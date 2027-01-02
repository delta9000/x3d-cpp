// Reflection-based conversion between field values and X3D wire strings.
// Structural codecs handle nodes; reflection string thunks handle enums.

#ifndef X3D_FIELD_VALUE_IO_HPP
#define X3D_FIELD_VALUE_IO_HPP

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include "FieldValueFwd.hpp"

#include <any>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::codec {

struct WriterOptions;

// Enum tokens are bare identifiers; strip MFString-style quotes before matching.
std::string stripEnumQuotes(const std::string &wire);
// Normalize field-specific enum aliases before handing tokens to reflection.
std::string enumInputTokens(const std::string &wire, std::string_view nodeType,
                            std::string_view field);
// Multiple-value wire types; node fields are handled by structural codecs.
bool isMF(X3DFieldType type);

// Low-level scalar formatting. Floats/doubles use the shortest round-trippable
// representation so the writer's output re-parses to the same value.

std::string fmtFloat(float v);

std::string fmtDouble(double v);

std::string fmtBool(bool b);
// Tokenizer: split an X3D MF value into whitespace/comma-separated tokens.

std::vector<std::string> tokenize(const std::string &s);

// Locale-independent numeric parsing. from_chars always uses '.' as the
// decimal point (no locale involvement), unlike std::stof/std::stod which honor
// the global C++ locale's numpunct facet. A token that is not a finite number
// of the type (garbage, inf, nan, out of range) reads as 0.
float parseFloat(const std::string &s);
double parseDouble(const std::string &s);
// UNIT factors must be complete positive numbers; ordinary node field parsing
// remains lenient for compatibility with existing reader recovery behavior.
double parseUnitConversionFactor(const std::string &s);
int parseInt(const std::string &s);

// MFString parsing: X3D wraps each string in double quotes, e.g.
// '"a" "b c" "d"'. Text with no quoted string at its start is one string, all of
// it: 'Hello World' is not two. White space at either end is dropped and
// backslashes are kept. After a quoted string, a bare run ends at white space.
// Also accept the bracketed `[ "a" "b" ]` form (the canonical
// ClassicVRML wire form for any MF value per ISO/IEC 19776-2); strip a single
// leading '[' and trailing ']' before tokenizing so parseValue is symmetric
// with the bracketed emission that the VRML/JSON writers produce.
std::vector<std::string> parseMFString(const std::string &s);

// MFString writing: quote each element, escaping embedded quotes/backslashes.
std::string fmtMFString(const std::vector<std::string> &v);
// Matrix formatting helpers. SFMatrix3f/3d/4f/4d store an N×N C array in
// row-major order (matrix[row][col]); the X3D wire form is the N*N elements
// listed row-major, space-separated (fieldTypes.md §5.3.9-5.3.12).

template <typename M, int N> inline std::string fmtMatrixF(const M &m) {
  std::string out;
  for (int r = 0; r < N; ++r)
    for (int c = 0; c < N; ++c) {
      if (r || c)
        out += ' ';
      out += fmtFloat(m.matrix[r][c]);
    }
  return out;
}

template <typename M, int N> inline std::string fmtMatrixD(const M &m) {
  std::string out;
  for (int r = 0; r < N; ++r)
    for (int c = 0; c < N; ++c) {
      if (r || c)
        out += ' ';
      out += fmtDouble(m.matrix[r][c]);
    }
  return out;
}

template <typename M, int N> inline M parseMatrixF(const std::string &s) {
  auto t = tokenize(s);
  M m{};
  std::size_t i = 0;
  for (int r = 0; r < N; ++r)
    for (int c = 0; c < N; ++c, ++i)
      m.matrix[r][c] = (i < t.size()) ? parseFloat(t[i]) : 0.0f;
  return m;
}

template <typename M, int N> inline M parseMatrixD(const std::string &s) {
  auto t = tokenize(s);
  M m{};
  std::size_t i = 0;
  for (int r = 0; r < N; ++r)
    for (int c = 0; c < N; ++c, ++i)
      m.matrix[r][c] = (i < t.size()) ? parseDouble(t[i]) : 0.0;
  return m;
}
// SFImage formatting. Wire form: `width height numComponents` then width*height
// integers, one per pixel; each pixel packs numComponents bytes as a single
// unsigned number, high byte first (fieldTypes.md §5.3.6). `data` holds the raw
// width*height*numComponents bytes in the same left-to-right/bottom-to-top
// order the wire form uses.

std::string fmtImage(const SFImage &img);

// Parse one integer token, supporting 0x.. hexadecimal or decimal.
unsigned long parseImagePixel(const std::string &tok);

SFImage parseImageFrom(const std::vector<std::string> &t, std::size_t &i);

SFImage parseImage(const std::string &s);
// formatValue: std::any (per X3DFieldType) -> X3D wire string.
//   Returns the attribute/field text. SFNode/MFNode return "" (structural,
//   handled by the caller). SFEnum/MFEnum are handled via the FieldInfo string
//   thunks by the caller, not here.

std::string formatValue(X3DFieldType type, const std::any &v);
std::string formatValue(X3DFieldType type, const std::any &v,
                        const WriterOptions &options);
// parseValue: X3D wire string -> std::any (per X3DFieldType), ready for a
//   FieldInfo `set` thunk. Returns an empty std::any for types handled
//   elsewhere (nodes/enums) or unsupported here.

std::any parseValue(X3DFieldType type, const std::string &s);

// A PROTO instance's scalar fieldValue boxed as the interface field's type.
// A reader that met the instance without its declaration kept the attribute
// text (a std::string); that text is parsed as `type` here.
std::any typedFieldValue(X3DFieldType type, const std::any &v);

// checkValueSyntax: report why `s` is not a well-formed value of `type`, or
//   nullopt when it is. Checks numeric/boolean token syntax (finite numbers;
//   float-typed fields within float range) and tuple arity (an SFVec3f needs
//   exactly 3 numbers; an MFVec3f a multiple of 3). Strings, enums, nodes and
//   images are not checked. parseValue stays lenient: it pads short tuples
//   with 0, reads an unparsable, non-finite or out-of-range number as 0 and
//   drops a trailing partial MF tuple.
std::optional<std::string> checkValueSyntax(X3DFieldType type,
                                            const std::string &s);

// One malformed authored value seen while a ValueDiagnosticScope was active.
struct ValueDiagnostic {
  std::string node;    // node type name, or the PROTO name
  std::string field;   // X3D field name
  std::string value;   // the authored text (truncated to 64 characters)
  std::string problem; // checkValueSyntax's explanation
  std::uint32_t line = 0; // of the statement, 0 when unknown
  bool preserved = false; // the whole text was kept, so nothing is lost
  std::string message() const;
};

// While a scope is alive on this thread, readers that label a field with
// ValueFieldContext record each malformed value into `sink`. Scopes nest; an
// inner scope (a nested Inline or EXTERNPROTO parse) shadows the outer one.
class ValueDiagnosticScope {
public:
  explicit ValueDiagnosticScope(std::vector<ValueDiagnostic> &sink);
  ~ValueDiagnosticScope();
  ValueDiagnosticScope(const ValueDiagnosticScope &) = delete;
  ValueDiagnosticScope &operator=(const ValueDiagnosticScope &) = delete;

private:
  std::vector<ValueDiagnostic> *previous_;
};

// The line recorded with the value diagnostics that follow on this thread.
void setValueDiagnosticLine(std::uint32_t line) noexcept;

// The diagnostics this thread's sink holds, and dropping those after the first
// `count`, for a reader that reads its text again.
std::size_t valueDiagnosticCount() noexcept;
void truncateValueDiagnostics(std::size_t count);

// Record that a closed enumeration field kept its value because it does not
// have the authored `wire` token.
void noteEnumValue(const std::string &node, const FieldInfo &field, const std::string &wire);
void noteLayoutEnumSyntax(const FieldInfo &field, const std::string &wire);

// Check `wire` for `node.field` and record a diagnostic into the active scope.
// Also notes an MFString whose text is not in double quotes.
// No-op (and no parsing cost) when no scope is active.
void noteValueSyntax(const std::string &node, const std::string &field,
                     X3DFieldType type, const std::string &wire);
// noteValueSyntax followed by parseValue. A single value that is short a
// number, or has a token that starts with none, gives an empty std::any
// instead, and the diagnostic ends with `otherwise`: what the caller does then.
// A well-formed numeric MF value is checked and decoded in one pass.
std::any parseCheckedValue(const std::string &node, const std::string &field,
                           X3DFieldType type, const std::string &wire,
                           std::string_view otherwise = "the default is kept");
// `otherwise` for the value in a PROTO, Script or shader field declaration.
inline constexpr std::string_view kNoDeclaredValue = "the declaration has no value";

// §33.4.3: the first four words are signed MFInt32 header values. Texels
// also accept unsigned packed pixels from §5.3.6 and preserve their 32 bits.
x3d::core::MFInt32 parsePixelTexture3DImage(const std::string &wire);

// Strict text codec over FieldValue (runtime/FieldValue.hpp), for input that
// must be rejected rather than repaired: a wire protocol or a tool argument.
// The lenient parseValue above stays the reader's path.
// Include FieldValue.hpp for the complete FieldValueParse result.

// Parse X3D attribute-form text (the XML encoding's field syntax) as `type`.
// Every number must be a complete finite token that fits the type (SFFloat
// within float range, SFInt32 within 32 bits); SF tuples need exactly their
// arity and MF tuples a whole number of tuples; MFString elements must each be
// double-quoted with only \" and \\ escapes; SFImage needs exactly
// width*height pixels of at most numComponents bytes; enum tokens must be
// non-empty, bare or each wrapped in one pair of double quotes (`LEFT TOP` or
// `"LEFT" "TOP"`); whether a token is valid for a particular field is checked
// where the field is known. Node types have no text form and fail.
FieldValueParse parseFieldValue(X3DFieldType type, std::string_view text);

// Attribute-form text for `value`, shortest round-trip floats; parseFieldValue
// reads it back to an equal value. Empty for node types.
std::string formatFieldValue(const x3d::runtime::FieldValue &value);

} // namespace x3d::codec

#endif // X3D_FIELD_VALUE_IO_HPP
