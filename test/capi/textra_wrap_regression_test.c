// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <textra/textra.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>

#define CHECK(condition)                                              \
  do {                                                                \
    if (!(condition)) {                                               \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
      abort();                                                        \
    }                                                                 \
  } while (0)
#define OK(expression) CHECK((expression) == TEXTRA_STATUS_OK)

enum wrap_mode {
  ADVANCE_TOP,
  EMPTY_RANGES,
  EMPTY_AFTER_CONTENT,
  NARROW_RANGE,
  BELOW_REGION,
  ADVANCE_FOR_HEIGHT,
  WIDTH_FOR_HEIGHT_LEGACY,
  WIDTH_FOR_HEIGHT_LINE_BOX
};

struct wrap_state {
  enum wrap_mode mode;
  unsigned calls;
  float max_queried_height;
};

static textra_status_t TEXTRA_CALL get_ranges(void* data, float* top,
                                              float height, float start,
                                              float end,
                                              textra_range_writer_t writer,
                                              void* writer_context) {
  struct wrap_state* state = (struct wrap_state*)data;
  ++state->calls;
  // Bound the regression test if a blocked line starts reflowing forever.
  CHECK(state->calls <= 12);
  if (state->mode == EMPTY_RANGES ||
      (state->mode == EMPTY_AFTER_CONTENT && state->calls > 1))
    return TEXTRA_STATUS_OK;
  if (state->mode == ADVANCE_TOP) *top = fmaxf(*top, 80);
  if (state->mode == BELOW_REGION) *top = fmaxf(*top, 500);
  if (state->mode == ADVANCE_FOR_HEIGHT)
    *top = fmaxf(*top, height >= 40 ? 100 : 50);
  if (state->mode >= WIDTH_FOR_HEIGHT_LEGACY) {
    CHECK(height >= state->max_queried_height);
    state->max_queried_height = height;
    if (height >= 40) end = fminf(end, 180);
  }
  textra_horizontal_range_t range = {
      start, state->mode == NARROW_RANGE ? start + 0.001f : end};
  return writer(writer_context, &range, 1);
}

static textra_status_t TEXTRA_CALL
measure_object(void* data, textra_run_metrics_t* metrics) {
  (void)data;
  metrics->ascent = -50;
  metrics->descent = 10;
  metrics->advance = 15;
  return TEXTRA_STATUS_OK;
}

static textra_layout_region_t* create_region(
    const textra_layout_page_callbacks_t* callbacks, void* userdata) {
  textra_layout_region_options_t options = {0};
  options.struct_size = sizeof(options);
  options.width = 300;
  options.height = 300;
  options.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  options.callbacks = callbacks;
  options.userdata = userdata;
  textra_layout_region_t* region = NULL;
  OK(textra_layout_region_create(&options, &region));
  return region;
}

static void test_wrap(textra_text_layout_t* layout, enum wrap_mode mode) {
  struct wrap_state state = {mode, 0, 0};
  textra_layout_page_callbacks_t callbacks = {0};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.get_ranges = get_ranges;
  textra_layout_region_t* region = create_region(&callbacks, &state);
  textra_paragraph_options_t options = {0};
  options.struct_size = sizeof(options);
  textra_paragraph_t* paragraph = NULL;
  textra_paragraph_t* next_paragraph = NULL;
  OK(textra_paragraph_create(&options, &paragraph));
  if (mode == WIDTH_FOR_HEIGHT_LINE_BOX) {
    textra_paragraph_style_t* paragraph_style = NULL;
    OK(textra_paragraph_style_create(&paragraph_style));
    OK(textra_paragraph_style_set_inline_alignment_mode(
        paragraph_style, TEXTRA_INLINE_ALIGNMENT_MODE_LINE_BOX));
    OK(textra_paragraph_set_paragraph_style(paragraph, paragraph_style));
    textra_paragraph_style_destroy(paragraph_style);
  }
  textra_style_t* style = NULL;
  OK(textra_style_create(&style));
  OK(textra_style_set_text_size(style, 20));
  OK(textra_paragraph_add_text_run(paragraph, style, "hello world", 11));
  if (mode == ADVANCE_FOR_HEIGHT || mode >= WIDTH_FOR_HEIGHT_LEGACY) {
    textra_run_callbacks_t object_callbacks = {0};
    object_callbacks.struct_size = sizeof(object_callbacks);
    object_callbacks.version = TEXTRA_ABI_VERSION;
    object_callbacks.measure = measure_object;
    textra_run_delegate_t* object = NULL;
    OK(textra_run_delegate_create(&object_callbacks, NULL, &object));
    OK(textra_paragraph_add_shape_run(paragraph, style, object, TEXTRA_FALSE));
    textra_run_delegate_destroy(object);
  }
  uint32_t char_count = 0;
  OK(textra_paragraph_get_char_count(paragraph, &char_count));
  textra_text_context_t* context = NULL;
  OK(textra_text_context_create(&context));
  textra_layout_flow_t flow = TEXTRA_LAYOUT_FLOW_NORMAL;
  OK(textra_text_layout_layout(layout, paragraph, region, context, &flow));
  textra_layout_region_metrics_t metrics = {0};
  metrics.struct_size = sizeof(metrics);
  OK(textra_layout_region_get_metrics(region, &metrics));
  uint32_t position = UINT32_MAX;
  OK(textra_text_context_get_position(context, &position));
  if (mode == ADVANCE_TOP || mode == ADVANCE_FOR_HEIGHT ||
      mode >= WIDTH_FOR_HEIGHT_LEGACY) {
    CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
    CHECK(position == char_count && metrics.line_count == 1);
    textra_text_line_metrics_t line = {0};

    OK(textra_text_line_get_metrics(region, 0, &line));
    const float expected_top = mode == ADVANCE_TOP          ? 80
                               : mode == ADVANCE_FOR_HEIGHT ? 100
                                                            : 0;
    CHECK(fabsf(line.bounds.top - expected_top) < 0.001f);
    CHECK(line.bounds.bottom > line.bounds.top);
    if (mode >= WIDTH_FOR_HEIGHT_LEGACY) {
      CHECK(state.max_queried_height >= 40);
      CHECK(state.calls <= 4);
      // A new paragraph in the same region must query its own short height.
      state.calls = 0;
      state.max_queried_height = 0;
      OK(textra_paragraph_create(&options, &next_paragraph));
      OK(textra_paragraph_add_text_run(next_paragraph, style, "A", 1));
      OK(textra_text_context_reset(context));
      OK(textra_text_layout_layout(layout, next_paragraph, region, context,
                                   &flow));
      CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
      OK(textra_layout_region_get_metrics(region, &metrics));
      CHECK(metrics.line_count == 2 && state.max_queried_height < 40);
    }
  } else {
    CHECK(flow == TEXTRA_LAYOUT_FLOW_BREAK_REGION);
    CHECK(position == 0 && metrics.line_count == 0 && metrics.full);
    textra_layout_region_t* next = create_region(NULL, NULL);
    OK(textra_text_layout_layout(layout, paragraph, next, context, &flow));
    CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
    OK(textra_text_context_get_position(context, &position));
    CHECK(position == char_count);
    textra_layout_region_destroy(next);
  }
  textra_layout_region_destroy(region);
  textra_text_context_destroy(context);
  textra_paragraph_destroy(next_paragraph);
  textra_paragraph_destroy(paragraph);
  textra_style_destroy(style);
}

static void test_backend(textra_rendering_backend_t backend) {
  textra_text_layout_options_t options = {0};
  options.struct_size = sizeof(options);
  options.backend = backend;
  textra_text_layout_t* layout = NULL;
  OK(textra_text_layout_create(&options, &layout));
  for (int mode = ADVANCE_TOP; mode <= WIDTH_FOR_HEIGHT_LINE_BOX; ++mode)
    test_wrap(layout, (enum wrap_mode)mode);
  textra_text_layout_destroy(layout);
}
#endif  // defined(__APPLE__)

void test_wrap_regressions(void) {
#if defined(__APPLE__)
  test_backend(TEXTRA_RENDERING_BACKEND_INVALID);
#if TARGET_OS_IPHONE
  test_backend(TEXTRA_RENDERING_BACKEND_IOS_SELF_RENDERING);
#else
  test_backend(TEXTRA_RENDERING_BACKEND_MACOS_SELF_RENDERING);
#endif
#endif
  puts("PASS: wrap top, empty ranges, and blocked-line continuation");
}
