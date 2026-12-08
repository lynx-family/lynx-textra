// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_TEXTRA_TEXT_CONTEXT_H_
#define PUBLIC_TEXTRA_TEXTRA_TEXT_CONTEXT_H_

#include <textra/textra_types.h>

/* Context contains per-operation configuration and continuation state.
 * Configure features before first use or after reset. Changing features on a
 * used context returns BUSY. reset clears continuation/bottom, preserving
 * configuration. Features may then change while old layout results remain
 * alive. Default features: LAST_LINE_CAN_OVERFLOW and TRIM_LINE_TAIL_SPACE are
 * true; every other feature is false. Unsupported platform features return
 * UNSUPPORTED. Feature IDs are stable C values, not internal FeatureOption
 * ordinals.
 *
 * Continuation positions are opaque and bound to a paragraph and engine.
 * The caller must keep paragraph content and styles unchanged while reusing
 * continuation state; paragraph edit versions are not tracked. Do not expose
 * run indices, which can change during internal layout. Contexts borrow their
 * paragraph and engine; callers keep both alive while using continuation state.
 * reset clears these borrowed references without destroying either object.
 */
TEXTRA_EXTERN_C_BEGIN

/* Process-wide copied key/value options. Batch updates and reads are atomic
 * relative to each other. Null keys/values in a batch are ignored. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_context_set_global_options(
    const char* const* keys, const char* const* values, uint32_t count);
/* out_size includes the terminator. NULL/zero queries the required size.
 * Missing keys use default_value (NULL means the empty string). */
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_context_copy_global_option(
    const char* key, const char* default_value, char* buffer, uint32_t capacity,
    uint32_t* out_size);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_text_context_create(textra_text_context_t** out_context);
TEXTRA_API void TEXTRA_CALL
textra_text_context_destroy(textra_text_context_t* context);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_text_context_reset(textra_text_context_t* context);

/* Saves an owned, immutable continuation position after successful GENERAL
 * layout (including paragraph completion), or from a restored position.
 * A fresh, failed, SINGLE_LINE or incompatible context returns INVALID_STATE.
 * The position itself is owned and may be cached/restored repeatedly. It
 * borrows the paragraph and engine independently of the context and regions;
 * the caller keeps both alive and the paragraph unchanged whenever reusing the
 * position. Only the current engine/features binding is checked, so
 * returning to a compatible binding permits reuse of saved positions.
 * out_position is required and receives NULL on failure. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_text_context_save_position(const textra_text_context_t* context,
                                  textra_layout_position_t** out_position);

/* Restores a position into this or another context with identical features,
 * bound to the saved paragraph and engine. The paragraph's current engine and
 * features must match the saved position; the context must have identical
 * features. A mismatch returns INVALID_STATE without changing the destination
 * context. The caller guarantees that the borrowed paragraph/engine are alive
 * and the paragraph has not been edited; restore does not retain them or
 * track/validate paragraph edit versions.
 * Restoring does not consume the position or change existing layout results.
 * The next layout starts at bottom=0; set_layout_bottom may override it.
 * SINGLE_LINE positions are not supported. Save/restore during layout/draw
 * callbacks return BUSY. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_context_restore_position(
    textra_text_context_t* context, const textra_layout_position_t* position);
TEXTRA_API void TEXTRA_CALL
textra_layout_position_destroy(textra_layout_position_t* position);
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_context_set_feature(
    textra_text_context_t* context, textra_feature_t feature,
    textra_bool_t enabled);
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_context_get_feature(
    const textra_text_context_t* context, textra_feature_t feature,
    textra_bool_t* out_enabled);
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_context_get_position(
    const textra_text_context_t* context, uint32_t* out_codepoint_offset);
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_context_get_layout_bottom(
    const textra_text_context_t* context, float* out_bottom);
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_context_set_layout_bottom(
    textra_text_context_t* context, float bottom);

TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_TEXTRA_TEXT_CONTEXT_H_
