// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "src/capi/textra_gradient_internal.h"
#include "src/capi/textra_style_internal.h"

void InitializeStyle(textra_style_t* style) {
  memset(style, 0, sizeof(*style));
  style->shape_style = GetDefaultShapeStyle();
  style->foreground_color = 0xff000000;
  style->background_color = 0;
  style->decoration_color = 0;
  style->decoration_type = TEXTRA_DECORATION_NONE;
  style->decoration_style = TEXTRA_LINE_STYLE_SOLID;
  style->decoration_thickness_multiplier = 1;
  style->decoration_element_length = 2.5f;
  style->decoration_gap_length = 1.5f;
  style->decoration_side_margin = 2.5f;
  style->bold = 0;
  style->italic = 0;
  style->vertical_alignment = TEXTRA_CHARACTER_ALIGNMENT_BASELINE;
  style->word_spacing = 0;
  style->letter_spacing = 0;
  style->word_break = TEXTRA_WORD_BREAK_NORMAL;
  style->baseline_offset = 0;
  style->text_skew = 0;
  style->text_stroke =
      ((uint64_t)10 << 32) | ((uint64_t)TEXTRA_LINE_STYLE_SOLID << 48);
}

void ClearStyle(textra_style_t* style) {
  UnrefShapeStyle(style->shape_style);
  textra_resolved_gradient_destroy(style->foreground_gradient);
  textra_host_paint_destroy(style->foreground_paint);
  free(style->shadows);
}

textra_status_t TEXTRA_CALL textra_style_create(textra_style_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = (textra_style_t*)malloc(sizeof(**out));
  if (!*out) return TEXTRA_STATUS_OUT_OF_MEMORY;
  InitializeStyle(*out);
  return TEXTRA_STATUS_OK;
}

void TEXTRA_CALL textra_style_destroy(textra_style_t* style) {
  if (!style) return;
  ClearStyle(style);
  free(style);
}

textra_status_t TEXTRA_CALL textra_style_reset(textra_style_t* style) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_style_t old = *style;
  InitializeStyle(style);
  ClearStyle(&old);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_text_size(textra_style_t* style,
                                                       float value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(isfinite(value) && value >= 0)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (style->shape_style->text_size == value) {
    style->flags |= 1u << kStyleTextSize;
    return TEXTRA_STATUS_OK;
  }
  textra_status_t status = EnsureUniqueShapeStyle(&style->shape_style);
  if (status) return status;
  style->shape_style->text_size = value;
  UpdateShapeStyleHash(style->shape_style);
  style->flags |= 1u << kStyleTextSize;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_get_text_size(const textra_style_t* style, float* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->shape_style->text_size;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_text_scale(textra_style_t* style,
                                                        float value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(isfinite(value) && value > 0)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (style->shape_style->text_scale == value) {
    style->flags |= 1u << kStyleTextScale;
    return TEXTRA_STATUS_OK;
  }
  textra_status_t status = EnsureUniqueShapeStyle(&style->shape_style);
  if (status) return status;
  style->shape_style->text_scale = value;
  UpdateShapeStyleHash(style->shape_style);
  style->flags |= 1u << kStyleTextScale;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_get_text_scale(const textra_style_t* style, float* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->shape_style->text_scale;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_set_foreground_color(textra_style_t* style, uint32_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->foreground_color = value;
  style->flags |= 1u << kStyleForegroundColor;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_get_foreground_color(const textra_style_t* style, uint32_t* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->foreground_color;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_set_background_color(textra_style_t* style, uint32_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->background_color = value;
  style->flags |= 1u << kStyleBackgroundColor;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_get_background_color(const textra_style_t* style, uint32_t* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->background_color;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_set_decoration_color(textra_style_t* style, uint32_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->decoration_color = value;
  style->flags |= 1u << kStyleDecorationColor;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_get_decoration_color(const textra_style_t* style, uint32_t* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->decoration_color;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_decoration_type(
    textra_style_t* style, textra_decoration_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(value <= 7)) return TEXTRA_STATUS_UNSUPPORTED;
  style->decoration_type = value;
  style->flags |= 1u << kStyleDecorationType;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_decoration_type(
    const textra_style_t* style, textra_decoration_t* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->decoration_type;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_decoration_style(
    textra_style_t* style, textra_line_style_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(value <= TEXTRA_LINE_STYLE_WAVY)) return TEXTRA_STATUS_UNSUPPORTED;
  style->decoration_style = value;
  style->flags |= 1u << kStyleDecorationStyle;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_decoration_style(
    const textra_style_t* style, textra_line_style_t* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->decoration_style;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_decoration_thickness_multiplier(
    textra_style_t* style, float value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(isfinite(value) && value >= 0)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->decoration_thickness_multiplier = value;
  style->flags |= 1u << kStyleDecorationThicknessMultiplier;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_decoration_thickness_multiplier(
    const textra_style_t* style, float* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->decoration_thickness_multiplier;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_set_decoration_element_length(textra_style_t* style, float value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(isfinite(value) && value >= 0)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->decoration_element_length = value;
  style->flags |= 1u << kStyleDecorationElementLength;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_decoration_element_length(
    const textra_style_t* style, float* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->decoration_element_length;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_set_decoration_gap_length(textra_style_t* style, float value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(isfinite(value) && value >= 0)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->decoration_gap_length = value;
  style->flags |= 1u << kStyleDecorationGapLength;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_decoration_gap_length(
    const textra_style_t* style, float* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->decoration_gap_length;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_set_decoration_side_margin(textra_style_t* style, float value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(isfinite(value) && value >= 0)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->decoration_side_margin = value;
  style->flags |= 1u << kStyleDecorationSideMargin;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_decoration_side_margin(
    const textra_style_t* style, float* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->decoration_side_margin;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_bold(textra_style_t* style,
                                                  textra_bool_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(value <= 1)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->bold = value;
  style->flags |= 1u << kStyleBold;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_bold(const textra_style_t* style,
                                                  textra_bool_t* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->bold;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_italic(textra_style_t* style,
                                                    textra_bool_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(value <= 1)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->italic = value;
  style->flags |= 1u << kStyleItalic;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_italic(const textra_style_t* style,
                                                    textra_bool_t* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->italic;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_vertical_alignment(
    textra_style_t* style, textra_character_alignment_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(value <= TEXTRA_CHARACTER_ALIGNMENT_BOTTOM))
    return TEXTRA_STATUS_UNSUPPORTED;
  style->vertical_alignment = value;
  style->flags |= 1u << kStyleVerticalAlignment;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_vertical_alignment(
    const textra_style_t* style, textra_character_alignment_t* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->vertical_alignment;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_word_spacing(textra_style_t* style,
                                                          float value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(isfinite(value))) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->word_spacing = value;
  style->flags |= 1u << kStyleWordSpacing;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_get_word_spacing(const textra_style_t* style, float* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->word_spacing;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_set_letter_spacing(textra_style_t* style, float value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(isfinite(value))) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->letter_spacing = value;
  style->flags |= 1u << kStyleLetterSpacing;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_get_letter_spacing(const textra_style_t* style, float* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->letter_spacing;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_set_word_break(textra_style_t* style, textra_word_break_t value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(value <= TEXTRA_WORD_BREAK_KEEP_ALL)) return TEXTRA_STATUS_UNSUPPORTED;
  style->word_break = value;
  style->flags |= 1u << kStyleWordBreak;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_word_break(
    const textra_style_t* style, textra_word_break_t* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->word_break;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_set_baseline_offset(textra_style_t* style, float value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(isfinite(value))) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->baseline_offset = value;
  style->flags |= 1u << kStyleBaselineOffset;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_get_baseline_offset(const textra_style_t* style, float* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->baseline_offset;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_text_skew(textra_style_t* style,
                                                       float value) {
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!(isfinite(value))) return TEXTRA_STATUS_INVALID_ARGUMENT;
  style->text_skew = value;
  style->flags |= 1u << kStyleTextSkew;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_style_get_text_skew(const textra_style_t* style, float* out) {
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = style->text_skew;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_font_descriptor(
    textra_style_t* style, const textra_font_descriptor_t* descriptor) {
  if (!style || !descriptor) return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_status_t status =
      SetShapeStyleFontDescriptor(&style->shape_style, descriptor);
  if (status) return status;
  style->flags |= 1u << kStyleFontDescriptor;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_font_descriptor(
    const textra_style_t* style, textra_font_descriptor_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  return textra_font_descriptor_clone(&style->shape_style->font_descriptor,
                                      out);
}

textra_status_t TEXTRA_CALL textra_style_set_text_stroke(textra_style_t* style,
                                                         uint32_t color,
                                                         float width) {
  if (!style || !isfinite(width) || width < 0)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  float fixed = roundf(fminf(width * 10, UINT16_MAX));
  style->text_stroke = (style->text_stroke & UINT64_C(0xffff000000000000)) |
                       color | ((uint64_t)(uint16_t)fixed << 32);
  style->flags |= 1u << kStyleTextStroke;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_text_stroke(
    const textra_style_t* style, uint32_t* color, float* width) {
  if (!style || !color || !width) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *color = (uint32_t)style->text_stroke;
  *width = (uint16_t)(style->text_stroke >> 32) / 10.0f;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_foreground_gradient(
    textra_style_t* style, textra_resolved_gradient_t* gradient) {
  textra_resolved_gradient_t* copy = NULL;
  textra_status_t status;
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  status = CloneResolvedGradient(gradient, &copy);
  if (status != TEXTRA_STATUS_OK) return status;
  textra_resolved_gradient_t* old = style->foreground_gradient;
  style->foreground_gradient = copy;
  textra_resolved_gradient_destroy(old);
  style->flags |= 1u << kStyleForegroundGradient;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_foreground_gradient(
    const textra_style_t* style, textra_resolved_gradient_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!style->foreground_gradient) return TEXTRA_STATUS_NOT_FOUND;
  return CloneResolvedGradient(style->foreground_gradient, out);
}

textra_status_t TEXTRA_CALL textra_style_set_foreground_paint(
    textra_style_t* style, const textra_host_paint_t* paint) {
  textra_host_paint_t* copy = NULL;
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  copy = RetainHostPaint(paint);
  textra_host_paint_t* old = style->foreground_paint;
  style->foreground_paint = copy;
  textra_host_paint_destroy(old);
  style->flags |= 1u << kStyleForegroundPaint;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_get_foreground_paint(
    const textra_style_t* style, textra_host_paint_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = RetainHostPaint(style->foreground_paint);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_set_text_shadows(
    textra_style_t* style, const textra_text_shadow_t* shadows,
    uint32_t count) {
  textra_text_shadow_t* copy = NULL;
  if (!style || (!shadows && count)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (count && SIZE_MAX / count < sizeof(*copy))
    return TEXTRA_STATUS_OUT_OF_RANGE;
  for (uint32_t i = 0; i < count; ++i) {
    if (!isfinite(shadows[i].offset_x) || !isfinite(shadows[i].offset_y) ||
        !isfinite(shadows[i].blur_radius) || shadows[i].blur_radius < 0)
      return TEXTRA_STATUS_INVALID_ARGUMENT;
  }
  if (count) {
    copy = (textra_text_shadow_t*)malloc((size_t)count * sizeof(*copy));
    if (!copy) return TEXTRA_STATUS_OUT_OF_MEMORY;
    memcpy(copy, shadows, (size_t)count * sizeof(*copy));
  }
  free(style->shadows);
  style->shadows = copy;
  style->shadow_count = count;
  style->flags |= 1u << kStyleTextShadows;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_copy_text_shadows(
    const textra_style_t* style, textra_text_shadow_t* buffer,
    uint32_t capacity, uint32_t* count) {
  if (!style || !count || (!buffer && capacity))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  *count = style->shadow_count;
  if (!buffer && !capacity) return TEXTRA_STATUS_OK;
  if (capacity < *count) return TEXTRA_STATUS_BUFFER_TOO_SMALL;
  if (*count) memcpy(buffer, style->shadows, (size_t)*count * sizeof(*buffer));
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_clone(const textra_style_t* source,
                                               textra_style_t** out) {
  textra_status_t status;
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!source) return TEXTRA_STATUS_INVALID_ARGUMENT;
  status = textra_style_create(out);
  if (status != TEXTRA_STATUS_OK) return status;
  status = CopyStyle(*out, source);
  if (status != TEXTRA_STATUS_OK) {
    textra_style_destroy(*out);
    *out = NULL;
  }
  return status;
}

textra_status_t CopyStyle(textra_style_t* target,
                          const textra_style_t* source) {
  textra_style_t next;
  textra_status_t status;
  if (!target || !source) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (target == source) return TEXTRA_STATUS_OK;
  next = *source;
  RefShapeStyle(next.shape_style);
  next.foreground_gradient = NULL;
  next.foreground_paint = NULL;
  next.shadows = NULL;
  next.shadow_count = 0;
  status = CloneResolvedGradient(source->foreground_gradient,
                                 &next.foreground_gradient);
  if (status) goto fail;
  next.foreground_paint = RetainHostPaint(source->foreground_paint);
  status = textra_style_set_text_shadows(&next, source->shadows,
                                         source->shadow_count);
  if (status) goto fail;
  next.flags = source->flags;
  textra_style_t old = *target;
  *target = next;
  ClearStyle(&old);
  return TEXTRA_STATUS_OK;
fail:
  ClearStyle(&next);
  return status;
}

static int AttributeBit(textra_style_attribute_t attribute) {
  switch (attribute) {
    case TEXTRA_STYLE_ATTRIBUTE_TEXT_SIZE:
      return kStyleTextSize;
    case TEXTRA_STYLE_ATTRIBUTE_TEXT_SCALE:
      return kStyleTextScale;
    case TEXTRA_STYLE_ATTRIBUTE_FOREGROUND_COLOR:
      return kStyleForegroundColor;
    case TEXTRA_STYLE_ATTRIBUTE_BACKGROUND_COLOR:
      return kStyleBackgroundColor;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_COLOR:
      return kStyleDecorationColor;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_TYPE:
      return kStyleDecorationType;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_STYLE:
      return kStyleDecorationStyle;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_THICKNESS_MULTIPLIER:
      return kStyleDecorationThicknessMultiplier;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_ELEMENT_LENGTH:
      return kStyleDecorationElementLength;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_GAP_LENGTH:
      return kStyleDecorationGapLength;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_SIDE_MARGIN:
      return kStyleDecorationSideMargin;
    case TEXTRA_STYLE_ATTRIBUTE_BOLD:
      return kStyleBold;
    case TEXTRA_STYLE_ATTRIBUTE_ITALIC:
      return kStyleItalic;
    case TEXTRA_STYLE_ATTRIBUTE_VERTICAL_ALIGNMENT:
      return kStyleVerticalAlignment;
    case TEXTRA_STYLE_ATTRIBUTE_WORD_SPACING:
      return kStyleWordSpacing;
    case TEXTRA_STYLE_ATTRIBUTE_LETTER_SPACING:
      return kStyleLetterSpacing;
    case TEXTRA_STYLE_ATTRIBUTE_WORD_BREAK:
      return kStyleWordBreak;
    case TEXTRA_STYLE_ATTRIBUTE_BASELINE_OFFSET:
      return kStyleBaselineOffset;
    case TEXTRA_STYLE_ATTRIBUTE_TEXT_SKEW:
      return kStyleTextSkew;
    case TEXTRA_STYLE_ATTRIBUTE_FONT_DESCRIPTOR:
      return kStyleFontDescriptor;
    case TEXTRA_STYLE_ATTRIBUTE_TEXT_STROKE:
      return kStyleTextStroke;
    case TEXTRA_STYLE_ATTRIBUTE_FOREGROUND_GRADIENT:
      return kStyleForegroundGradient;
    case TEXTRA_STYLE_ATTRIBUTE_FOREGROUND_PAINT:
      return kStyleForegroundPaint;
    case TEXTRA_STYLE_ATTRIBUTE_TEXT_SHADOWS:
      return kStyleTextShadows;
    default:
      return -1;
  }
}

textra_status_t TEXTRA_CALL textra_style_has_attribute(
    const textra_style_t* style, textra_style_attribute_t attribute,
    textra_bool_t* out) {
  int bit = AttributeBit(attribute);
  if (!style || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (bit < 0) return TEXTRA_STATUS_UNSUPPORTED;
  *out = (style->flags & (1u << bit)) != 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_style_unset_attribute(
    textra_style_t* style, textra_style_attribute_t attribute) {
  int bit = AttributeBit(attribute);
  textra_style_t defaults;
  if (!style) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (bit < 0) return TEXTRA_STATUS_UNSUPPORTED;
  InitializeStyle(&defaults);
  if (attribute == TEXTRA_STYLE_ATTRIBUTE_TEXT_SIZE ||
      attribute == TEXTRA_STYLE_ATTRIBUTE_TEXT_SCALE ||
      attribute == TEXTRA_STYLE_ATTRIBUTE_FONT_DESCRIPTOR) {
    textra_status_t status = EnsureUniqueShapeStyle(&style->shape_style);
    if (status) return status;
  }
  style->flags &= ~(1u << bit);
  switch (attribute) {
    case TEXTRA_STYLE_ATTRIBUTE_TEXT_SIZE:
      style->shape_style->text_size = defaults.shape_style->text_size;
      UpdateShapeStyleHash(style->shape_style);
      break;
    case TEXTRA_STYLE_ATTRIBUTE_TEXT_SCALE:
      style->shape_style->text_scale = defaults.shape_style->text_scale;
      UpdateShapeStyleHash(style->shape_style);
      break;
    case TEXTRA_STYLE_ATTRIBUTE_FOREGROUND_COLOR:
      style->foreground_color = defaults.foreground_color;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_BACKGROUND_COLOR:
      style->background_color = defaults.background_color;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_COLOR:
      style->decoration_color = defaults.decoration_color;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_TYPE:
      style->decoration_type = defaults.decoration_type;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_STYLE:
      style->decoration_style = defaults.decoration_style;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_THICKNESS_MULTIPLIER:
      style->decoration_thickness_multiplier =
          defaults.decoration_thickness_multiplier;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_ELEMENT_LENGTH:
      style->decoration_element_length = defaults.decoration_element_length;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_GAP_LENGTH:
      style->decoration_gap_length = defaults.decoration_gap_length;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_DECORATION_SIDE_MARGIN:
      style->decoration_side_margin = defaults.decoration_side_margin;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_BOLD:
      style->bold = defaults.bold;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_ITALIC:
      style->italic = defaults.italic;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_VERTICAL_ALIGNMENT:
      style->vertical_alignment = defaults.vertical_alignment;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_WORD_SPACING:
      style->word_spacing = defaults.word_spacing;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_LETTER_SPACING:
      style->letter_spacing = defaults.letter_spacing;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_WORD_BREAK:
      style->word_break = defaults.word_break;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_BASELINE_OFFSET:
      style->baseline_offset = defaults.baseline_offset;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_TEXT_SKEW:
      style->text_skew = defaults.text_skew;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_FONT_DESCRIPTOR:
      textra_font_descriptor_reset(&style->shape_style->font_descriptor);
      UpdateShapeStyleHash(style->shape_style);
      break;
    case TEXTRA_STYLE_ATTRIBUTE_FOREGROUND_GRADIENT:
      textra_resolved_gradient_destroy(style->foreground_gradient);
      style->foreground_gradient = NULL;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_FOREGROUND_PAINT: {
      textra_host_paint_t* old = style->foreground_paint;
      style->foreground_paint = NULL;
      textra_host_paint_destroy(old);
    } break;
    case TEXTRA_STYLE_ATTRIBUTE_TEXT_SHADOWS:
      free(style->shadows);
      style->shadows = NULL;
      style->shadow_count = 0;
      break;
    case TEXTRA_STYLE_ATTRIBUTE_TEXT_STROKE:
      style->text_stroke = defaults.text_stroke;
      break;
  }
  style->flags &= ~(1u << bit);
  return TEXTRA_STATUS_OK;
}
