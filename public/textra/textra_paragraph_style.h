// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_TEXTRA_PARAGRAPH_STYLE_H_
#define PUBLIC_TEXTRA_TEXTRA_PARAGRAPH_STYLE_H_

#include <textra/textra_style.h>
#include <textra/textra_value.h>

/* Paragraph style setters copy their inputs. Getters producing style handles
 * return independent copies. Spacing/indents use layout units unless explicitly
 * named _in_chars (font-relative character counts). Max lines = 0 is unlimited.
 * V1 defaults: LEFT/CENTER/ALPHABETIC alignment, AUTO direction, ANYWHERE wrap,
 * no indents/spacing/trim/ellipsis/punctuation compression, LEGACY inline
 * alignment, unlimited lines, automatic line height with factor=1. All boolean
 * options are false, including break_around_punctuation_allowed.
 */
typedef struct textra_punctuation_compress_config {
  uint32_t struct_size;
  uint32_t codepoint;
  textra_punctuation_type_t type; /* Default NONE. */
  float default_ratio;
  float line_edge_ratio;
  float adjacent_ratio;
} textra_punctuation_compress_config_t;

/* Bits 31..24 hold the textra_value_type_t tag. Bits 23..0 hold the stable
 * property number. Pass the full ID to textra_paragraph_style_set_property. */
typedef uint32_t textra_paragraph_style_property_t;
#define TEXTRA_PROPERTY_NUMBER(id) ((uint32_t)(id) & 0x00ffffffu)
#define TEXTRA_PROPERTY_VALUE_TYPE(id) ((textra_value_type_t)(id) >> 24)
#define TEXTRA_PROPERTY_ID(type, number) \
  (((uint32_t)(type) << 24) | TEXTRA_PROPERTY_NUMBER(number))

/* INT64, converted to uint32_t. */
#define TEXTRA_PROPERTY_MAX_LINES TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 1)

/* STRING. The style copies UTF-8 text. An empty string clears the ellipsis.
 * Use textra_paragraph_style_set_ellipsis_delegate() for delegates. */
#define TEXTRA_PROPERTY_ELLIPSIS TEXTRA_PROPERTY_ID(TEXTRA_VALUE_STRING, 2)

/* INT64, converted to uint8_t before the setter checks the enum or flags. */
#define TEXTRA_PROPERTY_HORIZONTAL_ALIGNMENT \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 3)
#define TEXTRA_PROPERTY_VERTICAL_ALIGNMENT \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 4)
#define TEXTRA_PROPERTY_DOMINANT_BASELINE \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 5)
#define TEXTRA_PROPERTY_WRITE_DIRECTION \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 6)
#define TEXTRA_PROPERTY_LINE_HEIGHT_TRIM \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 7)
#define TEXTRA_PROPERTY_INLINE_ALIGNMENT_MODE \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 8)
#define TEXTRA_PROPERTY_OVERFLOW_WRAP TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 9)
#define TEXTRA_PROPERTY_PUNCTUATION_COMPRESS \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 10)

/* BOOL. */
#define TEXTRA_PROPERTY_LINE_HEIGHT_OVERRIDE \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_BOOL, 11)
#define TEXTRA_PROPERTY_HALF_LEADING TEXTRA_PROPERTY_ID(TEXTRA_VALUE_BOOL, 12)
#define TEXTRA_PROPERTY_TEXT_BOUNDS_ENABLED \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_BOOL, 13)
#define TEXTRA_PROPERTY_BREAK_AROUND_PUNCTUATION_ALLOWED \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_BOOL, 14)
#define TEXTRA_PROPERTY_ELLIPSIS_USES_DEFAULT_FOREGROUND \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_BOOL, 15)

/* INT64, converted to int32_t. */
#define TEXTRA_PROPERTY_START_INDENT_IN_CHARS \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 16)
#define TEXTRA_PROPERTY_END_INDENT_IN_CHARS \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 17)
#define TEXTRA_PROPERTY_FIRST_LINE_INDENT_IN_CHARS \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 18)
#define TEXTRA_PROPERTY_HANGING_INDENT_IN_CHARS \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_INT64, 19)

/* Property number 20 is reserved for the justification threshold. */

/* DOUBLE, converted to float for the corresponding typed setter. */
#define TEXTRA_PROPERTY_SPACING_BEFORE \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 21)
#define TEXTRA_PROPERTY_SPACING_AFTER \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 22)
#define TEXTRA_PROPERTY_LINE_SPACE_BEFORE \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 23)
#define TEXTRA_PROPERTY_LINE_SPACE_AFTER \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 24)
#define TEXTRA_PROPERTY_START_INDENT TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 25)
#define TEXTRA_PROPERTY_END_INDENT TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 26)
#define TEXTRA_PROPERTY_FIRST_LINE_INDENT \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 27)
#define TEXTRA_PROPERTY_HANGING_INDENT \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 28)
#define TEXTRA_PROPERTY_LINE_HEIGHT_IN_PX_EXACT \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 29)
#define TEXTRA_PROPERTY_LINE_HEIGHT_IN_PX_AT_LEAST \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 30)
#define TEXTRA_PROPERTY_LINE_HEIGHT_IN_PERCENT \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 31)
#define TEXTRA_PROPERTY_LINE_HEIGHT_FACTOR \
  TEXTRA_PROPERTY_ID(TEXTRA_VALUE_DOUBLE, 32)

TEXTRA_EXTERN_C_BEGIN

/* Set one property using the same semantics as its typed setter. All input
 * storage is borrowed for this call. Errors leave the style unchanged.
 * A mismatch with the ID's type tag returns INVALID_ARGUMENT. Scalar values
 * ignore size. INT64 inputs must be in [INT32_MIN, UINT32_MAX] before
 * conversion to the setter's parameter type. Numeric overflow returns
 * OUT_OF_RANGE. Unknown IDs and unsupported enum values after conversion
 * return UNSUPPORTED.
 * Use the typed setters for default style, combined height/rule values and
 * per-codepoint punctuation configurations. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_set_property(
    textra_paragraph_style_t* style,
    textra_paragraph_style_property_t property_id, textra_value_t value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_create(textra_paragraph_style_t** out_style);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_clone(const textra_paragraph_style_t* source,
                             textra_paragraph_style_t** out_paragraph_style);
TEXTRA_API void TEXTRA_CALL
textra_paragraph_style_destroy(textra_paragraph_style_t* paragraph_style);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_set_default_style(
    textra_paragraph_style_t* style, const textra_style_t* default_style);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_get_default_style(
    const textra_paragraph_style_t* style, textra_style_t** out_default_style);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_horizontal_alignment(
    textra_paragraph_style_t* paragraph_style,
    textra_horizontal_alignment_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_horizontal_alignment(
    const textra_paragraph_style_t* paragraph_style,
    textra_horizontal_alignment_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_vertical_alignment(
    textra_paragraph_style_t* paragraph_style,
    textra_vertical_alignment_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_vertical_alignment(
    const textra_paragraph_style_t* paragraph_style,
    textra_vertical_alignment_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_dominant_baseline(
    textra_paragraph_style_t* paragraph_style,
    textra_dominant_baseline_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_dominant_baseline(
    const textra_paragraph_style_t* paragraph_style,
    textra_dominant_baseline_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_write_direction(
    textra_paragraph_style_t* paragraph_style, textra_write_direction_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_write_direction(
    const textra_paragraph_style_t* paragraph_style,
    textra_write_direction_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_spacing_before(
    textra_paragraph_style_t* paragraph_style, float value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_spacing_before(
    const textra_paragraph_style_t* paragraph_style, float* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_set_spacing_after(
    textra_paragraph_style_t* paragraph_style, float value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_get_spacing_after(
    const textra_paragraph_style_t* paragraph_style, float* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_line_height_trim(
    textra_paragraph_style_t* paragraph_style, textra_line_height_trim_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_line_height_trim(
    const textra_paragraph_style_t* paragraph_style,
    textra_line_height_trim_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_inline_alignment_mode(
    textra_paragraph_style_t* paragraph_style,
    textra_inline_alignment_mode_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_inline_alignment_mode(
    const textra_paragraph_style_t* paragraph_style,
    textra_inline_alignment_mode_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_line_space_before(
    textra_paragraph_style_t* paragraph_style, float value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_line_space_before(
    const textra_paragraph_style_t* paragraph_style, float* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_line_space_after(
    textra_paragraph_style_t* paragraph_style, float value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_line_space_after(
    const textra_paragraph_style_t* paragraph_style, float* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_set_max_lines(
    textra_paragraph_style_t* paragraph_style, uint32_t value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_get_max_lines(
    const textra_paragraph_style_t* paragraph_style, uint32_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_line_height_override(
    textra_paragraph_style_t* paragraph_style, textra_bool_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_line_height_override(
    const textra_paragraph_style_t* paragraph_style, textra_bool_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_set_half_leading(
    textra_paragraph_style_t* paragraph_style, textra_bool_t value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_get_half_leading(
    const textra_paragraph_style_t* paragraph_style, textra_bool_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_text_bounds_enabled(
    textra_paragraph_style_t* paragraph_style, textra_bool_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_text_bounds_enabled(
    const textra_paragraph_style_t* paragraph_style, textra_bool_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_set_overflow_wrap(
    textra_paragraph_style_t* paragraph_style, textra_overflow_wrap_t value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_get_overflow_wrap(
    const textra_paragraph_style_t* paragraph_style,
    textra_overflow_wrap_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_break_around_punctuation_allowed(
    textra_paragraph_style_t* paragraph_style, textra_bool_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_break_around_punctuation_allowed(
    const textra_paragraph_style_t* paragraph_style, textra_bool_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_punctuation_compress(
    textra_paragraph_style_t* paragraph_style,
    textra_punctuation_compress_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_punctuation_compress(
    const textra_paragraph_style_t* paragraph_style,
    textra_punctuation_compress_t* out_value);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_ellipsis_uses_default_foreground(
    textra_paragraph_style_t* paragraph_style, textra_bool_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_ellipsis_uses_default_foreground(
    const textra_paragraph_style_t* paragraph_style, textra_bool_t* out_value);

/* Setting either indent unit clears the other unit for this indent. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_set_start_indent(
    textra_paragraph_style_t* paragraph_style, float value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_get_start_indent(
    const textra_paragraph_style_t* paragraph_style, float* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_start_indent_in_chars(
    textra_paragraph_style_t* paragraph_style, int32_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_start_indent_in_chars(
    const textra_paragraph_style_t* paragraph_style, int32_t* out_value);

/* Setting either indent unit clears the other unit for this indent. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_set_end_indent(
    textra_paragraph_style_t* paragraph_style, float value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_get_end_indent(
    const textra_paragraph_style_t* paragraph_style, float* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_end_indent_in_chars(
    textra_paragraph_style_t* paragraph_style, int32_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_end_indent_in_chars(
    const textra_paragraph_style_t* paragraph_style, int32_t* out_value);

/* Setting either indent unit clears the other unit for this indent. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_first_line_indent(
    textra_paragraph_style_t* paragraph_style, float value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_first_line_indent(
    const textra_paragraph_style_t* paragraph_style, float* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_first_line_indent_in_chars(
    textra_paragraph_style_t* paragraph_style, int32_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_first_line_indent_in_chars(
    const textra_paragraph_style_t* paragraph_style, int32_t* out_value);

/* Setting either indent unit clears the other unit for this indent. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_hanging_indent(
    textra_paragraph_style_t* paragraph_style, float value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_hanging_indent(
    const textra_paragraph_style_t* paragraph_style, float* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_hanging_indent_in_chars(
    textra_paragraph_style_t* paragraph_style, int32_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_hanging_indent_in_chars(
    const textra_paragraph_style_t* paragraph_style, int32_t* out_value);

/* Independent line-height properties, matching the original C++ API.
 * set_line_height_in_px changes the pixel value and rule, preserving the
 * factor. set_line_height_in_percent changes only the factor, preserving the
 * pixel value and rule. Percent uses a factor (1.0 = 100 percent).
 * Pixels must be finite and nonnegative. Factors must be finite and
 * nonnegative, and positive when AUTO is active. Invalid input changes nothing.
 */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_line_height_in_px(textra_paragraph_style_t* style,
                                             float height,
                                             textra_line_height_rule_t rule);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_line_height_in_px(
    const textra_paragraph_style_t* style, float* out_height);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_line_height_in_px_exact(
    textra_paragraph_style_t* style, float height);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_line_height_in_px_at_least(
    textra_paragraph_style_t* style, float height);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_line_height_in_percent(
    textra_paragraph_style_t* style, float factor);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_line_height_in_percent(
    const textra_paragraph_style_t* style, float* out_factor);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_line_height_rule(
    const textra_paragraph_style_t* style, textra_line_height_rule_t* out_rule);

/* AT_LEAST/EXACT use absolute layout units. AUTO uses a relative factor
 * (1.0 = 100 percent). set_line_height_factor is shorthand for AUTO.
 * AUTO replaces the factor and clears the stored pixel height. Absolute
 * rules replace the pixel height and preserve the factor. get_line_height
 * returns the active value, rule, and whether the value is a relative factor.
 */
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_set_line_height(
    textra_paragraph_style_t* style, float height,
    textra_line_height_rule_t rule);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_line_height_factor(textra_paragraph_style_t* style,
                                              float factor);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_get_line_height(
    const textra_paragraph_style_t* style, float* out_value,
    textra_line_height_rule_t* out_rule, textra_bool_t* out_is_factor);

/* Text/delegate ellipsis setters replace one another. Empty text disables
 * ellipsis. The delegate is retained; copy_ellipsis returns NOT_FOUND when
 * delegate ellipsis is active. get_ellipsis_delegate returns an owned reference
 * or NOT_FOUND with NULL. Setting NULL delegate disables ellipsis. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_set_ellipsis(
    textra_paragraph_style_t* style, const char* utf8, uint32_t byte_count);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paragraph_style_copy_ellipsis(
    const textra_paragraph_style_t* style, char* buffer, uint32_t capacity,
    uint32_t* out_size);
/* Borrows UTF-32 codepoints without allocation. out_count excludes the
 * terminator and includes any embedded U+0000. No terminator is promised;
 * read exactly out_count elements. Empty text returns OK with NULL/zero.
 * Delegate ellipsis returns NOT_FOUND with NULL/zero. Both outputs are
 * required and are cleared when supplied, including on failure.
 * The pointer remains valid until ellipsis is replaced (including switching
 * to a delegate), the containing style is overwritten, or the style is
 * destroyed. Other attribute setters do not invalidate it. A clone owns an
 * independent copy. Callers must serialize mutation and reading. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_ellipsis_utf32(const textra_paragraph_style_t* style,
                                          const uint32_t** out_text,
                                          uint32_t* out_count);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_set_ellipsis_delegate(textra_paragraph_style_t* style,
                                             textra_run_delegate_t* delegate);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_ellipsis_delegate(
    const textra_paragraph_style_t* style,
    textra_run_delegate_t** out_delegate);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_update_punctuation_config(
    textra_paragraph_style_t* style,
    const textra_punctuation_compress_config_t* config);

/* Copies the configuration for one Unicode scalar. Invalid codepoints return
 * INVALID_ARGUMENT; an unconfigured codepoint returns NOT_FOUND. The output
 * is unchanged on failure. out_config requires struct_size >= sizeof(uint32_t).
 * Only complete known fields within that size are written; struct_size and
 * unknown trailing bytes are preserved. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paragraph_style_get_punctuation_config(
    const textra_paragraph_style_t* style, uint32_t codepoint,
    textra_punctuation_compress_config_t* out_config);

TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_TEXTRA_PARAGRAPH_STYLE_H_
