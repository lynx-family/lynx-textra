// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef SRC_PORTS_RENDERING_BACKEND_INTERNAL_H_
#define SRC_PORTS_RENDERING_BACKEND_INTERNAL_H_
#include <textra/textra_types.h>

namespace ttoffice {
namespace tttext {
enum class RenderingBackend : uint32_t {
  kInvalid = TEXTRA_RENDERING_BACKEND_INVALID,
  kSkity = TEXTRA_RENDERING_BACKEND_SKITY,
  kSkia = TEXTRA_RENDERING_BACKEND_SKIA,
  kAndroid = TEXTRA_RENDERING_BACKEND_ANDROID,
  kIOS = TEXTRA_RENDERING_BACKEND_IOS,
  kMacOS = TEXTRA_RENDERING_BACKEND_MACOS,
  kOHOS = TEXTRA_RENDERING_BACKEND_OHOS,
  kLVGL = TEXTRA_RENDERING_BACKEND_LVGL,
  kIOSSelfRendering = TEXTRA_RENDERING_BACKEND_IOS_SELF_RENDERING,
  kMacOSSelfRendering = TEXTRA_RENDERING_BACKEND_MACOS_SELF_RENDERING,
  kSkityCoreText = TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT,
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // SRC_PORTS_RENDERING_BACKEND_INTERNAL_H_
