// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_TEXTRA_TEXT_LINE_H_
#define PUBLIC_TEXTRA_TEXTRA_TEXT_LINE_H_

#include <textra/textra_layout_region.h>

/* Lines are addressed by region/index; no standalone borrowed line handles.
 * A frozen value snapshot in region coordinates. bounds uses left/top/right/
 * bottom, not width/height. All fields are returned together; no struct_size
 * or resource lifetime management is required. */
typedef struct textra_text_line_metrics {
  textra_rect_t bounds;
  float baseline;
} textra_text_line_metrics_t;

TEXTRA_EXTERN_C_BEGIN

TEXTRA_API textra_status_t TEXTRA_CALL textra_text_line_get_metrics(
    const textra_layout_region_t* region, uint32_t line_index,
    textra_text_line_metrics_t* out_metrics);
/* Content vertical bounds exclude the line's extra spacing. Horizontal
 * bounds use the same layout advance range as get_metrics, not tight glyph
 * ink bounds. Content bounds may extend outside the line box. Baseline and
 * all bounds are region-relative for both metrics queries. Invalid arguments
 * or line indices leave outputs unchanged. Query between layout mutations. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_line_get_content_metrics(
    const textra_layout_region_t* region, uint32_t line_index,
    textra_text_line_metrics_t* out_metrics);
/* Paragraph-relative codepoint range [start, end); count is end - start. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_line_get_char_range(
    const textra_layout_region_t* region, uint32_t line_index,
    textra_text_range_t* out_range);
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_line_get_indents(
    const textra_layout_region_t* region, uint32_t line_index, float* out_start,
    float* out_end);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_text_line_is_last_line_in_paragraph(const textra_layout_region_t* region,
                                           uint32_t line_index,
                                           textra_bool_t* out_last_line);
/* Returns an owned reference to the contributing paragraph. The caller must
 * keep that paragraph alive before this call; the region only borrows it.
 * Release the returned reference with textra_paragraph_destroy. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_line_get_paragraph(
    const textra_layout_region_t* region, uint32_t line_index,
    textra_paragraph_t** out_paragraph);
/* NULL range selects the full line; otherwise it must lie within that line.
 * Rectangles always use left/top/right/bottom in region coordinates, including
 * tight bounds (the adapter converts internal baseline-relative signed values).
 * Range bounding returns the enclosing rectangle, not disjoint bidi fragments.
 */
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_line_get_bounds(
    const textra_layout_region_t* region, uint32_t line_index,
    const textra_text_range_t* range, textra_bool_t tight,
    textra_rect_t* out_bounds);
/* x is region-relative; output is paragraph-relative, clamped to the line's
 * [start_char, end_char] insertion positions. This is codepoint hit testing,
 * not a promise of grapheme-safe caret placement or bidi affinity. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_line_hit_test(
    const textra_layout_region_t* region, uint32_t line_index, float x,
    uint32_t* out_char_index);

/* Change only this laid out line's horizontal placement/justification.
 * Paragraph configuration and region measured extents remain unchanged.
 * Call between operations while contributing paragraph resources remain valid.
 */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_text_line_set_horizontal_alignment(
    textra_layout_region_t* region, uint32_t line_index,
    textra_horizontal_alignment_t alignment);

TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_TEXTRA_TEXT_LINE_H_
