// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include "src/ports/native/lvgl/lvgl_typeface.h"
namespace ttoffice {
namespace tttext {
namespace lvgl_font {
const textra_backend_typeface_api_t& Callbacks() {
  static const auto table = [] {
    textra_backend_typeface_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) { delete static_cast<State*>(p); };
    a.font_style = [](void*, void*,
                      textra_font_style_t* out) -> textra_status_t {
      *out = {400, 5, 0};
      return TEXTRA_STATUS_OK;
    };
    a.get_native_font = [](void*, void* p,
                           const void** out) -> textra_status_t {
      *out = Select(*static_cast<State*>(p),
                    static_cast<State*>(p)->current_font_size_ > 0
                        ? static_cast<State*>(p)->current_font_size_
                        : 16);
      return TEXTRA_STATUS_OK;
    };
    a.create_font = [](void*, void* object, float size,
                       void** out) -> textra_status_t {
      *out = const_cast<lv_font_t*>(Select(*static_cast<State*>(object), size));
      return *out ? TEXTRA_STATUS_OK : TEXTRA_STATUS_NOT_FOUND;
    };
    a.font_callbacks.horizontal_advance = [](void*, const textra_font_t* font,
                                             uint16_t g,
                                             float* out) -> textra_status_t {
      lv_font_glyph_dsc_t d{};
      *out = lv_font_get_glyph_dsc(
                 static_cast<const lv_font_t*>(font->native_font), &d, g, 0)
                 ? d.adv_w
                 : 0;
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.horizontal_advances = [](void*, const textra_font_t* font,
                                              const uint16_t* g, uint32_t n,
                                              float* out) -> textra_status_t {
      auto native_font = static_cast<const lv_font_t*>(font->native_font);
      for (uint32_t i = 0; i < n; ++i) {
        lv_font_glyph_dsc_t d{};
        out[i] = lv_font_get_glyph_dsc(native_font, &d, g[i],
                                       i + 1 < n ? g[i + 1] : 0)
                     ? d.adv_w
                     : 0;
      }
      return TEXTRA_STATUS_OK;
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
    a.font_data = [](void*, void*, const void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_UNSUPPORTED;
    };
    a.font_data_size = [](void*, void*, uint64_t* out) -> textra_status_t {
      *out = 0;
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

      auto native_font = static_cast<const lv_font_t*>(font->native_font);
      out->ascent = native_font->base_line - native_font->line_height;
      out->descent = native_font->base_line;
      out->font_size = size;
      return TEXTRA_STATUS_OK;
    };
    a.unichar_to_glyph = [](void*, void* p, uint32_t c, uint32_t selector,
                            uint16_t* out) -> textra_status_t {
      *out = 0;
      if (selector || c > 0xffff) return TEXTRA_STATUS_OK;
      lv_font_glyph_dsc_t d{};
      if (lv_font_get_glyph_dsc(Select(*static_cast<State*>(p), 16), &d, c,
                                0) &&
          !d.is_placeholder)
        *out = static_cast<uint16_t>(c);
      return TEXTRA_STATUS_OK;
    };
    a.unichars_to_glyphs = [](void* u, void* p, const uint32_t* c, uint32_t n,
                              uint16_t* out) -> textra_status_t {
      for (uint32_t i = 0; i < n; ++i)
        Callbacks().unichar_to_glyph(u, p, c[i], 0, out + i);
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
}  // namespace lvgl_font
}  // namespace tttext
}  // namespace ttoffice
