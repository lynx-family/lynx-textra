// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef SRC_CAPI_TEXTRA_PARAGRAPH_STYLE_INTERNAL_H_
#define SRC_CAPI_TEXTRA_PARAGRAPH_STYLE_INTERNAL_H_
#include <textra/textra_paragraph_style.h>
#include <textra/textra_run_delegate.h>
// Internal spacing storage; no public layout or versioned record contract.
typedef struct textra_paragraph_spacing {
  textra_bool_t after_auto_spacing;
  textra_bool_t before_auto_spacing;
  float after_px;
  float before_px;
  float after_line_percent;
  float before_line_percent;
  float line_px;
  float line_percent;
  textra_line_height_rule_t line_rule;
  float line_space_before_px;
  float line_space_after_px;
} textra_paragraph_spacing_t;

typedef struct textra_paragraph_indent {
  float start, end, first_line, hanging;
  int32_t start_chars, end_chars, first_line_chars, hanging_chars;
} textra_paragraph_indent_t;
struct textra_paragraph_style {
  textra_style_t* default_style;
  textra_paragraph_indent_t indent;
  textra_paragraph_spacing_t spacing;
  textra_horizontal_alignment_t horizontal_alignment;
  float max_justify_ratio;
  textra_vertical_alignment_t vertical_alignment;
  textra_dominant_baseline_t dominant_baseline;
  textra_write_direction_t write_direction;
  textra_line_height_trim_t line_height_trim;
  textra_inline_alignment_mode_t inline_alignment_mode;
  textra_overflow_wrap_t overflow_wrap;
  textra_punctuation_compress_t punctuation_compress;
  uint8_t line_break_strategy;
  uint32_t max_lines;
  textra_bool_t line_height_override, half_leading, text_bounds_enabled;
  textra_bool_t ellipsis_uses_default_foreground;
  char* ellipsis_utf8;
  uint32_t ellipsis_byte_count;
  uint32_t* ellipsis;
  uint32_t ellipsis_count;
  textra_run_delegate_t* ellipsis_delegate;
  textra_punctuation_compress_config_t* punctuation_configs;
  uint32_t punctuation_config_count;
};
TEXTRA_EXTERN_C_BEGIN
textra_status_t CopyParagraphStyle(textra_paragraph_style_t* target,
                                   const textra_paragraph_style_t* source);
const textra_punctuation_compress_config_t* FindParagraphPunctuationConfig(
    const textra_paragraph_style_t* style, uint32_t codepoint);
TEXTRA_EXTERN_C_END
#endif  // SRC_CAPI_TEXTRA_PARAGRAPH_STYLE_INTERNAL_H_
