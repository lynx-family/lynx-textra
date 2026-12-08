// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include "ios_canvas.h"

namespace {
struct IOSCanvasState {
  textra_canvas_t canvas{};
  textra_backend_canvas_api_t callbacks{};
  void(TEXTRA_CALL* native_destroy)(void*, void*) = nullptr;
  void* native_userdata = nullptr;
  id<TTTextDrawerDelegate> drawer;
};
void TEXTRA_CALL DestroyIOSCanvasState(void* userdata, void* native_canvas) {
  auto* state = static_cast<IOSCanvasState*>(userdata);
  if (state->native_destroy)
    state->native_destroy(state->native_userdata, native_canvas);
  delete state;
}
}  // namespace

void DestroyIOSCanvas(textra_canvas_t* canvas) {
  if (canvas && TEXTRA_CANVAS_CALLBACK(canvas, destroy))
    canvas->callbacks->destroy(canvas->userdata, canvas->native_canvas);
}

IOSCanvasOwner CreateIOSCanvas(CGContextRef context,
                               id<TTTextDrawerDelegate> drawer) {
  auto state = std::make_unique<IOSCanvasState>();
  state->canvas.struct_size = sizeof(state->canvas);
  state->canvas.backend = TEXTRA_RENDERING_BACKEND_IOS;
  state->canvas.native_canvas = context;
  if (textra_native_canvas_callbacks_initialize(&state->canvas) !=
      TEXTRA_STATUS_OK)
    return {nullptr, DestroyIOSCanvas};
  state->drawer = drawer;
  state->callbacks = *state->canvas.callbacks;
  state->native_destroy = state->callbacks.destroy;
  state->native_userdata = state->canvas.userdata;
  state->callbacks.destroy = DestroyIOSCanvasState;
  state->canvas.callbacks = &state->callbacks;
  state->canvas.userdata = state.get();
  state->canvas.delegate_userdata = (__bridge void*)drawer;
  auto* canvas = &state.release()->canvas;
  return {canvas, DestroyIOSCanvas};
}
