// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include "ios_canvas.h"

namespace {
struct IOSCanvasState : textra_canvas_t {
  __strong id<TTTextDrawerDelegate> drawer;
};
}  // namespace

void DestroyIOSCanvas(textra_canvas_t* canvas) {
  if (!canvas) return;
  std::unique_ptr<IOSCanvasState> state(static_cast<IOSCanvasState*>(canvas));
  if (auto destroy = TEXTRA_CANVAS_CALLBACK(canvas, destroy))
    destroy(canvas->native_canvas);
}

IOSCanvasOwner CreateIOSCanvas(CGContextRef context,
                               id<TTTextDrawerDelegate> drawer) {
  auto state = std::make_unique<IOSCanvasState>();
  state->struct_size = sizeof(textra_canvas_t);
  state->backend = TEXTRA_RENDERING_BACKEND_IOS;
  state->native_canvas = context;
  if (textra_native_canvas_callbacks_initialize(state.get()) !=
      TEXTRA_STATUS_OK)
    return {nullptr, DestroyIOSCanvas};
  state->drawer = drawer;
  state->delegate_userdata = (__bridge void*)drawer;
  return {state.release(), DestroyIOSCanvas};
}
