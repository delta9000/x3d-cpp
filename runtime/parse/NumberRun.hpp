// Decodes a numeric field value straight from an encoding's source text,
// without a token or a string per number. The ClassicVRML, VRML97 and JSON
// readers try this first and keep FieldValueIO as the general decoder, which
// also owns the value diagnostics.
#ifndef X3D_PARSE_NUMBER_RUN_HPP
#define X3D_PARSE_NUMBER_RUN_HPP

#include "x3d/core/X3Dtypes.hpp"
#include "CoreTypes.hpp"

#include <any>
#include <cstddef>
#include <string_view>

namespace x3d::codec {

/// Read a value of numeric `type` from `text` at `pos`: one tuple for an SF
/// type, or tuples up to a `]` or the end of `text` for an MF type. Numbers
/// are separated by whitespace, commas and VRML `#` comments. On success `pos`
/// is just past the last SF number, or past the `]`.
///
/// Returns an empty any, with `pos` unchanged, for a type this does not cover
/// and for any text the general decoder must judge: a partial tuple, a number
/// outside the type's range, a leading `+`, hexadecimal, or another token.
/// Throws ParseResourceLimitError past ParseLimits::maxFieldElements.
/// `elements`, when known, is how many numbers follow; it only sizes storage.
std::any readNumbers(X3DFieldType type, std::string_view text, std::size_t &pos,
                     std::size_t elements = 0);

} // namespace x3d::codec

#endif // X3D_PARSE_NUMBER_RUN_HPP
