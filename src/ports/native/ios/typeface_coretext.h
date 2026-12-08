// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_PORTS_NATIVE_IOS_TYPEFACE_CORETEXT_H_
#define SRC_PORTS_NATIVE_IOS_TYPEFACE_CORETEXT_H_
#include <CoreText/CoreText.h>

#include <algorithm>
#include <atomic>
#include <cmath>

#include "src/textlayout/backend_resources.h"
namespace ttoffice {
namespace tttext {
namespace coretext_font {
inline void Metrics(CTFontRef font, textra_font_metrics_t* info,
                    float font_size) {
  if (font_size == CTFontGetSize(font)) {
    *info = textra_font_metrics_make(static_cast<float>(-CTFontGetAscent(font)),
                                     static_cast<float>(CTFontGetDescent(font)),
                                     font_size);
    return;
  }
  auto graphics_font = CTFontCopyGraphicsFont(font, nullptr);
  if (graphics_font == nullptr) {
    *info = textra_font_metrics_make(0, 0, 0);
    return;
  }

  // Read metrics from the same underlying graphics font without constructing
  // a new CTFont. CGFont metrics are in font units; textra_font_metrics_t
  // stores a negative ascent and a positive descent in layout units.
  const int units_per_em = CGFontGetUnitsPerEm(graphics_font);
  // Color fonts can use size-specific bitmap metrics rather than linear
  // scaling.
  const bool color_font =
      CTFontGetSymbolicTraits(font) & kCTFontColorGlyphsTrait;
  if (!color_font && units_per_em > 0 && font_size > 0 &&
      std::isfinite(font_size)) {
    const double scale = static_cast<double>(font_size) / units_per_em;
    *info = textra_font_metrics_make(
        static_cast<float>(-CGFontGetAscent(graphics_font) * scale),
        static_cast<float>(-CGFontGetDescent(graphics_font) * scale),
        font_size);
    CFRelease(graphics_font);
    return;
  }

  // Preserve CoreText's size handling when direct scaling is unavailable.
  // Keep the descriptor null, as required for fonts with variation axes.
  auto ct_font =
      CTFontCreateWithGraphicsFont(graphics_font, font_size, nullptr, nullptr);
  CFRelease(graphics_font);
  *info = ct_font == nullptr
              ? textra_font_metrics_make(0, 0, 0)
              : textra_font_metrics_make(
                    static_cast<float>(-CTFontGetAscent(ct_font)),
                    static_cast<float>(CTFontGetDescent(ct_font)), font_size);
  if (ct_font != nullptr) {
    CFRelease(ct_font);
  }
}
inline const textra_backend_typeface_api_t& Callbacks() {
  static const auto table = [] {
    textra_backend_typeface_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) { CFRelease(p); };
    a.font_style = [](void*, void* object,
                      textra_font_style_t* out) -> textra_status_t {
      auto font = static_cast<CTFontRef>(object);
      *out = {400, 5, TEXTRA_FONT_SLANT_UPRIGHT};
      const auto symbolic = CTFontGetSymbolicTraits(font);
      if (symbolic & kCTFontItalicTrait) out->slant = TEXTRA_FONT_SLANT_ITALIC;
      if (symbolic & kCTFontCondensedTrait) out->width = 3;
      if (symbolic & kCTFontExpandedTrait) out->width = 7;
      auto traits = CTFontCopyTraits(font);
      if (traits) {
        CGFloat weight = 0;
        auto value = static_cast<CFNumberRef>(
            CFDictionaryGetValue(traits, kCTFontWeightTrait));
        if (value && CFGetTypeID(value) == CFNumberGetTypeID() &&
            CFNumberGetValue(value, kCFNumberCGFloatType, &weight)) {
          // CoreText's normalized weights for CSS 100 through 900.
          constexpr CGFloat weights[] = {-.8, -.6, -.4, 0,  .23,
                                         .3,  .4,  .56, .62};
          size_t closest = 3;
          for (size_t i = 0; i < 9; ++i)
            if (std::abs(weight - weights[i]) <
                std::abs(weight - weights[closest]))
              closest = i;
          out->weight = static_cast<int32_t>((closest + 1) * 100);
        } else if (symbolic & kCTFontBoldTrait) {
          out->weight = 700;
        }
        CFRelease(traits);
      }
      return TEXTRA_STATUS_OK;
    };
    a.get_native_font = [](void*, void* p,
                           const void** out) -> textra_status_t {
      *out = p;
      return TEXTRA_STATUS_OK;
    };
    a.equal = [](void*, const void* first, const void* second) -> textra_bool_t {
      return CFEqual(first, second) ? TEXTRA_TRUE : TEXTRA_FALSE;
    };
    a.hash = [](void*, const void* token) -> uint64_t { return CFHash(token); };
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
      auto source = static_cast<CTFontRef>(object);
      auto font =
          size == CTFontGetSize(source)
              ? static_cast<CTFontRef>(CFRetain(source))
              : CTFontCreateCopyWithAttributes(source, size, nullptr, nullptr);
      *out = const_cast<void*>(static_cast<const void*>(font));
      return font ? TEXTRA_STATUS_OK : TEXTRA_STATUS_OUT_OF_MEMORY;
    };
    a.font_callbacks.destroy = [](void*, void* font) { CFRelease(font); };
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
    a.unichar_to_glyph = [](void*, void*, uint32_t, uint32_t,
                            uint16_t* out) -> textra_status_t {
      *out = 0;
      return TEXTRA_STATUS_UNSUPPORTED;
    };
    a.unichars_to_glyphs = [](void*, void*, const uint32_t*, uint32_t n,
                              uint16_t* out) -> textra_status_t {
      std::fill(out, out + n, 0);
      return TEXTRA_STATUS_UNSUPPORTED;
    };
    a.units_per_em = [](void*, void*, uint32_t* out) -> textra_status_t {
      *out = 0;
      return TEXTRA_STATUS_UNSUPPORTED;
    };
    a.font_index = [](void*, void*, int32_t* out) -> textra_status_t {
      *out = 0;
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.get_metrics =
        [](void*, const textra_font_t* font,
           textra_font_metrics_t* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float size = font->font_size;

      textra_font_metrics_t i{};
      Metrics(static_cast<CTFontRef>(p), &i, size);
      out->top = i.top;
      out->ascent = i.ascent;
      out->descent = i.descent;
      out->bottom = i.bottom;
      out->leading = i.leading;
      out->font_size = i.font_size;
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.width_bounds = [](void*, const textra_font_t* font,
                                       const uint16_t* glyphs, uint32_t count,
                                       textra_rect_t* out) -> textra_status_t {
      auto native_font = static_cast<CTFontRef>(font->native_font);
      const auto r = CTFontGetBoundingRectsForGlyphs(
          native_font, kCTFontOrientationDefault, glyphs, nullptr, count);
      *out = {static_cast<float>(r.origin.x),
              static_cast<float>(-r.origin.y - r.size.height),
              static_cast<float>(r.origin.x + r.size.width),
              static_cast<float>(-r.origin.y)};
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
inline textra_typeface_t* Create(CTFontRef font, uint32_t id) {
  if (!font) return nullptr;
  auto retained = const_cast<void*>(static_cast<const void*>(CFRetain(font)));
  auto* result =
      CreateTypefaceResource(&Callbacks(), nullptr, retained, id,
                             static_cast<uint32_t>(RenderingBackend::kIOS));
  if (!result) CFRelease(retained);
  return result;
}
}  // namespace coretext_font
}  // namespace tttext
}  // namespace ttoffice
#endif
