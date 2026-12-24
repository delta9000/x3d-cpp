// GlslPreprocessor.hpp — tokens of a GLSL stage after its preprocessor
// directives have run. The first step of ShaderTranslate.
//
// Sources come from scene files, so every cost is bounded: source bytes, tokens
// (also those macro expansion produces), nesting of conditionals, macro
// arguments and #if expressions. A source past a bound is an error.
#ifndef X3D_RUNTIME_EXTRACT_GLSL_PREPROCESSOR_HPP
#define X3D_RUNTIME_EXTRACT_GLSL_PREPROCESSOR_HPP

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime::extract::glsl {

inline constexpr std::size_t kMaxSourceBytes = std::size_t{1} << 20;
inline constexpr std::size_t kMaxTokens = std::size_t{1} << 18;
inline constexpr int kMaxNesting = 64;

/// A source that cannot be translated. The message is for the scene's author.
struct GlslError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct Token {
  enum class Kind : std::uint8_t { Identifier, Number, Punctuator };
  Kind kind = Kind::Punctuator;
  std::string text;
  bool is(std::string_view s) const { return text == s; }
  bool identifier() const { return kind == Kind::Identifier; }
};
using Tokens = std::vector<Token>;

/// The tokens of `text`, comments left out. Throws GlslError.
Tokens tokenize(std::string_view text);

/// `tokens` as source text, one statement per line.
std::string spell(std::span<const Token> tokens);

/// The value of an integer constant expression: literals, the operators of
/// C and the names `constant` knows. Nothing when it is not one.
std::optional<std::int64_t>
evaluateInteger(std::span<const Token> tokens,
                const std::function<std::optional<std::int64_t>(const std::string &)> &constant);

struct Preprocessed {
  Tokens tokens; // without directives, macros expanded
  int version = 0; // of the #version line; 0 without one
};

/// Run the directives of `source`. `prelude` is text of #define lines that
/// comes first. Throws GlslError.
Preprocessed preprocess(std::string_view source, std::string_view prelude);

} // namespace x3d::runtime::extract::glsl

#endif // X3D_RUNTIME_EXTRACT_GLSL_PREPROCESSOR_HPP
