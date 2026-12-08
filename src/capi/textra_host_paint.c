// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "src/capi/textra_host_paint_internal.h"
#include "src/capi/textra_struct_utils.h"

textra_host_paint_t* RetainHostPaint(const textra_host_paint_t* paint) {
  textra_host_paint_t* value = (textra_host_paint_t*)paint;
  if (value) __atomic_fetch_add(&value->references, 1, __ATOMIC_RELAXED);
  return value;
}

textra_status_t TEXTRA_CALL textra_host_paint_create(
    const textra_host_paint_options_t* options, textra_host_paint_t** out) {
  uint32_t size = 0;
  textra_host_paint_options_t resolved = {0};
  textra_host_paint_t* paint;
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!options) return TEXTRA_STATUS_INVALID_ARGUMENT;
  size = StructSize(options);
  if (size < sizeof(size)) return TEXTRA_STATUS_INVALID_ARGUMENT;
#define READ_OPTION(field)                                               \
  ReadField(options, size, offsetof(textra_host_paint_options_t, field), \
            &resolved.field, sizeof(resolved.field))
  READ_OPTION(paint);
  READ_OPTION(userdata);
  READ_OPTION(destroy);
#undef READ_OPTION
  if (!resolved.paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  paint = (textra_host_paint_t*)calloc(1, sizeof(*paint));
  if (!paint) return TEXTRA_STATUS_OUT_OF_MEMORY;
  paint->object = resolved.paint;
  paint->userdata = resolved.userdata;
  paint->destroy = resolved.destroy;
  paint->references = 1;
  *out = paint;
  return TEXTRA_STATUS_OK;
}

void TEXTRA_CALL textra_host_paint_destroy(textra_host_paint_t* paint) {
  if (!paint ||
      __atomic_fetch_sub(&paint->references, 1, __ATOMIC_ACQ_REL) != 1)
    return;
  if (paint->destroy) paint->destroy(paint->userdata, paint->object);
  free(paint);
}
