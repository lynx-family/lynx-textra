// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_HOST_PAINT_INTERNAL_H_
#define SRC_CAPI_TEXTRA_HOST_PAINT_INTERNAL_H_

#include <textra/textra_canvas.h>

/* Immutable platform payload shared by styles and paints. */
struct textra_host_paint {
  void* object;
  void* userdata;
  void(TEXTRA_CALL* destroy)(void* userdata, void* object);
  uint32_t references;
};

TEXTRA_EXTERN_C_BEGIN
/* Retains the same resource without allocating another handle. NULL is valid.
 */
textra_host_paint_t* RetainHostPaint(const textra_host_paint_t* paint);
TEXTRA_EXTERN_C_END
#endif  // SRC_CAPI_TEXTRA_HOST_PAINT_INTERNAL_H_
