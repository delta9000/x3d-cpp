#include "loss_report.hpp"

#include "detail.hpp"

#include "AssetImport.hpp"
#include "X3DProto.hpp"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <system_error>

namespace x3d::cli {

using detail::escapeString;

namespace {
// The `format` of the report. What raises it:
// docs/wiki/reference/subsystems/cli-suite.md, section JSON formats.
constexpr int kFormat = 1;
} // namespace

void Loss::name(const sdk::X3DNode &node) {
    if (nodes.size() >= kMaxNodes) return;
    for (const Node &named : nodes)
        if (named.type == node.nodeTypeName() && named.def == node.getDEF() &&
            named.line == node.sourceLine())
            return;
    nodes.push_back({node.nodeTypeName(), node.getDEF(), node.sourceLine()});
}

void LossReport::addImportLosses(const x3d::runtime::importer::ImportReport &report, const std::string &file) {
    namespace imp = x3d::runtime::importer;
    for (auto &w : report.allWarnings())
        add({.content = imp::contentName(w.content),
             .dropped = w.effect == imp::ImportWarning::Effect::Dropped,
             .message = std::move(w.message),
             .count = w.count,
             .file = file});
}

void LossReport::addReaderLosses(const sdk::X3DDocument &doc, bool keepsUnknownNodes, const std::string &file) {
    using Kind = x3d::runtime::ReaderWarning::Kind;
    for (const auto &w : doc.readerWarnings) {
        Loss loss{.content = "node", .message = w.detail, .line = w.line, .file = file};
        switch (w.kind) {
            case Kind::UnknownNode:
                if (w.preserved && keepsUnknownNodes) continue;
                // The reader's text says who keeps the node; this output does not.
                if (const auto kept = loss.message.find(" kept as opaque content"); w.preserved && kept != std::string::npos)
                    loss.message = loss.message.substr(0, kept) + " has no form in the output";
                break;
            case Kind::UnknownField:
            case Kind::Syntax:
                // A kept node is one that moved to the field that takes it; a kept
                // Syntax note discarded nothing.
                if (w.preserved && w.kind == Kind::Syntax) continue;
                loss.dropped = !w.preserved;
                loss.content = w.kind == Kind::Syntax ? "syntax" : "field";
                break;
            case Kind::CyclicUse: break;
            case Kind::Value:
                loss.content = "value";
                loss.dropped = false;
                break;
            case Kind::ProfileCoerced:
                loss.content = "header";
                loss.dropped = false;
                break;
            case Kind::NameConflict:
            case Kind::Version: continue; // kept as written
        }
        add(std::move(loss));
    }
}

void LossReport::addSceneLosses(const sdk::X3DDocument &doc, const std::string &file, bool read, bool loads) {
    using Proto = x3d::runtime::ProtoWarning::Kind;
    for (const auto &w : doc.protoWarnings)
        if (w.kind == Proto::MissingDeclaration ? read
                                                : loads && (w.kind == Proto::UnresolvedExtern || w.kind == Proto::RecursionLimit))
            add({.content = "node", .message = w.detail, .line = w.line, .file = file, .subject = w.instanceName});
        else if (read && (w.kind == Proto::UnknownField || w.kind == Proto::InterfaceMismatch))
            add({.content = "field", .message = w.detail, .line = w.line, .file = file, .subject = w.instanceName});
    using Link = x3d::runtime::InlineWarning::Kind;
    for (const auto &w : doc.inlineWarnings)
        if (loads && w.kind != Link::SourceWarning && w.kind != Link::CapabilityMismatch)
            add({.content = "file", .message = w.detail, .line = w.line, .file = file, .subject = w.inlineDEF});
}

bool LossReport::lossy() const {
    // Most published scenes carry <meta> statements; losing them changes
    // nothing that shows or runs, and would make the exit code say little.
    return std::any_of(losses_.begin(), losses_.end(),
                       [](const Loss &l) { return l.dropped && l.content != "metadata"; });
}

void LossReport::write(const std::string &input, const std::string &output, int exitCode) const {
    if (!asked_) return;
    if (!path_.empty()) {
        namespace fs = std::filesystem;
        // A file system can spell one file two ways that only show once it exists.
        std::error_code ec;
        if (!output.empty() && fs::equivalent(path_, output, ec))
            throw std::runtime_error("--report names the output file");
        if (const fs::path parent = fs::path(path_).parent_path(); !parent.empty())
            fs::create_directories(parent, ec); // else writeOutput says why not
    }
    detail::writeOutput(path_, json(input, output, exitCode));
}

int LossReport::run(const std::string &input, const std::string &output,
                    const std::function<int()> &command) {
    if (asked_ && path_.empty() && output.empty())
        throw UsageError("--report - and the output cannot both go to stdout");
    if (asked_ && !path_.empty()) {
        // Overwriting either would lose it.
        namespace fs = std::filesystem;
        const auto same = [&](const std::string &other) {
            if (other.empty()) return false;
            std::error_code ec, ec2;
            const auto a = fs::weakly_canonical(fs::absolute(path_, ec), ec);
            const auto b = fs::weakly_canonical(fs::absolute(other, ec2), ec2);
            return (!ec && !ec2 && a == b) || fs::equivalent(path_, other, ec);
        };
        if (same(input)) throw UsageError("--report names the input file");
        if (same(output)) throw UsageError("--report names the output file");
    }
    int exitCode = 0;
    try {
        exitCode = command();
    } catch (const UsageError &) {
        throw;
    } catch (const std::exception &e) {
        try {
            error_ = e.what();
            write(input, output, 2);
        } catch (const std::exception &report) {
            std::cerr << "error: --report: " << report.what() << "\n";
        }
        throw;
    }
    if (exitCode == 0 && failOnLoss_ && lossy()) exitCode = kExitLoss;
    write(input, output, exitCode);
    return exitCode;
}

std::string LossReport::json(const std::string &input, const std::string &output, int exitCode) const {
    const char *status = exitCode == 2                       ? "failed"
                         : exitCode == 3                     ? "invalid"
                         : exitCode == kExitLoss && !error_.empty() ? "refused"
                         : lossy()                           ? "lossy"
                                                             : "ok";
    std::string out = "{\n  \"format\": " + std::to_string(kFormat) + ",\n  \"command\": " +
                      escapeString(command_) + ",\n  \"input\": " + escapeString(input) +
                      ",\n  \"output\": " + escapeString(output.empty() ? "-" : output) +
                      ",\n  \"status\": \"" + status + "\",\n  \"exitCode\": " + std::to_string(exitCode);
    if (!error_.empty()) out += ",\n  \"error\": " + escapeString(error_);
    out += ",\n  \"losses\": [";
    for (std::size_t i = 0; i < losses_.size(); ++i) {
        const Loss &l = losses_[i];
        out += (i ? ",\n    {" : "\n    {");
        out += "\"content\": " + escapeString(l.content) + ", \"effect\": \"" +
               (l.dropped ? "dropped" : "approximated") + "\", \"count\": " + std::to_string(l.count) +
               ", \"message\": " + escapeString(l.message);
        if (!l.file.empty()) out += ", \"file\": " + escapeString(l.file);
        if (l.line) out += ", \"line\": " + std::to_string(l.line);
        if (!l.nodes.empty()) {
            out += ", \"nodes\": [";
            for (std::size_t n = 0; n < l.nodes.size(); ++n) {
                const Loss::Node &node = l.nodes[n];
                out += (n ? ", {" : "{");
                out += "\"type\": " + escapeString(node.type);
                if (!node.def.empty()) out += ", \"def\": " + escapeString(node.def);
                if (node.line) out += ", \"line\": " + std::to_string(node.line);
                out += "}";
            }
            out += "]";
        }
        out += "}";
    }
    out += losses_.empty() ? "]" : "\n  ]";
    out += ",\n  \"stats\": {";
    for (std::size_t i = 0; i < stats_.size(); ++i)
        out += std::string(i ? ", " : "") + escapeString(stats_[i].first) + ": " + std::to_string(stats_[i].second);
    return out + "}\n}\n";
}

} // namespace x3d::cli
