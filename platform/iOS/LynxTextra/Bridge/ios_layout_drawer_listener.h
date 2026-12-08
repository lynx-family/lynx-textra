// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef PLATFORM_IOS_LYNXTEXTRA_BRIDGE_IOS_LAYOUT_DRAWER_LISTENER_H_
#define PLATFORM_IOS_LYNXTEXTRA_BRIDGE_IOS_LAYOUT_DRAWER_LISTENER_H_
#include <textra/textra_layout_drawer.h>

#import "TTTextDrawerDelegate.h"

// Host-owned listener; keep it alive while the drawer borrows its userdata.
class IOSLayoutDrawerListener {
 public:
  explicit IOSLayoutDrawerListener(id<TTTextDrawerDelegate> listener)
      : listener_(listener) {}
  static const textra_layout_drawer_callbacks_t& Callbacks();
  uint32_t FetchThemeColor(textra_theme_category_t type, uint32_t run_color);

 private:
  __weak id<TTTextDrawerDelegate> listener_;
};
#endif  // PLATFORM_IOS_LYNXTEXTRA_BRIDGE_IOS_LAYOUT_DRAWER_LISTENER_H_
