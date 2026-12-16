// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static textra_status_t TEXTRA_CALL stop_after_line(
    void* userdata, const textra_layout_region_t* region,
    const textra_line_layout_event_t* event, textra_layout_flow_t* flow) {
  (void)userdata;
  (void)region;
  (void)event;
  *flow = TEXTRA_LAYOUT_FLOW_BREAK_REGION;
  return TEXTRA_STATUS_OK;
}

static textra_layout_region_t* create_region(int stop) {
  textra_layout_page_callbacks_t callbacks = {0};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.on_line = stop_after_line;
  textra_layout_region_options_t options = {0};
  options.struct_size = sizeof(options);
  options.width = 300;
  options.height = 300;
  options.width_mode = options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  options.callbacks = stop ? &callbacks : NULL;
  textra_layout_region_t* region = NULL;
  OK(textra_layout_region_create(&options, &region));
  return region;
}

static textra_text_layout_t* create_layout(textra_rendering_backend_t backend) {
  textra_text_layout_options_t options = {0};
  options.struct_size = sizeof(options);
  options.backend = backend;
  textra_text_layout_t* layout = NULL;
  OK(textra_text_layout_create(&options, &layout));
  return layout;
}

static void check_incompatible(textra_text_context_t* context,
                               const textra_layout_position_t* position) {
  uint32_t before = 0, after = UINT32_MAX;
  float bottom = 0;
  OK(textra_text_context_get_position(context, &before));
  OK(textra_text_context_set_layout_bottom(context, 17));
  CHECK(textra_text_context_restore_position(context, position) ==
        TEXTRA_STATUS_INVALID_STATE);
  OK(textra_text_context_get_position(context, &after));
  OK(textra_text_context_get_layout_bottom(context, &bottom));
  CHECK(before == after && bottom == 17);
}

static void test_bindings(textra_rendering_backend_t backend) {
  textra_text_layout_t* a = create_layout(backend);
  textra_text_layout_t* b = create_layout(backend);
  textra_paragraph_options_t options = {0};
  options.struct_size = sizeof(options);
  textra_paragraph_t* paragraph = NULL;
  OK(textra_paragraph_create(&options, &paragraph));
  const char* text = "head\nsecond line";
  OK(textra_paragraph_add_text_run(paragraph, NULL, text,
                                   (uint32_t)strlen(text)));
  textra_text_context_t *first = NULL, *completed = NULL, *other = NULL;
  OK(textra_text_context_create(&first));
  OK(textra_text_context_create(&completed));
  OK(textra_text_context_create(&other));
  textra_layout_region_t* region = create_region(1);
  textra_layout_region_t* remainder = create_region(0);
  textra_layout_flow_t flow = TEXTRA_LAYOUT_FLOW_NORMAL;
  OK(textra_text_layout_layout(a, paragraph, region, first, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_BREAK_REGION);
  textra_layout_position_t* saved = NULL;
  OK(textra_text_context_save_position(first, &saved));
  // A compatible replay remains legal while previous results are alive.
  OK(textra_text_layout_clear_font_cache(a));
  textra_text_layout_clear_shape_cache();
  OK(textra_text_context_restore_position(completed, saved));
  OK(textra_text_layout_layout(a, paragraph, remainder, completed, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
  OK(textra_text_context_reset(first));
  textra_layout_region_destroy(region);
  OK(textra_layout_region_clear(remainder));

  OK(textra_text_layout_layout(b, paragraph, remainder, other, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
  textra_rect_t before = {0}, after = {0};
  OK(textra_text_line_get_bounds(remainder, 1, NULL, TEXTRA_TRUE, &before));
  check_incompatible(first, saved);
  textra_layout_position_t* invalid = (textra_layout_position_t*)1;
  CHECK(textra_text_context_save_position(completed, &invalid) ==
        TEXTRA_STATUS_INVALID_STATE);
  CHECK(!invalid);
  textra_layout_position_t* end = NULL;
  OK(textra_text_context_save_position(other, &end));
  OK(textra_text_context_restore_position(first, end));
  check_incompatible(first, saved);
  // Rejection must preserve the restored B continuation.
  region = create_region(0);
  OK(textra_text_layout_layout(b, paragraph, region, first, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
  OK(textra_text_line_get_bounds(remainder, 1, NULL, TEXTRA_TRUE, &after));
  CHECK(!memcmp(&before, &after, sizeof(before)));
  textra_layout_region_destroy(region);
  OK(textra_layout_region_clear(remainder));

  // Returning to the original binding permits reuse of its saved positions.
  OK(textra_text_context_reset(first));
  OK(textra_text_layout_layout(a, paragraph, remainder, first, &flow));
  OK(textra_text_context_restore_position(completed, saved));
  uint32_t offset = 0;
  OK(textra_text_context_get_position(completed, &offset));
  CHECK(offset == 5);
  region = create_region(0);
  OK(textra_text_layout_layout(a, paragraph, region, completed, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
  textra_layout_region_destroy(region);
  CHECK(textra_text_context_save_position(other, &invalid) ==
        TEXTRA_STATUS_INVALID_STATE);
  CHECK(!invalid);
  textra_layout_position_t* current = NULL;
  OK(textra_text_context_save_position(first, &current));
  OK(textra_layout_region_clear(remainder));
  OK(textra_text_context_reset(other));
  OK(textra_text_context_set_feature(other, TEXTRA_FEATURE_DISABLE_SHAPE_CACHE,
                                     TEXTRA_TRUE));
  OK(textra_text_layout_layout(a, paragraph, remainder, other, &flow));
  check_incompatible(first, current);

  textra_layout_position_destroy(current);
  textra_layout_position_destroy(end);
  textra_layout_position_destroy(saved);
  textra_layout_region_destroy(remainder);
  textra_text_context_destroy(first);
  textra_text_context_destroy(completed);
  textra_text_context_destroy(other);
  textra_paragraph_destroy(paragraph);
  textra_text_layout_destroy(a);
  textra_text_layout_destroy(b);
}

static textra_status_t TEXTRA_CALL
measure_lifetime_object(void* userdata, textra_run_metrics_t* out) {
  (void)userdata;
  out->ascent = -10;
  out->descent = 2;
  out->advance = 4;
  return TEXTRA_STATUS_OK;
}

static void TEXTRA_CALL destroy_lifetime_object(void* userdata) {
  ++*(unsigned*)userdata;
}

static void test_caller_owned_lifetime(textra_rendering_backend_t backend) {
  textra_text_layout_t* layout = create_layout(backend);
  textra_paragraph_options_t options = {0};
  options.struct_size = sizeof(options);
  textra_paragraph_t* paragraph = NULL;
  OK(textra_paragraph_create(&options, &paragraph));
  unsigned destroyed = 0;
  textra_run_callbacks_t callbacks = {0};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.measure = measure_lifetime_object;
  callbacks.destroy = destroy_lifetime_object;
  textra_run_delegate_t* object = NULL;
  OK(textra_run_delegate_create(&callbacks, &destroyed, &object));
  OK(textra_paragraph_add_ghost_shape_run(paragraph, NULL, object));
  textra_run_delegate_destroy(object);
  OK(textra_paragraph_add_text_run(paragraph, NULL, "hello world", 11));
  textra_text_context_t* context = NULL;
  OK(textra_text_context_create(&context));
  textra_layout_region_t* region = create_region(0);
  textra_layout_flow_t flow = TEXTRA_LAYOUT_FLOW_BREAK_REGION;
  OK(textra_text_layout_layout(layout, paragraph, region, context, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
  textra_layout_position_t* position = NULL;
  OK(textra_text_context_save_position(context, &position));
  textra_paragraph_metrics_t before = {0}, after = {0};
  before.struct_size = after.struct_size = sizeof(before);
  OK(textra_paragraph_get_metrics(paragraph, &before));
  float min_before = 0, max_before = 0, min_after = 0, max_after = 0;
  OK(textra_paragraph_get_intrinsic_widths(paragraph, &min_before,
                                           &max_before));
  OK(textra_layout_region_clear(region));
  textra_layout_region_destroy(region);
  OK(textra_text_context_reset(context));
  textra_text_context_destroy(context);
  textra_layout_position_destroy(position);
  CHECK(destroyed == 0);
  // The caller keeps the engine alive while querying its paragraph results.
  OK(textra_paragraph_save_style(paragraph));
  OK(textra_paragraph_get_metrics(paragraph, &after));
  CHECK(!memcmp(&before, &after, sizeof(before)));
  OK(textra_paragraph_get_intrinsic_widths(paragraph, &min_after, &max_after));
  CHECK(min_before == min_after && max_before == max_after);
  textra_text_range_t word = {0}, grapheme = {0};
  textra_write_direction_t direction = TEXTRA_WRITE_DIRECTION_AUTO;
  OK(textra_paragraph_get_word_boundary(paragraph, 1, &word));
  OK(textra_paragraph_get_grapheme_boundary(paragraph, 1, &grapheme));
  OK(textra_paragraph_get_resolved_direction(paragraph, &direction));
  CHECK(word.start == 0 && word.end == 5);
  CHECK(grapheme.start == 1 && grapheme.end == 2);
  CHECK(direction == TEXTRA_WRITE_DIRECTION_LTR);
  OK(textra_paragraph_add_text_run(paragraph, NULL, "!", 1));
  CHECK(textra_paragraph_get_metrics(paragraph, &after) ==
        TEXTRA_STATUS_INVALID_STATE);
  textra_paragraph_destroy(paragraph);
  CHECK(destroyed == 1);
  textra_text_layout_destroy(layout);
}

struct region_callback_state {
  unsigned lines;
  unsigned destroyed;
};

static textra_status_t TEXTRA_CALL count_region_line(
    void* userdata, const textra_layout_region_t* region,
    const textra_line_layout_event_t* event, textra_layout_flow_t* flow) {
  (void)region;
  (void)event;
  ++((struct region_callback_state*)userdata)->lines;
  *flow = TEXTRA_LAYOUT_FLOW_NORMAL;
  return TEXTRA_STATUS_OK;
}

static void TEXTRA_CALL destroy_region_callback(void* userdata) {
  ++((struct region_callback_state*)userdata)->destroyed;
}

static void test_region_clear(textra_rendering_backend_t backend) {
  struct region_callback_state state = {0};
  textra_layout_page_callbacks_t callbacks = {0};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.on_line = count_region_line;
  callbacks.destroy = destroy_region_callback;
  textra_layout_region_options_t options = {0};
  options.struct_size = sizeof(options);
  options.width = -1;
  options.height = 300;
  options.line_pitch = 40;
  options.width_mode = options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  options.callbacks = &callbacks;
  options.userdata = &state;
  textra_layout_region_t* region = (textra_layout_region_t*)1;
  CHECK(textra_layout_region_create(&options, &region) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(!region && state.destroyed == 0);
  options.width = 300;
  OK(textra_layout_region_create(&options, &region));

  textra_text_layout_t* layout = create_layout(backend);
  textra_text_context_t* context = NULL;
  OK(textra_text_context_create(&context));
  textra_paragraph_options_t paragraph_options = {0};
  paragraph_options.struct_size = sizeof(paragraph_options);
  textra_paragraph_t *limited = NULL, *short_text = NULL;
  OK(textra_paragraph_create(&paragraph_options, &limited));
  OK(textra_paragraph_create(&paragraph_options, &short_text));
  textra_paragraph_style_t* paragraph_style = NULL;
  OK(textra_paragraph_style_create(&paragraph_style));
  OK(textra_paragraph_style_set_max_lines(paragraph_style, 1));
  OK(textra_paragraph_set_paragraph_style(limited, paragraph_style));
  textra_paragraph_style_destroy(paragraph_style);
  textra_style_t* style = NULL;
  OK(textra_style_create(&style));
  OK(textra_style_set_text_size(style, 14));
  OK(textra_paragraph_add_text_run(limited, style, "first\nsecond", 12));
  OK(textra_paragraph_add_text_run(short_text, style, "short\nagain", 11));
  textra_style_destroy(style);
  textra_layout_flow_t flow = TEXTRA_LAYOUT_FLOW_NORMAL;
  OK(textra_text_layout_layout(layout, limited, region, context, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_BREAK_REGION);
  textra_layout_region_metrics_t metrics = {0};
  metrics.struct_size = sizeof(metrics);
  OK(textra_layout_region_get_metrics(region, &metrics));
  CHECK(metrics.width > 0 && metrics.height > 0 && metrics.line_count == 1);
  CHECK(metrics.full && metrics.exceeded_max_lines && state.lines == 1);

  OK(textra_layout_region_clear(region));
  OK(textra_layout_region_get_metrics(region, &metrics));
  CHECK(metrics.width == 0 && metrics.height == 0 && metrics.line_count == 0);
  CHECK(!metrics.full && !metrics.exceeded_max_lines && state.destroyed == 0);
  OK(textra_text_context_reset(context));
  OK(textra_text_layout_layout(layout, short_text, region, context, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL && state.lines == 3);
  OK(textra_layout_region_get_metrics(region, &metrics));
  CHECK(metrics.line_count == 2 && !metrics.full &&
        !metrics.exceeded_max_lines);
  // Clearing preserves the configured pitch and dimensions, as verified
  // against a fresh region rather than assuming a fixed baseline increment.
  options.callbacks = NULL;
  options.userdata = NULL;
  textra_layout_region_t* control = NULL;
  OK(textra_layout_region_create(&options, &control));
  OK(textra_text_context_reset(context));
  OK(textra_text_layout_layout(layout, short_text, control, context, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL && state.lines == 3);
  textra_layout_region_metrics_t control_metrics = {0};
  control_metrics.struct_size = sizeof(control_metrics);
  OK(textra_layout_region_get_metrics(control, &control_metrics));
  CHECK(metrics.width == control_metrics.width &&
        metrics.height == control_metrics.height &&
        metrics.line_count == control_metrics.line_count &&
        metrics.full == control_metrics.full &&
        metrics.exceeded_max_lines == control_metrics.exceeded_max_lines);
  for (uint32_t i = 0; i < metrics.line_count; ++i) {
    textra_text_line_metrics_t actual = {0}, expected = {0};

    OK(textra_text_line_get_metrics(region, i, &actual));
    OK(textra_text_line_get_metrics(control, i, &expected));
    CHECK(!memcmp(&actual, &expected, sizeof(actual)));
    OK(textra_text_line_get_content_metrics(region, i, &actual));
    OK(textra_text_line_get_content_metrics(control, i, &expected));
    CHECK(!memcmp(&actual, &expected, sizeof(actual)));
    textra_text_range_t actual_range, expected_range;
    OK(textra_text_line_get_char_range(region, i, &actual_range));
    OK(textra_text_line_get_char_range(control, i, &expected_range));
    CHECK(actual_range.start == expected_range.start &&
          actual_range.end == expected_range.end);
    float actual_start, actual_end, expected_start, expected_end;
    OK(textra_text_line_get_indents(region, i, &actual_start, &actual_end));
    OK(textra_text_line_get_indents(control, i, &expected_start,
                                    &expected_end));
    CHECK(actual_start == expected_start && actual_end == expected_end);
    textra_bool_t actual_last, expected_last;
    OK(textra_text_line_is_last_line_in_paragraph(region, i, &actual_last));
    OK(textra_text_line_is_last_line_in_paragraph(control, i, &expected_last));
    CHECK(actual_last == expected_last);
  }
  textra_layout_region_destroy(control);
  CHECK(state.destroyed == 0);
  textra_layout_region_destroy(region);
  CHECK(state.destroyed == 1);
  textra_text_context_destroy(context);
  textra_paragraph_destroy(limited);
  textra_paragraph_destroy(short_text);
  textra_text_layout_destroy(layout);
}

static textra_status_t TEXTRA_CALL measure_spacer(void* userdata,
                                                  textra_run_metrics_t* out) {
  out->advance = *(float*)userdata;
  return TEXTRA_STATUS_OK;
}

static float spaced_width(textra_text_layout_t* layout, float advance,
                          int ghost) {
  textra_paragraph_options_t options = {0};
  options.struct_size = sizeof(options);
  textra_paragraph_t* paragraph = NULL;
  OK(textra_paragraph_create(&options, &paragraph));
  textra_run_callbacks_t callbacks = {0};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.measure = measure_spacer;
  textra_run_delegate_t* spacer = NULL;
  OK(textra_run_delegate_create(&callbacks, &advance, &spacer));
  OK(textra_paragraph_add_text_run(paragraph, NULL, "left", 4));
  if (ghost) {
    OK(textra_paragraph_add_ghost_shape_run(paragraph, NULL, spacer));
  } else {
    OK(textra_paragraph_add_shape_run(paragraph, NULL, spacer, TEXTRA_FALSE));
  }
  textra_run_delegate_destroy(spacer);
  OK(textra_paragraph_add_text_run(paragraph, NULL, "right", 5));
  textra_text_context_t* context = NULL;
  OK(textra_text_context_create(&context));
  textra_layout_region_t* region = create_region(0);
  textra_layout_flow_t flow = TEXTRA_LAYOUT_FLOW_BREAK_REGION;
  OK(textra_text_layout_layout(layout, paragraph, region, context, &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
  textra_text_line_metrics_t line = {0};
  OK(textra_text_line_get_metrics(region, 0, &line));
  textra_layout_region_destroy(region);
  textra_text_context_destroy(context);
  textra_paragraph_destroy(paragraph);
  return line.bounds.right - line.bounds.left;
}

static void test_signed_spacing(textra_rendering_backend_t backend) {
  textra_text_layout_t* layout = create_layout(backend);
  for (int ghost = 0; ghost <= 1; ++ghost) {
    float baseline = spaced_width(layout, 0, ghost);
    float reduced = spaced_width(layout, -4, ghost);
    CHECK(fabsf(baseline - reduced - 4) < 0.01f);
  }
  textra_text_layout_destroy(layout);
}

static void test_backend(textra_rendering_backend_t backend) {
  test_signed_spacing(backend);
  test_bindings(backend);
  test_caller_owned_lifetime(backend);
  test_region_clear(backend);
}
#endif  // defined(__APPLE__)

void test_layout_regressions(void) {
#if defined(__APPLE__)
  test_backend(TEXTRA_RENDERING_BACKEND_INVALID);
#if TARGET_OS_IPHONE
  test_backend(TEXTRA_RENDERING_BACKEND_IOS_SELF_RENDERING);
#else
  test_backend(TEXTRA_RENDERING_BACKEND_MACOS_SELF_RENDERING);
#endif
#endif
  puts("PASS: layout bindings and caller-owned paragraph lifetime");
}
