// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef TEST_CAPI_TYPEFACE_OPERATIONS_TEST_SUPPORT_H_
#define TEST_CAPI_TYPEFACE_OPERATIONS_TEST_SUPPORT_H_
#include <math.h>
#include <string.h>
#include <textra/textra.h>

#include "src/capi/textra_font_internal.h"
static inline float textra_typeface_get_horizontal_advance(
    const textra_typeface_t* face, uint16_t g, float z) {
  float v = 0;
  textra_font_t* font = textra_font_create((textra_typeface_t*)face, z);
  if (font && font->callbacks.horizontal_advance)
    font->callbacks.horizontal_advance(font->userdata, font, g, &v);
  textra_font_unref(font);
  if (!isfinite(v)) {
    return 0;
  }
  return v;
}
static inline void textra_typeface_get_horizontal_advances(
    const textra_typeface_t* face, uint16_t* g, uint32_t n, float* v, float z) {
  if (n) memset(v, 0, (size_t)n * sizeof(*v));
  textra_font_t* font = textra_font_create((textra_typeface_t*)face, z);
  if (font && font->callbacks.horizontal_advances)
    font->callbacks.horizontal_advances(font->userdata, font, g, n, v);
  textra_font_unref(font);
  for (uint32_t i = 0; i < n; ++i)
    if (!isfinite(v[i])) {
      v[i] = 0;
    }
}
static inline void textra_typeface_get_width_bound(
    const textra_typeface_t* face, float* v, uint16_t g, float z) {
  textra_rect_t r = {0};
  textra_font_t* font = textra_font_create((textra_typeface_t*)face, z);
  if (font && font->callbacks.width_bound)
    font->callbacks.width_bound(font->userdata, font, g, &r);
  textra_font_unref(font);
  if (!isfinite(r.left) || !isfinite(r.top) || !isfinite(r.right) ||
      !isfinite(r.bottom)) {
    r = (textra_rect_t){0};
  }
  v[0] = r.left;
  v[1] = r.top;
  v[2] = r.right - r.left;
  v[3] = r.bottom - r.top;
}
static inline void textra_typeface_get_width_bounds(textra_typeface_t* face,
                                                    float* v, uint16_t* g,
                                                    uint32_t n, float z) {
  textra_rect_t r = {0};
  textra_font_t* font = textra_font_create((textra_typeface_t*)face, z);
  if (font && font->callbacks.width_bounds)
    font->callbacks.width_bounds(font->userdata, font, g, n, &r);
  textra_font_unref(font);
  if (!isfinite(r.left) || !isfinite(r.top) || !isfinite(r.right) ||
      !isfinite(r.bottom)) {
    r = (textra_rect_t){0};
  }
  v[0] = r.left;
  v[1] = r.top;
  v[2] = r.right;
  v[3] = r.bottom;
}
static inline int textra_typeface_get_font_index(
    const textra_typeface_t* face) {
  int32_t v = 0;
  face->callbacks.font_index(face->userdata, face->native_font, &v);
  return v;
}
static inline uint16_t textra_typeface_unichar_to_glyph(
    const textra_typeface_t* face, uint32_t c, uint32_t s) {
  uint16_t v = 0;
  face->callbacks.unichar_to_glyph(face->userdata, face->native_font, c, s, &v);
  return v;
}
static inline void textra_typeface_unichars_to_glyphs(
    const textra_typeface_t* face, const uint32_t* c, uint32_t n, uint16_t* v) {
  if (n) memset(v, 0, (size_t)n * sizeof(*v));
  face->callbacks.unichars_to_glyphs(face->userdata, face->native_font, c, n,
                                     v);
}
static inline uint32_t textra_typeface_get_units_per_em(
    const textra_typeface_t* face) {
  uint32_t v = 0;
  face->callbacks.units_per_em(face->userdata, face->native_font, &v);
  return v;
}
#endif  // TEST_CAPI_TYPEFACE_OPERATIONS_TEST_SUPPORT_H_
