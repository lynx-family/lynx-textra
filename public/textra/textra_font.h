// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef PUBLIC_TEXTRA_TEXTRA_FONT_H_
#define PUBLIC_TEXTRA_TEXTRA_FONT_H_

#include <textra/textra_types.h>

typedef struct textra_font_metrics {
  uint32_t struct_size;
  float top;
  float ascent;
  float descent;
  float bottom;
  float leading;
  float font_size;
} textra_font_metrics_t;
typedef struct textra_font_em_height {
  uint32_t struct_size;
  float ascent;
  float descent;
} textra_font_em_height_t;

static inline textra_font_metrics_t textra_font_metrics_make(float ascent,
                                                             float descent,
                                                             float font_size) {
  textra_font_metrics_t result = {
      sizeof(textra_font_metrics_t), 0, ascent, descent, 0, 0, font_size};
  return result;
}
static inline float textra_font_metrics_get_height(
    const textra_font_metrics_t* metrics) {
  return metrics->descent - metrics->ascent;
}
/* Font operations. The record and its typeface are borrowed for each
 * synchronous call. Providers read borrowed native objects and font properties
 * through the font accessors. This embedded callback record is frozen in
 * ABI 1.0; it inherits the containing typeface table version and must never
 * grow. */
typedef struct textra_backend_font_api {
  void(TEXTRA_CALL* destroy)(void* userdata, void* native_font);
  textra_status_t(TEXTRA_CALL* horizontal_advance)(void* userdata,
                                                   const textra_font_t* font,
                                                   uint16_t glyph,
                                                   float* advance);
  textra_status_t(TEXTRA_CALL* horizontal_advances)(void* userdata,
                                                    const textra_font_t* font,
                                                    const uint16_t* glyphs,
                                                    uint32_t count,
                                                    float* advances);
  /* Both width_bound and width_bounds return left/top/right/bottom.
   * width_bounds preserves the provider's aggregation. */
  textra_status_t(TEXTRA_CALL* width_bound)(void* userdata,
                                            const textra_font_t* font,
                                            uint16_t glyph,
                                            textra_rect_t* bounds);
  textra_status_t(TEXTRA_CALL* width_bounds)(void* userdata,
                                             const textra_font_t* font,
                                             const uint16_t* glyphs,
                                             uint32_t count,
                                             textra_rect_t* bounds);
  textra_status_t(TEXTRA_CALL* get_metrics)(void* userdata,
                                            const textra_font_t* font,
                                            textra_font_metrics_t* metrics);
  /* Optional; defaults to -get_metrics.ascent / get_metrics.descent. */
  textra_status_t(TEXTRA_CALL* em_height)(void* userdata,
                                          const textra_font_t* font,
                                          textra_font_em_height_t* em_height);
} textra_backend_font_api_t;

/* Font resources retain their typeface and remain immutable once shared.
 * Drawing synthesis belongs to Paint and does not change these resources. */
TEXTRA_EXTERN_C_BEGIN
/* Typeface and native objects are borrowed for the font lifetime. Getters
 * return NULL/zero for a NULL font, except scale_x which defaults to one. */
TEXTRA_API textra_typeface_t* TEXTRA_CALL
textra_font_get_typeface(const textra_font_t* font);
TEXTRA_API float TEXTRA_CALL textra_font_get_size(const textra_font_t* font);
TEXTRA_API textra_bool_t TEXTRA_CALL
textra_font_get_subpixel(const textra_font_t* font);
TEXTRA_API float TEXTRA_CALL textra_font_get_scale_x(const textra_font_t* font);
TEXTRA_API void* TEXTRA_CALL
textra_font_get_native_font(const textra_font_t* font);
/* Returns the provider typeface object originally passed to create_font. */
TEXTRA_API void* TEXTRA_CALL
textra_font_get_native_typeface(const textra_font_t* font);
TEXTRA_API textra_font_t* TEXTRA_CALL
textra_font_create_with_properties(textra_typeface_t* typeface, float font_size,
                                   textra_bool_t subpixel, float scale_x);
TEXTRA_API textra_font_t* TEXTRA_CALL
textra_font_create(textra_typeface_t* typeface, float font_size);
TEXTRA_API uint64_t TEXTRA_CALL textra_font_hash(const textra_font_t* font);
TEXTRA_API textra_bool_t TEXTRA_CALL
textra_font_equal(const textra_font_t* left, const textra_font_t* right);
TEXTRA_API void TEXTRA_CALL textra_font_ref(textra_font_t* font);
TEXTRA_API void TEXTRA_CALL textra_font_unref(textra_font_t* font);
/* Cached metrics remain valid while the font or its typeface is retained.
 * Failed provider queries are not cached. */
TEXTRA_API const textra_font_metrics_t* TEXTRA_CALL
textra_font_get_metrics(const textra_font_t* font);
TEXTRA_API const textra_font_em_height_t* TEXTRA_CALL
textra_font_get_em_height(const textra_font_t* font);
TEXTRA_EXTERN_C_END
#endif  // PUBLIC_TEXTRA_TEXTRA_FONT_H_
