// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef PUBLIC_TEXTRA_TEXTRA_PAINT_H_
#define PUBLIC_TEXTRA_TEXTRA_PAINT_H_
#include <textra/textra_gradient.h>

/* Mutable, exclusively owned paint. No ref/unref operations. Canvas draws
 * borrow the paint synchronously; callers serialize mutations and drawing.
 * Both creation functions use engine defaults. canvas_create_paint also
 * validates the canvas without invoking provider callbacks. Neither form
 * retains its canvas. Native paints live only during synchronous drawing;
 * the engine paint value may subsequently be destroyed safely.
 * Setters leave the value unchanged on failure. Strings and arrays are copied;
 * gradients are copied and host-paint dependencies are retained. No paint is
 * attached to Style. Available since ABI 1.0. */
typedef uint8_t textra_paint_cap_t;
#define TEXTRA_PAINT_CAP_BUTT ((textra_paint_cap_t)0)
#define TEXTRA_PAINT_CAP_ROUND ((textra_paint_cap_t)1)
#define TEXTRA_PAINT_CAP_SQUARE ((textra_paint_cap_t)2)
typedef uint8_t textra_paint_join_t;
#define TEXTRA_PAINT_JOIN_MITER ((textra_paint_join_t)0)
#define TEXTRA_PAINT_JOIN_ROUND ((textra_paint_join_t)1)
#define TEXTRA_PAINT_JOIN_BEVEL ((textra_paint_join_t)2)

TEXTRA_EXTERN_C_BEGIN
/* Color presence is independent of ARGB: zero is explicit transparent black.
 * New paints have neither color set. clear restores that unset state. */
TEXTRA_API textra_bool_t TEXTRA_CALL
textra_paint_has_fill_color(const textra_paint_t* paint);
TEXTRA_API textra_bool_t TEXTRA_CALL
textra_paint_has_stroke_color(const textra_paint_t* paint);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_clear_fill_color(textra_paint_t* paint);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_clear_stroke_color(textra_paint_t* paint);

TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_create(textra_paint_t** out_paint);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_canvas_create_paint(textra_canvas_t* canvas, textra_paint_t** out_paint);
/* destroy(NULL) is a no-op. The caller must not destroy an active paint from
 * inside one of its callbacks. */
TEXTRA_API void TEXTRA_CALL textra_paint_destroy(textra_paint_t* paint);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_fill_color(textra_paint_t* paint, uint32_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_get_fill_color(const textra_paint_t* paint, uint32_t* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_stroke_color(textra_paint_t* paint, uint32_t value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_get_stroke_color(const textra_paint_t* paint, uint32_t* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_stroke_width(textra_paint_t* paint, float value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_get_stroke_width(const textra_paint_t* paint, float* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_stroke_miter(textra_paint_t* paint, float value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_get_stroke_miter(const textra_paint_t* paint, float* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_text_size(textra_paint_t* paint, float value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_get_text_size(const textra_paint_t* paint, float* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_text_skew(textra_paint_t* paint, float value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_get_text_skew(const textra_paint_t* paint, float* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_underline(textra_paint_t* paint, textra_bool_t value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_get_underline(
    const textra_paint_t* paint, textra_bool_t* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_cap(textra_paint_t* paint, textra_paint_cap_t value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_get_cap(
    const textra_paint_t* paint, textra_paint_cap_t* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_join(textra_paint_t* paint, textra_paint_join_t value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_get_join(
    const textra_paint_t* paint, textra_paint_join_t* out_value);
/* UTF-8, without a terminator in the input length. Empty input clears it.
 * copy_font_family returns the byte count without a terminating NUL.
 * NULL buffer with zero capacity queries the required size. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_set_font_family(
    textra_paint_t* paint, const char* utf8, uint32_t length);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_copy_font_family(const textra_paint_t* paint, char* buffer,
                              uint32_t capacity, uint32_t* out_size);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_set_fill_gradient(
    textra_paint_t* paint, const textra_resolved_gradient_t* gradient);
/* Returns an owned gradient copy, or NULL when unset. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_get_fill_gradient(
    const textra_paint_t* paint, textra_resolved_gradient_t** out_gradient);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_set_shadows(
    textra_paint_t* paint, const textra_text_shadow_t* shadows, uint32_t count);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_copy_shadows(
    const textra_paint_t* paint, textra_text_shadow_t* buffer,
    uint32_t capacity, uint32_t* out_count);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_set_host_paint(
    textra_paint_t* paint, const textra_host_paint_t* host_paint);
/* Returns an owned host-paint handle, or NULL when unset. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_get_host_paint(
    const textra_paint_t* paint, textra_host_paint_t** out_host_paint);
/* Borrowed read-only data, valid until mutation/destruction. In a canvas
 * callback these pointers are valid only for that synchronous call; do not
 * mutate/destroy the paint or retain the returned pointers. No copies,
 * allocations or reference count changes are performed by these getters. */
TEXTRA_API const char* TEXTRA_CALL
textra_paint_get_font_family(const textra_paint_t* paint);
TEXTRA_API const textra_text_shadow_t* TEXTRA_CALL
textra_paint_get_shadows(const textra_paint_t* paint, uint32_t* out_count);
TEXTRA_API const textra_resolved_gradient_t* TEXTRA_CALL
textra_paint_get_gradient(const textra_paint_t* paint);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_get_host_object(const textra_paint_t* paint, void** out_object);
/* Drawing-only synthesis, independent of Font matching and metrics. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_fake_bold(textra_paint_t* paint, textra_bool_t value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_get_fake_bold(
    const textra_paint_t* paint, textra_bool_t* out_value);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_paint_set_fake_italic(textra_paint_t* paint, textra_bool_t value);
TEXTRA_API textra_status_t TEXTRA_CALL textra_paint_get_fake_italic(
    const textra_paint_t* paint, textra_bool_t* out_value);
TEXTRA_EXTERN_C_END
#endif  // PUBLIC_TEXTRA_TEXTRA_PAINT_H_
