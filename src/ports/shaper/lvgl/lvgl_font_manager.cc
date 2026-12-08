// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include "src/ports/native/lvgl/lvgl_font_manager.h"
namespace ttoffice {
namespace tttext {
namespace lvgl_manager {
const textra_backend_font_manager_api_t& Callbacks() {
  static const auto table = [] {
    textra_backend_font_manager_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.count_families = [](void*, void*, int32_t* out) -> textra_status_t {
      *out = 2;
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style = [](void*, void*, const char*,
                              const textra_font_style_t*,
                              void** out) -> textra_status_t {
      *out = new lvgl_font::State{lvgl_font::Kind::Montserrat};
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style_literal = a.match_family_style;
    a.match_family_style_character =
        [](void*, void*, const char*, const textra_font_style_t*,
           const char* const*, uint32_t, uint32_t c,
           void** out) -> textra_status_t {
      *out = nullptr;
      auto state = std::make_unique<lvgl_font::State>();
      state->kind = lvgl_font::Kind::Montserrat;
      lv_font_glyph_dsc_t d{};
      if (!lv_font_get_glyph_dsc(lvgl_font::Select(*state, 16), &d, c, 0) ||
          d.is_placeholder) {
        state->kind = lvgl_font::Kind::CJK;
        if (!lv_font_get_glyph_dsc(lvgl_font::Select(*state, 16), &d, c, 0) ||
            d.is_placeholder)
          return TEXTRA_STATUS_OK;
      }
      *out = state.release();
      return TEXTRA_STATUS_OK;
    };
    a.match_generic_family = [](void*, void*, const char*,
                                const textra_font_style_t*,
                                void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.legacy_make_typeface = a.match_generic_family;
    a.legacy_make_typeface_literal = a.match_generic_family;
    a.make_from_file = [](void*, void*, const char*, int32_t,
                          void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.create_typeface_from_native_font = [](void*, void*, const void* font,
                                            void** out) -> textra_status_t {
      *out = font ? new lvgl_font::State{lvgl_font::Kind::Imported,
                                         static_cast<const lv_font_t*>(font)}
                  : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.get_native_font = [](void*, void*, void* p,
                           const void** out) -> textra_status_t {
      *out = lvgl_font::Select(*static_cast<lvgl_font::State*>(p), 16);
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
textra_font_manager_t* Create() {
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  options.manager_callbacks = &Callbacks();
  options.typeface_callbacks = &lvgl_font::Callbacks();
  return textra_font_manager_create_callback_resource(
      (options).manager_callbacks, (options).typeface_callbacks,
      (options).userdata, (options).font_manager,
      static_cast<uint32_t>(RenderingBackend::kLVGL));
}
}  // namespace lvgl_manager
}  // namespace tttext
}  // namespace ttoffice
