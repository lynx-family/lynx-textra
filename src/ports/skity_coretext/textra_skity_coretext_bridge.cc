// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <CoreText/CoreText.h>
#include <textra/platform/textra_capi_skity_coretext.h>

#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <skity/hpp/skity_bridge.hpp>
#include <skity/text/font_manager.hpp>
#include <skity/text/ports/typeface_ct.hpp>
#include <utility>

namespace {
textra_status_t WrapTypeface(const std::shared_ptr<skity::Typeface>& face,
                             void** out) {
  *out = nullptr;
  if (!face) return TEXTRA_STATUS_OK;
  // SDK Typeface owns the CoreText token used by the shaping callback.
  CTFontRef font = skity::TypefaceCT::CTFontFromTypeface(face);
  if (!font) return TEXTRA_STATUS_UNSUPPORTED;
  auto handle = skity_typeface_from_native(face.get());
  if (!handle) return TEXTRA_STATUS_OUT_OF_MEMORY;
  void* object = nullptr;
  auto status = textra_skity_impl_wrap_typeface(handle, &object);
  if (status) return status;
  auto* state = static_cast<textra_skity_impl_typeface_t*>(object);
  state->platform_font = font;
  *out = state;
  return TEXTRA_STATUS_OK;
}

const textra_backend_typeface_api_t& TypefaceCallbacks() {
  static const auto callbacks = [] {
    auto api = textra_skity_impl_typeface_api;
    api.get_native_font = [](void*, void* object,
                             const void** out) -> textra_status_t {
      *out = static_cast<textra_skity_impl_typeface_t*>(object)->platform_font;
      return *out ? TEXTRA_STATUS_OK : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.equal = [](void*, const void* first,
                   const void* second) -> textra_bool_t {
      return CFEqual(first, second) ? TEXTRA_TRUE : TEXTRA_FALSE;
    };
    api.hash = [](void*, const void* token) -> uint64_t {
      return CFHash(token);
    };
    return api;
  }();
  return callbacks;
}

struct FontManagerState {
  std::shared_ptr<skity::FontManager> owned_manager;
  skity::FontManager* manager;
  bool webkit_legacy;
};
skity::FontStyle ToFontStyle(const textra_font_style_t& style) {
  return skity::FontStyle(style.weight, style.width,
                          static_cast<skity::FontStyle::Slant>(style.slant));
}
textra_status_t MatchLiteral(void*, void* object, const char* family,
                             const textra_font_style_t* style, void** out) {
  auto& state = *static_cast<FontManagerState*>(object);
  return WrapTypeface(
      state.manager->MatchFamilyStyle(family, ToFontStyle(*style)), out);
}
const textra_backend_font_manager_api_t& FontManagerCallbacks();
const textra_backend_font_manager_api_t& FontManagerCallbacks() {
  static const auto callbacks = [] {
    textra_backend_font_manager_api_t api{};
    api.struct_size = sizeof(api);
    api.version = TEXTRA_ABI_VERSION;
    api.destroy = [](void*, void* object) {
      delete static_cast<FontManagerState*>(object);
    };
    api.count_families = [](void*, void* object,
                            int32_t* out) -> textra_status_t {
      *out = static_cast<FontManagerState*>(object)->manager->CountFamilies();
      return TEXTRA_STATUS_OK;
    };
    api.match_generic_family = [](void*, void* object, const char* family,
                                  const textra_font_style_t* style,
                                  void** out) -> textra_status_t {
      auto& manager = static_cast<FontManagerState*>(object)->manager;
      auto font_style = ToFontStyle(*style);
      return WrapTypeface(!family || std::strcmp(family, "sans-serif") == 0
                              ? manager->GetDefaultTypeface(font_style)
                              : manager->MatchFamilyStyle(family, font_style),
                          out);
    };
    api.match_family_style =
        [](void* userdata, void* object, const char* family,
           const textra_font_style_t* style, void** out) -> textra_status_t {
      auto& state = *static_cast<FontManagerState*>(object);
      if (!state.webkit_legacy)
        return FontManagerCallbacks().match_generic_family(userdata, object,
                                                           family, style, out);
      // Preserve the original WebKit legacy MatchFamily()->MatchStyle() path.
      auto styles = state.manager->MatchFamily(family);
      return WrapTypeface(
          styles ? styles->MatchStyle(ToFontStyle(*style)) : nullptr, out);
    };
    api.match_family_style_literal = MatchLiteral;
    api.legacy_make_typeface = api.match_family_style;
    api.legacy_make_typeface_literal = MatchLiteral;
    api.match_family_style_character =
        [](void*, void* object, const char* family,
           const textra_font_style_t* style, const char* const* languages,
           uint32_t language_count, uint32_t character,
           void** out) -> textra_status_t {
      *out = nullptr;
      if (language_count >
          static_cast<uint32_t>(std::numeric_limits<int>::max()))
        return TEXTRA_STATUS_INVALID_ARGUMENT;
      return WrapTypeface(static_cast<FontManagerState*>(object)
                              ->manager->MatchFamilyStyleCharacter(
                                  family, ToFontStyle(*style),
                                  const_cast<const char**>(languages),
                                  static_cast<int>(language_count), character),
                          out);
    };
    api.make_from_file = [](void*, void* object, const char* path,
                            int32_t index, void** out) -> textra_status_t {
      return WrapTypeface(
          static_cast<FontManagerState*>(object)->manager->MakeFromFile(path,
                                                                        index),
          out);
    };
    api.create_typeface_from_native_font = [](void*, void*, const void* font,
                                              void** out) -> textra_status_t {
      *out = nullptr;
      if (!font) return TEXTRA_STATUS_INVALID_ARGUMENT;
      return WrapTypeface(
          skity::TypefaceCT::TypefaceFromCTFont(static_cast<CTFontRef>(font)),
          out);
    };
    api.get_native_font = [](void*, void*, void* face,
                             const void** out) -> textra_status_t {
      *out = static_cast<textra_skity_impl_typeface_t*>(face)->platform_font;
      return *out ? TEXTRA_STATUS_OK : TEXTRA_STATUS_UNSUPPORTED;
    };
    return api;
  }();
  return callbacks;
}

textra_status_t InitializeFontManager(textra_font_manager_options_t* options,
                                      bool webkit_legacy) {
  if (!options || options->struct_size < sizeof(*options) ||
      options->manager_callbacks || options->typeface_callbacks)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  std::unique_ptr<FontManagerState> state(new (std::nothrow)
                                              FontManagerState{});
  if (!state) return TEXTRA_STATUS_OUT_OF_MEMORY;
  state->webkit_legacy = webkit_legacy;
  state->manager = static_cast<skity::FontManager*>(options->font_manager);
  if (!state->manager) {
    state->owned_manager = skity::FontManager::RefDefault();
    state->manager = state->owned_manager.get();
  }
  if (!state->manager) return TEXTRA_STATUS_NOT_FOUND;
  options->font_manager = state.release();
  options->manager_callbacks = &FontManagerCallbacks();
  options->typeface_callbacks = &TypefaceCallbacks();
  return TEXTRA_STATUS_OK;
}
}  // namespace

textra_status_t TEXTRA_CALL
textra_skity_coretext_font_manager_callbacks_initialize(
    textra_font_manager_options_t* options) {
  return InitializeFontManager(options, false);
}
textra_status_t TEXTRA_CALL
textra_skity_coretext_webkit_font_manager_callbacks_initialize(
    textra_font_manager_options_t* options) {
  return InitializeFontManager(options, true);
}
textra_status_t TEXTRA_CALL textra_skity_coretext_typeface_callbacks_initialize(
    textra_typeface_options_t* options) {
  if (!options || options->struct_size < sizeof(*options) || options->flags ||
      options->callbacks || !options->native_font)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  const auto font = static_cast<CTFontRef>(options->native_font);
  if (CFGetTypeID(font) != CTFontGetTypeID())
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  void* object = nullptr;
  auto status =
      WrapTypeface(skity::TypefaceCT::TypefaceFromCTFont(font), &object);
  if (status != TEXTRA_STATUS_OK) return status;
  if (!object) return TEXTRA_STATUS_NOT_FOUND;
  options->backend = TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT;
  options->native_font = object;
  options->callbacks = &TypefaceCallbacks();
  return TEXTRA_STATUS_OK;
}
