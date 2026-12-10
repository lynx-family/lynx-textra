// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_TEXTRA_LAYOUT_REGION_H_
#define PUBLIC_TEXTRA_TEXTRA_LAYOUT_REGION_H_

#include <textra/textra_layout_page_listener.h>
#include <textra/textra_run_delegate.h>

/* Region owns lines and borrows every contributing paragraph and engine.
 * The caller keeps them alive with unchanged content/layout attributes while
 * the lines are in use. Pure paint range edits between operations are allowed.
 * Continuation may append with the same engine/features; discard old results
 * before editing or rebinding a contributing paragraph. These requirements
 * are caller-managed; the region does not retain or lock paragraphs/engines.
 * Clear drops lines and resets measured size/overflow, retaining dimensions,
 * line pitch and callbacks. Contexts and cached positions remain independent.
 *
 * Layout errors may leave partial lines in a region and advance its context;
 * after failure clear the region and reset the context before reuse. Previously
 * returned metric copies remain ordinary values. No borrowed TextLine objects
 * or mutable C++ region internals are exposed. Width and height must be
 * finite and in [0, TEXTRA_LAYOUT_MAX_EXTENT].
 */
typedef struct textra_layout_region_options {
  uint32_t struct_size;
  float width;                      /* Default 0; finite, nonnegative. */
  float height;                     /* Default 0; finite, nonnegative. */
  textra_layout_mode_t width_mode;  /* Default INDEFINITE. */
  textra_layout_mode_t height_mode; /* Default INDEFINITE. */
  float line_pitch;                 /* Default 0 (no grid). */
  const textra_layout_page_callbacks_t* callbacks;
  void* userdata;
  /* Optional per-region line cap. Zero leaves the paragraph's configured cap
   * unchanged; a positive value uses the smaller cap for this layout only. */
  uint32_t max_lines;
} textra_layout_region_options_t;

typedef struct textra_layout_region_metrics {
  uint32_t struct_size;
  float width;
  float height;
  uint32_t line_count;
  textra_bool_t full;
  textra_bool_t exceeded_max_lines;
} textra_layout_region_metrics_t;

TEXTRA_EXTERN_C_BEGIN

TEXTRA_API textra_status_t TEXTRA_CALL
textra_layout_region_create(const textra_layout_region_options_t* options,
                            textra_layout_region_t** out_region);
TEXTRA_API void TEXTRA_CALL
textra_layout_region_destroy(textra_layout_region_t* region);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_layout_region_clear(textra_layout_region_t* region);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_layout_region_get_metrics(const textra_layout_region_t* region,
                                 textra_layout_region_metrics_t* out_metrics);

/* Reapply the paragraph's horizontal alignment to a new available width,
 * without reflowing or changing the region's measured content dimensions.
 * Discards no lines. Call only between layout/draw operations. This supports
 * clipped, unwrapped content whose alignment width differs from its layout
 * width. The new width must be finite and in [0, TEXTRA_LAYOUT_MAX_EXTENT]. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_layout_region_align_lines(textra_layout_region_t* region, float width);
/* Position of the first visible occurrence of delegate, including generated
 * ellipsis. Coordinates match its draw callback (region-local x and top).
 * Does not use the delegate's last placement in another region. NOT_FOUND
 * initializes out_position to zero; an inactive ellipsis is not visible. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_layout_region_get_delegate_position(
    const textra_layout_region_t* region, const textra_run_delegate_t* delegate,
    textra_point_t* out_position);

/* Apply the paragraph's configured ellipsis to a laid out line, including
 * a complete paragraph followed by hidden Markdown content. Updates region
 * extents with the resulting line; the existing measured width never shrinks.
 * Paragraph content and configured style are unchanged. Call only between
 * operations, with all borrowed paragraph/font resources alive. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_layout_region_apply_ellipsis(
    textra_layout_region_t* region, uint32_t line_index);

TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_TEXTRA_LAYOUT_REGION_H_
