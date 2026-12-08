// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "demos/darwin/macos/ttreaderdemo/TTReaderDemo.h"

#include <memory>

#include "demos/darwin/macos/skia_app_demo/SkiaAdaptor.h"
#include "demos/darwin/macos/ttreaderdemo/paragraph_test.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPicture.h"
#include "include/core/SkPictureRecorder.h"
#include "include/core/SkStream.h"
#include "include/encode/SkEncoder.h"
#include "include/encode/SkPngEncoder.h"

int MainWork(const char* path, const char* password, const char* output,
             int width, int height, uint32_t test_id, bool count = false) {
  SkPictureRecorder recoder;
  auto recorder_canvas = recoder.beginRecording(width, height);
  textra_canvas_t record{};
  record.struct_size = sizeof(record);
  record.native_canvas = recorder_canvas;
  if (textra_skia_canvas_callbacks_initialize(&record)) return -1;
  textra_font_manager_options_t manager{};
  manager.struct_size = sizeof(manager);
  manager.font_manager = skia_font_mgr.get();
  if (textra_skia_font_manager_callbacks_initialize(&manager)) return -1;
  textra_text_layout_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_SKIA;
  options.default_font_manager = &manager;
  {
    ParagraphTest paragraph_test(options);
    paragraph_test.TestWithId(&record, width, test_id);
  }
  textra_text_layout_clear_shape_cache();
  manager.manager_callbacks->destroy(manager.userdata, manager.font_manager);
  auto skpicture = recoder.finishRecordingAsPicture();
  SkBitmap bitmap;
  SkImageInfo imageInfo =
      SkImageInfo::Make(width, height, SkColorType::kRGBA_8888_SkColorType,
                        kUnpremul_SkAlphaType);
  if (!bitmap.tryAllocPixels(imageInfo)) return -1;
  SkCanvas canvas(bitmap);
  canvas.drawPicture(skpicture);
  SkFILEWStream dst("layout.png");
  auto ret = SkPngEncoder::Encode(&dst, bitmap.pixmap(), {});
  return ret;
}
void printUsage() {
  printf(
      "usage: TTReaderDemo <file> [options]\n"
      "\t-p <password>\t\t\t\tpassword of the file\n"
      "\t-o <dir>\t\t\t\t\tspecify the EXISTING dump folder\n"
      "\t-w <width>\t\t\t\t\twidth of output images\n"
      "\t-h <height>\t\t\t\t\theight of output images\n"
      "\t-c\t\t\t\t\t\tshow count of pages\n");
}
int main(int argc, char* argv[]) {
  /* Default values */
  const char* output = ".";
  const char* pwd = "";
  int width = 1920;
  int height = 1200;
  uint32_t test_id = 0;
  bool count = false;

  for (int i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "-o") == 0) {
      /* *
       * The output path requires to be resolved already,
       * i.e. no relative ".."
       * */
      output = argv[++i];
    } else if (strcmp(argv[i], "-p") == 0) {
      pwd = argv[++i];
    } else if (strcmp(argv[i], "-w") == 0) {
      width = atoi(argv[++i]);
    } else if (strcmp(argv[i], "-h") == 0) {
      height = atoi(argv[++i]);
    } else if (strcmp(argv[i], "-c") == 0) {
      count = true;
    } else if (strcmp(argv[i], "-t") == 0) {
      test_id = atoi(argv[++i]);
    } else if (strcmp(argv[i], "--help") == 0) {
      printUsage();
      return 0;
    } else {
      printf("Unknown parameter: %s\n", argv[i]);
      return -1;
    }
  }
  int c = MainWork(argv[1], pwd, output, width, height, test_id, count);
  return count ? c : 0;
}
