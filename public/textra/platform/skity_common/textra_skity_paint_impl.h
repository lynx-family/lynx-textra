// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef PUBLIC_TEXTRA_PLATFORM_SKITY_COMMON_TEXTRA_SKITY_PAINT_IMPL_H_
#define PUBLIC_TEXTRA_PLATFORM_SKITY_COMMON_TEXTRA_SKITY_PAINT_IMPL_H_

#include <textra/platform/skity_common/textra_skity_common.h>

TEXTRA_EXTERN_C_BEGIN
static inline skity_shader textra_skity_impl_make_gradient_shader(
    const textra_resolved_gradient_t* fill) {
  skity_color4f* colors;
  skity_shader result = NULL;
  skity_matrix matrix = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
  uint32_t i;
  if (!fill->stop_count || fill->stop_count > INT32_MAX || !fill->colors ||
      !fill->positions)
    return NULL;
  void* storage = textra_skity_impl_allocate(fill->stop_count, sizeof(*colors));
#ifdef __cplusplus
  colors = static_cast<skity_color4f*>(storage);
#else
  colors = storage;
#endif
  if (!colors) return NULL;
  for (i = 0; i < fill->stop_count; ++i) {
    uint32_t c = fill->colors[i];
    colors[i].x = ((c >> 16) & 255) / 255.f;
    colors[i].y = ((c >> 8) & 255) / 255.f;
    colors[i].z = (c & 255) / 255.f;
    colors[i].w = (c >> 24) / 255.f;
  }
  switch (fill->type) {
    case TEXTRA_GRADIENT_TYPE_LINEAR: {
      const skity_point points[2] = {{{{fill->start.x, fill->start.y, 0, 1}}},
                                     {{{fill->end.x, fill->end.y, 0, 1}}}};
      result = skity_shader_create_linear(points, colors, fill->positions,
                                          (int32_t)fill->stop_count,
                                          SKITY_TILE_MODE_CLAMP, 0);
      break;
    }
    case TEXTRA_GRADIENT_TYPE_RADIAL: {
      const float ratio = fill->radius_x == 0 || fill->radius_y == 0
                              ? 1
                              : fill->radius_x / fill->radius_y;
      const skity_point center = {{{fill->center.x, fill->center.y, 0, 1}}};
      result = skity_shader_create_radial(
          center, fmaxf(fill->radius_x, 1.f), colors, fill->positions,
          (int32_t)fill->stop_count, SKITY_TILE_MODE_CLAMP, 0);
      matrix.m[5] = 1 / ratio;
      matrix.m[13] = fill->center.y * (1 - matrix.m[5]);
      if (result) skity_shader_set_local_matrix(result, &matrix);
      break;
    }
    case TEXTRA_GRADIENT_TYPE_CONIC: {
      const float angle =
          (fill->start_angle - 90) * 3.14159265358979323846f / 180;
      const float c = cosf(angle), s = sinf(angle);
      result = skity_shader_create_sweep(
          fill->center.x, fill->center.y, 0, 360, colors, fill->positions,
          (int32_t)fill->stop_count, SKITY_TILE_MODE_CLAMP, 0);
      matrix.m[0] = matrix.m[5] = c;
      matrix.m[1] = s;
      matrix.m[4] = -s;
      matrix.m[12] = fill->center.x * (1 - c) + fill->center.y * s;
      matrix.m[13] = fill->center.y * (1 - c) - fill->center.x * s;
      if (result) skity_shader_set_local_matrix(result, &matrix);
      break;
    }
  }
  free(colors);
  return result;
}
static inline textra_status_t textra_skity_impl_apply_paint(
    skity_paint native_paint, const textra_paint_t* paint) {
  textra_paint_cap_t paint_cap = 0;
  textra_paint_get_cap(paint, &paint_cap);
  uint32_t paint_fill_color = 0;
  textra_paint_get_fill_color(paint, &paint_fill_color);
  const textra_resolved_gradient_t* paint_gradient =
      textra_paint_get_gradient(paint);
  textra_paint_join_t paint_join = 0;
  textra_paint_get_join(paint, &paint_join);
  uint32_t paint_stroke_color = 0;
  textra_paint_get_stroke_color(paint, &paint_stroke_color);
  float paint_stroke_miter = 0;
  textra_paint_get_stroke_miter(paint, &paint_stroke_miter);
  float paint_stroke_width = 0;
  textra_paint_get_stroke_width(paint, &paint_stroke_width);
  float paint_text_size = 0;
  textra_paint_get_text_size(paint, &paint_text_size);
  /* Only called for a freshly created paint. */
  skity_paint_set_text_size(native_paint, paint_text_size);
  skity_paint_set_stroke_width(native_paint, paint_stroke_width);
  /* Zero is the engine's unset value; preserve Skity's default miter limit. */
  if (paint_stroke_miter > 0)
    skity_paint_set_stroke_miter(native_paint, paint_stroke_miter);
  skity_paint_set_stroke_cap(native_paint, (skity_paint_cap)(paint_cap));
  skity_paint_set_stroke_join(native_paint, (skity_paint_join)(paint_join));
  if (textra_paint_has_fill_color(paint)) {
    skity_paint_set_fill_color(native_paint, paint_fill_color);
    skity_paint_set_style(native_paint, SKITY_PAINT_STYLE_FILL);
  }
  if (textra_paint_has_stroke_color(paint) &&
      (paint_stroke_color || !textra_paint_has_fill_color(paint))) {
    skity_paint_set_stroke_color(native_paint, paint_stroke_color);
    skity_paint_set_style(native_paint, paint_fill_color
                                            ? SKITY_PAINT_STYLE_STROKE_AND_FILL
                                            : SKITY_PAINT_STYLE_STROKE);
  }
  if (paint_gradient) {
    skity_paint_set_style(native_paint, SKITY_PAINT_STYLE_FILL);
    skity_paint_set_color(native_paint, 0xffffffff);
    skity_shader shader =
        textra_skity_impl_make_gradient_shader(paint_gradient);
    if (!shader) {
      return TEXTRA_STATUS_OUT_OF_MEMORY;
    }
    skity_paint_set_shader(native_paint, shader);
    skity_shader_destroy(shader);
  }
  return TEXTRA_STATUS_OK;
}
static inline skity_paint textra_skity_impl_build_paint(
    const textra_paint_t* view) {
  skity_paint paint = skity_paint_create();
  if (paint && textra_skity_impl_apply_paint(paint, view)) {
    skity_paint_destroy(paint);
    return NULL;
  }
  return paint;
}

static inline textra_bool_t textra_skity_impl_has_host_paint(
    const textra_paint_t* view) {
  void* host = NULL;
  return textra_paint_get_host_object(view, &host) == TEXTRA_STATUS_OK && host;
}
static inline skity_paint textra_skity_impl_build_resolved_paint(
    const textra_paint_t* view) {
  textra_paint_cap_t view_cap = 0;
  textra_paint_get_cap(view, &view_cap);
  float view_text_size = 0;
  textra_paint_get_text_size(view, &view_text_size);
  void* host = NULL;
  if (textra_paint_get_host_object(view, &host) == TEXTRA_STATUS_OK && host) {
    skity_paint result = skity_paint_clone((skity_paint)host);
    if (result) {
      skity_paint_set_text_size(result, view_text_size);
      if (view_cap)
        skity_paint_set_stroke_cap(result, (skity_paint_cap)view_cap);
    }
    return result;
  }
  return textra_skity_impl_build_paint(view);
}
/* Draw a gradient fill first and, when present, its separate solid stroke. */
static inline textra_bool_t textra_skity_impl_stroke_pass(
    const textra_paint_t* paint_options, skity_paint native_paint) {
  const textra_resolved_gradient_t* paint_options_gradient =
      textra_paint_get_gradient(paint_options);
  uint32_t paint_options_stroke_color = 0;
  textra_paint_get_stroke_color(paint_options, &paint_options_stroke_color);
  if (textra_skity_impl_has_host_paint(paint_options) ||
      !paint_options_gradient || !paint_options_stroke_color)
    return TEXTRA_FALSE;
  skity_paint_set_shader(native_paint, NULL);
  skity_paint_set_color(native_paint, paint_options_stroke_color);
  skity_paint_set_style(native_paint, SKITY_PAINT_STYLE_STROKE);
  return TEXTRA_TRUE;
}
TEXTRA_EXTERN_C_END
#endif  // PUBLIC_TEXTRA_PLATFORM_SKITY_COMMON_TEXTRA_SKITY_PAINT_IMPL_H_
