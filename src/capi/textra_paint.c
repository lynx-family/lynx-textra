// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "src/capi/textra_paint_internal.h"

static const char kDefaultFontFamily[] = "pingfang";

textra_status_t TEXTRA_CALL textra_paint_create(textra_paint_t** out) {
  textra_paint_t* paint;
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  paint = (textra_paint_t*)calloc(1, sizeof(*paint));
  if (!paint) return TEXTRA_STATUS_OUT_OF_MEMORY;
  paint->font_family = (char*)kDefaultFontFamily;
  paint->text_size = 14;
  *out = paint;
  return TEXTRA_STATUS_OK;
}

static void ClearPaint(textra_paint_t* paint) {
  textra_host_paint_destroy(paint->host);
  textra_resolved_gradient_destroy(paint->gradient);
  if (paint->font_family != kDefaultFontFamily) free(paint->font_family);
  free(paint->shadows);
}

void TEXTRA_CALL textra_paint_destroy(textra_paint_t* paint) {
  if (!paint) return;
  ClearPaint(paint);
  free(paint);
}

textra_status_t TEXTRA_CALL textra_paint_set_fill_color(textra_paint_t* paint,
                                                        uint32_t value) {
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->fill_color = value;
  paint->has_fill_color = TEXTRA_TRUE;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paint_get_fill_color(const textra_paint_t* paint, uint32_t* out) {
  if (!paint || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = paint->fill_color;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_stroke_color(textra_paint_t* paint,
                                                          uint32_t value) {
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->stroke_color = value;
  paint->has_stroke_color = TEXTRA_TRUE;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paint_get_stroke_color(const textra_paint_t* paint, uint32_t* out) {
  if (!paint || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = paint->stroke_color;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_stroke_width(textra_paint_t* paint,
                                                          float value) {
  if (!paint || !isfinite(value) || value < 0)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->stroke_width = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paint_get_stroke_width(const textra_paint_t* paint, float* out) {
  if (!paint || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = paint->stroke_width;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_stroke_miter(textra_paint_t* paint,
                                                          float value) {
  if (!paint || !isfinite(value) || value < 0)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->stroke_miter = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paint_get_stroke_miter(const textra_paint_t* paint, float* out) {
  if (!paint || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = paint->stroke_miter;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_text_size(textra_paint_t* paint,
                                                       float value) {
  if (!paint || !isfinite(value) || value < 0)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->text_size = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paint_get_text_size(const textra_paint_t* paint, float* out) {
  if (!paint || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = paint->text_size;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_text_skew(textra_paint_t* paint,
                                                       float value) {
  if (!paint || !isfinite(value)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->text_skew = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paint_get_text_skew(const textra_paint_t* paint, float* out) {
  if (!paint || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = paint->text_skew;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_underline(textra_paint_t* paint,
                                                       textra_bool_t value) {
  if (!paint || value > 1) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->underline = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paint_get_underline(const textra_paint_t* paint, textra_bool_t* out) {
  if (!paint || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = paint->underline;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_cap(textra_paint_t* paint,
                                                 textra_paint_cap_t value) {
  if (!paint || value > 2) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->cap = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_get_cap(const textra_paint_t* paint,
                                                 textra_paint_cap_t* out) {
  if (!paint || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = (textra_paint_cap_t)paint->cap;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_join(textra_paint_t* paint,
                                                  textra_paint_join_t value) {
  if (!paint || value > 2) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->join = value;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_get_join(const textra_paint_t* paint,
                                                  textra_paint_join_t* out) {
  if (!paint || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = (textra_paint_join_t)paint->join;
  return TEXTRA_STATUS_OK;
}

/* Bounded UTF-8 validation, including overlong encodings and surrogate values.
 */
static int valid_utf8(const char* text, uint32_t length) {
  uint32_t i = 0;
  while (i < length) {
    uint32_t c = (unsigned char)text[i++], value, minimum, remaining;
    if (!c) return 0;
    if (c < 0x80) continue;
    if (c >= 0xc2 && c <= 0xdf) {
      value = c & 31;
      minimum = 0x80;
      remaining = 1;
    } else if (c >= 0xe0 && c <= 0xef) {
      value = c & 15;
      minimum = 0x800;
      remaining = 2;
    } else if (c >= 0xf0 && c <= 0xf4) {
      value = c & 7;
      minimum = 0x10000;
      remaining = 3;
    } else
      return 0;
    if (remaining > length - i) return 0;
    while (remaining--) {
      c = (unsigned char)text[i++];
      if ((c & 0xc0) != 0x80) return 0;
      value = (value << 6) | (c & 63);
    }
    if (value < minimum || value > 0x10ffff ||
        (value >= 0xd800 && value <= 0xdfff))
      return 0;
  }
  return 1;
}

textra_status_t TEXTRA_CALL textra_paint_set_font_family(textra_paint_t* paint,
                                                         const char* text,
                                                         uint32_t length) {
  char* copy;
  if (!paint || (!text && length) || (length && !valid_utf8(text, length)))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if ((size_t)length == SIZE_MAX) return TEXTRA_STATUS_OUT_OF_RANGE;
  copy = (char*)malloc((size_t)length + 1);
  if (!copy) return TEXTRA_STATUS_OUT_OF_MEMORY;
  if (length) memcpy(copy, text, length);
  copy[length] = 0;
  if (paint->font_family != kDefaultFontFamily) free(paint->font_family);
  paint->font_family = copy;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_paint_copy_font_family(const textra_paint_t* paint, char* buffer,
                              uint32_t capacity, uint32_t* count) {
  size_t length;
  if (!paint || !count || (!buffer && capacity))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  length = strlen(paint->font_family);
  *count = (uint32_t)length;
  if (!buffer && !capacity) return TEXTRA_STATUS_OK;
  if (capacity < length) return TEXTRA_STATUS_BUFFER_TOO_SMALL;
  if (length) memcpy(buffer, paint->font_family, length);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_shadows(
    textra_paint_t* paint, const textra_text_shadow_t* values, uint32_t count) {
  textra_text_shadow_t* copy = NULL;
  uint32_t i;
  if (!paint || (!values && count)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (count && SIZE_MAX / count < sizeof(*copy))
    return TEXTRA_STATUS_OUT_OF_RANGE;
  for (i = 0; i < count; ++i)
    if (!isfinite(values[i].offset_x) || !isfinite(values[i].offset_y) ||
        !isfinite(values[i].blur_radius) || values[i].blur_radius < 0)
      return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (count) {
    copy = (textra_text_shadow_t*)malloc(count * sizeof(*copy));
    if (!copy) return TEXTRA_STATUS_OUT_OF_MEMORY;
    memcpy(copy, values, count * sizeof(*copy));
  }
  free((void*)paint->shadows);
  paint->shadows = copy;
  paint->shadow_count = count;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_copy_shadows(
    const textra_paint_t* paint, textra_text_shadow_t* buffer,
    uint32_t capacity, uint32_t* count) {
  if (!paint || !count || (!buffer && capacity))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  *count = paint->shadow_count;
  if (!buffer && !capacity) return TEXTRA_STATUS_OK;
  if (capacity < *count) return TEXTRA_STATUS_BUFFER_TOO_SMALL;
  if (*count) memcpy(buffer, paint->shadows, *count * sizeof(*buffer));
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_fill_gradient(
    textra_paint_t* paint, const textra_resolved_gradient_t* value) {
  textra_resolved_gradient_t* copy = NULL;
  textra_status_t status;
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  status = CloneResolvedGradient(value, &copy);
  if (status) return status;
  textra_resolved_gradient_destroy(paint->gradient);
  paint->gradient = copy;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_get_fill_gradient(
    const textra_paint_t* paint, textra_resolved_gradient_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  return paint ? CloneResolvedGradient(paint->gradient, out)
               : TEXTRA_STATUS_INVALID_ARGUMENT;
}

textra_status_t TEXTRA_CALL textra_paint_set_host_paint(
    textra_paint_t* paint, const textra_host_paint_t* value) {
  textra_host_paint_t* copy = NULL;
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  copy = RetainHostPaint(value);
  textra_host_paint_t* old = paint->host;
  paint->host = copy;
  textra_host_paint_destroy(old);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_get_host_paint(
    const textra_paint_t* paint, textra_host_paint_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = RetainHostPaint(paint->host);
  return TEXTRA_STATUS_OK;
}

const char* TEXTRA_CALL
textra_paint_get_font_family(const textra_paint_t* paint) {
  return paint ? paint->font_family : NULL;
}
const textra_text_shadow_t* TEXTRA_CALL
textra_paint_get_shadows(const textra_paint_t* paint, uint32_t* out_count) {
  if (out_count) *out_count = paint ? paint->shadow_count : 0;
  return paint ? paint->shadows : NULL;
}
const textra_resolved_gradient_t* TEXTRA_CALL
textra_paint_get_gradient(const textra_paint_t* paint) {
  return paint ? paint->gradient : NULL;
}
textra_status_t TEXTRA_CALL
textra_paint_get_host_object(const textra_paint_t* paint, void** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = paint->host ? paint->host->object : NULL;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_fake_bold(textra_paint_t* paint,
                                                       textra_bool_t value) {
  if (!paint || value > 1) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->fake_bold = value;
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL textra_paint_get_fake_bold(
    const textra_paint_t* paint, textra_bool_t* out_value) {
  if (!paint || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = paint->fake_bold;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_paint_set_fake_italic(textra_paint_t* paint,
                                                         textra_bool_t value) {
  if (!paint || value > 1) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->fake_italic = value;
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL textra_paint_get_fake_italic(
    const textra_paint_t* paint, textra_bool_t* out_value) {
  if (!paint || !out_value) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_value = paint->fake_italic;
  return TEXTRA_STATUS_OK;
}

textra_bool_t TEXTRA_CALL
textra_paint_has_fill_color(const textra_paint_t* paint) {
  return paint && paint->has_fill_color;
}
textra_bool_t TEXTRA_CALL
textra_paint_has_stroke_color(const textra_paint_t* paint) {
  return paint && paint->has_stroke_color;
}
textra_status_t TEXTRA_CALL
textra_paint_clear_fill_color(textra_paint_t* paint) {
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->fill_color = 0;
  paint->has_fill_color = TEXTRA_FALSE;
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL
textra_paint_clear_stroke_color(textra_paint_t* paint) {
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint->stroke_color = 0;
  paint->has_stroke_color = TEXTRA_FALSE;
  return TEXTRA_STATUS_OK;
}
