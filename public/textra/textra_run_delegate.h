// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_TEXTRA_RUN_DELEGATE_H_
#define PUBLIC_TEXTRA_TEXTRA_RUN_DELEGATE_H_

#include <textra/textra_types.h>

/* Non-text run callback contract:
 * measure is required and runs at creation/append and again before each
 * general paragraph layout. A host may update placeholder geometry after
 * discarding affected regions and continuation positions. draw is optional for
 * measurement-only content. If draw is absent, drawing visible delegate content
 * returns UNSUPPORTED. The library copies complete known callback fields, never
 * retains the table. Use the caller's TEXTRA_ABI_VERSION. Missing optional
 * fields are NULL. On successful creation, userdata follows the common callback
 * ownership rules; destroy is called exactly once on final release if present.
 * Failure leaves it with the caller. Callbacks execute synchronously on the
 * calling thread, must not throw, and must not reenter layout/draw or mutate
 * participating resources, except for the explicit textra_canvas_draw_region
 * nested drawing operation. They may return status failures; those propagate
 * out of the enclosing operation.
 *
 * Delegates must keep geometry and draw-visible state unchanged while used by
 * a live region or a valid single-line result. Callback canvas is borrowed and
 * cannot be retained/destroyed. Native drawing may be performed using
 * userdata's own backend context; no C++ canvas methods are exported through
 * this handle.
 */
/* ascent/descent are signed baseline-relative top/bottom coordinates. Both
 * must be finite, descent >= ascent, with a finite height. A raised box may
 * have a negative descent; a lowered box may have a positive ascent. advance
 * is a finite signed offset along the line. Negative values move the next
 * run back toward the preceding content. */
typedef struct textra_run_metrics {
  uint32_t struct_size;
  float ascent;  /* Signed relative to baseline, normally <= 0. */
  float descent; /* Signed relative to baseline, normally >= 0. */
  float advance;
} textra_run_metrics_t;

typedef struct textra_run_callbacks {
  uint32_t struct_size;
  uint32_t version;
  textra_status_t(TEXTRA_CALL* measure)(void* userdata,
                                        textra_run_metrics_t* out_metrics);
  textra_status_t(TEXTRA_CALL* draw)(void* userdata, textra_canvas_t* canvas,
                                     float x, float baseline_y);
  void(TEXTRA_CALL* destroy)(void* userdata);
} textra_run_callbacks_t;

TEXTRA_EXTERN_C_BEGIN

/* Opaque resource. Metrics, placement and references are engine-managed. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_run_delegate_create(
    const textra_run_callbacks_t* callbacks, void* userdata,
    textra_run_delegate_t** out_delegate);
/* Retains one reference; destroy releases one reference. NULL is allowed. */
TEXTRA_API void TEXTRA_CALL
textra_run_delegate_ref(textra_run_delegate_t* delegate);
TEXTRA_API void TEXTRA_CALL
textra_run_delegate_destroy(textra_run_delegate_t* delegate);

TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_TEXTRA_RUN_DELEGATE_H_
