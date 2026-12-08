// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_PORTS_NATIVE_ARK_GRAPHICS_AG_TYPEFACE_HELPER_H_
#define SRC_PORTS_NATIVE_ARK_GRAPHICS_AG_TYPEFACE_HELPER_H_
#include <dlfcn.h>
#include <native_drawing/drawing_font.h>
#include <native_drawing/drawing_typeface.h>
#include <native_drawing/drawing_types.h>

#include <algorithm>

#include "src/textlayout/backend_resources.h"
namespace ttoffice {
namespace tttext {
namespace ag_font {
struct State {
  OH_Drawing_Font* font;
  bool owned;
};
inline const textra_backend_typeface_api_t& Callbacks() {
  static const auto table = [] {
    textra_backend_typeface_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) {
      auto* s = static_cast<State*>(p);
      if (s->owned) OH_Drawing_FontDestroy(s->font);
      delete s;
    };
    a.font_style = [](void*, void* object,
                      textra_font_style_t* out) -> textra_status_t {
      auto* font = static_cast<State*>(object)->font;
      *out = {400, 5, TEXTRA_FONT_SLANT_UPRIGHT};
      // SDKs before API 23 do not declare typeface trait queries. Resolve
      // optional symbols so the adapter also builds against those SDKs.
      using TraitQuery =
          OH_Drawing_ErrorCode (*)(const OH_Drawing_Typeface*, bool*);
      static auto is_bold = reinterpret_cast<TraitQuery>(
          dlsym(RTLD_DEFAULT, "OH_Drawing_TypefaceIsBold"));
      static auto is_italic = reinterpret_cast<TraitQuery>(
          dlsym(RTLD_DEFAULT, "OH_Drawing_TypefaceIsItalic"));
      auto* typeface = OH_Drawing_FontGetTypeface(font);
      bool bold = false;
      bool italic = false;
      if (is_bold && is_bold(typeface, &bold) == 0 && bold) out->weight = 700;
      if (is_italic && is_italic(typeface, &italic) == 0 && italic)
        out->slant = TEXTRA_FONT_SLANT_ITALIC;
      // Some typography fonts already carry native synthesis.
      if (OH_Drawing_FontIsFakeBoldText(font)) out->weight = 700;
      if (OH_Drawing_FontGetTextSkewX(font) != 0)
        out->slant = TEXTRA_FONT_SLANT_ITALIC;
      return TEXTRA_STATUS_OK;
    };
    a.get_native_font = [](void*, void* p,
                           const void** out) -> textra_status_t {
      *out = static_cast<State*>(p)->font;
      return TEXTRA_STATUS_OK;
    };
    a.font_data = [](void*, void*, const void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_UNSUPPORTED;
    };
    a.font_data_size = [](void*, void*, uint64_t* out) -> textra_status_t {
      *out = 0;
      return TEXTRA_STATUS_UNSUPPORTED;
    };
    a.create_font = [](void*, void* object, float size,
                       void** out) -> textra_status_t {
      auto* source = static_cast<State*>(object)->font;
      auto* font = OH_Drawing_FontCreate();
      *out = font;
      if (!font) return TEXTRA_STATUS_OUT_OF_MEMORY;
      OH_Drawing_FontSetTypeface(font, OH_Drawing_FontGetTypeface(source));
      OH_Drawing_FontSetTextSize(font, size);
      OH_Drawing_FontSetBaselineSnap(font,
                                     OH_Drawing_FontIsBaselineSnap(source));
      OH_Drawing_FontSetSubpixel(font, OH_Drawing_FontIsSubpixel(source));
      OH_Drawing_FontSetForceAutoHinting(
          font, OH_Drawing_FontIsForceAutoHinting(source));
      OH_Drawing_FontSetLinearText(font, OH_Drawing_FontIsLinearText(source));
      OH_Drawing_FontSetTextSkewX(font, OH_Drawing_FontGetTextSkewX(source));
      OH_Drawing_FontSetFakeBoldText(font,
                                     OH_Drawing_FontIsFakeBoldText(source));
      OH_Drawing_FontSetScaleX(font, OH_Drawing_FontGetScaleX(source));
      OH_Drawing_FontSetHinting(font, OH_Drawing_FontGetHinting(source));
      OH_Drawing_FontSetEmbeddedBitmaps(
          font, OH_Drawing_FontIsEmbeddedBitmaps(source));
      OH_Drawing_FontSetEdging(font, OH_Drawing_FontGetEdging(source));
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.destroy = [](void*, void* font) {
      OH_Drawing_FontDestroy(static_cast<OH_Drawing_Font*>(font));
    };
    a.font_callbacks.horizontal_advance = [](void*, const textra_font_t* font,
                                             uint16_t,
                                             float* out) -> textra_status_t {
      *out = 0;
      return TEXTRA_STATUS_UNSUPPORTED;
    };
    a.font_callbacks.horizontal_advances = [](void*, const textra_font_t* font,
                                              const uint16_t*, uint32_t n,
                                              float* out) -> textra_status_t {
      std::fill(out, out + n, 0);
      return TEXTRA_STATUS_UNSUPPORTED;
    };
    a.font_callbacks.width_bound = [](void*, const textra_font_t* font,
                                      uint16_t,
                                      textra_rect_t* out) -> textra_status_t {
      *out = {};
      return TEXTRA_STATUS_UNSUPPORTED;
    };
    a.font_callbacks.width_bounds = [](void*, const textra_font_t* font,
                                       const uint16_t*, uint32_t,
                                       textra_rect_t* out) -> textra_status_t {
      *out = {};
      return TEXTRA_STATUS_UNSUPPORTED;
    };
    a.font_index = [](void*, void*, int32_t* out) -> textra_status_t {
      *out = 0;
      return TEXTRA_STATUS_OK;
    };
    a.units_per_em = [](void*, void*, uint32_t* out) -> textra_status_t {
      *out = 0;
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.get_metrics =
        [](void*, const textra_font_t* font,
           textra_font_metrics_t* out) -> textra_status_t {
      float size = font->font_size;

      auto* native_font = static_cast<OH_Drawing_Font*>(font->native_font);
      OH_Drawing_Font_Metrics m{};
      OH_Drawing_FontGetMetrics(native_font, &m);
      out->ascent = m.ascent;
      out->descent = m.descent;
      out->leading = m.leading;
      out->font_size = size;
      return TEXTRA_STATUS_OK;
    };
    a.unichar_to_glyph = [](void*, void* p, uint32_t c, uint32_t,
                            uint16_t* out) -> textra_status_t {
      OH_Drawing_FontTextToGlyphs(static_cast<State*>(p)->font, &c, 4,
                                  TEXT_ENCODING_UTF32, out, 1);
      return TEXTRA_STATUS_OK;
    };
    a.unichars_to_glyphs = [](void*, void* p, const uint32_t* c, uint32_t n,
                              uint16_t* out) -> textra_status_t {
      OH_Drawing_FontTextToGlyphs(static_cast<State*>(p)->font, c, 4 * n,
                                  TEXT_ENCODING_UTF32, out, n);
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
}  // namespace ag_font
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_PORTS_NATIVE_ARK_GRAPHICS_AG_TYPEFACE_HELPER_H_
