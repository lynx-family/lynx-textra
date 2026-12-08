// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <inttypes.h>
#include <stdio.h>
#include <textra/textra_color.h>
textra_status_t TEXTRA_CALL textra_color_to_hex_string(textra_color_t color,
                                                       char* buffer,
                                                       uint32_t capacity) {
  if (!buffer || capacity < 9) return TEXTRA_STATUS_INVALID_ARGUMENT;
  snprintf(buffer, capacity, "%8" PRIx32, color);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_color_read_hex_string(const char* text, textra_color_t* out_color) {
  if (!text || !out_color) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_color = 0;
  return sscanf(text, "%8" SCNx32, out_color) == 1
             ? TEXTRA_STATUS_OK
             : TEXTRA_STATUS_INVALID_ARGUMENT;
}
