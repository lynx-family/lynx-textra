// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_PLATFORM_SKITY_TEXTRA_SKITY_PAINT_H_
#define PUBLIC_TEXTRA_PLATFORM_SKITY_TEXTRA_SKITY_PAINT_H_

#include <textra/textra.h>

#include <memory>
#include <skity/graphic/paint.hpp>
#include <skity/hpp/skity_bridge.hpp>

namespace textra::skity_cpp {

// The Skity callback backend consumes a C paint handle. Copy the native paint
// with its shader and effects; the paragraph owns the copy through HostPaint.
template <typename PaintOwner>
inline textra_status_t CreateSkityHostPaint(const skity::Paint& paint,
                                            PaintOwner& host,
                                            skity_paint* borrowed = nullptr) {
  auto native = skity_paint_from_native(&paint);
  if (!native) return TEXTRA_STATUS_OUT_OF_MEMORY;
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = native;
  options.destroy = [](void*, void* object) {
    skity_paint_destroy(static_cast<skity_paint>(object));
  };
  textra_host_paint_t* result = nullptr;
  auto status = textra_host_paint_create(&options, &result);
  if (status != TEXTRA_STATUS_OK) {
    skity_paint_destroy(native);
    return status;
  }
  host.reset(result);
  if (borrowed) *borrowed = native;
  return TEXTRA_STATUS_OK;
}

inline textra_status_t SetSkityForegroundPaint(textra_style_t* style,
                                               const skity::Paint& paint) {
  std::unique_ptr<textra_host_paint_t, decltype(&textra_host_paint_destroy)>
      host(nullptr, textra_host_paint_destroy);
  auto status = CreateSkityHostPaint(paint, host);
  return status == TEXTRA_STATUS_OK
             ? textra_style_set_foreground_paint(style, host.get())
             : status;
}

}  // namespace textra::skity_cpp
#endif  // PUBLIC_TEXTRA_PLATFORM_SKITY_TEXTRA_SKITY_PAINT_H_
