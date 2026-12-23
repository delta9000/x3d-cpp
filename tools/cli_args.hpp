// Command-line arguments of the x3d tools: one walk over the options, and one
// form of usage error.
#ifndef X3D_TOOLS_CLI_ARGS_HPP
#define X3D_TOOLS_CLI_ARGS_HPP

#include <cmath>
#include <cstddef>
#include <exception>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::cli {

/// A command line the tool cannot act on. runCommand() reports it, exit 1.
struct UsageError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

/// Walks one command's arguments. After next(), ask flag() and value() for
/// each option the command has, then hand anything else to positional().
/// A long option takes its value as `--name V` or `--name=V`, and `--` ends
/// the options.
class Args {
public:
  explicit Args(const std::vector<std::string> &args) : args_(args) {}

  /// Whether --help or -h stands among the options, or as the value of one.
  bool wantsHelp() const {
    for (const auto &a : args_) {
      if (a == "--") return false;
      if (a == "--help" || a == "-h") return true;
    }
    return false;
  }

  bool next() {
    if (!optionsEnded_ && at_ < args_.size() && args_[at_] == "--") {
      optionsEnded_ = true;
      ++at_;
    }
    if (at_ >= args_.size()) return false;
    current_ = args_[at_++];
    name_ = current_;
    inline_ = false;
    if (const auto eq = current_.find('='); isOption() && current_.starts_with("--") &&
                                            eq != std::string::npos) {
      name_ = current_.substr(0, eq);
      inline_ = true;
    }
    return true;
  }

  /// The current argument is the option `name`, which takes no value.
  bool flag(std::string_view name) const {
    if (!isOption() || name_ != name) return false;
    if (inline_) throw UsageError(name_ + " takes no value");
    return true;
  }

  /// The current argument is the option `name`; its value goes to `out`.
  bool value(std::string_view name, std::string &out) {
    if (!isOption() || name_ != name) return false;
    if (inline_) {
      out = current_.substr(name_.size() + 1);
    } else {
      // The next option is not a value: `-o --json` must not write a file
      // called --json.
      if (at_ >= args_.size() || looksLikeOption(args_[at_]))
        throw UsageError(name_ + " requires a value");
      out = args_[at_++];
    }
    if (out.empty()) throw UsageError(name_ + " requires a value");
    return true;
  }

  /// An output path option, given at most once; `-` names stdout, as leaving
  /// the option out does.
  bool output(std::string_view name, std::string &out) {
    std::string path;
    if (!value(name, path)) return false;
    setOutput(path, out);
    return true;
  }

  void setOutput(const std::string &path, std::string &out) {
    if (haveOutput_) throw UsageError("more than one output path: " + path);
    haveOutput_ = true;
    out = path == "-" ? std::string() : path;
  }

  /// The current argument, which no option of the command matched.
  const std::string &positional() const {
    if (isOption()) throw UsageError("unknown option: " + name_);
    if (current_.empty()) throw UsageError("empty argument");
    return current_;
  }

  /// Stores the current argument as the command's one input path.
  void input(std::string &out) const {
    const std::string &path = positional();
    if (!out.empty()) throw UsageError("unexpected argument: " + path);
    out = path;
  }

private:
  static bool looksLikeOption(const std::string &a) {
    // -5 and "-5 0 0 -> 5 0 0 over 1" are values.
    return a.starts_with("--") ||
           (a.size() == 2 && a[0] == '-' &&
            ((a[1] >= 'a' && a[1] <= 'z') || (a[1] >= 'A' && a[1] <= 'Z')));
  }
  bool isOption() const { return !optionsEnded_ && current_.size() > 1 && current_[0] == '-'; }

  const std::vector<std::string> &args_;
  std::size_t at_ = 0;
  std::string current_, name_;
  bool inline_ = false, optionsEnded_ = false, haveOutput_ = false;
};

/// The whole of `text` as a finite number.
inline double parseNumber(std::string_view option, const std::string &text) {
  std::size_t used = 0;
  double v = std::numeric_limits<double>::quiet_NaN();
  try {
    v = std::stod(text, &used);
  } catch (const std::logic_error &) {
    used = 0;
  }
  if (used == 0 || used != text.size() || !std::isfinite(v))
    throw UsageError(std::string(option) + " requires a finite number, not '" + text + "'");
  return v;
}

/// The whole of `text` as an integer from `low` to `high`.
inline int parseInteger(std::string_view option, const std::string &text, int low, int high) {
  std::size_t used = 0;
  int v = 0;
  try {
    v = std::stoi(text, &used);
  } catch (const std::logic_error &) {
    used = 0;
  }
  if (used == 0 || used != text.size() || v < low || v > high) {
    std::string range = high == std::numeric_limits<int>::max()
                            ? "of at least " + std::to_string(low)
                            : "from " + std::to_string(low) + " to " + std::to_string(high);
    throw UsageError(std::string(option) + " requires an integer " + range + ", not '" + text +
                     "'");
  }
  return v;
}

/// Runs one command and turns what it throws into an exit code: 1 for a usage
/// error, with a pointer to the command's help, and 2 for any other failure.
inline int runCommand(const std::string &command, const std::function<int()> &run) {
  try {
    return run();
  } catch (const UsageError &e) {
    std::cerr << "error: " << e.what() << "\nRun '" << command << " --help' for usage.\n";
    return 1;
  } catch (const std::exception &e) {
    std::cerr << "error: " << e.what() << "\n";
    return 2;
  }
}

} // namespace x3d::cli

#endif
