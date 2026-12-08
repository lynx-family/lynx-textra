// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_PAINT_INTERNAL_H_
#define SRC_CAPI_TEXTRA_PAINT_INTERNAL_H_
#include <textra/textra_paint.h>

#include "src/capi/textra_gradient_internal.h"
#include "src/capi/textra_host_paint_internal.h"

/* C-owned paint attributes and retained gradient/host resources. */
struct textra_paint {
  uint32_t fill_color, stroke_color;
  textra_bool_t has_fill_color, has_stroke_color;
  float stroke_width, stroke_miter, text_size, text_skew;
  char* font_family;
  uint32_t underline, cap, join;
  textra_bool_t fake_bold, fake_italic;
  textra_text_shadow_t* shadows;
  uint32_t shadow_count;
  textra_resolved_gradient_t* gradient;
  textra_host_paint_t* host;
};
#endif
