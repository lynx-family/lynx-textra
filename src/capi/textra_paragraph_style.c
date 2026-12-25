// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "src/capi/textra_paragraph_style_internal.h"
#include "src/capi/textra_style_internal.h"
static void ClearParagraphStyle(textra_paragraph_style_t* style) {
  textra_style_destroy(style->default_style);
  textra_run_delegate_destroy(style->ellipsis_delegate);
  free(style->ellipsis_utf8);
  free(style->ellipsis);
  free(style->punctuation_configs);
}

textra_status_t TEXTRA_CALL
textra_paragraph_style_create(textra_paragraph_style_t** out_style) {
  if (!out_style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_style = NULL;
  textra_paragraph_style_t* style = calloc(1, sizeof(*style));
  if (!style) return TEXTRA_STATUS_OUT_OF_MEMORY;
  textra_status_t status = textra_style_create(&style->default_style);
  if (status) {
    free(style);
    return status;
  }
  style->horizontal_alignment = TEXTRA_HORIZONTAL_ALIGNMENT_LEFT;
  style->max_justify_ratio = 1.f;
  style->vertical_alignment = TEXTRA_VERTICAL_ALIGNMENT_CENTER;
  style->dominant_baseline = TEXTRA_DOMINANT_BASELINE_ALPHABETIC;
  style->write_direction = TEXTRA_WRITE_DIRECTION_AUTO;
  style->overflow_wrap = TEXTRA_OVERFLOW_WRAP_ANYWHERE;
  style->max_lines = UINT32_MAX;
  style->line_break_strategy = UINT8_MAX;
  style->spacing.line_rule = TEXTRA_LINE_HEIGHT_RULE_AUTO;
  style->spacing.line_percent = 1;
  *out_style = style;
  return TEXTRA_STATUS_OK;
}

void TEXTRA_CALL
textra_paragraph_style_destroy(textra_paragraph_style_t* style) {
  if (!style) return;
  ClearParagraphStyle(style);
  free(style);
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_horizontal_alignment(
    textra_paragraph_style_t* style, textra_horizontal_alignment_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value > 6) return TEXTRA_STATUS_UNSUPPORTED;
  style->horizontal_alignment = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_horizontal_alignment(
    const textra_paragraph_style_t* style,
    textra_horizontal_alignment_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->horizontal_alignment;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_max_justify_ratio(
    textra_paragraph_style_t* style, float value) {
  if (!style || !isfinite(value) || value < 0.f || value > 1.f)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->max_justify_ratio = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_max_justify_ratio(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->max_justify_ratio;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_vertical_alignment(
    textra_paragraph_style_t* style, textra_vertical_alignment_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value > 2) return TEXTRA_STATUS_UNSUPPORTED;
  style->vertical_alignment = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_vertical_alignment(
    const textra_paragraph_style_t* style,
    textra_vertical_alignment_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->vertical_alignment;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_dominant_baseline(
    textra_paragraph_style_t* style, textra_dominant_baseline_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value > 5) return TEXTRA_STATUS_UNSUPPORTED;
  style->dominant_baseline = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_dominant_baseline(
    const textra_paragraph_style_t* style,
    textra_dominant_baseline_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->dominant_baseline;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_write_direction(
    textra_paragraph_style_t* style, textra_write_direction_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value > 4) return TEXTRA_STATUS_UNSUPPORTED;
  style->write_direction = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_write_direction(
    const textra_paragraph_style_t* style,
    textra_write_direction_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->write_direction;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_line_height_trim(
    textra_paragraph_style_t* style, textra_line_height_trim_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value > 3) return TEXTRA_STATUS_UNSUPPORTED;
  style->line_height_trim = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_line_height_trim(
    const textra_paragraph_style_t* style,
    textra_line_height_trim_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->line_height_trim;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_inline_alignment_mode(
    textra_paragraph_style_t* style, textra_inline_alignment_mode_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value > 1) return TEXTRA_STATUS_UNSUPPORTED;
  style->inline_alignment_mode = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_inline_alignment_mode(
    const textra_paragraph_style_t* style,
    textra_inline_alignment_mode_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->inline_alignment_mode;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_overflow_wrap(
    textra_paragraph_style_t* style, textra_overflow_wrap_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value > 2) return TEXTRA_STATUS_UNSUPPORTED;
  style->overflow_wrap = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_overflow_wrap(
    const textra_paragraph_style_t* style, textra_overflow_wrap_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->overflow_wrap;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_punctuation_compress(
    textra_paragraph_style_t* style, textra_punctuation_compress_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value > 7) return TEXTRA_STATUS_UNSUPPORTED;
  style->punctuation_compress = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_punctuation_compress(
    const textra_paragraph_style_t* style,
    textra_punctuation_compress_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->punctuation_compress;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_spacing_before(
    textra_paragraph_style_t* style, float value) {
  if (!style || !isfinite(value)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->spacing.before_px = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_spacing_before(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->spacing.before_px;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_spacing_after(
    textra_paragraph_style_t* style, float value) {
  if (!style || !isfinite(value)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->spacing.after_px = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_spacing_after(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->spacing.after_px;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_line_space_before(
    textra_paragraph_style_t* style, float value) {
  if (!style || !isfinite(value)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->spacing.line_space_before_px = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_line_space_before(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->spacing.line_space_before_px;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_line_space_after(
    textra_paragraph_style_t* style, float value) {
  if (!style || !isfinite(value)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->spacing.line_space_after_px = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_line_space_after(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->spacing.line_space_after_px;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_line_height_override(
    textra_paragraph_style_t* style, textra_bool_t value) {
  if (!style || value > 1) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->line_height_override = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_line_height_override(
    const textra_paragraph_style_t* style, textra_bool_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->line_height_override;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_half_leading(
    textra_paragraph_style_t* style, textra_bool_t value) {
  if (!style || value > 1) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->half_leading = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_half_leading(
    const textra_paragraph_style_t* style, textra_bool_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->half_leading;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_text_bounds_enabled(
    textra_paragraph_style_t* style, textra_bool_t value) {
  if (!style || value > 1) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->text_bounds_enabled = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_text_bounds_enabled(
    const textra_paragraph_style_t* style, textra_bool_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->text_bounds_enabled;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paragraph_style_set_ellipsis_uses_default_foreground(
    textra_paragraph_style_t* style, textra_bool_t value) {
  if (!style || value > 1) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->ellipsis_uses_default_foreground = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paragraph_style_get_ellipsis_uses_default_foreground(
    const textra_paragraph_style_t* style, textra_bool_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->ellipsis_uses_default_foreground;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_start_indent(
    textra_paragraph_style_t* style, float value) {
  if (!style || !isfinite(value)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->indent.start = value;
  style->indent.start_chars = 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_start_indent(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->indent.start;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_start_indent_in_chars(
    textra_paragraph_style_t* style, int32_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->indent.start_chars = value;
  style->indent.start = 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_start_indent_in_chars(
    const textra_paragraph_style_t* style, int32_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->indent.start_chars;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_end_indent(
    textra_paragraph_style_t* style, float value) {
  if (!style || !isfinite(value)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->indent.end = value;
  style->indent.end_chars = 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_end_indent(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->indent.end;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_end_indent_in_chars(
    textra_paragraph_style_t* style, int32_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->indent.end_chars = value;
  style->indent.end = 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_end_indent_in_chars(
    const textra_paragraph_style_t* style, int32_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->indent.end_chars;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_first_line_indent(
    textra_paragraph_style_t* style, float value) {
  if (!style || !isfinite(value)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->indent.first_line = value;
  style->indent.first_line_chars = 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_first_line_indent(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->indent.first_line;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paragraph_style_set_first_line_indent_in_chars(
    textra_paragraph_style_t* style, int32_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->indent.first_line_chars = value;
  style->indent.first_line = 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paragraph_style_get_first_line_indent_in_chars(
    const textra_paragraph_style_t* style, int32_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->indent.first_line_chars;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_hanging_indent(
    textra_paragraph_style_t* style, float value) {
  if (!style || !isfinite(value)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->indent.hanging = value;
  style->indent.hanging_chars = 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_hanging_indent(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->indent.hanging;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_hanging_indent_in_chars(
    textra_paragraph_style_t* style, int32_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->indent.hanging_chars = value;
  style->indent.hanging = 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_hanging_indent_in_chars(
    const textra_paragraph_style_t* style, int32_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->indent.hanging_chars;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_max_lines(
    textra_paragraph_style_t* style, uint32_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->max_lines = value ? value : UINT32_MAX;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_max_lines(
    const textra_paragraph_style_t* style, uint32_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->max_lines == UINT32_MAX ? 0 : style->max_lines;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paragraph_style_set_break_around_punctuation_allowed(
    textra_paragraph_style_t* style, textra_bool_t value) {
  if (!style || value > 1) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value)
    style->line_break_strategy &= (uint8_t)~1u;
  else
    style->line_break_strategy |= 1u;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paragraph_style_get_break_around_punctuation_allowed(
    const textra_paragraph_style_t* style, textra_bool_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = !(style->line_break_strategy & 1u);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_default_style(
    textra_paragraph_style_t* style, const textra_style_t* value) {
  if (!style || !value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  return CopyStyle(style->default_style, value);
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_default_style(
    const textra_paragraph_style_t* style, textra_style_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  return textra_style_clone(style->default_style, out);
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_line_height_in_px(
    textra_paragraph_style_t* style, float value,
    textra_line_height_rule_t rule) {
  if (!style || !isfinite(value) || value < 0)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (rule > TEXTRA_LINE_HEIGHT_RULE_EXACT) return TEXTRA_STATUS_UNSUPPORTED;
  if (rule == TEXTRA_LINE_HEIGHT_RULE_AUTO && style->spacing.line_percent <= 0)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->spacing.line_px = value;
  style->spacing.line_rule = rule;
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL textra_paragraph_style_get_line_height_in_px(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->spacing.line_px;
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL textra_paragraph_style_set_line_height_in_px_exact(
    textra_paragraph_style_t* style, float value) {
  return textra_paragraph_style_set_line_height_in_px(
      style, value, TEXTRA_LINE_HEIGHT_RULE_EXACT);
}
textra_status_t TEXTRA_CALL
textra_paragraph_style_set_line_height_in_px_at_least(
    textra_paragraph_style_t* style, float value) {
  return textra_paragraph_style_set_line_height_in_px(
      style, value, TEXTRA_LINE_HEIGHT_RULE_AT_LEAST);
}
textra_status_t TEXTRA_CALL textra_paragraph_style_set_line_height_in_percent(
    textra_paragraph_style_t* style, float value) {
  if (!style || !isfinite(value) || value < 0 ||
      (value == 0 && style->spacing.line_rule == TEXTRA_LINE_HEIGHT_RULE_AUTO))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->spacing.line_percent = value;
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL textra_paragraph_style_get_line_height_in_percent(
    const textra_paragraph_style_t* style, float* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->spacing.line_percent;
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL textra_paragraph_style_get_line_height_rule(
    const textra_paragraph_style_t* style,
    textra_line_height_rule_t* out_value) {
  if (!style || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = style->spacing.line_rule;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_line_height(
    textra_paragraph_style_t* style, float value,
    textra_line_height_rule_t rule) {
  if (!style || !isfinite(value) || value < 0)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (rule > TEXTRA_LINE_HEIGHT_RULE_EXACT) return TEXTRA_STATUS_UNSUPPORTED;
  if (rule == TEXTRA_LINE_HEIGHT_RULE_AUTO) {
    if (value <= 0) return TEXTRA_STATUS_INVALID_ARGUMENT;
    style->spacing.line_px = 0;
    style->spacing.line_percent = value;
  } else {
    style->spacing.line_px = value;
  }
  style->spacing.line_rule = rule;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_line_height_factor(
    textra_paragraph_style_t* style, float value) {
  return textra_paragraph_style_set_line_height(style, value,
                                                TEXTRA_LINE_HEIGHT_RULE_AUTO);
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_line_height(
    const textra_paragraph_style_t* style, float* out_value,
    textra_line_height_rule_t* out_rule, textra_bool_t* out_factor) {
  if (!style || !out_value || !out_rule || !out_factor)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_rule = style->spacing.line_rule;
  *out_factor = *out_rule == TEXTRA_LINE_HEIGHT_RULE_AUTO;
  *out_value =
      *out_factor ? style->spacing.line_percent : style->spacing.line_px;
  return TEXTRA_STATUS_OK;
}

/* Validates one bounded UTF-8 sequence without reading outside byte_count. */
static int DecodeCodepoint(const char* text, uint32_t size, uint32_t* offset,
                           uint32_t* out) {
  uint32_t value = (unsigned char)text[(*offset)++];
  if (value < 0x80) {
    *out = value;
    return 1;
  }
  uint32_t extra, minimum;
  if (value >= 0xc2 && value <= 0xdf) {
    value &= 0x1f;
    extra = 1;
    minimum = 0x80;
  } else if (value >= 0xe0 && value <= 0xef) {
    value &= 0x0f;
    extra = 2;
    minimum = 0x800;
  } else if (value >= 0xf0 && value <= 0xf4) {
    value &= 7;
    extra = 3;
    minimum = 0x10000;
  } else {
    return 0;
  }
  if (extra > size - *offset) return 0;
  while (extra--) {
    uint32_t byte = (unsigned char)text[(*offset)++];
    if ((byte & 0xc0) != 0x80) return 0;
    value = (value << 6) | (byte & 0x3f);
  }
  if (value < minimum || value > 0x10ffff ||
      (value >= 0xd800 && value <= 0xdfff))
    return 0;
  *out = value;
  return 1;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_ellipsis(
    textra_paragraph_style_t* style, const char* text, uint32_t size) {
  if (!style || (!text && size)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  uint32_t count = 0, offset = 0, cp;
  while (offset < size) {
    if (!DecodeCodepoint(text, size, &offset, &cp))
      return TEXTRA_STATUS_INVALID_ARGUMENT;
    ++count;
  }
  if (count == UINT32_MAX ||
      SIZE_MAX / ((size_t)count + 1) < sizeof(uint32_t) ||
      (size == UINT32_MAX && sizeof(size_t) == 4))
    return TEXTRA_STATUS_OUT_OF_RANGE;
  uint32_t* codepoints = malloc(((size_t)count + 1) * sizeof(*codepoints));
  char* utf8 = malloc((size_t)size + 1);
  if (!codepoints || !utf8) {
    free(codepoints);
    free(utf8);
    return TEXTRA_STATUS_OUT_OF_MEMORY;
  }
  offset = 0;
  count = 0;
  while (offset < size)
    DecodeCodepoint(text, size, &offset, &codepoints[count++]);
  codepoints[count] = 0;
  if (size) memcpy(utf8, text, size);
  utf8[size] = 0;
  uint32_t* old_codepoints = style->ellipsis;
  char* old_utf8 = style->ellipsis_utf8;
  textra_run_delegate_t* old_delegate = style->ellipsis_delegate;
  style->ellipsis = codepoints;
  style->ellipsis_utf8 = utf8;
  style->ellipsis_count = count;
  style->ellipsis_byte_count = size;
  style->ellipsis_delegate = NULL;
  free(old_codepoints);
  free(old_utf8);
  textra_run_delegate_destroy(old_delegate);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_copy_ellipsis(
    const textra_paragraph_style_t* style, char* buffer, uint32_t capacity,
    uint32_t* out_size) {
  if (!style || !out_size) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (style->ellipsis_delegate) return TEXTRA_STATUS_NOT_FOUND;
  if (!buffer && capacity) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_size = style->ellipsis_byte_count;
  if (!buffer && !capacity) return TEXTRA_STATUS_OK;
  if (capacity < *out_size) return TEXTRA_STATUS_BUFFER_TOO_SMALL;
  if (*out_size) memcpy(buffer, style->ellipsis_utf8, *out_size);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_ellipsis_delegate(
    textra_paragraph_style_t* style, textra_run_delegate_t* delegate) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_run_delegate_ref(delegate);
  textra_run_delegate_t* old = style->ellipsis_delegate;
  style->ellipsis_delegate = delegate;
  free(style->ellipsis);
  style->ellipsis = NULL;
  style->ellipsis_count = 0;
  free(style->ellipsis_utf8);
  style->ellipsis_utf8 = NULL;
  style->ellipsis_byte_count = 0;
  textra_run_delegate_destroy(old);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_ellipsis_delegate(
    const textra_paragraph_style_t* style, textra_run_delegate_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!style->ellipsis_delegate) return TEXTRA_STATUS_NOT_FOUND;
  textra_run_delegate_ref(style->ellipsis_delegate);
  *out = style->ellipsis_delegate;
  return TEXTRA_STATUS_OK;
}

const textra_punctuation_compress_config_t* FindParagraphPunctuationConfig(
    const textra_paragraph_style_t* style, uint32_t cp) {
  uint32_t first = 0, last = style->punctuation_config_count;
  while (first < last) {
    uint32_t mid = first + (last - first) / 2;
    if (style->punctuation_configs[mid].codepoint < cp)
      first = mid + 1;
    else
      last = mid;
  }
  return first < style->punctuation_config_count &&
                 style->punctuation_configs[first].codepoint == cp
             ? &style->punctuation_configs[first]
             : NULL;
}

#define READ_CONFIG(field, fallback)                               \
  (config->struct_size >=                                          \
           offsetof(textra_punctuation_compress_config_t, field) + \
               sizeof(config->field)                               \
       ? config->field                                             \
       : (fallback))
textra_status_t TEXTRA_CALL textra_paragraph_style_update_punctuation_config(
    textra_paragraph_style_t* style,
    const textra_punctuation_compress_config_t* config) {
  if (!style || !config || config->struct_size < sizeof(uint32_t))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_punctuation_compress_config_t value = {0};
  value.struct_size = sizeof(value);
  value.codepoint = READ_CONFIG(codepoint, 0);
  value.type = READ_CONFIG(type, TEXTRA_PUNCTUATION_TYPE_NONE);
  if (value.type > TEXTRA_PUNCTUATION_TYPE_CENTER)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (value.codepoint > 0x10ffff ||
      (value.codepoint >= 0xd800 && value.codepoint <= 0xdfff))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  value.default_ratio = READ_CONFIG(default_ratio, 0);
  value.line_edge_ratio = READ_CONFIG(line_edge_ratio, 0);
  value.adjacent_ratio = READ_CONFIG(adjacent_ratio, 0);
  if (!isfinite(value.default_ratio) || value.default_ratio < 0 ||
      !isfinite(value.line_edge_ratio) || value.line_edge_ratio < 0 ||
      !isfinite(value.adjacent_ratio) || value.adjacent_ratio < 0)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  const textra_punctuation_compress_config_t* existing =
      FindParagraphPunctuationConfig(style, value.codepoint);
  if (existing) {
    style->punctuation_configs[existing - style->punctuation_configs] = value;
    return TEXTRA_STATUS_OK;
  }
  if (style->punctuation_config_count == UINT32_MAX ||
      SIZE_MAX / ((size_t)style->punctuation_config_count + 1) < sizeof(value))
    return TEXTRA_STATUS_OUT_OF_RANGE;
  uint32_t count = style->punctuation_config_count;
  void* allocation =
      realloc(style->punctuation_configs, ((size_t)count + 1) * sizeof(value));
  if (!allocation) return TEXTRA_STATUS_OUT_OF_MEMORY;
  style->punctuation_configs = allocation;
  uint32_t index = 0;
  while (index < count &&
         style->punctuation_configs[index].codepoint < value.codepoint)
    ++index;
  memmove(style->punctuation_configs + index + 1,
          style->punctuation_configs + index,
          (size_t)(count - index) * sizeof(value));
  style->punctuation_configs[index] = value;
  style->punctuation_config_count = count + 1;
  return TEXTRA_STATUS_OK;
}

#undef READ_CONFIG
textra_status_t CopyParagraphStyle(textra_paragraph_style_t* target,
                                   const textra_paragraph_style_t* source) {
  if (!target || !source) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (target == source) return TEXTRA_STATUS_OK;
  textra_paragraph_style_t next = *source;
  next.default_style = NULL;
  next.ellipsis = NULL;
  next.ellipsis_utf8 = NULL;
  next.ellipsis_delegate = NULL;
  next.punctuation_configs = NULL;
  next.ellipsis_count = 0;
  next.ellipsis_byte_count = 0;
  next.punctuation_config_count = 0;
  textra_status_t status =
      textra_style_clone(source->default_style, &next.default_style);
  if (status) goto fail;
  status = textra_paragraph_style_set_ellipsis(&next, source->ellipsis_utf8,
                                               source->ellipsis_byte_count);
  if (status) goto fail;
  if (source->ellipsis_delegate)
    textra_paragraph_style_set_ellipsis_delegate(&next,
                                                 source->ellipsis_delegate);
  if (source->punctuation_config_count) {
    size_t bytes = (size_t)source->punctuation_config_count *
                   sizeof(*next.punctuation_configs);
    next.punctuation_configs = malloc(bytes);
    if (!next.punctuation_configs) {
      status = TEXTRA_STATUS_OUT_OF_MEMORY;
      goto fail;
    }
    memcpy(next.punctuation_configs, source->punctuation_configs, bytes);
    next.punctuation_config_count = source->punctuation_config_count;
  }
  textra_paragraph_style_t old = *target;
  *target = next;
  ClearParagraphStyle(&old);
  return TEXTRA_STATUS_OK;
fail:
  ClearParagraphStyle(&next);
  return status;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_clone(
    const textra_paragraph_style_t* source, textra_paragraph_style_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!source) return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_status_t status = textra_paragraph_style_create(out);
  if (status) return status;
  status = CopyParagraphStyle(*out, source);
  if (status) {
    textra_paragraph_style_destroy(*out);
    *out = NULL;
  }
  return status;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_get_ellipsis_utf32(
    const textra_paragraph_style_t* style, const uint32_t** out_text,
    uint32_t* out_count) {
  if (out_text) *out_text = NULL;
  if (out_count) *out_count = 0;
  if (!style || !out_text || !out_count) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (style->ellipsis_delegate) return TEXTRA_STATUS_NOT_FOUND;
  if (style->ellipsis_count) *out_text = style->ellipsis;
  *out_count = style->ellipsis_count;
  return TEXTRA_STATUS_OK;
}

#define WRITE_PUNCTUATION(field)                                \
  do {                                                          \
    if (out_config->struct_size >=                              \
        offsetof(textra_punctuation_compress_config_t, field) + \
            sizeof(out_config->field))                          \
      out_config->field = config->field;                        \
  } while (0)
textra_status_t TEXTRA_CALL textra_paragraph_style_get_punctuation_config(
    const textra_paragraph_style_t* style, uint32_t codepoint,
    textra_punctuation_compress_config_t* out_config) {
  if (!style || !out_config || out_config->struct_size < sizeof(uint32_t) ||
      codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  const textra_punctuation_compress_config_t* config =
      FindParagraphPunctuationConfig(style, codepoint);
  if (!config) return TEXTRA_STATUS_NOT_FOUND;
  WRITE_PUNCTUATION(codepoint);
  WRITE_PUNCTUATION(type);
  WRITE_PUNCTUATION(default_ratio);
  WRITE_PUNCTUATION(line_edge_ratio);
  WRITE_PUNCTUATION(adjacent_ratio);
  return TEXTRA_STATUS_OK;
}

#undef WRITE_PUNCTUATION

static textra_status_t ReadEnum(textra_value_t value, uint8_t* out) {
  if (value.type != TEXTRA_VALUE_INT64) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value.data.integer < 0 || value.data.integer > UINT8_MAX)
    return TEXTRA_STATUS_UNSUPPORTED;
  *out = (uint8_t)value.data.integer;
  return TEXTRA_STATUS_OK;
}

static textra_status_t ReadUint32(textra_value_t value, uint32_t* out) {
  if (value.type != TEXTRA_VALUE_INT64) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value.data.integer < 0 || value.data.integer > UINT32_MAX)
    return TEXTRA_STATUS_OUT_OF_RANGE;
  *out = (uint32_t)value.data.integer;
  return TEXTRA_STATUS_OK;
}

static textra_status_t ReadInt32(textra_value_t value, int32_t* out) {
  if (value.type != TEXTRA_VALUE_INT64) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value.data.integer < INT32_MIN || value.data.integer > INT32_MAX)
    return TEXTRA_STATUS_OUT_OF_RANGE;
  *out = (int32_t)value.data.integer;
  return TEXTRA_STATUS_OK;
}

static textra_status_t ReadBool(textra_value_t value, textra_bool_t* out) {
  if (value.type != TEXTRA_VALUE_BOOL) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = value.data.boolean;
  return TEXTRA_STATUS_OK;
}

static textra_status_t ReadFloat(textra_value_t value, float* out) {
  if (value.type != TEXTRA_VALUE_DOUBLE || !isfinite(value.data.number))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (fabs(value.data.number) > FLT_MAX) return TEXTRA_STATUS_OUT_OF_RANGE;
  *out = (float)value.data.number;
  if (*out == 0 && value.data.number != 0) return TEXTRA_STATUS_OUT_OF_RANGE;
  return TEXTRA_STATUS_OK;
}

static textra_status_t ReadJustifyRatio(textra_value_t value, float* out) {
  // A double just above 1 may round to 1 when converted to float.
  textra_status_t status = ReadFloat(value, out);
  if (status) return status;
  if (value.data.number > 1) return TEXTRA_STATUS_INVALID_ARGUMENT;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paragraph_style_set_property(
    textra_paragraph_style_t* style,
    textra_paragraph_style_property_t property_id, textra_value_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (value.type > TEXTRA_VALUE_INTPTR) return TEXTRA_STATUS_UNSUPPORTED;
  if (value.size &&
      (value.type <= TEXTRA_VALUE_DOUBLE || value.type == TEXTRA_VALUE_INTPTR))
    return TEXTRA_STATUS_INVALID_ARGUMENT;

#define SCALAR_PROPERTY(id, name, type, read)                   \
  case TEXTRA_PROPERTY_##id: {                                  \
    type converted;                                             \
    textra_status_t status = read(value, &converted);           \
    if (status) return status;                                  \
    return textra_paragraph_style_set_##name(style, converted); \
  }
  switch (property_id) {
    SCALAR_PROPERTY(MAX_LINES, max_lines, uint32_t, ReadUint32)
    SCALAR_PROPERTY(HORIZONTAL_ALIGNMENT, horizontal_alignment, uint8_t,
                    ReadEnum)
    SCALAR_PROPERTY(VERTICAL_ALIGNMENT, vertical_alignment, uint8_t, ReadEnum)
    SCALAR_PROPERTY(DOMINANT_BASELINE, dominant_baseline, uint8_t, ReadEnum)
    SCALAR_PROPERTY(WRITE_DIRECTION, write_direction, uint8_t, ReadEnum)
    SCALAR_PROPERTY(LINE_HEIGHT_TRIM, line_height_trim, uint8_t, ReadEnum)
    SCALAR_PROPERTY(INLINE_ALIGNMENT_MODE, inline_alignment_mode, uint8_t,
                    ReadEnum)
    SCALAR_PROPERTY(OVERFLOW_WRAP, overflow_wrap, uint8_t, ReadEnum)
    SCALAR_PROPERTY(PUNCTUATION_COMPRESS, punctuation_compress, uint8_t,
                    ReadEnum)
    SCALAR_PROPERTY(LINE_HEIGHT_OVERRIDE, line_height_override, textra_bool_t,
                    ReadBool)
    SCALAR_PROPERTY(HALF_LEADING, half_leading, textra_bool_t, ReadBool)
    SCALAR_PROPERTY(TEXT_BOUNDS_ENABLED, text_bounds_enabled, textra_bool_t,
                    ReadBool)
    SCALAR_PROPERTY(BREAK_AROUND_PUNCTUATION_ALLOWED,
                    break_around_punctuation_allowed, textra_bool_t, ReadBool)
    SCALAR_PROPERTY(ELLIPSIS_USES_DEFAULT_FOREGROUND,
                    ellipsis_uses_default_foreground, textra_bool_t, ReadBool)
    SCALAR_PROPERTY(START_INDENT_IN_CHARS, start_indent_in_chars, int32_t,
                    ReadInt32)
    SCALAR_PROPERTY(END_INDENT_IN_CHARS, end_indent_in_chars, int32_t,
                    ReadInt32)
    SCALAR_PROPERTY(FIRST_LINE_INDENT_IN_CHARS, first_line_indent_in_chars,
                    int32_t, ReadInt32)
    SCALAR_PROPERTY(HANGING_INDENT_IN_CHARS, hanging_indent_in_chars, int32_t,
                    ReadInt32)
    SCALAR_PROPERTY(MAX_JUSTIFY_RATIO, max_justify_ratio, float,
                    ReadJustifyRatio)
    SCALAR_PROPERTY(SPACING_BEFORE, spacing_before, float, ReadFloat)
    SCALAR_PROPERTY(SPACING_AFTER, spacing_after, float, ReadFloat)
    SCALAR_PROPERTY(LINE_SPACE_BEFORE, line_space_before, float, ReadFloat)
    SCALAR_PROPERTY(LINE_SPACE_AFTER, line_space_after, float, ReadFloat)
    SCALAR_PROPERTY(START_INDENT, start_indent, float, ReadFloat)
    SCALAR_PROPERTY(END_INDENT, end_indent, float, ReadFloat)
    SCALAR_PROPERTY(FIRST_LINE_INDENT, first_line_indent, float, ReadFloat)
    SCALAR_PROPERTY(HANGING_INDENT, hanging_indent, float, ReadFloat)
    SCALAR_PROPERTY(LINE_HEIGHT_IN_PX_EXACT, line_height_in_px_exact, float,
                    ReadFloat)
    SCALAR_PROPERTY(LINE_HEIGHT_IN_PX_AT_LEAST, line_height_in_px_at_least,
                    float, ReadFloat)
    SCALAR_PROPERTY(LINE_HEIGHT_IN_PERCENT, line_height_in_percent, float,
                    ReadFloat)
    SCALAR_PROPERTY(LINE_HEIGHT_FACTOR, line_height_factor, float, ReadFloat)
#undef SCALAR_PROPERTY
    case TEXTRA_PROPERTY_ELLIPSIS:
      if (value.type == TEXTRA_VALUE_NULL)
        return textra_paragraph_style_set_ellipsis_delegate(style, NULL);
      if (value.type == TEXTRA_VALUE_INTPTR)
        return textra_paragraph_style_set_ellipsis_delegate(
            style, (textra_run_delegate_t*)value.data.intptr);
      if (value.type != TEXTRA_VALUE_STRING)
        return TEXTRA_STATUS_INVALID_ARGUMENT;
      return textra_paragraph_style_set_ellipsis(style, value.data.string,
                                                 value.size);
    default:
      return TEXTRA_STATUS_UNSUPPORTED;
  }
}
