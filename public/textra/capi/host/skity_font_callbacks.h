// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_CAPI_HOST_SKITY_FONT_CALLBACKS_H_
#define PUBLIC_TEXTRA_CAPI_HOST_SKITY_FONT_CALLBACKS_H_

#include <textra/capi/textra_platform.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <textra/capi/host/skity_font_metrics.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <skity/text/font_manager.hpp>
#include <utility>
#include <vector>

#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#include <skity/text/ports/typeface_ct.hpp>
#endif

namespace textra_host {

// Callback objects retain the host's existing Skity resources. No Textra C++
// type or Skity C handle is exchanged across the text engine boundary.
struct SkityTypeface {
  explicit SkityTypeface(std::shared_ptr<skity::Typeface> value)
      : face(std::move(value)), em_metrics(face) {}
  std::shared_ptr<skity::Typeface> face;
  SkityFontMetrics em_metrics;
};

inline textra_status_t AdoptSkityTypeface(std::shared_ptr<skity::Typeface> face,
                                          void** result) {
  *result = nullptr;
  if (!face) return TEXTRA_STATUS_OK;
  *result = new (std::nothrow) SkityTypeface(std::move(face));
  return *result ? TEXTRA_STATUS_OK : TEXTRA_STATUS_OUT_OF_MEMORY;
}

inline skity::FontStyle SkityFontStyle(const textra_font_style_t& style) {
  return {style.weight, static_cast<int>(style.width),
          static_cast<skity::FontStyle::Slant>(style.slant)};
}

inline const textra_backend_typeface_api_t& SkityTypefaceCallbacks() {
  static const auto callbacks = [] {
    textra_backend_typeface_api_t api{};
    api.struct_size = sizeof(api);
    api.version = TEXTRA_TYPEFACE_API_VERSION;
    api.destroy = [](void*, void* value) {
      delete static_cast<SkityTypeface*>(value);
    };
    api.horizontal_advances = [](void*, void* value, const uint16_t* glyphs,
                                 uint32_t count, float size, float* advances) {
      skity::Font font(static_cast<SkityTypeface*>(value)->face, size);
      font.SetHinting(skity::Font::FontHinting::kSlight);
      font.GetWidths(glyphs, count, advances);
      return TEXTRA_STATUS_OK;
    };
    api.horizontal_advance = [](void*, void* value, uint16_t glyph, float size,
                                float* advance) {
      return SkityTypefaceCallbacks().horizontal_advances(
          nullptr, value, &glyph, 1, size, advance);
    };
    api.width_bound = [](void*, void* value, uint16_t glyph, float size,
                         textra_rect_t* bounds) {
      skity::Font font(static_cast<SkityTypeface*>(value)->face, size);
      font.SetHinting(skity::Font::FontHinting::kSlight);
      skity::Rect rect;
      font.GetWidths(&glyph, 1, nullptr, &rect);
      *bounds = {rect.Left(), rect.Top(), rect.Width(), rect.Height()};
      return TEXTRA_STATUS_OK;
    };
    api.width_bounds = [](void*, void* value, const uint16_t* glyphs,
                          uint32_t count, float size, textra_rect_t* bounds) {
      *bounds = {};
      if (!count) return TEXTRA_STATUS_OK;
      skity::Font font(static_cast<SkityTypeface*>(value)->face, size);
      font.SetHinting(skity::Font::FontHinting::kSlight);
      std::vector<skity::Rect> rects(count);
      font.GetWidths(glyphs, count, nullptr, rects.data());
      float top = rects[0].Top(), bottom = rects[0].Bottom(), width = 0;
      for (const auto& rect : rects) {
        top = std::min(top, rect.Top());
        bottom = std::max(bottom, rect.Bottom());
        width += rect.Width();
      }
      *bounds = {rects[0].Left(), top, rects[0].Left() + width, bottom};
      return TEXTRA_STATUS_OK;
    };
    api.font_data = [](void*, void* value, const void** result) {
      const auto& data = static_cast<SkityTypeface*>(value)->face->GetData();
      *result = data ? data->RawData() : nullptr;
      return TEXTRA_STATUS_OK;
    };
    api.font_data_size = [](void*, void* value, uint64_t* result) {
      const auto& data = static_cast<SkityTypeface*>(value)->face->GetData();
      *result = data ? data->Size() : 0;
      return TEXTRA_STATUS_OK;
    };
    api.supports_table_access = [](void*, void* value, uint8_t* result) {
      *result = static_cast<SkityTypeface*>(value)->face != nullptr;
      return TEXTRA_STATUS_OK;
    };
    api.get_table_data = [](void*, void* value, uint32_t tag, uint64_t offset,
                            uint64_t length, void* data, uint64_t* result) {
      const auto& face = static_cast<SkityTypeface*>(value)->face;
      *result = 0;
      if (!data)
        *result = face->GetTableSize(tag);
      else if (offset <= SIZE_MAX && length <= SIZE_MAX)
        *result = face->GetTableData(tag, static_cast<size_t>(offset),
                                     static_cast<size_t>(length), data);
      return TEXTRA_STATUS_OK;
    };
    api.font_index = [](void*, void*, int32_t* result) {
      *result = 0;
      return TEXTRA_STATUS_OK;
    };
    api.unichar_to_glyph = [](void*, void* value, uint32_t character, uint32_t,
                              uint16_t* result) {
      *result =
          static_cast<SkityTypeface*>(value)->face->UnicharToGlyph(character);
      return TEXTRA_STATUS_OK;
    };
    api.unichars_to_glyphs = [](void*, void* value, const uint32_t* characters,
                                uint32_t count, uint16_t* result) {
      static_cast<SkityTypeface*>(value)->face->UnicharsToGlyphs(characters,
                                                                 count, result);
      return TEXTRA_STATUS_OK;
    };
    api.units_per_em = [](void*, void* value, uint32_t* result) {
      *result = static_cast<SkityTypeface*>(value)->face->GetUnitsPerEm();
      return TEXTRA_STATUS_OK;
    };
    api.font_info = [](void*, void* value, float size,
                       textra_backend_font_metrics_t* result) {
      skity::Font font(static_cast<SkityTypeface*>(value)->face, size);
      font.SetHinting(skity::Font::FontHinting::kSlight);
      skity::FontMetrics metrics{};
      font.GetMetrics(&metrics);
      result->ascent = metrics.ascent_;
      result->descent = metrics.descent_;
      result->font_size = size;
      return TEXTRA_STATUS_OK;
    };
    api.em_height = [](void*, void* value, float size,
                       textra_backend_em_height_t* result) {
      auto em =
          static_cast<SkityTypeface*>(value)->em_metrics.GetAscentAndDescent(
              size);
      result->ascent = em.first;
      result->descent = em.second;
      return TEXTRA_STATUS_OK;
    };
    api.font_style = [](void*, void* value, textra_font_style_t* result) {
      auto style = static_cast<SkityTypeface*>(value)->face->GetFontStyle();
      result->weight = style.weight();
      result->width = style.width();
      result->slant = static_cast<textra_font_slant_t>(style.slant());
      return TEXTRA_STATUS_OK;
    };
    api.native_font = [](void*, void* value, const void** result) {
#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
      *result = skity::TypefaceCT::CTFontFromTypeface(
          static_cast<SkityTypeface*>(value)->face);
      return *result ? TEXTRA_STATUS_OK : TEXTRA_STATUS_NOT_FOUND;
#else
      *result = nullptr;
      return TEXTRA_STATUS_UNSUPPORTED;
#endif
    };
    return api;
  }();
  return callbacks;
}

enum class SkityFamilyPolicy { kCss, kLegacy, kWebKitLegacy };

struct SkityFontManager {
  std::shared_ptr<skity::FontManager> manager;
  SkityFamilyPolicy family_policy = SkityFamilyPolicy::kCss;
};

inline std::shared_ptr<skity::Typeface> MatchSkityFamily(
    const SkityFontManager& source, const char* family,
    const skity::FontStyle& style, bool literal) {
  if (source.family_policy == SkityFamilyPolicy::kWebKitLegacy) {
    auto set = source.manager->MatchFamily(family);
    return set ? set->MatchStyle(style) : nullptr;
  }
  if ((!literal || source.family_policy == SkityFamilyPolicy::kLegacy) &&
      (!family || std::strcmp(family, "sans-serif") == 0)) {
    return source.manager->GetDefaultTypeface(style);
  }
  return source.manager->MatchFamilyStyle(family, style);
}

inline const textra_backend_font_manager_api_t& SkityFontManagerCallbacks() {
  static const auto callbacks = [] {
    textra_backend_font_manager_api_t api{};
    api.struct_size = sizeof(api);
    api.version = TEXTRA_FONT_MANAGER_API_VERSION;
    api.destroy = [](void*, void* value) {
      delete static_cast<SkityFontManager*>(value);
    };
    api.count_families = [](void*, void*, int32_t* result) {
      *result = 1;
      return TEXTRA_STATUS_OK;
    };
    api.match_family_style_literal = [](void*, void* value, const char* family,
                                        const textra_font_style_t* style,
                                        void** result) {
      return AdoptSkityTypeface(
          MatchSkityFamily(*static_cast<SkityFontManager*>(value), family,
                           SkityFontStyle(*style), true),
          result);
    };
    api.match_generic_family = [](void*, void* value, const char* family,
                                  const textra_font_style_t* style,
                                  void** result) {
      auto face = MatchSkityFamily(*static_cast<SkityFontManager*>(value),
                                   family, SkityFontStyle(*style), false);
      return AdoptSkityTypeface(std::move(face), result);
    };
    api.match_family_style = api.match_generic_family;
    api.legacy_make_typeface = api.match_generic_family;
    api.legacy_make_typeface_literal = api.match_family_style_literal;
    api.match_family_style_character =
        [](void*, void* value, const char* family,
           const textra_font_style_t* style, const char* const* languages,
           uint32_t language_count, uint32_t character, void** result) {
          std::vector<const char*> language_list;
          if (language_count) {
            language_list.assign(languages, languages + language_count);
          }
          return AdoptSkityTypeface(
              static_cast<SkityFontManager*>(value)
                  ->manager->MatchFamilyStyleCharacter(
                      family, SkityFontStyle(*style), language_list.data(),
                      language_count, character),
              result);
        };
    api.make_from_file = [](void*, void* value, const char* path, int32_t index,
                            void** result) {
      return AdoptSkityTypeface(
          static_cast<SkityFontManager*>(value)->manager->MakeFromFile(path,
                                                                       index),
          result);
    };
    api.create_typeface_from_platform_font = [](void*, void*, const void* font,
                                                void** result) {
      *result = nullptr;
#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
      return AdoptSkityTypeface(
          skity::TypefaceCT::TypefaceFromCTFont(static_cast<CTFontRef>(font)),
          result);
#else
      return TEXTRA_STATUS_UNSUPPORTED;
#endif
    };
    api.platform_font = [](void*, void*, void* face, const void** result) {
      return SkityTypefaceCallbacks().native_font(nullptr, face, result);
    };
    return api;
  }();
  return callbacks;
}

// Keep this temporary owner until layout creation succeeds, then call Adopt().
// Failure releases only the new callback reference, leaving host managers
// alive.
class SkityFontSource {
 public:
  explicit SkityFontSource(std::shared_ptr<skity::FontManager> manager,
                           SkityFamilyPolicy policy = SkityFamilyPolicy::kCss,
                           const textra_backend_font_manager_api_t* callbacks =
                               &SkityFontManagerCallbacks())
      : owner_(manager ? new(std::nothrow)
                             SkityFontManager{std::move(manager), policy}
                       : nullptr) {
    options_.struct_size = sizeof(options_);
    options_.font_manager = owner_.get();
    options_.manager_callbacks = callbacks;
    options_.typeface_callbacks = &SkityTypefaceCallbacks();
  }
  const textra_font_manager_options_t* Get() const {
    return owner_ ? &options_ : nullptr;
  }
  void Adopt() { owner_.release(); }

 private:
  std::unique_ptr<SkityFontManager> owner_;
  textra_font_manager_options_t options_{};
};

}  // namespace textra_host

#endif  // PUBLIC_TEXTRA_CAPI_HOST_SKITY_FONT_CALLBACKS_H_
