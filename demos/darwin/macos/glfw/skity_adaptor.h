// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef DEMOS_DARWIN_MACOS_GLFW_SKITY_ADAPTOR_H_
#define DEMOS_DARWIN_MACOS_GLFW_SKITY_ADAPTOR_H_

#include <textra/platform/textra_capi_skity.h>

#include <memory>
#include <skity/hpp/skity_bridge.hpp>
#include <skity/text/font_manager.hpp>
#include <skity/text/typeface.hpp>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

inline auto TF_DEFAULT = skity::Typeface::MakeFromFile(
    FONT_ROOT "Noto_Sans_CJK/NotoSansCJK-Regular.ttc");
inline auto TF_MENLO = skity::Typeface::MakeFromFile(
    FONT_ROOT "JetBrains_Mono/JetBrainsMono-VariableFont_wght.ttf");
inline auto TF_HELVETICA = skity::Typeface::MakeFromFile(
    FONT_ROOT "Inter/Inter-VariableFont_opsz,wght.ttf");
inline auto TF_EMOJI = skity::Typeface::MakeFromFile(
    FONT_ROOT "Noto_Color_Emoji/NotoColorEmoji-Regular.ttf");
inline auto TF_ARABIC = skity::Typeface::MakeFromFile(
    FONT_ROOT "Noto_Kufi_Arabic/NotoKufiArabic-VariableFont_wght.ttf");
inline auto TF_HEBREW = skity::Typeface::MakeFromFile(
    FONT_ROOT "Noto_Sans_Hebrew/NotoSansHebrew-VariableFont_wdth,wght.ttf");
inline auto TF_THAI = skity::Typeface::MakeFromFile(
    FONT_ROOT "Noto_Sans_Thai/NotoSansThai-VariableFont_wdth,wght.ttf");
inline auto TF_URDU = skity::Typeface::MakeFromFile(
    FONT_ROOT "Noto_Nastaliq_Urdu/NotoNastaliqUrdu-VariableFont_wght.ttf");
inline std::shared_ptr<textra_typeface_t> CreateSkityDemoTypeface(
    const std::shared_ptr<skity::Typeface>& native) {
  if (!native) return {};
  auto bridge = skity_typeface_from_native(native.get());
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  if (textra_skity_font_manager_callbacks_initialize(&options)) {
    skity_typeface_destroy(bridge);
    return {};
  }
  auto* manager = textra_font_manager_create_callback_resource(
      options.manager_callbacks, options.typeface_callbacks, options.userdata,
      options.font_manager, TEXTRA_RENDERING_BACKEND_SKITY);
  if (!manager) {
    options.manager_callbacks->destroy(options.userdata, options.font_manager);
    skity_typeface_destroy(bridge);
    return {};
  }
  auto* face = textra_font_manager_get_typeface_from_native(manager, bridge);
  skity_typeface_destroy(bridge);
  textra_font_manager_destroy(manager);
  return {face, textra_typeface_unref};
}
inline auto TFH_DEFAULT = CreateSkityDemoTypeface(TF_DEFAULT);
inline auto TFH_MENLO = CreateSkityDemoTypeface(TF_MENLO);
inline auto TFH_HELVETICA = CreateSkityDemoTypeface(TF_HELVETICA);
inline auto TFH_EMOJI = CreateSkityDemoTypeface(TF_EMOJI);
inline auto TFH_ARABIC = CreateSkityDemoTypeface(TF_ARABIC);
inline auto TFH_HEBREW = CreateSkityDemoTypeface(TF_HEBREW);
inline auto TFH_THAI = CreateSkityDemoTypeface(TF_THAI);
inline auto TFH_URDU = CreateSkityDemoTypeface(TF_URDU);

struct SkityTestFontState {
  std::unordered_map<std::string, std::shared_ptr<skity::Typeface>> fonts;
};
inline textra_font_manager_options_t CreateSkityTestFontManager() {
  auto state = std::make_unique<SkityTestFontState>();
  std::vector<std::pair<std::string, const char*>> font_list = {
      {"sans-serif", FONT_ROOT "Noto_Sans_CJK/NotoSansCJK-Regular.ttc"},
      {"NotoSansCJK", FONT_ROOT "Noto_Sans_CJK/NotoSansCJK-Regular.ttc"},
      {"NotoColorEmoji",
       FONT_ROOT "Noto_Color_Emoji/NotoColorEmoji-Regular.ttf"},
      {"NotoKufiArabic",
       FONT_ROOT "Noto_Kufi_Arabic/NotoKufiArabic-VariableFont_wght.ttf"},
      {"NotoSansHebrew",
       FONT_ROOT "Noto_Sans_Hebrew/NotoSansHebrew-VariableFont_wdth,wght.ttf"},
      {"NotoSansThai",
       FONT_ROOT "Noto_Sans_Thai/NotoSansThai-VariableFont_wdth,wght.ttf"},
      {"Inter", FONT_ROOT "Inter/Inter-VariableFont_opsz,wght.ttf"},
      {"NotoSansSC", FONT_ROOT "Noto_Sans_SC/NotoSansSC-VariableFont_wght.ttf"},
      {"Menlo", FONT_ROOT "JetBrains_Mono/JetBrainsMono-VariableFont_wght.ttf"},
  };

  for (auto& item : font_list)
    state->fonts[item.first] = skity::Typeface::MakeFromFile(item.second);
  static const auto callbacks = [] {
    textra_backend_font_manager_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) {
      delete static_cast<SkityTestFontState*>(p);
    };
    a.count_families = [](void*, void* p, int32_t* out) -> textra_status_t {
      *out = static_cast<SkityTestFontState*>(p)->fonts.size();
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style = [](void*, void* p, const char* name,
                              const textra_font_style_t*,
                              void** out) -> textra_status_t {
      auto& fonts = static_cast<SkityTestFontState*>(p)->fonts;
      auto found = fonts.find(name ? name : "");
      if (found == fonts.end() || !found->second) {
        *out = nullptr;
        return TEXTRA_STATUS_OK;
      }
      auto bridge = skity_typeface_from_native(found->second.get());
      auto status = textra_skity_impl_wrap_typeface(bridge, out);
      return status;
    };
    a.match_family_style_literal = a.match_family_style;
    a.match_family_style_character =
        [](void*, void* p, const char*, const textra_font_style_t*,
           const char* const*, uint32_t, uint32_t ch,
           void** out) -> textra_status_t {
      for (auto& entry : static_cast<SkityTestFontState*>(p)->fonts) {
        if (entry.second && entry.second->UnicharToGlyph(ch)) {
          auto bridge = skity_typeface_from_native(entry.second.get());
          auto status = textra_skity_impl_wrap_typeface(bridge, out);
          return status;
        }
      }
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.make_from_file = [](void*, void*, const char* file, int32_t,
                          void** out) -> textra_status_t {
      auto face = skity::Typeface::MakeFromFile(file);
      auto bridge = skity_typeface_from_native(face.get());
      auto status = textra_skity_impl_wrap_typeface(bridge, out);
      return status;
    };
    a.legacy_make_typeface = [](void*, void*, const char*,
                                const textra_font_style_t*,
                                void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.legacy_make_typeface_literal = a.legacy_make_typeface;
    return a;
  }();
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  options.font_manager = state.get();
  options.manager_callbacks = &callbacks;
  options.typeface_callbacks = &textra_skity_impl_typeface_api;
  state.release();
  return options;
}
#endif  // DEMOS_DARWIN_MACOS_GLFW_SKITY_ADAPTOR_H_
