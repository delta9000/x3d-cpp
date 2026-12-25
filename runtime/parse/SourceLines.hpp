// SourceLines.hpp — line numbers for the readers' diagnostics.
#ifndef X3D_PARSE_SOURCE_LINES_HPP
#define X3D_PARSE_SOURCE_LINES_HPP

#include "FieldValueIO.hpp"
#include "X3DProto.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace x3d::codec {

/// The 1-based line of a byte offset in one text. Every line start is indexed
/// up front, so a lookup costs a binary search.
class SourceLines {
public:
  SourceLines() = default;
  explicit SourceLines(std::string_view text) {
    const char *const begin = text.data(), *const end = begin + text.size();
    for (const char *p = begin; p != end; ++p) {
      p = static_cast<const char *>(std::memchr(p, '\n', static_cast<std::size_t>(end - p)));
      if (!p) break;
      ends_.push_back(static_cast<std::size_t>(p - begin));
    }
  }
  std::uint32_t lineAt(std::size_t offset) const {
    // size_t: ptrdiff_t has 32 bits on wasm32 and cannot hold the largest uint32_t.
    const auto before = static_cast<std::size_t>(
        std::lower_bound(ends_.begin(), ends_.end(), offset) - ends_.begin());
    return static_cast<std::uint32_t>(
        std::min<std::size_t>(before, std::numeric_limits<std::uint32_t>::max() - 1) + 1);
  }

private:
  std::vector<std::size_t> ends_; // offset of each '\n'
};

/// Gives each warning the line of the statement being read when it was
/// recorded. A reader opens a Scope per statement; warnings recorded inside it
/// and outside any nested Scope get its line.
class StatementLines {
public:
  StatementLines(std::vector<runtime::ReaderWarning> &reader,
                 std::vector<runtime::ProtoWarning> &proto)
      : reader_(reader), proto_(proto) {}
  StatementLines(const StatementLines &) = delete;
  StatementLines &operator=(const StatementLines &) = delete;

  void reset() {
    readerDone_ = protoDone_ = 0;
    line_ = 0;
    setValueDiagnosticLine(0);
  }
  std::uint32_t line() const { return line_; }

  /// Name each warning's line in its text. Call once, after the last Scope.
  void finish() {
    const auto name = [](auto &warning) {
      const auto line = std::exchange(warning.line, 0);
      runtime::setWarningLine(warning, line);
    };
    for (auto &warning : reader_) name(warning);
    for (auto &warning : proto_) name(warning);
  }

  class Scope {
  public:
    Scope(StatementLines &owner, std::uint32_t line) : owner_(owner), outer_(owner.line_) {
      owner_.moveTo(line);
    }
    ~Scope() { owner_.moveTo(outer_); }
    Scope(const Scope &) = delete;
    Scope &operator=(const Scope &) = delete;

  private:
    StatementLines &owner_;
    std::uint32_t outer_;
  };

private:
  void moveTo(std::uint32_t line) noexcept {
    for (; readerDone_ < reader_.size(); ++readerDone_)
      if (reader_[readerDone_].line == 0) reader_[readerDone_].line = line_;
    for (; protoDone_ < proto_.size(); ++protoDone_)
      if (proto_[protoDone_].line == 0) proto_[protoDone_].line = line_;
    line_ = line;
    setValueDiagnosticLine(line);
  }

  std::vector<runtime::ReaderWarning> &reader_;
  std::vector<runtime::ProtoWarning> &proto_;
  std::size_t readerDone_ = 0, protoDone_ = 0;
  std::uint32_t line_ = 0;
};

} // namespace x3d::codec

#endif // X3D_PARSE_SOURCE_LINES_HPP
