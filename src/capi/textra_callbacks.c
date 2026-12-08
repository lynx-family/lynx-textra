// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "src/capi/textra_run_delegate_internal.h"
#include "src/capi/textra_struct_utils.h"

textra_status_t RefreshRunDelegate(textra_run_delegate_t* delegate) {
  textra_run_metrics_t metrics = {sizeof(metrics), 0, 0, 0};
  textra_status_t status;
  if (!delegate || !delegate->callbacks.measure)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  status = delegate->callbacks.measure(delegate->userdata, &metrics);
  if (status) return status;
  if (!isfinite(metrics.ascent) || !isfinite(metrics.descent) ||
      metrics.descent < metrics.ascent ||
      !isfinite(metrics.descent - metrics.ascent) ||
      !isfinite(metrics.advance) || metrics.advance < 0)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  delegate->metrics = metrics;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_run_delegate_create(const textra_run_callbacks_t* callbacks,
                           void* userdata, textra_run_delegate_t** out) {
  uint32_t size = 0;
  textra_run_callbacks_t resolved = {0};
  textra_run_delegate_t* delegate;
  textra_status_t status;
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!callbacks) return TEXTRA_STATUS_INVALID_ARGUMENT;
  size = StructSize(callbacks);
  if (size < sizeof(size)) return TEXTRA_STATUS_INVALID_ARGUMENT;
#define READ_CALLBACK(field)                                          \
  ReadField(callbacks, size, offsetof(textra_run_callbacks_t, field), \
            &resolved.field, sizeof(resolved.field))
  READ_CALLBACK(version);
  READ_CALLBACK(measure);
  READ_CALLBACK(draw);
  READ_CALLBACK(destroy);
#undef READ_CALLBACK
  if (resolved.version != TEXTRA_ABI_VERSION) return TEXTRA_STATUS_UNSUPPORTED;
  if (!resolved.measure) return TEXTRA_STATUS_INVALID_ARGUMENT;
  delegate = (textra_run_delegate_t*)calloc(1, sizeof(*delegate));
  if (!delegate) return TEXTRA_STATUS_OUT_OF_MEMORY;
  delegate->callbacks = resolved;
  delegate->callbacks.struct_size = sizeof(delegate->callbacks);
  delegate->userdata = userdata;
  delegate->references = 1;
  delegate->x_offset = delegate->y_offset = -FLT_MAX;
  status = RefreshRunDelegate(delegate);
  if (status) {
    /* Failure does not acquire the caller's userdata. */
    free(delegate);
    return status;
  }
  *out = delegate;
  return TEXTRA_STATUS_OK;
}

void TEXTRA_CALL textra_run_delegate_ref(textra_run_delegate_t* delegate) {
  if (delegate) __atomic_fetch_add(&delegate->references, 1, __ATOMIC_RELAXED);
}

void TEXTRA_CALL textra_run_delegate_destroy(textra_run_delegate_t* delegate) {
  if (!delegate ||
      __atomic_fetch_sub(&delegate->references, 1, __ATOMIC_ACQ_REL) != 1)
    return;
  if (delegate->callbacks.destroy)
    delegate->callbacks.destroy(delegate->userdata);
  free(delegate);
}
