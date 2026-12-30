// What a conversion did not carry over, as JSON (--report) and as an exit code
// (--fail-on-loss).
#ifndef X3D_CLI_LOSS_REPORT_HPP
#define X3D_CLI_LOSS_REPORT_HPP

#include "../cli_args.hpp"
#include "x3d/document.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace x3d::runtime::importer {
struct ImportReport;
}

namespace x3d::cli {

/// Exit code of a command that lost content, or that stopped before it would.
inline constexpr int kExitLoss = 4;

struct Loss {
    struct Node {
        std::string type;
        std::string def;
        std::uint32_t line = 0; ///< 0: unknown, or in another file than the input
    };
    std::string content;  ///< "material", "sound", ...; the "Loss report" table of cli-suite.md
    bool dropped = true;  ///< false: approximated
    std::string message;
    std::size_t count = 1;
    std::uint32_t line = 0;
    std::string file{};        ///< the inlined or EXTERNPROTO file it happened in, else empty
    std::string subject{};     ///< the PROTO instance or the DEF of the Inline it is about; not written
    std::vector<Node> nodes{}; ///< the first kMaxNodes of them
    static constexpr std::size_t kMaxNodes = 20;

    void name(const sdk::X3DNode &node);
};

class LossReport {
public:
    explicit LossReport(std::string command) : command_(std::move(command)) {}

    /// Reads --report and --fail-on-loss.
    bool option(Args &args) {
        std::string path;
        if (args.value("--report", path)) {
            if (asked_) throw UsageError("more than one --report");
            path_ = path == "-" ? std::string() : path;
            return asked_ = true;
        }
        return args.flag("--fail-on-loss") && (failOnLoss_ = true);
    }

    void add(Loss loss) { losses_.push_back(std::move(loss)); }
    /// What the reader discarded or replaced. An unknown node it kept counts
    /// when the output cannot hold one.
    void addReaderLosses(const sdk::X3DDocument &doc, bool keepsUnknownNodes, const std::string &file = {});
    /// The warnings of a model import.
    void addImportLosses(const x3d::runtime::importer::ImportReport &report, const std::string &file = {});
    /// PROTO instances and Inlines that did not resolve, for a command
    /// whose output holds what they stand for. `read`: what the document asks
    /// of its prototypes in vain; `loads`: the files it could not load.
    void addSceneLosses(const sdk::X3DDocument &doc, const std::string &file = {}, bool read = true, bool loads = true);
    /// Why the command gave up, for a body that returns an exit code instead
    /// of throwing.
    void setError(std::string error) { error_ = std::move(error); }
    const std::vector<Loss> &losses() const { return losses_; }
    void stat(std::string name, std::size_t value) { stats_.emplace_back(std::move(name), value); }

    /// Runs the command, writes the report, also when the command throws, and
    /// returns the exit code.
    int run(const std::string &input, const std::string &output, const std::function<int()> &command);

private:
    std::string json(const std::string &input, const std::string &output, int exitCode) const;
    bool lossy() const;
    void write(const std::string &input, const std::string &output, int exitCode) const;

    std::string command_, path_, error_;
    bool asked_ = false, failOnLoss_ = false;
    std::vector<Loss> losses_;
    std::vector<std::pair<std::string, std::size_t>> stats_;
};

} // namespace x3d::cli

#endif
