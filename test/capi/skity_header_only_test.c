// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <math.h>
#include <skity/c/skity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <textra/platform/textra_capi_skity.h>
#include <textra/platform/textra_capi_skity_coretext.h>

#define CHECK(condition)                                              \
  do {                                                                \
    if (!(condition)) {                                               \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
      abort();                                                        \
    }                                                                 \
  } while (0)
#define OK(expression) CHECK((expression) == TEXTRA_STATUS_OK)

textra_status_t skity_header_peer_initialize(
    textra_typeface_options_t* options);

static void draw_scene(textra_canvas_options_t* c, textra_typeface_options_t* f,
                       textra_typeface_t* font_face) {
  const textra_backend_canvas_api_t* a = c->callbacks;
  textra_paint_t* paint = NULL;
  textra_resolved_gradient_t gradient;
  textra_text_shadow_t shadow = {0x80000000u, 2, 2, 1.5};
  const uint32_t colors[] = {0xffff0000u, 0xff0000ffu};
  const float stops[] = {0, 1};
  uint16_t glyph;
  float x = 0, y = 0;
  void* canvas = c->native_canvas;
  void* face = (void*)f->native_font;
  OK(textra_paint_create(&paint));
  OK(textra_paint_set_fill_color(paint, 0));
  {
    skity_paint native_paint = textra_skity_impl_build_paint(paint);
    skity_vec4 color;
    CHECK(native_paint);
    skity_paint_get_fill_color(native_paint, &color);
    CHECK(color.w == 0);
    skity_paint_destroy(native_paint);
  }
  OK(textra_paint_set_fill_color(paint, 0xff123456u));
  OK(textra_paint_set_stroke_color(paint, 0xff00ff00u));
  OK(textra_paint_set_stroke_width(paint, 2));
  OK(textra_paint_set_stroke_miter(paint, 4));
  OK(textra_paint_set_text_size(paint, 24));
  memset(&gradient, 0, sizeof(gradient));
  gradient.struct_size = sizeof(gradient);
  gradient.start.x = 10;
  gradient.end.x = 100;
  gradient.center.x = gradient.center.y = 50;
  gradient.radius_x = 40;
  gradient.radius_y = 20;
  gradient.colors = colors;
  gradient.positions = stops;
  gradient.stop_count = 2;
  OK(a->clear(canvas));
  OK(a->start_paint(canvas));
  OK(a->save(canvas));
  OK(a->translate(canvas, 1, 1));
  OK(a->scale(canvas, 1, 1));
  OK(a->rotate(canvas, 0));
  OK(a->skew(canvas, 0, 0));
  OK(a->clip_rect(canvas, 0, 0, 128, 128, 1));
  OK(a->fill_rect(canvas, 0, 0, 128, 128, 0xffffffffu));
  OK(a->draw_line(canvas, 5, 5, 120, 5, paint));
  gradient.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  OK(textra_paint_set_fill_gradient(paint, &gradient));
  OK(a->draw_rect(canvas, 10, 10, 60, 30, paint));
  gradient.type = TEXTRA_GRADIENT_TYPE_RADIAL;
  OK(textra_paint_set_fill_gradient(paint, &gradient));
  OK(a->draw_oval(canvas, 65, 10, 115, 30, paint));
  gradient.type = TEXTRA_GRADIENT_TYPE_CONIC;
  gradient.start_angle = 45;
  OK(textra_paint_set_fill_gradient(paint, &gradient));
  OK(a->draw_circle(canvas, 25, 50, 15, paint));
  OK(a->draw_arc(canvas, 55, 35, 110, 65, 0, 200, 1, paint));
  OK(a->draw_round_rect(canvas, 5, 70, 55, 95, 5, paint));
  OK(a->draw_arc_to(canvas, 60, 70, 105, 70, 105, 95, 6, paint));
  {
    const textra_point_t points[] = {{5, 100}, {40, 100}, {45, 120}};
    textra_path_t path;
    memset(&path, 0, sizeof(path));
    path.struct_size = sizeof(path);
    path.kind = TEXTRA_PATH_KIND_BEZIER;
    path.points = points;
    path.point_count = 3;
    OK(a->draw_path(canvas, &path, paint));
  }
  OK(f->callbacks->unichar_to_glyph(NULL, face, 'A', 0, &glyph));
  OK(textra_paint_set_shadows(paint, &shadow, 1));
  textra_font_t* font =
      textra_font_create_with_properties(font_face, 24, TEXTRA_FALSE, 1);
  CHECK(font != NULL);
  OK(textra_paint_set_fake_bold(paint, TEXTRA_TRUE));
  OK(textra_paint_set_fake_italic(paint, TEXTRA_TRUE));
  skity_font native_font = (skity_font)textra_font_get_native_font(font);
  float original_skew = skity_font_get_skew_x(native_font);
  uint32_t original_bold = skity_font_is_embolden(native_font);
  uint32_t original_snap = skity_font_is_baseline_snap(native_font);
  OK(a->draw_glyphs(canvas, font, 1, &glyph, TEXTRA_WRITE_DIRECTION_LTR, 65,
                    120, &x, &y, paint));
  CHECK(skity_font_get_skew_x(native_font) == original_skew);
  CHECK(skity_font_is_embolden(native_font) == original_bold);
  CHECK(skity_font_is_baseline_snap(native_font) == original_snap);
  textra_font_unref(font);
  OK(a->restore(canvas));
  OK(a->end_paint(canvas));
  textra_paint_destroy(paint);
}

int main(int argc, char** argv) {
  textra_font_manager_options_t manager;
  textra_typeface_options_t face, failed_face;
  textra_canvas_options_t canvas;
  textra_font_style_t style = {400, 5, 0};
  skity_font_manager native_manager = skity_font_manager_ref_default();
  skity_typeface native_face;
  const skity_font_style native_style = {400, 5, SKITY_FONT_SLANT_UPRIGHT};
  skity_bitmap bitmap;
  skity_canvas native_canvas;
  const void* data;
  const void* native;
  void* matched = NULL;
  float advance, advances[2];
  textra_rect_t bound, bounds;
  textra_font_em_height_t em;
  textra_font_metrics_t metrics;
  uint16_t glyph, glyphs[2];
  const uint32_t chars[] = {'A', 'B'};
  uint64_t data_size;
  int32_t count;
  uint32_t units;
  size_t bytes;
  unsigned char* pixels;
  unsigned char* first;
  int userdata = 42;
  CHECK(native_manager);
  memset(&manager, 0, sizeof(manager));
  manager.struct_size = sizeof(manager);
  manager.font_manager = native_manager;
  manager.userdata = &userdata;
  OK(textra_skity_font_manager_callbacks_initialize(&manager));
  CHECK(manager.userdata == &userdata);
  CHECK(textra_skity_font_manager_callbacks_initialize(&manager) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  OK(manager.manager_callbacks->count_families(NULL, manager.font_manager,
                                               &count));
  CHECK(count > 0);
  OK(manager.manager_callbacks->match_family_style(NULL, manager.font_manager,
                                                   NULL, &style, &matched));
  CHECK(matched);
  manager.typeface_callbacks->destroy(NULL, matched);
  native_face =
      skity_font_manager_get_default_typeface(native_manager, native_style);
  CHECK(native_face);
  memset(&face, 0, sizeof(face));
  face.struct_size = sizeof(face);
  face.native_font = native_face;
  face.userdata = &userdata;
  OK(skity_header_peer_initialize(&face));
  CHECK(face.userdata == &userdata);
  skity_typeface_destroy(native_face);
  failed_face = face;
  CHECK(textra_skity_typeface_callbacks_initialize(&face) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(memcmp(&failed_face, &face, sizeof(face)) == 0);
  OK(face.callbacks->unichar_to_glyph(NULL, (void*)face.native_font, 'A', 0,
                                      &glyph));
  CHECK(glyph);
  OK(face.callbacks->unichars_to_glyphs(NULL, (void*)face.native_font, chars, 2,
                                        glyphs));
  CHECK(glyphs[0] == glyph && glyphs[1]);
  textra_typeface_t* font_face = NULL;
  textra_font_manager_t* resource_manager =
      textra_font_manager_create_callback_resource(
          manager.manager_callbacks, manager.typeface_callbacks,
          manager.userdata, manager.font_manager, face.backend);
  CHECK(resource_manager);
  OK(face.callbacks->get_native_font(face.userdata, (void*)face.native_font,
                                     &native));
  font_face =
      textra_font_manager_get_typeface_from_native(resource_manager, native);
  CHECK(font_face);
  textra_font_t* measured_font = textra_font_create(font_face, 24);
  CHECK(measured_font);
  OK(face.callbacks->font_callbacks.horizontal_advance(
      face.userdata, measured_font, glyph, &advance));
  OK(face.callbacks->font_callbacks.horizontal_advances(
      face.userdata, measured_font, glyphs, 2, advances));
  CHECK(advance > 0 && advance == advances[0]);
  OK(face.callbacks->font_callbacks.width_bound(face.userdata, measured_font,
                                                glyph, &bound));
  OK(face.callbacks->font_callbacks.width_bounds(face.userdata, measured_font,
                                                 glyphs, 2, &bounds));
  CHECK(bound.right > 0 && bounds.right > bounds.left);
  {
    skity_rect native_bounds;
    skity_font_get_bounds(
        (skity_font)textra_font_get_native_font(measured_font), &glyph, 1,
        &native_bounds);
    CHECK(bound.left == native_bounds.left && bound.top == native_bounds.top);
    CHECK(bound.right == native_bounds.right &&
          bound.bottom == native_bounds.bottom);
  }

  OK(face.callbacks->units_per_em(NULL, (void*)face.native_font, &units));
  CHECK(units > 0);
  OK(face.callbacks->font_callbacks.get_metrics(face.userdata, measured_font,
                                                &metrics));
  OK(face.callbacks->font_callbacks.em_height(face.userdata, measured_font,
                                              &em));
  CHECK(fabsf(em.ascent + em.descent - 24) < 0.001f);
  {
    textra_bool_t supported = TEXTRA_FALSE;
    uint8_t head[4] = {0};
    uint64_t table_size = 0, copied = 0;
    OK(face.callbacks->supports_table_access(NULL, (void*)face.native_font,
                                             &supported));
    CHECK(supported);
    OK(face.callbacks->get_table_data(NULL, (void*)face.native_font,
                                      0x68656164u, 0, 0, NULL, &table_size));
    CHECK(table_size >= sizeof(head));
    OK(face.callbacks->get_table_data(NULL, (void*)face.native_font,
                                      0x68656164u, 0, sizeof(head), head,
                                      &copied));
    CHECK(copied == sizeof(head));
    CHECK(head[0] == 0 && head[1] == 1); /* head.version = 1.0 */
    /* Per-table reads must leave the optional whole-font copy unmaterialized.
     */
    CHECK(((textra_skity_impl_typeface_t*)face.native_font)->data == NULL);
  }
  OK(face.callbacks->font_data(NULL, (void*)face.native_font, &data));
  OK(face.callbacks->font_data_size(NULL, (void*)face.native_font, &data_size));
  CHECK(data && data_size);
  OK(face.callbacks->get_native_font(NULL, (void*)face.native_font, &native));
  CHECK(native);
  bitmap = skity_bitmap_create(128, 128, SKITY_ALPHA_TYPE_PREMUL,
                               SKITY_COLOR_TYPE_RGBA);
  CHECK(bitmap);
  native_canvas = skity_canvas_make_software_canvas(bitmap);
  CHECK(native_canvas);
  memset(&canvas, 0, sizeof(canvas));
  canvas.struct_size = sizeof(canvas);
  canvas.native_canvas = native_canvas;
  OK(textra_skity_canvas_callbacks_initialize(&canvas));
  draw_scene(&canvas, &face, font_face);
  bytes = (size_t)skity_bitmap_get_row_bytes(bitmap) *
          skity_bitmap_get_height(bitmap);
  pixels = (unsigned char*)skity_bitmap_get_pixels(bitmap);
  first = (unsigned char*)malloc(bytes);
  CHECK(first);
  memcpy(first, pixels, bytes);
  draw_scene(&canvas, &face, font_face);
  CHECK(memcmp(first, pixels, bytes) == 0);
  if (argc == 2) {
    FILE* output = fopen(argv[1], "wb");
    CHECK(output);
    CHECK(fwrite(pixels, 1, bytes, output) == bytes);
    CHECK(fclose(output) == 0);
  }
  free(first);
  canvas.callbacks->destroy(native_canvas);
  skity_canvas_draw_color(native_canvas, 0xff00ff00u, SKITY_BLEND_MODE_SRC);
  CHECK(pixels[1] == 255 && pixels[3] == 255);
  OK(textra_skity_coretext_canvas_callbacks_initialize(&canvas));
  CHECK(canvas.backend == TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT);
  textra_font_unref(measured_font);
  textra_typeface_unref(font_face);
  face.callbacks->destroy(face.userdata, (void*)face.native_font);
  textra_font_manager_destroy(resource_manager);
  CHECK(skity_font_manager_count_families(native_manager) == count);
  memset(&manager, 0, sizeof(manager));
  manager.struct_size = sizeof(manager);
  manager.font_manager = native_manager;
  OK(textra_skity_font_manager_callbacks_initialize(&manager));
  manager.manager_callbacks->destroy(NULL, manager.font_manager);
  memset(&manager, 0, sizeof(manager));
  manager.struct_size = sizeof(manager);
  OK(textra_skity_font_manager_callbacks_initialize(&manager));
  manager.manager_callbacks->destroy(NULL, manager.font_manager);
  skity_font_manager_destroy(native_manager);
  skity_canvas_destroy(native_canvas);
  skity_bitmap_destroy(bitmap);
  puts("PASS: C header-only multi-TU ownership, metrics and repeated drawing");
  return 0;
}
