// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#pragma once
#include <native_drawing/drawing_font_mgr.h>
#include <native_drawing/drawing_text_typography.h>

#include "src/ports/native/ark_graphics/ag_typeface_helper.h"
#include "src/textlayout/backend_resources.h"
namespace ttoffice {
namespace tttext {
namespace ag_manager {
struct State {
  OH_Drawing_FontMgr* manager;
};
inline OH_Drawing_FontStyleStruct ConvertOHDrawingFontStyle(
    const textra_font_style_t& style) {
  OH_Drawing_FontStyleStruct oh_font_style{};
  switch (style.weight) {
    case 0:
      oh_font_style.weight = FONT_WEIGHT_100;
      break;
    case 100:
      oh_font_style.weight = FONT_WEIGHT_100;
      break;
    case 200:
      oh_font_style.weight = FONT_WEIGHT_200;
      break;
    case 300:
      oh_font_style.weight = FONT_WEIGHT_300;
      break;
    case 400:
      oh_font_style.weight = FONT_WEIGHT_400;
      break;
    case 500:
      oh_font_style.weight = FONT_WEIGHT_500;
      break;
    case 600:
      oh_font_style.weight = FONT_WEIGHT_600;
      break;
    case 700:
      oh_font_style.weight = FONT_WEIGHT_700;
      break;
    case 800:
      oh_font_style.weight = FONT_WEIGHT_800;
      break;
    case 900:
      oh_font_style.weight = FONT_WEIGHT_900;
      break;
    case 1000:
      oh_font_style.weight = FONT_WEIGHT_900;
      break;
  }
  switch (style.slant) {
    case 0:
      oh_font_style.slant = FONT_STYLE_NORMAL;
      break;
    case 1:
      oh_font_style.slant = FONT_STYLE_ITALIC;
      break;
    case 2:
      oh_font_style.slant = FONT_STYLE_OBLIQUE;
      break;
  }
  switch (style.width) {
    case 1:
      oh_font_style.width = FONT_WIDTH_ULTRA_CONDENSED;
      break;
    case 2:
      oh_font_style.width = FONT_WIDTH_EXTRA_CONDENSED;
      break;
    case 3:
      oh_font_style.width = FONT_WIDTH_CONDENSED;
      break;
    case 4:
      oh_font_style.width = FONT_WIDTH_SEMI_CONDENSED;
      break;
    case 5:
      oh_font_style.width = FONT_WIDTH_NORMAL;
      break;
    case 6:
      oh_font_style.width = FONT_WIDTH_SEMI_EXPANDED;
      break;
    case 7:
      oh_font_style.width = FONT_WIDTH_EXPANDED;
      break;
    case 8:
      oh_font_style.width = FONT_WIDTH_EXTRA_EXPANDED;
      break;
    case 9:
      oh_font_style.width = FONT_WIDTH_ULTRA_EXPANDED;
      break;
  }
  return oh_font_style;
}
inline const textra_backend_font_manager_api_t& Callbacks() {
  static const auto table = [] {
    textra_backend_font_manager_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) {
      auto* s = static_cast<State*>(p);
      OH_Drawing_FontMgrDestroy(s->manager);
      delete s;
    };
    a.count_families = [](void*, void* p, int32_t* out) -> textra_status_t {
      *out = OH_Drawing_FontMgrGetFamilyCount(static_cast<State*>(p)->manager);
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style = [](void*, void* p, const char* n,
                              const textra_font_style_t* s,
                              void** out) -> textra_status_t {
      auto style = ConvertOHDrawingFontStyle(*s);
      auto face = OH_Drawing_FontMgrMatchFamilyStyle(
          static_cast<State*>(p)->manager, n, style);
      auto font = OH_Drawing_FontCreate();
      if (face) OH_Drawing_FontSetTypeface(font, face);
      *out = new ag_font::State{font, true};
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style_literal = a.match_family_style;
    a.match_family_style_character =
        [](void*, void* p, const char* n, const textra_font_style_t* s,
           const char* const* l, uint32_t count, uint32_t c,
           void** out) -> textra_status_t {
      auto style = ConvertOHDrawingFontStyle(*s);
      auto face = OH_Drawing_FontMgrMatchFamilyStyleCharacter(
          static_cast<State*>(p)->manager, n, style,
          const_cast<const char**>(l), static_cast<int>(count), c);
      auto font = OH_Drawing_FontCreate();
      if (face) OH_Drawing_FontSetTypeface(font, face);
      *out = new ag_font::State{font, true};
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
      *out = font ? new ag_font::State{static_cast<OH_Drawing_Font*>(
                                           const_cast<void*>(font)),
                                       false}
                  : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.get_native_font = [](void*, void*, void* p,
                           const void** out) -> textra_status_t {
      *out = static_cast<ag_font::State*>(p)->font;
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
inline textra_font_manager_t* Create() {
  auto state = std::make_unique<State>();
  state->manager = OH_Drawing_FontMgrCreate();
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  options.font_manager = state.get();
  options.manager_callbacks = &Callbacks();
  options.typeface_callbacks = &ag_font::Callbacks();
  auto* manager = textra_font_manager_create_callback_resource(
      (options).manager_callbacks, (options).typeface_callbacks,
      (options).userdata, (options).font_manager,
      static_cast<uint32_t>(RenderingBackend::kOHOS));
  if (manager)
    state.release();
  else if (state->manager)
    OH_Drawing_FontMgrDestroy(state->manager);
  return manager;
}
}  // namespace ag_manager
}  // namespace tttext
}  // namespace ttoffice
