// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <include/core/SkBitmap.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkFontMgr.h>
#include <include/core/SkTypeface.h>
#include <include/ports/SkFontMgr_empty.h>
#include <textra/platform/textra_capi_skia.h>

#include <cstdio>
#include <cstring>
#include <vector>

textra_status_t InitializeSkiaCanvasInPeer(textra_canvas_options_t* options);
textra_status_t InitializeSkiaTypefaceInPeer(
    textra_typeface_options_t* options);

#define CHECK(condition)                                      \
  do {                                                        \
    if (!(condition)) {                                       \
      std::fprintf(stderr, "%d: %s\n", __LINE__, #condition); \
      return 1;                                               \
    }                                                         \
  } while (0)

int main(int argc, char** argv) {
  CHECK(argc == 2);
  auto manager = SkFontMgr_New_Custom_Empty();
  CHECK(manager && manager->unique());
  textra_font_manager_options_t manager_options{};
  manager_options.struct_size = sizeof(manager_options);
  manager_options.font_manager = manager.get();
  CHECK(textra_skia_font_manager_callbacks_initialize(&manager_options) == 0);
  CHECK(!manager->unique());
  auto native_face = manager->makeFromFile(argv[1]);
  CHECK(native_face);
  textra_typeface_options_t face{};
  face.struct_size = sizeof(face);
  face.native_font = native_face.get();
  CHECK(InitializeSkiaTypefaceInPeer(&face) == 0);
  native_face.reset();
  void* typeface = const_cast<void*>(face.native_font);
  uint16_t glyph = 0;
  float advance = 0;
  CHECK(face.callbacks->unichar_to_glyph(nullptr, typeface, 'H', 0, &glyph) ==
        0);
  CHECK(glyph);
  auto* resource_manager = textra_font_manager_create_callback_resource(
      manager_options.manager_callbacks, manager_options.typeface_callbacks,
      manager_options.userdata, manager_options.font_manager, face.backend);
  CHECK(resource_manager);
  const void* native_token = nullptr;
  CHECK(face.callbacks->get_native_font(face.userdata, typeface,
                                        &native_token) == TEXTRA_STATUS_OK);
  auto* font_face = textra_font_manager_get_typeface_from_native(
      resource_manager, native_token);
  CHECK(font_face);
  auto* font = textra_font_create(font_face, 32);
  CHECK(font);
  CHECK(face.callbacks->font_callbacks.horizontal_advance(
            face.userdata, font, glyph, &advance) == 0);
  CHECK(advance > 0);
  SkBitmap bitmap;
  CHECK(bitmap.tryAllocPixels(SkImageInfo::MakeN32Premul(128, 64)));
  SkCanvas canvas(bitmap);
  textra_canvas_options_t canvas_options{};
  canvas_options.struct_size = sizeof(canvas_options);
  canvas_options.native_canvas = &canvas;
  CHECK(InitializeSkiaCanvasInPeer(&canvas_options) == 0);
  textra_paint_t* paint = nullptr;
  CHECK(textra_paint_create(&paint) == TEXTRA_STATUS_OK);
  CHECK(textra_paint_set_fill_color(paint, 0) == TEXTRA_STATUS_OK);
  CHECK(textra_native::skia_backend::Paint(paint).getAlpha() == 0);
  CHECK(textra_paint_set_fill_color(paint, 0xff202020) == TEXTRA_STATUS_OK);
  CHECK(textra_paint_set_text_size(paint, 24) == TEXTRA_STATUS_OK);
  CHECK(textra_paint_set_fake_bold(paint, TEXTRA_TRUE) == TEXTRA_STATUS_OK);
  CHECK(textra_paint_set_fake_italic(paint, TEXTRA_TRUE) == TEXTRA_STATUS_OK);
  CHECK(textra_paint_set_stroke_miter(paint, 4) == TEXTRA_STATUS_OK);
  std::vector<unsigned char> first(bitmap.computeByteSize());
  float x = 0, y = 0;
  for (int pass = 0; pass < 2; ++pass) {
    canvas.clear(SK_ColorWHITE);
    CHECK(canvas_options.callbacks->draw_glyphs(&canvas, font, 1, &glyph,
                                                TEXTRA_WRITE_DIRECTION_LTR, 10,
                                                45, &x, &y, paint) == 0);
    if (!pass) {
      bool ink = false;
      for (int row = 0; row < bitmap.height(); ++row)
        for (int column = 0; column < bitmap.width(); ++column)
          ink |= bitmap.getColor(column, row) != SK_ColorWHITE;
      CHECK(ink);
      std::memcpy(first.data(), bitmap.getPixels(), first.size());
    } else {
      CHECK(std::memcmp(first.data(), bitmap.getPixels(), first.size()) == 0);
    }
    canvas_options.callbacks->destroy(&canvas);
  }
  textra_paint_destroy(paint);
  textra_font_unref(font);
  textra_typeface_unref(font_face);
  // Initialization owns one provider reference; imported font resources own
  // their separate references and were released above.
  face.callbacks->destroy(face.userdata, typeface);
  textra_font_manager_destroy(resource_manager);
  CHECK(manager->unique());
  std::puts(
      "PASS: Skia header-only multi-TU ownership, metrics and repeated draws");
  return 0;
}
