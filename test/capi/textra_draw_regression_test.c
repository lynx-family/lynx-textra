// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <textra/textra.h>

#include "src/capi/textra_canvas_internal.h"
#include "test/capi/canvas_operations_test_support.h"

#if defined(__APPLE__)
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#endif

#define CHECK(condition)                                              \
  do {                                                                \
    if (!(condition)) {                                               \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
      abort();                                                        \
    }                                                                 \
  } while (0)
#define OK(expression) CHECK((expression) == TEXTRA_STATUS_OK)

static int destroyed;
static int token;
static void TEXTRA_CALL destroy_object(void* userdata, void* object) {
  CHECK(userdata == NULL && object == &token);
  ++destroyed;
}
static void TEXTRA_CALL destroy_canvas(void* object) {
  destroy_object(NULL, object);
}
static textra_status_t TEXTRA_CALL font_style(void* userdata, void* object,
                                              textra_font_style_t* out) {
  CHECK(userdata == NULL && object == &token);
  *out =
      (textra_font_style_t){TEXTRA_FONT_WEIGHT_NORMAL, TEXTRA_FONT_WIDTH_NORMAL,
                            TEXTRA_FONT_SLANT_UPRIGHT};
  return TEXTRA_STATUS_OK;
}

static void test_nested_struct_sizes(void) {
  textra_backend_canvas_api_t canvas_api = {0};
  canvas_api.struct_size = sizeof(canvas_api);
  canvas_api.version = TEXTRA_ABI_VERSION;
  canvas_api.destroy = destroy_canvas;
  textra_canvas_options_t canvas = {
      sizeof(canvas), TEXTRA_RENDERING_BACKEND_SKITY, 0, &token, &canvas_api};
  textra_layout_drawer_options_t draw = {sizeof(draw), &canvas, NULL, NULL};
  textra_layout_drawer_t* drawer = NULL;
  textra_backend_typeface_api_t face_api = {0};
  face_api.struct_size = sizeof(face_api);
  face_api.version = TEXTRA_ABI_VERSION;
  face_api.destroy = destroy_object;
  face_api.font_style = font_style;
  textra_typeface_options_t face = {
      sizeof(face), TEXTRA_RENDERING_BACKEND_SKITY, 0, &token, &face_api, NULL};
  textra_font_descriptor_t* descriptor = NULL;
  OK(textra_font_descriptor_create(&descriptor));
  const uint32_t sizes[] = {0, sizeof(uint32_t),
                            offsetof(textra_canvas_options_t, native_canvas),
                            offsetof(textra_canvas_options_t, native_canvas) +
                                sizeof(canvas.native_canvas) - 1};
  for (uint32_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
    canvas.struct_size = sizes[i];
    CHECK(textra_layout_drawer_create(&draw, &drawer) ==
          TEXTRA_STATUS_INVALID_ARGUMENT);
    CHECK(drawer == NULL);
    face.struct_size = sizes[i];
    CHECK(textra_font_descriptor_set_typeface(descriptor, &face) ==
          TEXTRA_STATUS_INVALID_ARGUMENT);
    CHECK(destroyed == 0);
  }
  canvas.struct_size = sizeof(canvas);
  face.struct_size = sizeof(face);
  canvas_api.struct_size = sizeof(uint32_t);
  CHECK(textra_layout_drawer_create(&draw, &drawer) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  face_api.struct_size = sizeof(uint32_t) * 2;
  CHECK(textra_font_descriptor_set_typeface(descriptor, &face) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  canvas_api.struct_size = sizeof(canvas_api);
  face_api.struct_size = sizeof(face_api);
  canvas_api.version = face_api.version = 99;
  CHECK(textra_layout_drawer_create(&draw, &drawer) ==
        TEXTRA_STATUS_UNSUPPORTED);
  CHECK(textra_font_descriptor_set_typeface(descriptor, &face) ==
        TEXTRA_STATUS_UNSUPPORTED);
  CHECK(destroyed == 0);

  canvas_api.version = TEXTRA_ABI_VERSION;
  face_api.version = TEXTRA_ABI_VERSION;
  // Canvas is a complete borrowed record; font factory options still accept
  // frozen prefixes and ignore fields outside their declared size.
  canvas.struct_size = offsetof(textra_canvas_t, delegate_userdata);
  CHECK(textra_layout_drawer_create(&draw, &drawer) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  canvas.struct_size = sizeof(canvas);
  face.struct_size = offsetof(textra_typeface_options_t, userdata);
  face.userdata = &token;
  OK(InitializeTestCanvas(draw.canvas));
  OK(textra_layout_drawer_create(&draw, &drawer));
  OK(textra_font_descriptor_set_typeface(descriptor, &face));
  textra_layout_drawer_destroy(drawer);
  textra_font_descriptor_destroy(descriptor);
  CHECK(destroyed == 1);
  canvas.callbacks->destroy(canvas.native_canvas);
  CHECK(destroyed == 2);

  // A header-only canvas callback table has no required drawing operations.
  // Its physically present destroy field is outside the declared prefix.
  canvas_api.struct_size = sizeof(uint32_t) * 2;
  OK(InitializeTestCanvas(draw.canvas));
  OK(textra_layout_drawer_create(&draw, &drawer));
  textra_layout_drawer_destroy(drawer);
  CHECK(destroyed == 2);
}

#if defined(__APPLE__)
static textra_status_t TEXTRA_CALL measure(void* userdata,
                                           textra_run_metrics_t* out) {
  (void)userdata;
  out->ascent = -12;
  out->descent = 3;
  out->advance = 10;
  return TEXTRA_STATUS_OK;
}
static int drawn_objects;
static textra_status_t TEXTRA_CALL draw_object(void* userdata,
                                               textra_canvas_t* canvas, float x,
                                               float y) {
  (void)userdata;
  (void)x;
  (void)y;
  CHECK(canvas != NULL);
  ++drawn_objects;
  return TEXTRA_STATUS_OK;
}
static textra_paragraph_t* paragraph(textra_paragraph_style_t* style) {
  textra_paragraph_options_t options = {0};
  options.struct_size = sizeof(options);
  textra_paragraph_t* result = NULL;
  OK(textra_paragraph_create(&options, &result));
  if (style) OK(textra_paragraph_set_paragraph_style(result, style));
  return result;
}
static void layout(textra_text_layout_t* engine, textra_paragraph_t* p,
                   textra_layout_region_t* region,
                   textra_text_context_t* context) {
  OK(textra_text_context_reset(context));
  textra_layout_flow_t flow;
  OK(textra_text_layout_layout(engine, p, region, context, &flow));
}
static int has_pixels(const unsigned char* pixels, size_t count) {
  for (size_t i = 0; i < count; ++i)
    if (pixels[i]) return 1;
  return 0;
}
struct NestedContent {
  textra_layout_region_t* region;
  textra_layout_drawer_t* drawer;
  textra_canvas_t* observed_canvas;
  void* expected_native;
  int count;
  float x;
  float y;
};
static textra_status_t TEXTRA_CALL draw_nested(void* userdata,
                                               textra_canvas_t* canvas, float x,
                                               float y) {
  struct NestedContent* content = (struct NestedContent*)userdata;
  textra_rendering_backend_t backend = 0;
  void* native = NULL;
  OK(textra_canvas_get_native_context(canvas, &backend, &native));
  CHECK(backend == canvas->backend && native == content->expected_native);
  void* delegate_userdata = &token;
  OK(textra_canvas_get_delegate_userdata(canvas, &delegate_userdata));
  CHECK(delegate_userdata == NULL);
  content->observed_canvas = canvas;
  content->x = x;
  content->y = y;
  ++content->count;
  CHECK(textra_layout_drawer_draw_region(content->drawer, content->region) ==
        TEXTRA_STATUS_BUSY);
  CHECK(textra_layout_region_align_lines(content->region, 100) ==
        TEXTRA_STATUS_BUSY);
  CHECK(textra_layout_region_apply_ellipsis(content->region, 0) ==
        TEXTRA_STATUS_BUSY);
  return textra_canvas_draw_region(canvas, content->region, x + 11, y + 17);
}
struct CallbackCanvasState {
  int saves;
  int restores;
  int glyphs;
  int rtl_runs;
};
static textra_status_t TEXTRA_CALL callback_save(void* native) {
  CHECK(native != NULL);
  ++((struct CallbackCanvasState*)native)->saves;
  return TEXTRA_STATUS_OK;
}
static textra_status_t TEXTRA_CALL callback_restore(void* native) {
  CHECK(native != NULL);
  ++((struct CallbackCanvasState*)native)->restores;
  return TEXTRA_STATUS_OK;
}
static textra_status_t TEXTRA_CALL callback_translate(void* native, float x,
                                                      float y) {
  CHECK(native != NULL && isfinite(x) && isfinite(y));
  return TEXTRA_STATUS_OK;
}
static textra_status_t TEXTRA_CALL
callback_glyphs(void* native, const textra_font_t* font, uint32_t count,
                const uint16_t* glyphs, textra_write_direction_t direction,
                float origin_x, float origin_y, const float* x, const float* y,
                const textra_paint_t* paint) {
  CHECK(native != NULL && count && glyphs && x && y && paint);
  CHECK(direction == TEXTRA_WRITE_DIRECTION_LTR ||
        direction == TEXTRA_WRITE_DIRECTION_RTL);
  if (direction == TEXTRA_WRITE_DIRECTION_RTL)
    ++((struct CallbackCanvasState*)native)->rtl_runs;
  CHECK(font && textra_font_get_typeface(font) &&
        CFGetTypeID((CFTypeRef)textra_font_get_native_font(font)) ==
            CTFontGetTypeID());
  CHECK(CTFontGetGlyphCount((CTFontRef)textra_font_get_native_font(font)) > 0);
  ((struct CallbackCanvasState*)native)->glyphs += (int)count;
  return TEXTRA_STATUS_OK;
}
static void test_nested_content(textra_text_layout_t* engine,
                                textra_layout_drawer_t* drawer,
                                CGContextRef native, unsigned char* pixels,
                                size_t bytes) {
  textra_layout_region_options_t options = {0};
  options.struct_size = sizeof(options);
  options.width = 300;
  options.height = 300;
  options.width_mode = options.height_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
  textra_layout_region_t* child = NULL;
  textra_layout_region_t* parent = NULL;
  textra_layout_region_t* absent = NULL;
  OK(textra_layout_region_create(&options, &child));
  OK(textra_layout_region_create(&options, &parent));
  OK(textra_layout_region_create(&options, &absent));
  textra_text_context_t* context = NULL;
  OK(textra_text_context_create(&context));
  textra_paragraph_t* text = paragraph(NULL);
  OK(textra_paragraph_add_text_run(text, NULL, "nested", 6));
  layout(engine, text, child, context);
  struct NestedContent content = {child, drawer, NULL, native, 0, 0, 0};
  textra_run_callbacks_t callbacks = {sizeof(callbacks), TEXTRA_ABI_VERSION,
                                      measure, draw_nested, NULL};
  textra_run_delegate_t* delegate = NULL;
  OK(textra_run_delegate_create(&callbacks, &content, &delegate));
  textra_paragraph_style_t* style = NULL;
  OK(textra_paragraph_style_create(&style));
  OK(textra_paragraph_style_set_horizontal_alignment(
      style, TEXTRA_HORIZONTAL_ALIGNMENT_CENTER));
  textra_paragraph_t* object = paragraph(style);
  OK(textra_paragraph_add_shape_run(object, NULL, delegate, TEXTRA_FALSE));
  layout(engine, object, parent, context);
  textra_point_t point = {0, 0};
  OK(textra_layout_region_get_delegate_position(parent, delegate, &point));
  CHECK(point.x > 100 && isfinite(point.y));
  textra_point_t missing = {1, 1};
  CHECK(textra_layout_region_get_delegate_position(
            absent, delegate, &missing) == TEXTRA_STATUS_NOT_FOUND);
  CHECK(missing.x == 0 && missing.y == 0);
  textra_layout_region_metrics_t before = {0};
  before.struct_size = sizeof(before);
  OK(textra_layout_region_get_metrics(parent, &before));
  OK(textra_layout_region_align_lines(parent, 100));
  textra_point_t aligned = {0, 0};
  OK(textra_layout_region_get_delegate_position(parent, delegate, &aligned));
  CHECK(fabsf(aligned.x - point.x + 100) < 0.001f);
  textra_layout_region_metrics_t after = {0};
  after.struct_size = sizeof(after);
  OK(textra_layout_region_get_metrics(parent, &after));
  CHECK(before.width == after.width && before.height == after.height);
  CHECK(textra_layout_region_align_lines(parent, NAN) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(textra_layout_region_align_lines(parent, 1000001) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  unsigned char* expected = (unsigned char*)malloc(bytes);
  CHECK(expected);
  memset(pixels, 0, bytes);
  OK(textra_layout_drawer_draw_region_at(drawer, child, aligned.x + 11,
                                         aligned.y + 17));
  CHECK(textra_layout_drawer_draw_region_at(drawer, child, NAN, 0) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(has_pixels(pixels, bytes));
  memcpy(expected, pixels, bytes);
  for (int i = 0; i < 2; ++i) {
    memset(pixels, 0, bytes);
    OK(textra_layout_drawer_draw_region(drawer, parent));
    CHECK(memcmp(expected, pixels, bytes) == 0);
    CHECK(content.x == aligned.x && content.y == aligned.y);
  }
  CHECK(content.count == 2);
  textra_rendering_backend_t backend = 99;
  void* out_native = native;
  CHECK(textra_canvas_get_native_context(content.observed_canvas, &backend,
                                         &out_native) ==
        TEXTRA_STATUS_INVALID_STATE);
  CHECK(backend == 0 && out_native == NULL);
  CHECK(textra_canvas_draw_region(content.observed_canvas, child, 0, 0) ==
        TEXTRA_STATUS_INVALID_STATE);
  content.region = parent;
  CGAffineTransform transform = CGContextGetCTM(native);
  CHECK(textra_layout_drawer_draw_region(drawer, parent) == TEXTRA_STATUS_BUSY);
  CHECK(CGAffineTransformEqualToTransform(transform, CGContextGetCTM(native)));
  content.region = child;
  memset(pixels, 0, bytes);
  OK(textra_layout_drawer_draw_region(drawer, parent));
  CHECK(memcmp(expected, pixels, bytes) == 0);
  // Native engine fonts must reach custom canvases as SDK font tokens,
  // without casting native ITypefaceHelper objects to callback wrappers.
  struct CallbackCanvasState stats = {0};
  textra_backend_canvas_api_t api = {0};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.save = callback_save;
  api.restore = callback_restore;
  api.translate = callback_translate;
  api.draw_glyphs = callback_glyphs;
  textra_canvas_options_t custom_canvas = {sizeof(custom_canvas), 0, 0, &stats,
                                           &api};
  textra_layout_drawer_options_t custom_options = {sizeof(custom_options),
                                                   &custom_canvas, NULL, NULL};
  textra_layout_drawer_t* custom_drawer = NULL;
  OK(InitializeTestCanvas(custom_options.canvas));
  OK(textra_layout_drawer_create(&custom_options, &custom_drawer));
  content.drawer = custom_drawer;
  content.expected_native = &stats;
  OK(textra_layout_drawer_draw_region_at(custom_drawer, parent, 3, 4));
  CHECK(stats.glyphs == 6);
  CHECK(stats.saves == 2 && stats.restores == 2);
  {
    textra_paragraph_options_t po = {sizeof(po), TEXTRA_PARAGRAPH_TYPE_GENERAL};
    textra_paragraph_t* rtl = NULL;
    textra_layout_region_t* rtl_region = NULL;
    textra_layout_flow_t flow;
    const char arabic[] = "مرحبا";
    OK(textra_paragraph_create(&po, &rtl));
    OK(textra_paragraph_add_text_run(rtl, NULL, arabic, sizeof(arabic) - 1));
    OK(textra_layout_region_create(&options, &rtl_region));
    OK(textra_text_context_reset(context));
    OK(textra_text_layout_layout(engine, rtl, rtl_region, context, &flow));
    OK(textra_layout_drawer_draw_region(custom_drawer, rtl_region));
    CHECK(stats.rtl_runs > 0);
    textra_layout_region_destroy(rtl_region);
    textra_paragraph_destroy(rtl);
  }
  textra_layout_drawer_destroy(custom_drawer);
  free(expected);
  textra_layout_region_destroy(parent);
  textra_layout_region_destroy(absent);
  textra_layout_region_destroy(child);
  textra_paragraph_destroy(object);
  textra_paragraph_destroy(text);
  textra_paragraph_style_destroy(style);
  textra_run_delegate_destroy(delegate);
  textra_text_context_destroy(context);
}
struct DynamicMetrics {
  float width;
  float height;
  int destroyed;
};
static textra_status_t TEXTRA_CALL
dynamic_measure(void* userdata, textra_run_metrics_t* metrics) {
  const struct DynamicMetrics* value = (const struct DynamicMetrics*)userdata;
  metrics->ascent = -value->height;
  metrics->descent = 0;
  metrics->advance = value->width;
  return TEXTRA_STATUS_OK;
}
static void TEXTRA_CALL dynamic_destroy(void* userdata) {
  ++((struct DynamicMetrics*)userdata)->destroyed;
}
static void test_dynamic_metrics(textra_text_layout_t* engine) {
  struct DynamicMetrics metrics = {0, 0, 0};
  textra_run_callbacks_t callbacks = {sizeof(callbacks), TEXTRA_ABI_VERSION,
                                      dynamic_measure, NULL, dynamic_destroy};
  textra_run_delegate_t* delegate = NULL;
  OK(textra_run_delegate_create(&callbacks, &metrics, &delegate));
  textra_paragraph_style_t* style = NULL;
  OK(textra_paragraph_style_create(&style));
  OK(textra_paragraph_style_set_line_height(style, 24,
                                            TEXTRA_LINE_HEIGHT_RULE_EXACT));
  OK(textra_paragraph_style_set_inline_alignment_mode(
      style, TEXTRA_INLINE_ALIGNMENT_MODE_LINE_BOX));
  textra_paragraph_t* p = paragraph(style);
  OK(textra_paragraph_add_shape_run(p, NULL, delegate, TEXTRA_FALSE));
  textra_run_delegate_destroy(delegate);
  textra_layout_region_options_t options = {0};
  options.struct_size = sizeof(options);
  options.width = options.height = 300;
  options.width_mode = options.height_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
  textra_layout_region_t* region = NULL;
  OK(textra_layout_region_create(&options, &region));
  textra_text_context_t* context = NULL;
  OK(textra_text_context_create(&context));
  // Host inline measurement runs after construction and before each layout.
  metrics.width = 40;
  metrics.height = 60;
  layout(engine, p, region, context);
  textra_layout_region_metrics_t result = {0};
  result.struct_size = sizeof(result);
  OK(textra_layout_region_get_metrics(region, &result));
  CHECK(result.width >= 40 && result.height >= 60);
  OK(textra_layout_region_clear(region));
  metrics.width = 10;
  metrics.height = 1;
  layout(engine, p, region, context);
  OK(textra_layout_region_get_metrics(region, &result));
  CHECK(fabsf(result.width - 10) < 0.001f &&
        fabsf(result.height - 24) < 0.001f);
  OK(textra_layout_region_clear(region));
  OK(textra_text_context_reset(context));
  metrics.height = -1;
  textra_layout_flow_t flow = 0;
  CHECK(textra_text_layout_layout(engine, p, region, context, &flow) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  textra_paragraph_metrics_t invalid = {0};
  invalid.struct_size = sizeof(invalid);
  CHECK(textra_paragraph_get_metrics(p, &invalid) ==
        TEXTRA_STATUS_INVALID_STATE);
  textra_layout_region_destroy(region);
  textra_text_context_destroy(context);
  textra_paragraph_destroy(p);
  textra_paragraph_style_destroy(style);
  CHECK(metrics.destroyed == 1);
}
struct SignedBox {
  float top, bottom, width;
  int draws;
  float draw_x, draw_y;
};
static textra_status_t TEXTRA_CALL
measure_signed_box(void* userdata, textra_run_metrics_t* metrics) {
  const struct SignedBox* box = (const struct SignedBox*)userdata;
  metrics->ascent = box->top;
  metrics->descent = box->bottom;
  metrics->advance = box->width;
  return TEXTRA_STATUS_OK;
}
static textra_status_t TEXTRA_CALL draw_signed_box(void* userdata,
                                                   textra_canvas_t* canvas,
                                                   float x, float y) {
  struct SignedBox* box = (struct SignedBox*)userdata;
  (void)canvas;
  ++box->draws;
  box->draw_x = x;
  box->draw_y = y;
  return TEXTRA_STATUS_OK;
}
static void test_signed_delegate_metrics(textra_text_layout_t* engine,
                                         void* native) {
  textra_run_callbacks_t callbacks = {sizeof(callbacks), TEXTRA_ABI_VERSION,
                                      measure_signed_box, draw_signed_box,
                                      NULL};
  struct SignedBox box = {-12, -4, 20, 0, 0, 0};
  const float signed_boxes[][2] = {{-12, -4}, {2, 10}, {0, 0}};
  textra_text_context_t* context = NULL;
  OK(textra_text_context_create(&context));
  textra_canvas_options_t canvas = {sizeof(canvas), 0, 0, native, NULL};
  textra_layout_drawer_options_t options = {sizeof(options), &canvas, NULL,
                                            NULL};
  textra_layout_drawer_t* drawer = NULL;
  OK(InitializeTestCanvas(options.canvas));
  OK(textra_layout_drawer_create(&options, &drawer));
  for (uint32_t i = 0; i < 3; ++i) {
    box.top = signed_boxes[i][0];
    box.bottom = signed_boxes[i][1];
    textra_run_delegate_t* delegate = NULL;
    OK(textra_run_delegate_create(&callbacks, &box, &delegate));
    textra_paragraph_t* p = paragraph(NULL);
    OK(textra_paragraph_add_shape_run(p, NULL, delegate, TEXTRA_FALSE));
    textra_layout_region_options_t region_options = {0};
    region_options.struct_size = sizeof(region_options);
    region_options.width = region_options.height = 100;
    region_options.width_mode = region_options.height_mode =
        TEXTRA_LAYOUT_MODE_AT_MOST;
    textra_layout_region_t* region = NULL;
    OK(textra_layout_region_create(&region_options, &region));
    layout(engine, p, region, context);
    textra_point_t point = {0, 0};
    OK(textra_layout_region_get_delegate_position(region, delegate, &point));
    const int before = box.draws;
    OK(textra_layout_drawer_draw_region(drawer, region));
    CHECK(box.draws == before + 1);
    CHECK(fabsf(box.draw_x - point.x) < 0.001f);
    CHECK(fabsf(box.draw_y - point.y) < 0.001f);
    const textra_text_range_t range = {0, 1};
    textra_rect_t bounds = {0};
    OK(textra_text_line_get_bounds(region, 0, &range, TEXTRA_TRUE, &bounds));
    CHECK(fabsf(bounds.left - point.x) < 0.001f);
    CHECK(fabsf(bounds.top - point.y) < 0.001f);
    CHECK(fabsf(bounds.right - bounds.left - box.width) < 0.001f);
    CHECK(fabsf(bounds.bottom - bounds.top - (box.bottom - box.top)) < 0.001f);
    textra_layout_region_destroy(region);
    textra_paragraph_destroy(p);
    textra_run_delegate_destroy(delegate);
  }
  const float invalid_boxes[][3] = {{1, 0, 20},
                                    {NAN, 0, 20},
                                    {0, INFINITY, 20},
                                    {-1, 0, -INFINITY},
                                    {-FLT_MAX, FLT_MAX, 20}};
  for (uint32_t i = 0; i < 5; ++i) {
    box.top = invalid_boxes[i][0];
    box.bottom = invalid_boxes[i][1];
    box.width = invalid_boxes[i][2];
    textra_run_delegate_t* delegate = NULL;
    CHECK(textra_run_delegate_create(&callbacks, &box, &delegate) ==
          TEXTRA_STATUS_INVALID_ARGUMENT);
    CHECK(delegate == NULL);
  }
  textra_layout_drawer_destroy(drawer);
  textra_text_context_destroy(context);
}
static void test_region_line_cap_and_ellipsis(textra_text_layout_t* engine) {
  textra_paragraph_style_t* style = NULL;
  OK(textra_paragraph_style_create(&style));
  OK(textra_paragraph_style_set_ellipsis(style, "...", 3));
  textra_paragraph_t* p = paragraph(style);
  const char* content = "Text text text text text text text text text text";
  OK(textra_paragraph_add_text_run(p, NULL, content,
                                   (uint32_t)strlen(content)));
  textra_layout_region_options_t options = {0};
  options.struct_size = sizeof(options);
  options.width = 50;
  options.height = 300;
  options.width_mode = options.height_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
  options.max_lines = 1;
  textra_layout_region_t* capped = NULL;
  OK(textra_layout_region_create(&options, &capped));
  textra_text_context_t* context = NULL;
  OK(textra_text_context_create(&context));
  layout(engine, p, capped, context);
  textra_layout_region_metrics_t metrics = {0};
  metrics.struct_size = sizeof(metrics);
  OK(textra_layout_region_get_metrics(capped, &metrics));
  CHECK(metrics.line_count == 1 && metrics.exceeded_max_lines);
  textra_paragraph_style_t* configured = NULL;
  OK(textra_paragraph_get_paragraph_style(p, &configured));
  uint32_t max_lines = 123;
  OK(textra_paragraph_style_get_max_lines(configured, &max_lines));
  CHECK(max_lines == 0);
  textra_paragraph_style_destroy(configured);
  textra_layout_region_destroy(capped);
  options.max_lines = 0;
  textra_layout_region_t* full = NULL;
  OK(textra_layout_region_create(&options, &full));
  layout(engine, p, full, context);
  OK(textra_layout_region_get_metrics(full, &metrics));
  CHECK(metrics.line_count > 1 && !metrics.exceeded_max_lines);
  textra_layout_region_destroy(full);
  textra_paragraph_destroy(p);

  // A fully laid out final visible paragraph may still need an ellipsis when
  // the following Markdown block is hidden by the host's global page limit.
  p = paragraph(style);
  OK(textra_paragraph_add_text_run(p, NULL, "Text", 4));
  options.width = 300;
  OK(textra_layout_region_create(&options, &full));
  layout(engine, p, full, context);
  OK(textra_layout_region_get_metrics(full, &metrics));
  textra_text_line_metrics_t line = {0};

  OK(textra_text_line_get_metrics(full, 0, &line));
  textra_bool_t last_before, last_after;
  OK(textra_text_line_is_last_line_in_paragraph(full, 0, &last_before));
  const float original_left = line.bounds.left;
  const float original_advance = line.bounds.right - line.bounds.left;
  OK(textra_text_line_set_horizontal_alignment(
      full, 0, TEXTRA_HORIZONTAL_ALIGNMENT_CENTER));
  OK(textra_text_line_get_metrics(full, 0, &line));
  CHECK(line.bounds.left > original_left);
  textra_text_line_metrics_t line_content;
  OK(textra_text_line_get_content_metrics(full, 0, &line_content));
  CHECK(line_content.bounds.left == line.bounds.left &&
        line_content.bounds.right == line.bounds.right);
  CHECK(line_content.baseline == line.baseline);
  OK(textra_text_line_is_last_line_in_paragraph(full, 0, &last_after));
  CHECK(last_before == last_after);

  CHECK(fabsf(line.bounds.right - line.bounds.left - original_advance) < 0.01f);
  OK(textra_layout_region_get_metrics(full, &metrics));
  CHECK(fabsf(metrics.width - original_advance) < 0.01f);
  CHECK(textra_text_line_set_horizontal_alignment(full, 1, 0) ==
        TEXTRA_STATUS_OUT_OF_RANGE);
  CHECK(textra_text_line_set_horizontal_alignment(full, 0, UINT8_MAX) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  OK(textra_text_line_set_horizontal_alignment(
      full, 0, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT));
  const float before = metrics.width;
  OK(textra_layout_region_apply_ellipsis(full, 0));
  OK(textra_layout_region_get_metrics(full, &metrics));
  CHECK(metrics.width > before && metrics.line_count == 1);
  uint32_t count = 0;
  OK(textra_paragraph_get_char_count(p, &count));
  CHECK(count == 4);
  CHECK(textra_layout_region_apply_ellipsis(full, UINT32_MAX) ==
        TEXTRA_STATUS_OUT_OF_RANGE);
  textra_layout_region_destroy(full);
  textra_paragraph_destroy(p);
  textra_paragraph_style_destroy(style);
  textra_text_context_destroy(context);
}
struct PrimitiveState {
  int saves, restores, circles;
  int fail;
  void* host;
  textra_canvas_t* canvas;
  textra_style_t* style;
};
static textra_status_t TEXTRA_CALL primitive_save(void* native) {
  CHECK(native != NULL);
  ++((struct PrimitiveState*)native)->saves;
  return TEXTRA_STATUS_OK;
}
static textra_status_t TEXTRA_CALL primitive_restore(void* native) {
  CHECK(native != NULL);
  ++((struct PrimitiveState*)native)->restores;
  return TEXTRA_STATUS_OK;
}
static textra_status_t TEXTRA_CALL primitive_circle(
    void* native, float x, float y, float radius, const textra_paint_t* paint) {
  uint32_t fill_color = 0;
  textra_paint_get_fill_color(paint, &fill_color);
  uint32_t stroke_color = 0;
  textra_paint_get_stroke_color(paint, &stroke_color);
  struct PrimitiveState* state = (struct PrimitiveState*)native;
  CHECK(native != NULL && x == 20 && y == 20 && radius == 3);
  CHECK(fill_color == 0xffff0000 && stroke_color == 0xff0000ff);
  float stroke_width = 0;
  textra_paint_cap_t cap = 0;
  OK(textra_paint_get_stroke_width(paint, &stroke_width));
  OK(textra_paint_get_cap(paint, &cap));
  CHECK(stroke_width == 2 && cap == 1);
  void* host = NULL;
  OK(textra_paint_get_host_object(paint, &host));
  CHECK(host == state->host);
  // A backend callback cannot reuse the caller's delegate capability.
  CHECK(textra_test_canvas_save(state->canvas) == TEXTRA_STATUS_BUSY);
  ++state->circles;
  return state->fail ? TEXTRA_STATUS_UNSUPPORTED : TEXTRA_STATUS_OK;
}
static textra_status_t TEXTRA_CALL primitive_delegate(void* userdata,
                                                      textra_canvas_t* canvas,
                                                      float x, float y) {
  (void)x;
  (void)y;
  struct PrimitiveState* state = (struct PrimitiveState*)userdata;
  state->canvas = canvas;
  OK(textra_test_canvas_save(canvas));
  textra_test_canvas_paint_options_t paint = {sizeof(paint), state->style, 1};
  textra_status_t status =
      textra_test_canvas_draw_circle(canvas, 20, 20, 3, &paint);
  CHECK(status == TEXTRA_STATUS_UNSUPPORTED);
  CHECK(textra_test_canvas_restore(canvas) == status);
  return status;
}
static void test_canvas_operations(textra_text_layout_t* engine,
                                   CGContextRef native, unsigned char* pixels,
                                   size_t bytes) {
  textra_canvas_options_t options = {sizeof(options), 0, 0, native, NULL};
  textra_canvas_t* canvas = NULL;
  CHECK(ValidateCanvas(NULL) == TEXTRA_STATUS_INVALID_ARGUMENT);
  OK((canvas = &options,
      options.callbacks ? ValidateCanvas(canvas)
                        : textra_native_canvas_callbacks_initialize(canvas)));
  textra_style_t* style = NULL;
  OK(textra_style_create(&style));
  OK(textra_style_set_foreground_color(style, 0xffff0000));
  textra_test_canvas_paint_options_t paint = {sizeof(paint), style, 1};
  CHECK(textra_test_canvas_draw_circle(canvas, 20, 20, -1, &paint) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(textra_test_canvas_translate(canvas, NAN, 0) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  paint.cap = 3;
  CHECK(textra_test_canvas_draw_circle(canvas, 20, 20, 3, &paint) ==
        TEXTRA_STATUS_UNSUPPORTED);
  paint.cap = 1;
  memset(pixels, 0, bytes);
  CGAffineTransform before = CGContextGetCTM(native);
  OK(textra_test_canvas_save(canvas));
  textra_rect_t clip = {10, 10, 30, 30};
  OK(textra_test_canvas_clip_rect(canvas, &clip, TEXTRA_FALSE));
  OK(textra_test_canvas_translate(canvas, 20, 20));
  OK(textra_test_canvas_draw_circle(canvas, 0, 0, 20, &paint));
  OK(textra_test_canvas_restore(canvas));
  CHECK(CGAffineTransformEqualToTransform(before, CGContextGetCTM(native)));
  CHECK(has_pixels(pixels, bytes));
  const textra_rect_t rect = {40, 40, 60, 60};
  OK(textra_test_canvas_draw_rect(canvas, &rect, &paint));
  OK(textra_test_canvas_draw_round_rect(canvas, &rect, 3, &paint));
  OK(textra_test_canvas_draw_line(canvas, 0, 0, 10, 10, &paint));
  if (TEXTRA_CANVAS_CALLBACK(canvas, destroy))
    canvas->callbacks->destroy(canvas->native_canvas);

  struct PrimitiveState state = {0};
  state.style = style;
  OK(textra_style_set_text_stroke(style, 0xff0000ff, 2));
  textra_backend_canvas_api_t api = {0};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.save = primitive_save;
  api.restore = primitive_restore;
  api.draw_circle = primitive_circle;
  options.native_canvas = &state;
  options.callbacks = &api;
  OK((canvas = &options,
      options.callbacks ? ValidateCanvas(canvas)
                        : textra_native_canvas_callbacks_initialize(canvas)));
  state.canvas = canvas;
  OK(textra_test_canvas_save(canvas));
  OK(textra_test_canvas_draw_circle(canvas, 20, 20, 3, &paint));
  state.fail = 1;
  CHECK(textra_test_canvas_draw_circle(canvas, 20, 20, 3, &paint) ==
        TEXTRA_STATUS_UNSUPPORTED);
  OK(textra_test_canvas_restore(canvas));
  state.fail = 0;
  OK(textra_test_canvas_draw_circle(canvas, 20, 20, 3, &paint));
  CHECK(state.saves == 1 && state.restores == 1 && state.circles == 3);
  textra_host_paint_options_t host_options = {0};
  host_options.struct_size = sizeof(host_options);
  host_options.paint = &state;
  textra_host_paint_t* host = NULL;
  OK(textra_host_paint_create(&host_options, &host));
  OK(textra_style_set_foreground_paint(style, host));
  textra_host_paint_destroy(host);
  state.host = &state;
  OK(textra_test_canvas_draw_circle(canvas, 20, 20, 3, &paint));
  if (TEXTRA_CANVAS_CALLBACK(canvas, destroy))
    canvas->callbacks->destroy(canvas->native_canvas);

  // Drawing failure inside a delegate propagates while restore still runs.
  state.fail = 1;
  textra_layout_drawer_options_t drawer_options = {sizeof(drawer_options),
                                                   &options, NULL, NULL};
  textra_layout_drawer_t* drawer = NULL;
  OK(InitializeTestCanvas(drawer_options.canvas));
  OK(textra_layout_drawer_create(&drawer_options, &drawer));
  textra_run_callbacks_t run_callbacks = {sizeof(run_callbacks),
                                          TEXTRA_ABI_VERSION, measure,
                                          primitive_delegate, NULL};
  textra_run_delegate_t* delegate = NULL;
  OK(textra_run_delegate_create(&run_callbacks, &state, &delegate));
  textra_paragraph_t* p = paragraph(NULL);
  OK(textra_paragraph_add_shape_run(p, NULL, delegate, TEXTRA_FALSE));
  textra_layout_region_options_t region_options = {0};
  region_options.struct_size = sizeof(region_options);
  region_options.width = region_options.height = 100;
  textra_layout_region_t* region = NULL;
  OK(textra_layout_region_create(&region_options, &region));
  textra_text_context_t* context = NULL;
  OK(textra_text_context_create(&context));
  layout(engine, p, region, context);
  CHECK(textra_layout_drawer_draw_region(drawer, region) ==
        TEXTRA_STATUS_UNSUPPORTED);
  CHECK(state.saves == 2 && state.restores == 2);
  textra_layout_region_destroy(region);
  textra_paragraph_destroy(p);
  textra_run_delegate_destroy(delegate);
  textra_text_context_destroy(context);
  textra_layout_drawer_destroy(drawer);
  textra_style_destroy(style);
}
static void test_visible_draw_resources(void) {
  enum { kWidth = 400, kHeight = 400, kBytes = kWidth * kHeight * 4 };
  unsigned char* pixels = (unsigned char*)calloc(kBytes, 1);
  CHECK(pixels);
  CGColorSpaceRef colors = CGColorSpaceCreateDeviceRGB();
  CGContextRef target =
      CGBitmapContextCreate(pixels, kWidth, kHeight, 8, kWidth * 4, colors,
                            kCGImageAlphaPremultipliedLast);
  CGColorSpaceRelease(colors);
  CHECK(target);
  CGContextTranslateCTM(target, 0, kHeight);
  CGContextScaleCTM(target, 1, -1);
  textra_canvas_options_t canvas = {sizeof(canvas), 0, 0, target, NULL};
  textra_layout_drawer_options_t draw = {sizeof(draw), &canvas, NULL, NULL};
  textra_layout_drawer_t* drawer = NULL;
  // Absent optional pointers must not be read from a native options prefix.
  textra_backend_canvas_api_t ignored = {0};
  ignored.struct_size = sizeof(ignored);
  ignored.version = 99;
  canvas.callbacks = &ignored;
  canvas.struct_size = offsetof(textra_canvas_t, callbacks);
  CHECK(textra_layout_drawer_create(&draw, &drawer) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  canvas.struct_size = sizeof(canvas);
  canvas.callbacks = NULL;
  OK(InitializeTestCanvas(draw.canvas));
  OK(textra_layout_drawer_create(&draw, &drawer));
  textra_font_descriptor_t* descriptor = NULL;
  OK(textra_font_descriptor_create(&descriptor));
  CTFontRef native_font = CTFontCreateWithName(CFSTR("Helvetica"), 14, NULL);
  textra_backend_typeface_api_t ignored_face = {0};
  ignored_face.struct_size = sizeof(ignored_face);
  ignored_face.version = 99;
  textra_typeface_options_t face = {sizeof(face),  0,   0, native_font,
                                    &ignored_face, NULL};
  face.struct_size = offsetof(textra_typeface_options_t, callbacks);
  OK(textra_font_descriptor_set_typeface(descriptor, &face));
  textra_font_descriptor_destroy(descriptor);
  CFRelease(native_font);
  textra_text_layout_options_t engine_options = {0};
  engine_options.struct_size = sizeof(engine_options);
  textra_text_layout_t* engine = NULL;
  OK(textra_text_layout_create(&engine_options, &engine));
  textra_text_context_t* context = NULL;
  OK(textra_text_context_create(&context));
  textra_layout_region_options_t region_options = {0};
  region_options.struct_size = sizeof(region_options);
  region_options.width = kWidth;
  region_options.height = kHeight;
  region_options.width_mode = region_options.height_mode =
      TEXTRA_LAYOUT_MODE_DEFINITE;
  textra_layout_region_t* region = NULL;
  OK(textra_layout_region_create(&region_options, &region));
  CHECK(textra_layout_drawer_draw_region(NULL, region) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(textra_layout_drawer_draw_line(drawer, NULL, 0, NULL) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(textra_layout_drawer_draw_single_line(drawer, NULL, 0, 0) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(textra_layout_drawer_draw_line(drawer, region, UINT32_MAX, NULL) ==
        TEXTRA_STATUS_OUT_OF_RANGE);
  OK(textra_layout_drawer_draw_region(drawer, region));
  textra_paragraph_options_t single_options = {
      sizeof(single_options), TEXTRA_PARAGRAPH_TYPE_SINGLE_LINE};
  textra_paragraph_t* single = NULL;
  OK(textra_paragraph_create(&single_options, &single));
  OK(textra_paragraph_add_text_run(single, NULL, "Text", 4));
  CHECK(textra_layout_drawer_draw_single_line(drawer, single, 0, 0) ==
        TEXTRA_STATUS_INVALID_STATE);
  OK(textra_text_layout_layout_single_line(engine, single, context));
  CHECK(textra_layout_drawer_draw_single_line(drawer, single, NAN, 0) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(textra_layout_drawer_draw_single_line(drawer, single, 0, INFINITY) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  OK(textra_layout_drawer_draw_single_line(drawer, single, 0, 0));
  OK(textra_text_context_reset(context));
  textra_paragraph_destroy(single);
  memset(pixels, 0, kBytes);
  textra_run_callbacks_t callbacks = {sizeof(callbacks), TEXTRA_ABI_VERSION,
                                      measure, NULL, NULL};
  textra_run_delegate_t* object = NULL;
  OK(textra_run_delegate_create(&callbacks, NULL, &object));

  textra_paragraph_t* object_p = paragraph(NULL);
  textra_paragraph_t* text_p = paragraph(NULL);
  OK(textra_paragraph_add_shape_run(object_p, NULL, object, TEXTRA_FALSE));
  OK(textra_paragraph_add_text_run(text_p, NULL, "Text", 4));
  layout(engine, object_p, region, context);
  layout(engine, text_p, region, context);
  textra_text_range_t range = {2, 1};
  CHECK(textra_layout_drawer_draw_line(drawer, region, 1, &range) ==
        TEXTRA_STATUS_OUT_OF_RANGE);
  range = (textra_text_range_t){0, 5};
  CHECK(textra_layout_drawer_draw_line(drawer, region, 1, &range) ==
        TEXTRA_STATUS_OUT_OF_RANGE);
  OK(textra_layout_drawer_draw_line(drawer, region, 1, NULL));
  CHECK(has_pixels(pixels, kBytes));
  memset(pixels, 0, kBytes);
  CHECK(textra_layout_drawer_draw_region(drawer, region) ==
        TEXTRA_STATUS_UNSUPPORTED);
  CHECK(textra_layout_drawer_draw_line(drawer, region, UINT32_MAX, NULL) ==
        TEXTRA_STATUS_OUT_OF_RANGE);
  OK(textra_layout_region_clear(region));
  OK(textra_text_context_reset(context));
  textra_paragraph_destroy(object_p);
  textra_paragraph_destroy(text_p);

  // A measure-only object on a later line in this paragraph is also unrelated.
  textra_paragraph_t* multiline = paragraph(NULL);
  OK(textra_paragraph_add_text_run(multiline, NULL, "Text\n", 5));
  OK(textra_paragraph_add_shape_run(multiline, NULL, object, TEXTRA_FALSE));
  layout(engine, multiline, region, context);
  OK(textra_layout_drawer_draw_line(drawer, region, 0, NULL));
  CHECK(has_pixels(pixels, kBytes));
  OK(textra_layout_region_clear(region));
  OK(textra_text_context_reset(context));
  textra_paragraph_destroy(multiline);
  memset(pixels, 0, kBytes);

  // Missing draw is reported when reached, after the preceding text is painted.
  textra_paragraph_t* mixed = paragraph(NULL);
  OK(textra_paragraph_add_text_run(mixed, NULL, "Text", 4));
  OK(textra_paragraph_add_shape_run(mixed, NULL, object, TEXTRA_FALSE));
  layout(engine, mixed, region, context);
  CHECK(textra_layout_drawer_draw_line(drawer, region, 0, NULL) ==
        TEXTRA_STATUS_UNSUPPORTED);
  CHECK(has_pixels(pixels, kBytes));
  memset(pixels, 0, kBytes);
  range = (textra_text_range_t){0, 4};
  OK(textra_layout_drawer_draw_line(drawer, region, 0, &range));
  CHECK(has_pixels(pixels, kBytes));
  OK(textra_layout_region_clear(region));
  OK(textra_text_context_reset(context));
  textra_paragraph_destroy(mixed);
  memset(pixels, 0, kBytes);

  // An inactive ellipsis is not a visible drawing requirement.
  textra_paragraph_style_t* style = NULL;
  OK(textra_paragraph_style_create(&style));
  OK(textra_paragraph_style_set_property(
      style, TEXTRA_PROPERTY_ELLIPSIS_DELEGATE,
      textra_value_intptr((intptr_t)object)));
  textra_paragraph_t* short_p = paragraph(style);
  OK(textra_paragraph_add_text_run(short_p, NULL, "Text", 4));
  callbacks.draw = draw_object;
  textra_run_delegate_t* drawable = NULL;
  OK(textra_run_delegate_create(&callbacks, NULL, &drawable));
  OK(textra_paragraph_add_shape_run(short_p, NULL, drawable, TEXTRA_FALSE));
  textra_run_delegate_destroy(drawable);
  layout(engine, short_p, region, context);
  textra_point_t ellipsis_position = {1, 1};
  CHECK(textra_layout_region_get_delegate_position(
            region, object, &ellipsis_position) == TEXTRA_STATUS_NOT_FOUND);
  CHECK(ellipsis_position.x == 0 && ellipsis_position.y == 0);
  OK(textra_layout_drawer_draw_region(drawer, region));
  CHECK(has_pixels(pixels, kBytes));
  CHECK(drawn_objects == 1);
  OK(textra_layout_region_clear(region));
  OK(textra_text_context_reset(context));
  textra_paragraph_destroy(short_p);
  memset(pixels, 0, kBytes);

  // Once inserted, a measure-only ellipsis fails when drawing reaches it.
  OK(textra_paragraph_style_set_max_lines(style, 1));
  textra_paragraph_t* long_p = paragraph(style);
  const char* text =
      "Text Text Text Text Text Text Text Text Text Text Text "
      "Text Text Text Text Text Text Text Text Text Text";
  OK(textra_paragraph_add_text_run(long_p, NULL, text, (uint32_t)strlen(text)));
  layout(engine, long_p, region, context);
  OK(textra_layout_region_get_delegate_position(region, object,
                                                &ellipsis_position));
  CHECK(isfinite(ellipsis_position.x) && isfinite(ellipsis_position.y));
  CHECK(textra_layout_drawer_draw_region(drawer, region) ==
        TEXTRA_STATUS_UNSUPPORTED);

  // A partial logical range excludes the generated ellipsis at the line end.
  range = (textra_text_range_t){0, 1};
  OK(textra_layout_drawer_draw_line(drawer, region, 0, &range));
  CHECK(has_pixels(pixels, kBytes));
  OK(textra_layout_region_clear(region));
  OK(textra_text_context_reset(context));
  memset(pixels, 0, kBytes);

  test_nested_content(engine, drawer, target, pixels, kBytes);
  test_dynamic_metrics(engine);
  test_canvas_operations(engine, target, pixels, kBytes);
  test_signed_delegate_metrics(engine, target);
  test_region_line_cap_and_ellipsis(engine);

  textra_paragraph_destroy(long_p);
  textra_paragraph_style_destroy(style);
  textra_run_delegate_destroy(object);
  textra_layout_region_destroy(region);
  textra_text_context_destroy(context);
  textra_text_layout_destroy(engine);
  textra_layout_drawer_destroy(drawer);
  CGContextRelease(target);
  free(pixels);
}
#endif

void test_draw_regressions(void) {
  test_nested_struct_sizes();
#if defined(__APPLE__)
  test_visible_draw_resources();
#endif
  puts("C API nested option sizes and visible drawing resources passed");
}
