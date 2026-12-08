// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <include/core/SkBitmap.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkFontMgr.h>
#include <include/core/SkStream.h>
#include <include/encode/SkPngEncoder.h>
#include <include/ports/SkFontMgr_empty.h>
#include <textra/platform/textra_capi_skia.h>
#include <textra/textra.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

// Exercise the prebuilt C++ ABI through Textra's font and painter wrappers.
int main(int argc, char** argv) {
  if (argc != 3) return 1;
  auto manager = SkFontMgr_New_Custom_Empty();
  if (!manager) return 2;
  auto native = manager->makeFromFile(argv[1]);
  if (!native) return 3;
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  options.font_manager = manager.get();
  if (textra_skia_font_manager_callbacks_initialize(&options)) return 4;
  auto* resource = textra_font_manager_create_callback_resource(
      options.manager_callbacks, options.typeface_callbacks, options.userdata,
      options.font_manager, TEXTRA_RENDERING_BACKEND_SKIA);
  if (!resource) return 4;
  std::unique_ptr<textra_font_manager_t, decltype(&textra_font_manager_destroy)>
      resource_owner(resource, textra_font_manager_destroy);
  auto* raw =
      textra_font_manager_get_typeface_from_native(resource, native.get());
  if (!raw) return 4;
  std::unique_ptr<textra_typeface_t, decltype(&textra_typeface_unref)> face(
      raw, textra_typeface_unref);
  uint16_t glyph = native->unicharToGlyph('A');
  native.reset();
  auto* font = textra_font_create(face.get(), 24);
  std::unique_ptr<textra_font_t, decltype(&textra_font_unref)> font_owner(
      font, textra_font_unref);
  float advance = 0;
  if (!font || !glyph ||
      options.typeface_callbacks->font_callbacks.horizontal_advance(
          options.userdata, font, glyph, &advance) ||
      advance <= 0)
    return 4;
  SkBitmap bitmap;
  if (!bitmap.tryAllocPixels(SkImageInfo::MakeN32Premul(128, 64))) return 5;
  SkCanvas canvas(bitmap);
  textra_canvas_t helper{};
  helper.struct_size = sizeof(helper);
  helper.native_canvas = &canvas;
  if (textra_skia_canvas_callbacks_initialize(&helper)) return 5;
  textra_paint_t* raw_paint = nullptr;
  if (textra_paint_create(&raw_paint)) return 5;
  std::unique_ptr<textra_paint_t, decltype(&textra_paint_destroy)> paint(
      raw_paint, textra_paint_destroy);
  textra_paint_set_text_size(paint.get(), 24);
  textra_paint_set_fill_color(paint.get(), TEXTRA_COLOR_BLACK);
  const auto bytes = bitmap.computeByteSize();
  std::vector<unsigned char> first(bytes);
  for (int pass = 0; pass < 2; ++pass) {
    canvas.clear(SK_ColorWHITE);
    float x = 0, y = 0;
    if (helper.callbacks->draw_glyphs(helper.native_canvas, font, 1, &glyph,
                                      TEXTRA_WRITE_DIRECTION_LTR, 4, 32, &x, &y,
                                      paint.get()))
      return 6;
    if (!pass) {
      bool ink = false;
      for (int row = 0; row < bitmap.height(); ++row)
        for (int column = 0; column < bitmap.width(); ++column)
          ink |= bitmap.getColor(column, row) != SK_ColorWHITE;
      if (!ink) return 6;
      std::memcpy(first.data(), bitmap.getPixels(), bytes);
    } else if (std::memcmp(first.data(), bitmap.getPixels(), bytes)) {
      return 7;
    }
  }
  SkFILEWStream output(argv[2]);
  if (!SkPngEncoder::Encode(&output, bitmap.pixmap(), {})) return 8;
  std::puts(
      "PASS: prebuilt Skia font lifetime, metrics, repeated Textra draws and "
      "PNG encoding");
  return 0;
}
