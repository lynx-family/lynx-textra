// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PLATFORM_HARMONY_LYNXTEXTRA_SRC_MAIN_CPP_INCLUDE_HARMONY_RUN_DELEGATE_H_
#define PLATFORM_HARMONY_LYNXTEXTRA_SRC_MAIN_CPP_INCLUDE_HARMONY_RUN_DELEGATE_H_

#include <textra/textra_run_delegate.h>

#include <memory>

#include "platform/harmony/lynxtextra/src/main/cpp/include/arkui_node.h"

namespace ttoffice {
namespace tttext {
struct HarmonyRunDelegate {
  explicit HarmonyRunDelegate(ArkUI_NodeHandle handle, double width,
                              double height)
      : ark_ui_node(std::make_shared<NativeModule::ArkUINode>(handle)),
        ascent(-height),
        width(width) {}
  // Borrowed while the paragraph owns the callback resource.
  textra_run_delegate_t* resource = nullptr;
  std::shared_ptr<NativeModule::ArkUINode> ark_ui_node;
  float ascent = 0;
  float descent = 0;
  float width = 0;
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // PLATFORM_HARMONY_LYNXTEXTRA_SRC_MAIN_CPP_INCLUDE_HARMONY_RUN_DELEGATE_H_
