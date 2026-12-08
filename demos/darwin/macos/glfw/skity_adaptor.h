// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef DEMOS_DARWIN_MACOS_GLFW_SKITY_ADAPTOR_H_
#define DEMOS_DARWIN_MACOS_GLFW_SKITY_ADAPTOR_H_

#include <textra/platform/skity/skity_typeface_helper.h>

#include <memory>
#include <skity/text/font_manager.hpp>
#include <skity/text/typeface.hpp>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/ports/platform_helper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/text_layout.h"

using namespace tttext;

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
inline auto TFH_DEFAULT = skity::textlayout::CreateSkityTypeface(TF_DEFAULT);
inline auto TFH_MENLO = skity::textlayout::CreateSkityTypeface(TF_MENLO);
inline auto TFH_HELVETICA =
    skity::textlayout::CreateSkityTypeface(TF_HELVETICA);
inline auto TFH_EMOJI = skity::textlayout::CreateSkityTypeface(TF_EMOJI);
inline auto TFH_ARABIC = skity::textlayout::CreateSkityTypeface(TF_ARABIC);
inline auto TFH_HEBREW = skity::textlayout::CreateSkityTypeface(TF_HEBREW);
inline auto TFH_THAI = skity::textlayout::CreateSkityTypeface(TF_THAI);
inline auto TFH_URDU = skity::textlayout::CreateSkityTypeface(TF_URDU);

struct SkityTestFontState {
  std::unordered_map<std::string, std::shared_ptr<skity::Typeface>> fonts;
};
inline FontManagerOwner CreateSkityTestFontManager() {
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
      return textra_skity_impl_wrap_typeface(
          skity_typeface_from_native(found->second.get()), out);
    };
    a.match_family_style_literal = a.match_family_style;
    a.match_family_style_character =
        [](void*, void* p, const char*, const textra_font_style_t*,
           const char* const*, uint32_t, uint32_t ch,
           void** out) -> textra_status_t {
      for (auto& entry : static_cast<SkityTestFontState*>(p)->fonts)
        if (entry.second && entry.second->UnicharToGlyph(ch))
          return textra_skity_impl_wrap_typeface(
              skity_typeface_from_native(entry.second.get()), out);
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.make_from_file = [](void*, void*, const char* file, int32_t,
                          void** out) -> textra_status_t {
      return textra_skity_impl_wrap_typeface(
          skity_typeface_from_native(skity::Typeface::MakeFromFile(file).get()),
          out);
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
  auto result = ttoffice::tttext::AdoptFontManager(CreatePlatformFontManager(
      static_cast<textra_rendering_backend_t>(RenderingBackend::kSkity),
      &options));
  if (result) state.release();
  return result;
}
#endif  // DEMOS_DARWIN_MACOS_GLFW_SKITY_ADAPTOR_H_
