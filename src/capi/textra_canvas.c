// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <textra/textra_paint.h>

#include "src/capi/textra_canvas_internal.h"

textra_status_t ValidateCanvasCallbacks(
    const textra_backend_canvas_api_t* callbacks) {
  if (!callbacks || callbacks->struct_size < 2 * sizeof(uint32_t))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (callbacks->version != TEXTRA_ABI_VERSION)
    return TEXTRA_STATUS_UNSUPPORTED;
  return TEXTRA_STATUS_OK;
}

textra_status_t ValidateCanvas(const textra_canvas_t* canvas) {
  if (!canvas || canvas->struct_size < sizeof(*canvas))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (canvas->flags) return TEXTRA_STATUS_UNSUPPORTED;
  return ValidateCanvasCallbacks(canvas->callbacks);
}

textra_status_t TEXTRA_CALL textra_canvas_create_paint(textra_canvas_t* canvas,
                                                       textra_paint_t** out) {
  textra_status_t status;
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  status = ValidateCanvas(canvas);
  if (status != TEXTRA_STATUS_OK) return status;
  return textra_paint_create(out);
}
