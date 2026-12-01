// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef SRC_TEXTLAYOUT_STYLE_HOST_PAINT_H_
#define SRC_TEXTLAYOUT_STYLE_HOST_PAINT_H_

namespace ttoffice {
namespace tttext {

// An immutable host-owned rendering resource, independent of renderer SDKs.
struct HostPaint {
  void* object = nullptr;
  void* userdata = nullptr;
  void (*destroy)(void*, void*) = nullptr;
  ~HostPaint() {
    if (destroy) destroy(userdata, object);
  }
};

inline thread_local const HostPaint* current_host_paint = nullptr;

// Foreground paint belongs to one glyph/style piece, not the canvas. Restore
// the previous binding even if a callback reports an error during drawing.
class HostPaintScope {
 public:
  explicit HostPaintScope(const HostPaint* paint)
      : previous_(current_host_paint) {
    current_host_paint = paint;
  }
  ~HostPaintScope() { current_host_paint = previous_; }
  HostPaintScope(const HostPaintScope&) = delete;
  HostPaintScope& operator=(const HostPaintScope&) = delete;

 private:
  const HostPaint* previous_;
};

}  // namespace tttext
}  // namespace ttoffice

#endif  // SRC_TEXTLAYOUT_STYLE_HOST_PAINT_H_
