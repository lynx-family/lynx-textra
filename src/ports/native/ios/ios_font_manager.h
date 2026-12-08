// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_PORTS_NATIVE_IOS_IOS_FONT_MANAGER_H_
#define SRC_PORTS_NATIVE_IOS_IOS_FONT_MANAGER_H_
#include <CoreText/CoreText.h>

#include <string>
#include <unordered_map>

#include "src/ports/native/ios/typeface_coretext.h"
#include "src/textlayout/backend_resources.h"
namespace ttoffice {
namespace tttext {
namespace coretext_manager {
struct State {
  std::unordered_map<std::string, CFStringRef> families;
};
inline const textra_backend_font_manager_api_t& Callbacks() {
  static const auto table = [] {
    textra_backend_font_manager_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) {
      auto* state = static_cast<State*>(p);
      for (auto& e : state->families) CFRelease(e.second);
      delete state;
    };
    a.count_families = [](void*, void* p, int32_t* out) -> textra_status_t {
      *out = static_cast<int32_t>(static_cast<State*>(p)->families.size());
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style = [](void*, void* p, const char* name,
                              const textra_font_style_t*,
                              void** out) -> textra_status_t {
      auto& families = static_cast<State*>(p)->families;
      auto i = families.find(name ? name : "");
      *out = i == families.end()
                 ? nullptr
                 : const_cast<void*>(static_cast<const void*>(
                       CTFontCreateWithName(i->second, 24, nullptr)));
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style_literal = a.match_family_style;
    a.match_generic_family = [](void*, void*, const char*,
                                const textra_font_style_t*,
                                void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.legacy_make_typeface = a.match_generic_family;
    a.legacy_make_typeface_literal = a.match_generic_family;
    a.match_family_style_character = [](void*, void*, const char*,
                                        const textra_font_style_t*,
                                        const char* const*, uint32_t, uint32_t,
                                        void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.make_from_file = [](void*, void*, const char*, int32_t,
                          void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.create_typeface_from_native_font = [](void*, void*, const void* font,
                                            void** out) -> textra_status_t {
      *out = font ? const_cast<void*>(static_cast<const void*>(CFRetain(font)))
                  : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.get_native_font = [](void*, void*, void* font,
                           const void** out) -> textra_status_t {
      *out = font;
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
inline textra_font_manager_t* Create(RenderingBackend backend) {
  auto state = std::make_unique<State>();
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  options.font_manager = state.get();
  options.manager_callbacks = &Callbacks();
  options.typeface_callbacks = &coretext_font::Callbacks();
  auto* manager = textra_font_manager_create_callback_resource(
      (options).manager_callbacks, (options).typeface_callbacks,
      (options).userdata, (options).font_manager,
      static_cast<uint32_t>(backend));
  if (manager) state.release();
  return manager;
}
}  // namespace coretext_manager
}  // namespace tttext
}  // namespace ttoffice
#endif
