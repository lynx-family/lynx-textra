// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#pragma once
#include <jni.h>
#include "src/textlayout/backend_resources.h"

#include "src/ports/native/java/scoped_global_ref.h"
namespace ttoffice {
namespace tttext {
struct JavaTypefaceState {
  std::shared_ptr<ScopedGlobalRef> java_instance_;
  uint32_t unique_id_ = 0;
  textra_font_style_t font_style_{400, 5, TEXTRA_FONT_SLANT_UPRIGHT};
  float font_ascent_ratio_ = 0, font_descent_ratio_ = 0;
  bool round_font_metrics_ = false, floor_font_size_ = false;
  std::weak_ptr<JavaTypefaceState> self;
};
inline std::shared_ptr<JavaTypefaceState> MakeJavaTypeface(uint32_t id) {
  auto p = std::make_shared<JavaTypefaceState>();
  p->unique_id_ = id;
  p->self = p;
  return p;
}
inline uint32_t JavaTypefaceGetUniqueId(const JavaTypefaceState* p) {
  return p->unique_id_;
}
inline float JavaTypefaceGetAscentRatio(const JavaTypefaceState* p) {
  return p->font_ascent_ratio_;
}
inline float JavaTypefaceGetDescentRatio(const JavaTypefaceState* p) {
  return p->font_descent_ratio_;
}
inline void JavaTypefaceSetStaticLayoutMetricsEnabled(JavaTypefaceState* p,
                                                      bool enabled,
                                                      bool floor = false) {
  p->round_font_metrics_ = enabled;
  p->floor_font_size_ = enabled && floor;
}
TypefaceRef WrapJavaTypeface(const std::shared_ptr<JavaTypefaceState>&);
const textra_backend_typeface_api_t& JavaTypefaceCallbacks();
jobject JavaTypefaceGetInstance(JavaTypefaceState* state);
std::shared_ptr<JavaTypefaceState> JavaTypefaceCopyWithFallbackMetrics(
    JavaTypefaceState* state, float ascent_ratio, float descent_ratio);
void JavaTypefaceBindJavaHandler(JavaTypefaceState* state, JNIEnv* env,
                                 jobject handler, uint32_t unique_id,
                                 float font_ascent_ratio,
                                 float font_descent_ratio);
float JavaTypefaceGetHorizontalAdvance(JavaTypefaceState* state,
                                       GlyphID glyph_id, float font_size);
void JavaTypefaceGetHorizontalAdvances(JavaTypefaceState* state,
                                       GlyphID* glyph_ids, uint32_t count,
                                       float* widths, float font_size);
void JavaTypefaceGetWidthBound(JavaTypefaceState* state, float* rect_f,
                               GlyphID glyph_id, float font_size);
void JavaTypefaceGetWidthBounds(JavaTypefaceState* state, float* rect_ltrb,
                                GlyphID glyphs[], uint32_t glyph_count,
                                float font_size);
const void* JavaTypefaceGetFontData(JavaTypefaceState* state);
size_t JavaTypefaceGetFontDataSize(JavaTypefaceState* state);
int JavaTypefaceGetFontIndex(JavaTypefaceState* state);
uint32_t JavaTypefaceGetUnitsPerEm(JavaTypefaceState* state);
uint16_t JavaTypefaceUnicharToGlyph(JavaTypefaceState* state, Unichar codepoint,
                                    uint32_t variationSelector);
void JavaTypefaceUnicharsToGlyphs(JavaTypefaceState* state,
                                  const Unichar* unichars, uint32_t count,
                                  GlyphID* glyphs);
void JavaTypefaceOnCreateFontInfo(JavaTypefaceState* state, textra_font_metrics_t* info,
                                  float font_size);
}  // namespace tttext
}  // namespace ttoffice
