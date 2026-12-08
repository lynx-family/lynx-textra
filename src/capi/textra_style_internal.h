// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_STYLE_INTERNAL_H_
#define SRC_CAPI_TEXTRA_STYLE_INTERNAL_H_
#include <textra/textra_style.h>

#include "src/capi/textra_host_paint_internal.h"
#include "src/capi/textra_shape_style_internal.h"

enum TextraStyleAttributeIndex {
  kStyleFontDescriptor = 0,
  kStyleTextSize = 1,
  kStyleTextScale = 2,
  kStyleVerticalAlignment = 3,
  kStyleWordSpacing = 4,
  kStyleLetterSpacing = 5,
  kStyleForegroundColor = 6,
  kStyleBackgroundColor = 7,
  kStyleDecorationColor = 8,
  kStyleDecorationType = 9,
  kStyleDecorationStyle = 10,
  kStyleDecorationThicknessMultiplier = 11,
  kStyleTextStroke = 12,
  kStyleBold = 13,
  kStyleItalic = 14,
  kStyleTextShadows = 15,
  kStyleForegroundPainter = 16,
  kStyleBackgroundPainter = 17,
  kStyleWordBreak = 18,
  kStyleBaselineOffset = 19,
  kStyleTextSkew = 20,
  kStyleDecorationElementLength = 21,
  kStyleDecorationGapLength = 22,
  kStyleDecorationSideMargin = 23,
  kStyleForegroundGradient = 24,
  kStyleForegroundPaint = 25,
};

struct textra_style {
  TextraShapeStyle* shape_style;
  uint32_t foreground_color;
  uint32_t background_color;
  uint32_t decoration_color;
  textra_decoration_t decoration_type;
  textra_line_style_t decoration_style;
  float decoration_thickness_multiplier;
  float decoration_element_length;
  float decoration_gap_length;
  float decoration_side_margin;
  textra_bool_t bold;
  textra_bool_t italic;
  textra_character_alignment_t vertical_alignment;
  float word_spacing;
  float letter_spacing;
  textra_word_break_t word_break;
  float baseline_offset;
  float text_skew;
  uint64_t text_stroke;
  textra_resolved_gradient_t* foreground_gradient;
  textra_host_paint_t* foreground_paint;
  textra_paint_t* foreground_painter;
  textra_paint_t* background_painter;
  textra_text_shadow_t* shadows;
  uint32_t shadow_count;
  uint32_t flags;
};
TEXTRA_EXTERN_C_BEGIN
void InitializeStyle(textra_style_t* style);
void ClearStyle(textra_style_t* style);
textra_status_t CopyStyle(textra_style_t* target, const textra_style_t* source);
TEXTRA_EXTERN_C_END
#endif  // SRC_CAPI_TEXTRA_STYLE_INTERNAL_H_
