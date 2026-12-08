// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef TEST_CAPI_CANVAS_PAINT_TEST_SUPPORT_H_
#define TEST_CAPI_CANVAS_PAINT_TEST_SUPPORT_H_
#include <cstring>

#include "src/capi/textra_canvas_internal.h"
#include "src/capi/textra_paint_internal.h"

// Test fixture for exercising the callback table without invoking layout.
typedef struct TestCanvasPaint {
  textra_host_paint_t* host_paint;
  textra_status_t status;
  textra_paint_t value;
} TestCanvasPaint;

inline void InitializeTestCanvasPaint(TestCanvasPaint* resource,
                                      const textra_paint_t* paint,
                                      const textra_canvas_t* canvas,
                                      const textra_host_paint_t* host_paint) {
  memset(resource, 0, sizeof(*resource));
  if (!paint) return;
  resource->host_paint = RetainHostPaint(host_paint ? host_paint : paint->host);
  resource->value = *paint;
  resource->value.host = resource->host_paint;
  (void)canvas;
}
inline void DestroyTestCanvasPaint(TestCanvasPaint* resource) {
  textra_host_paint_destroy(resource->host_paint);
}

#endif  // TEST_CAPI_CANVAS_PAINT_TEST_SUPPORT_H_
