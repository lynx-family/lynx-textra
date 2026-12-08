// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "src/capi/textra_gradient_internal.h"

static textra_status_t ValidateGradient(
    const textra_resolved_gradient_t* view) {
  if (view->type < TEXTRA_GRADIENT_TYPE_LINEAR ||
      view->type > TEXTRA_GRADIENT_TYPE_CONIC)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (!view->colors || !view->positions || view->stop_count < 2)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!isfinite(view->start.x) || !isfinite(view->start.y) ||
      !isfinite(view->end.x) || !isfinite(view->end.y) ||
      !isfinite(view->center.x) || !isfinite(view->center.y) ||
      !isfinite(view->radius_x) || !isfinite(view->radius_y) ||
      view->radius_x < 0 || view->radius_y < 0 || !isfinite(view->start_angle))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (view->type == TEXTRA_GRADIENT_TYPE_LINEAR &&
      view->start.x == view->end.x && view->start.y == view->end.y)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  for (uint32_t i = 0; i < view->stop_count; ++i) {
    if (!isfinite(view->positions[i]) || view->positions[i] < 0 ||
        view->positions[i] > 1 ||
        (i && view->positions[i] < view->positions[i - 1]))
      return TEXTRA_STATUS_INVALID_ARGUMENT;
  }
  return TEXTRA_STATUS_OK;
}

textra_status_t CloneResolvedGradient(const textra_resolved_gradient_t* view,
                                      textra_resolved_gradient_t** out) {
  textra_resolved_gradient_t* gradient;
  uint32_t* colors;
  float* positions;
  textra_status_t status;
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!view) return TEXTRA_STATUS_OK;
  if (view->struct_size < sizeof(*view)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  status = ValidateGradient(view);
  if (status != TEXTRA_STATUS_OK) return status;
  if (SIZE_MAX / view->stop_count < sizeof(*colors) ||
      SIZE_MAX / view->stop_count < sizeof(*positions))
    return TEXTRA_STATUS_OUT_OF_RANGE;
  gradient = (textra_resolved_gradient_t*)malloc(sizeof(*gradient));
  if (!gradient) return TEXTRA_STATUS_OUT_OF_MEMORY;
  colors = (uint32_t*)malloc((size_t)view->stop_count * sizeof(*colors));
  positions = (float*)malloc((size_t)view->stop_count * sizeof(*positions));
  if (!colors || !positions) {
    free(colors);
    free(positions);
    free(gradient);
    return TEXTRA_STATUS_OUT_OF_MEMORY;
  }
  memcpy(colors, view->colors, (size_t)view->stop_count * sizeof(*colors));
  memcpy(positions, view->positions,
         (size_t)view->stop_count * sizeof(*positions));
  *gradient = *view;
  gradient->colors = colors;
  gradient->positions = positions;
  *out = gradient;
  return TEXTRA_STATUS_OK;
}

void TEXTRA_CALL
textra_resolved_gradient_destroy(textra_resolved_gradient_t* gradient) {
  if (!gradient) return;
  free((void*)gradient->colors);
  free((void*)gradient->positions);
  free(gradient);
}

/* Read only fields covered by struct_size, preserving frozen-record defaults.
 */
#define READ_OPTION(field)                                        \
  do {                                                            \
    if (options->struct_size >=                                   \
        offsetof(textra_resolved_gradient_options_t, field) +     \
            sizeof(options->field))                               \
      memcpy(&value.field, &options->field, sizeof(value.field)); \
  } while (0)

textra_status_t TEXTRA_CALL textra_resolved_gradient_create(
    const textra_resolved_gradient_options_t* options,
    textra_resolved_gradient_t** out) {
  textra_resolved_gradient_options_t value = {0};
  textra_resolved_gradient_t view = {0};
  uint32_t* colors;
  float* positions;
  textra_status_t status;
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!options || options->struct_size < sizeof(uint32_t))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  value.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  READ_OPTION(type);
  if (value.type == 0) value.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  READ_OPTION(start);
  READ_OPTION(end);
  READ_OPTION(center);
  READ_OPTION(radius_x);
  READ_OPTION(radius_y);
  READ_OPTION(start_angle);
  READ_OPTION(stops);
  READ_OPTION(stop_count);
  if (value.type < TEXTRA_GRADIENT_TYPE_LINEAR ||
      value.type > TEXTRA_GRADIENT_TYPE_CONIC)
    return TEXTRA_STATUS_UNSUPPORTED;
  if (!value.stops || value.stop_count < 2)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (SIZE_MAX / value.stop_count < sizeof(*colors) ||
      SIZE_MAX / value.stop_count < sizeof(*positions))
    return TEXTRA_STATUS_OUT_OF_RANGE;
  colors = (uint32_t*)malloc((size_t)value.stop_count * sizeof(*colors));
  positions = (float*)malloc((size_t)value.stop_count * sizeof(*positions));
  if (!colors || !positions) {
    free(colors);
    free(positions);
    return TEXTRA_STATUS_OUT_OF_MEMORY;
  }
  for (uint32_t i = 0; i < value.stop_count; ++i) {
    colors[i] = value.stops[i].argb;
    positions[i] = value.stops[i].position;
  }
  view.struct_size = sizeof(view);
  view.type = value.type;
  view.start = value.start;
  view.end = value.end;
  view.center = value.center;
  view.radius_x = value.radius_x;
  view.radius_y = value.radius_y;
  view.start_angle = value.start_angle;
  view.colors = colors;
  view.positions = positions;
  view.stop_count = value.stop_count;
  status = ValidateGradient(&view);
  if (status == TEXTRA_STATUS_OK) {
    *out = (textra_resolved_gradient_t*)malloc(sizeof(**out));
    if (*out) {
      **out = view;
      return TEXTRA_STATUS_OK;
    }
    status = TEXTRA_STATUS_OUT_OF_MEMORY;
  }
  free(colors);
  free(positions);
  return status;
}

#undef READ_OPTION
