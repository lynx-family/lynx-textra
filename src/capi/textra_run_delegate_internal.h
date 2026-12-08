// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_RUN_DELEGATE_INTERNAL_H_
#define SRC_CAPI_TEXTRA_RUN_DELEGATE_INTERNAL_H_
#include <textra/textra_run_delegate.h>

/* C resource shared by runs and ellipsis styles. Callback fields are copied at
 * construction. Metrics/offsets and references are engine-managed; do not copy
 * or mutate a live resource. */
struct textra_run_delegate {
  textra_run_callbacks_t callbacks;
  void* userdata;
  textra_run_metrics_t metrics;
  float x_offset, y_offset;
  uint32_t references;
};

TEXTRA_EXTERN_C_BEGIN
/* Publishes new metrics only after a successful, validated measurement. */
textra_status_t RefreshRunDelegate(textra_run_delegate_t* delegate);
TEXTRA_EXTERN_C_END
#endif  // SRC_CAPI_TEXTRA_RUN_DELEGATE_INTERNAL_H_
