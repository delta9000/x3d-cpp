// Audit a scene directory and emit JSONL findings.
// Findings are data: a sweep that finds some still exits 0.
// A missing directory is skipped for portable ctest runs.
#include "cli_args.hpp"
#include "corpus_audit.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace audit = x3d::audit;
namespace sdk = x3d::sdk;
namespace fs = std::filesystem;

namespace {

const char *const kUsage =
    "usage: x3d_corpus_audit <dir> [options]\n"
    "\n"
    "  Check every scene file under <dir> that parses: finite bounds, repeatable\n"
    "  ticks and extraction, and a write and re-read in each encoding. Findings go\n"
    "  to a JSON Lines file, one object per line; stdout gets one line per file and\n"
    "  a summary. A <dir> that does not exist is skipped with exit 0.\n"
    "\n"
    "  Options:\n"
    "    --out PATH            findings file\n"
    "                          (default /tmp/corpus_audit_findings.jsonl)\n"
    "    --limit N             audit only the first N files, in path order\n"
    "    --roundtrip-limit N   write and re-read only the first N parsed files\n"
    "    --invariants-only     do not write and re-read any file\n"
    "    --quiet               print only the summary\n"
    "\n"
    "  Exit codes: 0 done, findings included, 1 usage error, 2 the findings file\n"
    "  cannot be written.\n";

struct Options {
  std::string dir;
  int limit = -1;
  int roundtripLimit = -1; // -1 = all parsed files.
  bool invariantsOnly = false;
  bool quiet = false;
  std::string out = "/tmp/corpus_audit_findings.jsonl";
};

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return s;
}

bool isSceneFile(const fs::path &p) {
  const std::string ext = lower(p.extension().string());
  return ext == ".x3d" || ext == ".x3dv" || ext == ".wrl" || ext == ".json" ||
         ext == ".x3dz" || ext == ".x3dvz" || ext == ".wrz";
}

// Minimal JSON string escaper (control chars, quotes, backslashes).
std::string jesc(const std::string &s) {
  std::string o;
  o.reserve(s.size() + 8);
  for (char c : s) {
    switch (c) {
    case '"': o += "\\\""; break;
    case '\\': o += "\\\\"; break;
    case '\n': o += "\\n"; break;
    case '\r': o += "\\r"; break;
    case '\t': o += "\\t"; break;
    default:
      if (static_cast<unsigned char>(c) < 0x20) {
        char buf[8];
        std::snprintf(buf, sizeof buf, "\\u%04x", c & 0xff);
        o += buf;
      } else {
        o += c;
      }
    }
  }
  return o;
}

void writeJsonl(std::ostream &os, const audit::Finding &f) {
  os << '{' << "\"file\":\"" << jesc(f.file) << "\","
     << "\"check\":\"" << jesc(f.check) << "\","
     << "\"encoding\":\"" << jesc(f.encoding) << "\","
     << "\"nodeType\":\"" << jesc(f.nodeType) << "\","
     << "\"detail\":\"" << jesc(f.detail) << "\","
     << "\"signature\":\"" << jesc(f.signature) << "\"}" << '\n';
}

int run(const std::vector<std::string> &args) {
  if (args.empty()) {
    std::cerr << kUsage;
    return 1;
  }
  x3d::cli::Args walk(args);
  if (walk.wantsHelp()) {
    std::cout << kUsage;
    return 0;
  }
  constexpr int kMax = std::numeric_limits<int>::max();
  Options a;
  // An unknown flag or a second directory would silently switch a check off.
  for (std::string v; walk.next();) {
    if (walk.value("--out", a.out)) continue;
    if (walk.value("--limit", v)) a.limit = x3d::cli::parseInteger("--limit", v, 0, kMax);
    else if (walk.value("--roundtrip-limit", v))
      a.roundtripLimit = x3d::cli::parseInteger("--roundtrip-limit", v, 0, kMax);
    else if (walk.flag("--invariants-only")) a.invariantsOnly = true;
    else if (walk.flag("--quiet")) a.quiet = true;
    else walk.input(a.dir);
  }
  if (a.dir.empty()) throw x3d::cli::UsageError("missing directory");

  std::error_code ec;
  if (!fs::exists(a.dir, ec) || !fs::is_directory(a.dir, ec)) {
    std::cout << "SKIPPED: audit dir not present: " << a.dir << "\n";
    return 0; // portable: a machine without the corpus is not a failure.
  }

  // Collect + sort for determinism.
  std::vector<fs::path> files;
  for (auto it = fs::recursive_directory_iterator(
           a.dir, fs::directory_options::skip_permission_denied, ec);
       it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (ec) { ec.clear(); continue; }
    if (it->is_regular_file(ec) && isSceneFile(it->path()))
      files.push_back(it->path());
  }
  std::sort(files.begin(), files.end());
  if (a.limit >= 0 && files.size() > static_cast<std::size_t>(a.limit))
    files.resize(static_cast<std::size_t>(a.limit));

  std::ofstream jsonl(a.out, std::ios::trunc);
  if (!jsonl) throw std::runtime_error("cannot write '" + a.out + "'");

  long total = 0, parsed = 0, parseErr = 0, rtRan = 0;
  long long findingCount = 0;
  std::map<std::string, long long> byCheck, byEnc, bySig;

  const auto t0 = std::chrono::steady_clock::now();
  for (const fs::path &p : files) {
    ++total;
    const std::string rel = fs::relative(p, a.dir, ec).string();

    sdk::X3DDocument doc;
    try {
      doc = sdk::parseFile(p.string());
    } catch (const std::exception &) {
      ++parseErr; // parse-reject: skip — not this audit's concern.
      continue;
    }
    ++parsed;

    audit::AuditOptions ao;
    ao.invariantsOnly = a.invariantsOnly;
    ao.doRoundTrip = !a.invariantsOnly &&
                     (a.roundtripLimit < 0 || rtRan < a.roundtripLimit);
    if (ao.doRoundTrip) ++rtRan;

    std::vector<audit::Finding> findings;
    // A crash in one file should not lose the whole run's JSONL; guard the
    // per-file audit so a thrown (non-aborting) failure still records + moves on.
    try {
      audit::auditDocument(doc, rel, ao, findings);
    } catch (const std::exception &ex) {
      findings.push_back(audit::makeFinding(
          rel, "audit-throw", "", "",
          std::string("audit driver threw: ") + ex.what()));
    }

    for (const audit::Finding &f : findings) {
      writeJsonl(jsonl, f);
      ++findingCount;
      ++byCheck[f.check];
      if (!f.encoding.empty()) ++byEnc[f.encoding];
      ++bySig[f.signature];
    }
    if (!a.quiet)
      std::cout << (findings.empty() ? "CLEAN " : "FIND  ") << rel << "  ("
                << findings.size() << " finding(s))\n";
  }
  if (!jsonl.flush()) throw std::runtime_error("cannot write '" + a.out + "'");
  const auto t1 = std::chrono::steady_clock::now();
  const double secs = std::chrono::duration<double>(t1 - t0).count();

  std::cout << "\n=============== CORPUS AUDIT SUMMARY ===============\n";
  std::cout << "dir              : " << a.dir << "\n";
  std::cout << "files seen       : " << total << "  in " << secs << "s\n";
  std::cout << "parsed OK        : " << parsed << "\n";
  std::cout << "parse-rejects    : " << parseErr << "  (skipped)\n";
  std::cout << "round-trip ran   : " << rtRan
            << (a.invariantsOnly ? "  (--invariants-only)" : "") << "\n";
  std::cout << "findings         : " << findingCount << "\n";
  std::cout << "findings JSONL   : " << a.out << "\n";

  auto dumpMap = [](const char *title, const std::map<std::string, long long> &m) {
    if (m.empty()) return;
    std::vector<std::pair<std::string, long long>> v(m.begin(), m.end());
    std::sort(v.begin(), v.end(),
              [](auto &x, auto &y) { return x.second > y.second; });
    std::cout << "\n-- " << title << " --\n";
    for (const auto &kv : v)
      std::cout << "  " << kv.second << "  " << kv.first << "\n";
  };
  dumpMap("by check", byCheck);
  dumpMap("by encoding", byEnc);

  // Top signatures — cap the print.
  if (!bySig.empty()) {
    std::vector<std::pair<std::string, long long>> v(bySig.begin(), bySig.end());
    std::sort(v.begin(), v.end(),
              [](auto &x, auto &y) { return x.second > y.second; });
    std::cout << "\n-- top signatures (cluster heads) --\n";
    int shown = 0;
    for (const auto &kv : v) {
      if (shown++ >= 25) break;
      std::cout << "  " << kv.second << "  " << kv.first << "\n";
    }
    if (static_cast<int>(v.size()) > 25)
      std::cout << "  ... and " << (v.size() - 25) << " more signature(s)\n";
  }
  std::cout << "===================================================\n";
  return 0;
}

} // namespace

int main(int argc, char **argv) {
  return x3d::cli::runCommand("x3d_corpus_audit",
                              [&] { return run({argv + 1, argv + argc}); });
}
