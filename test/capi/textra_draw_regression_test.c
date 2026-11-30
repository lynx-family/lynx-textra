// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <textra/capi/textra.h>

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
  canvas_api.version = TEXTRA_CANVAS_API_VERSION;
  canvas_api.destroy = destroy_object;
  textra_canvas_options_t canvas = {sizeof(canvas),
                                    TEXTRA_RENDERING_BACKEND_SKITY,
                                    0,
                                    &token,
                                    &canvas_api,
                                    NULL};
  textra_layout_drawer_options_t draw = {sizeof(draw), &canvas, NULL, NULL};
  textra_layout_drawer_t* drawer = NULL;
  textra_backend_typeface_api_t face_api = {0};
  face_api.struct_size = sizeof(face_api);
  face_api.version = TEXTRA_TYPEFACE_API_VERSION;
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

  canvas_api.version = TEXTRA_CANVAS_API_VERSION;
  face_api.version = TEXTRA_TYPEFACE_API_VERSION;
  // Trailing userdata is absent, even though the backing records contain it.
  canvas.struct_size = offsetof(textra_canvas_options_t, userdata);
  face.struct_size = offsetof(textra_typeface_options_t, userdata);
  canvas.userdata = face.userdata = &token;
  OK(textra_layout_drawer_create(&draw, &drawer));
  OK(textra_font_descriptor_set_typeface(descriptor, &face));
  textra_layout_drawer_destroy(drawer);
  textra_font_descriptor_destroy(descriptor);
  CHECK(destroyed == 2);

  // A header-only canvas callback table has no required drawing operations.
  // Its physically present destroy field is outside the declared prefix.
  canvas_api.struct_size = sizeof(uint32_t) * 2;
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
  textra_canvas_options_t canvas = {sizeof(canvas), 0, 0, target, NULL, NULL};
  textra_layout_drawer_options_t draw = {sizeof(draw), &canvas, NULL, NULL};
  textra_layout_drawer_t* drawer = NULL;
  // Absent optional pointers must not be read from a native options prefix.
  textra_backend_canvas_api_t ignored = {0};
  ignored.struct_size = sizeof(ignored);
  ignored.version = 99;
  canvas.callbacks = &ignored;
  canvas.struct_size = offsetof(textra_canvas_options_t, callbacks);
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
  textra_run_callbacks_t callbacks = {sizeof(callbacks), 1, measure, NULL,
                                      NULL};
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
  OK(textra_paragraph_style_set_ellipsis_delegate(style, object));
  textra_paragraph_t* short_p = paragraph(style);
  OK(textra_paragraph_add_text_run(short_p, NULL, "Text", 4));
  callbacks.draw = draw_object;
  textra_run_delegate_t* drawable = NULL;
  OK(textra_run_delegate_create(&callbacks, NULL, &drawable));
  OK(textra_paragraph_add_shape_run(short_p, NULL, drawable, TEXTRA_FALSE));
  textra_run_delegate_destroy(drawable);
  layout(engine, short_p, region, context);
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
  CHECK(textra_layout_drawer_draw_region(drawer, region) ==
        TEXTRA_STATUS_UNSUPPORTED);

  // A partial logical range excludes the generated ellipsis at the line end.
  range = (textra_text_range_t){0, 1};
  OK(textra_layout_drawer_draw_line(drawer, region, 0, &range));
  CHECK(has_pixels(pixels, kBytes));
  OK(textra_layout_region_clear(region));
  OK(textra_text_context_reset(context));
  memset(pixels, 0, kBytes);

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
