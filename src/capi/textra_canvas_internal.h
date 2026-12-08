// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_CANVAS_INTERNAL_H_
#define SRC_CAPI_TEXTRA_CANVAS_INTERNAL_H_
#include <textra/textra_platform.h>

TEXTRA_EXTERN_C_BEGIN
textra_status_t ValidateCanvasCallbacks(
    const textra_backend_canvas_api_t* callbacks);
textra_status_t ValidateCanvas(const textra_canvas_t* canvas);
TEXTRA_EXTERN_C_END
#endif  // SRC_CAPI_TEXTRA_CANVAS_INTERNAL_H_
