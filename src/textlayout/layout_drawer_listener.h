// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_TEXTLAYOUT_LAYOUT_DRAWER_LISTENER_H_
#define SRC_TEXTLAYOUT_LAYOUT_DRAWER_LISTENER_H_

#include "src/textlayout/layout_definition.h"
#include <textra/textra_color.h>
namespace ttoffice {
namespace tttext {
class LayoutDrawerListener {
 public:
  LayoutDrawerListener() = default;
  virtual ~LayoutDrawerListener() = default;

 public:
  virtual uint32_t FetchThemeColor(ThemeCategory style_type,
                                   const textra_color_t& color) {
    return color;
  }

 public:
  static LayoutDrawerListener* GetInstance() {
    static LayoutDrawerListener instance;
    return &instance;
  }
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_TEXTLAYOUT_LAYOUT_DRAWER_LISTENER_H_
