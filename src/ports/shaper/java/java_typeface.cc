// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include "src/ports/native/java/java_typeface.h"

#include <algorithm>
#include <cmath>

#include "src/ports/native/java/tttext_jni_proxy.h"
#include "src/ports/shaper/java/java_utils.h"
namespace ttoffice {
namespace tttext {
jobject JavaTypefaceGetInstance(JavaTypefaceState* state) {
  return state->java_instance_->get();
}
std::shared_ptr<JavaTypefaceState> JavaTypefaceCopyWithFallbackMetrics(
    JavaTypefaceState* state, float ascent_ratio, float descent_ratio) {
  auto typeface = MakeJavaTypeface(state->unique_id_);
  typeface->java_instance_ = state->java_instance_;

  typeface->font_style_ = state->font_style_;
  typeface->font_ascent_ratio_ =
      std::min(state->font_ascent_ratio_, ascent_ratio);
  typeface->font_descent_ratio_ =
      std::max(state->font_descent_ratio_, descent_ratio);
  typeface->round_font_metrics_ = state->round_font_metrics_;
  typeface->floor_font_size_ = state->floor_font_size_;
  return typeface;
}
void JavaTypefaceBindJavaHandler(JavaTypefaceState* state, JNIEnv* env,
                                 jobject handler, uint32_t unique_id,
                                 float font_ascent_ratio,
                                 float font_descent_ratio) {
  state->java_instance_ = std::make_shared<ScopedGlobalRef>(env, handler);
  state->unique_id_ = unique_id;

  state->font_ascent_ratio_ = font_ascent_ratio;
  state->font_descent_ratio_ = font_descent_ratio;
}
float JavaTypefaceGetHorizontalAdvance(JavaTypefaceState* state,
                                       GlyphID glyph_id, float font_size) {
  return 0;
}
void JavaTypefaceGetHorizontalAdvances(JavaTypefaceState* state,
                                       GlyphID* glyph_ids, uint32_t count,
                                       float* widths, float font_size) {}
void JavaTypefaceGetWidthBound(JavaTypefaceState* state, float* rect_f,
                               GlyphID glyph_id, float font_size) {}
void JavaTypefaceGetWidthBounds(JavaTypefaceState* state, float* rect_ltrb,
                                GlyphID glyphs[], uint32_t glyph_count,
                                float font_size) {
  auto& proxy = TTTextJNIProxy::GetInstance();
  auto env = proxy.GetCurrentJNIEnv();
  auto jchar_array = env->NewCharArray(glyph_count);
  env->SetCharArrayRegion(jchar_array, 0, glyph_count,
                          reinterpret_cast<const jchar*>(glyphs));
  jobject jrect_ltrb = env->CallObjectMethod(
      state->java_instance_->get(), proxy.JavaTypeface_method_GetTextBounds,
      jchar_array, font_size);
  if (jrect_ltrb == nullptr) {
    ClearException(env);
    std::memset(rect_ltrb, 0, 4 * sizeof(float));
    return;
  }
  auto* jarray = env->GetFloatArrayElements((jfloatArray)jrect_ltrb, nullptr);
  std::memcpy(rect_ltrb, jarray, 4 * sizeof(float));
  env->ReleaseFloatArrayElements((jfloatArray)jrect_ltrb, jarray, 0);
  env->DeleteLocalRef(jchar_array);
  env->DeleteLocalRef(jrect_ltrb);
}
const void* JavaTypefaceGetFontData(JavaTypefaceState* state) {
  return nullptr;
}
size_t JavaTypefaceGetFontDataSize(JavaTypefaceState* state) { return 0; }
int JavaTypefaceGetFontIndex(JavaTypefaceState* state) { return 0; }
uint32_t JavaTypefaceGetUnitsPerEm(JavaTypefaceState* state) { return 0; }
uint16_t JavaTypefaceUnicharToGlyph(JavaTypefaceState* state, Unichar codepoint,
                                    uint32_t variationSelector) {
  return 0;
}
void JavaTypefaceUnicharsToGlyphs(JavaTypefaceState* state,
                                  const Unichar* unichars, uint32_t count,
                                  GlyphID* glyphs) {}
void JavaTypefaceOnCreateFontInfo(JavaTypefaceState* state, textra_font_metrics_t* info,
                                  float font_size) {
  const float metrics_size =
      state->floor_font_size_ ? std::floor(font_size) : font_size;
  const float ascent = state->font_ascent_ratio_ * metrics_size;
  const float descent = state->font_descent_ratio_ * metrics_size;
  const bool round_metrics = state->round_font_metrics_;
  info->ascent = round_metrics ? std::floor(ascent + 0.5f) : ascent;
  info->descent = round_metrics ? std::floor(descent + 0.5f) : descent;
  info->font_size = font_size;
}
const textra_backend_typeface_api_t& JavaTypefaceCallbacks() {
  static const auto table = [] {
    textra_backend_typeface_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) {
      delete static_cast<std::shared_ptr<JavaTypefaceState>*>(p);
    };
    a.font_style = [](void*, void* p,
                      textra_font_style_t* out) -> textra_status_t {
      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      const auto& f = state->font_style_;
      *out = {f.weight, f.width, f.slant};
      return TEXTRA_STATUS_OK;
    };
    a.get_native_font = [](void*, void* p,
                           const void** out) -> textra_status_t {
      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      *out = reinterpret_cast<void*>(static_cast<uintptr_t>(state->unique_id_));
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.horizontal_advance = [](void*, const textra_font_t* font,
                                             uint16_t g,
                                             float* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      *out = JavaTypefaceGetHorizontalAdvance(state, g, z);
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.horizontal_advances = [](void*, const textra_font_t* font,
                                              const uint16_t* g, uint32_t n,
                                              float* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      JavaTypefaceGetHorizontalAdvances(state, const_cast<uint16_t*>(g), n, out,
                                        z);
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.width_bound = [](void*, const textra_font_t* font,
                                      uint16_t g,
                                      textra_rect_t* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      float r[4]{};
      JavaTypefaceGetWidthBound(state, r, g, z);
      *out = {r[0], r[1], r[0] + r[2], r[1] + r[3]};
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.width_bounds = [](void*, const textra_font_t* font,
                                       const uint16_t* g, uint32_t n,
                                       textra_rect_t* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      float r[4]{};
      JavaTypefaceGetWidthBounds(state, r, const_cast<uint16_t*>(g), n, z);
      *out = {r[0], r[1], r[2], r[3]};
      return TEXTRA_STATUS_OK;
    };
    a.unichar_to_glyph = [](void*, void* p, uint32_t c, uint32_t sel,
                            uint16_t* out) -> textra_status_t {
      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      *out = JavaTypefaceUnicharToGlyph(state, c, sel);
      return TEXTRA_STATUS_OK;
    };
    a.unichars_to_glyphs = [](void*, void* p, const uint32_t* c, uint32_t n,
                              uint16_t* out) -> textra_status_t {
      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      JavaTypefaceUnicharsToGlyphs(state, c, n, out);
      return TEXTRA_STATUS_OK;
    };
    a.units_per_em = [](void*, void* p, uint32_t* out) -> textra_status_t {
      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      *out = JavaTypefaceGetUnitsPerEm(state);
      return TEXTRA_STATUS_OK;
    };
    a.font_index = [](void*, void* p, int32_t* out) -> textra_status_t {
      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      *out = JavaTypefaceGetFontIndex(state);
      return TEXTRA_STATUS_OK;
    };
    a.font_data = [](void*, void* p, const void** out) -> textra_status_t {
      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      *out = JavaTypefaceGetFontData(state);
      return TEXTRA_STATUS_OK;
    };
    a.font_data_size = [](void*, void* p, uint64_t* out) -> textra_status_t {
      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      *out = JavaTypefaceGetFontDataSize(state);
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.get_metrics =
        [](void*, const textra_font_t* font,
           textra_font_metrics_t* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* state = static_cast<std::shared_ptr<JavaTypefaceState>*>(p)->get();
      textra_font_metrics_t i{};
      JavaTypefaceOnCreateFontInfo(state, &i, z);
      out->top = i.top;
      out->ascent = i.ascent;
      out->descent = i.descent;
      out->bottom = i.bottom;
      out->leading = i.leading;
      out->font_size = i.font_size;
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
TypefaceRef WrapJavaTypeface(const std::shared_ptr<JavaTypefaceState>& state) {
  if (!state) return nullptr;
  auto owner = std::make_unique<std::shared_ptr<JavaTypefaceState>>(state);
  auto face = ttoffice::tttext::AdoptTypefaceRef(CreateTypefaceResource(
      &(JavaTypefaceCallbacks()), nullptr, owner.get(), state->unique_id_,
      static_cast<uint32_t>(RenderingBackend::kAndroid)));
  if (face) owner.release();
  return face;
}
}  // namespace tttext
}  // namespace ttoffice
