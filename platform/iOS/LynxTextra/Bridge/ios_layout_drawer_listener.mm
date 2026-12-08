// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#import "ios_layout_drawer_listener.h"

#import <Foundation/Foundation.h>

const textra_layout_drawer_callbacks_t& IOSLayoutDrawerListener::Callbacks() {
  static const auto callbacks = [] {
    textra_layout_drawer_callbacks_t callbacks{};
    callbacks.struct_size = sizeof(callbacks);
    callbacks.version = TEXTRA_ABI_VERSION;
    callbacks.resolve_color = [](void* userdata,
                                 textra_theme_category_t category,
                                 uint32_t original, uint32_t* color) {
      *color = static_cast<IOSLayoutDrawerListener*>(userdata)->FetchThemeColor(
          category, original);
      return TEXTRA_STATUS_OK;
    };
    return callbacks;
  }();
  return callbacks;
}

uint32_t IOSLayoutDrawerListener::FetchThemeColor(textra_theme_category_t type,
                                                  uint32_t run_color) {
  // Public paint colors are already resolved ARGB values.
  return run_color;
}
