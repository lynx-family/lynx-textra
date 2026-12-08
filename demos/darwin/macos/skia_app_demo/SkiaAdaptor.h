// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef DEMOS_DARWIN_MACOS_SKIA_APP_DEMO_SKIAADAPTOR_H_
#define DEMOS_DARWIN_MACOS_SKIA_APP_DEMO_SKIAADAPTOR_H_

#include <include/core/SkFontMgr.h>
#include <include/ports/SkFontMgr_directory.h>
#include <textra/platform/skia/skia_typeface_helper.h>

#include <memory>

#include <textra/textra.h>

#if defined(__linux__)
// Linux demos use the repository fixtures, not the macOS system font path.
inline auto skia_font_mgr =
    SkFontMgr_New_Custom_Directory(FONT_ROOT "Noto_Sans_CJK/");
#else
inline auto skia_font_mgr =
    SkFontMgr_New_Custom_Directory("/System/Library/Fonts/");
#endif
inline auto TF_DEFAULT = skia_font_mgr->makeFromFile(
    FONT_ROOT "Noto_Sans_CJK/NotoSansCJK-Regular.ttc", 0);
inline auto TF_MENLO = skia_font_mgr->makeFromFile(
    FONT_ROOT "JetBrains_Mono/JetBrainsMono-VariableFont_wght.ttf", 0);
inline auto TF_HELVETICA = skia_font_mgr->makeFromFile(
    FONT_ROOT "Inter/Inter-VariableFont_opsz,wght.ttf", 0);
inline auto TF_EMOJI = skia_font_mgr->makeFromFile(
    FONT_ROOT "Noto_Color_Emoji/NotoColorEmoji-Regular.ttf", 0);
inline auto TFH_DEFAULT = tttext::CreateSkiaTypeface(TF_DEFAULT);
inline auto TFH_MENLO = tttext::CreateSkiaTypeface(TF_MENLO);
inline auto TFH_HELVETICA = tttext::CreateSkiaTypeface(TF_HELVETICA);
inline auto TFH_EMOJI = tttext::CreateSkiaTypeface(TF_EMOJI);

struct SkiaDemoFontState {
  sk_sp<SkTypeface> face;
};
inline FontManagerOwner CreateSkiaDemoFontManager() {
  auto state = std::make_unique<SkiaDemoFontState>();
  state->face = TF_DEFAULT;
  static const auto callbacks = [] {
    textra_backend_font_manager_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) {
      delete static_cast<SkiaDemoFontState*>(p);
    };
    a.count_families = [](void*, void*, int32_t* out) -> textra_status_t {
      *out = 1;
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style = [](void*, void* p, const char*,
                              const textra_font_style_t*,
                              void** out) -> textra_status_t {
      return textra_native::skia_backend::Wrap(
          static_cast<SkiaDemoFontState*>(p)->face, out);
    };
    a.match_family_style_literal = a.match_family_style;
    a.match_generic_family = a.match_family_style;
    a.legacy_make_typeface = a.match_family_style;
    a.legacy_make_typeface_literal = a.match_family_style;
    a.match_family_style_character =
        [](void*, void* p, const char*, const textra_font_style_t*,
           const char* const*, uint32_t, uint32_t c,
           void** out) -> textra_status_t {
      auto& f = static_cast<SkiaDemoFontState*>(p)->face;
      return textra_native::skia_backend::Wrap(
          f && f->unicharToGlyph(c) ? f : nullptr, out);
    };
    a.make_from_file = [](void*, void*, const char* path, int32_t index,
                          void** out) -> textra_status_t {
      return textra_native::skia_backend::Wrap(
          skia_font_mgr->makeFromFile(path, index), out);
    };
    return a;
  }();
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  options.font_manager = state.get();
  options.manager_callbacks = &callbacks;
  options.typeface_callbacks = &textra_native::skia_backend::FaceApi();
  auto result = std::make_shared<tttext::FontManager>(
      options, tttext::RenderingBackend::kSkia);
  state.release();
  return result;
}

#endif  // DEMOS_DARWIN_MACOS_SKIA_APP_DEMO_SKIAADAPTOR_H_
