// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef DEMOS_SKITY_CPP_FONT_MANAGER_H_
#define DEMOS_SKITY_CPP_FONT_MANAGER_H_

#include <textra/platform/textra_capi_skity.h>

#include <cstring>
#include <limits>
#include <memory>
#include <skity/hpp/skity_bridge.hpp>
#include <skity/text/font_manager.hpp>
#include <utility>

namespace textra_demo {
inline skity::FontStyle ToSkityFontStyle(const textra_font_style_t& style) {
  return skity::FontStyle(style.weight, style.width,
                          static_cast<skity::FontStyle::Slant>(style.slant));
}

// The bridge retains the C++ face; the callback transfers that reference.
inline textra_status_t WrapSkityTypeface(
    const std::shared_ptr<skity::Typeface>& face, void** out) {
  return textra_skity_impl_wrap_typeface(
      face ? skity_typeface_from_native(face.get()) : nullptr, out);
}

// SDK calls stay C++; the engine receives a C callback table and owns its
// state.
inline std::unique_ptr<textra_font_manager_t,
                       decltype(&textra_font_manager_destroy)>
CreateCppSkityFontManager(std::shared_ptr<skity::FontManager> manager) {
  if (!manager) return {nullptr, textra_font_manager_destroy};
  using Manager = std::shared_ptr<skity::FontManager>;
  auto state = std::make_unique<Manager>(std::move(manager));
  static const auto callbacks = [] {
    textra_backend_font_manager_api_t api{};
    api.struct_size = sizeof(api);
    api.version = TEXTRA_ABI_VERSION;
    api.destroy = [](void*, void* object) {
      delete static_cast<Manager*>(object);
    };
    api.count_families = [](void*, void* object,
                            int32_t* count) -> textra_status_t {
      *count = (*static_cast<Manager*>(object))->CountFamilies();
      return TEXTRA_STATUS_OK;
    };
    api.match_family_style = [](void*, void* object, const char* family,
                                const textra_font_style_t* style,
                                void** out) -> textra_status_t {
      auto& manager = *static_cast<Manager*>(object);
      auto font_style = ToSkityFontStyle(*style);
      return WrapSkityTypeface(
          !family || std::strcmp(family, "sans-serif") == 0
              ? manager->GetDefaultTypeface(font_style)
              : manager->MatchFamilyStyle(family, font_style),
          out);
    };
    api.match_generic_family = api.match_family_style;
    api.match_family_style_literal = [](void*, void* object, const char* family,
                                        const textra_font_style_t* style,
                                        void** out) -> textra_status_t {
      return WrapSkityTypeface(
          (*static_cast<Manager*>(object))
              ->MatchFamilyStyle(family, ToSkityFontStyle(*style)),
          out);
    };
    api.legacy_make_typeface = api.match_family_style;
    api.legacy_make_typeface_literal = api.match_family_style_literal;
    api.match_family_style_character =
        [](void*, void* object, const char* family,
           const textra_font_style_t* style, const char* const* languages,
           uint32_t language_count, uint32_t character,
           void** out) -> textra_status_t {
      *out = nullptr;
      if (language_count >
          static_cast<uint32_t>(std::numeric_limits<int>::max()))
        return TEXTRA_STATUS_INVALID_ARGUMENT;
      return WrapSkityTypeface(
          (*static_cast<Manager*>(object))
              ->MatchFamilyStyleCharacter(family, ToSkityFontStyle(*style),
                                          const_cast<const char**>(languages),
                                          static_cast<int>(language_count),
                                          character),
          out);
    };
    api.make_from_file = [](void*, void* object, const char* path,
                            int32_t index, void** out) -> textra_status_t {
      return WrapSkityTypeface(
          (*static_cast<Manager*>(object))->MakeFromFile(path, index), out);
    };
    return api;
  }();
  auto* resource = textra_font_manager_create_callback_resource(
      &callbacks, &textra_skity_impl_typeface_api, nullptr, state.get(),
      TEXTRA_RENDERING_BACKEND_SKITY);
  if (!resource) return {nullptr, textra_font_manager_destroy};
  state.release();
  return {resource, textra_font_manager_destroy};
}
}  // namespace textra_demo
#endif  // DEMOS_SKITY_CPP_FONT_MANAGER_H_
