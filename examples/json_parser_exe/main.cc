// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <skity/c/skity.h>
#include <textra/platform/textra_capi_skity.h>

#include <cmath>
#include <fstream>
#include <iostream>
#include <skity/graphic/bitmap.hpp>
#include <skity/hpp/skity_bridge.hpp>
#include <skity/render/canvas.hpp>
#include <sstream>
#include <string>

#include "demos/darwin/macos/skity_png.h"
#include "examples/json_parser/json_parser.h"

using namespace ttoffice::tttext;

// Read file content into a string
std::string ReadFile(const char* file_path) {
  std::ifstream file(file_path);
  if (!file.is_open()) {
    throw std::runtime_error("Failed to open file: " + std::string(file_path));
  }
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

/**
 * A CLI executable that generates a PNG file from an input JSON file.
 *
 * This program takes a JSON file path as input, parses the JSON into TTText
 * objects (paragraphs, layout regions, context), performs text layout, and
 * renders the layout to a PNG file.
 *
 * See ./specification.json for details on how to write the input JSON file,
 * including allowed fields, types, values, and whether each field is required
 * or optional.
 *
 * Usage: ./program <json_file_path>
 * Output: <json_file_name>.png
 */
int main(int argc, char* argv[]) {
  if (argc != 2) {
    std::cerr << "Usage: " << argv[0] << " <json_file_path>" << std::endl;
    return 1;
  }

  const char* file_path = argv[1];

  // Read file content
  std::string json_content = ReadFile(file_path);

  // Parse JSON string into TTText C++ objects
  std::unique_ptr<JsonDocumentContent> parsed_text =
      ParseJsonStringIntoTTTextObject(json_content);
  auto& debug_settings = parsed_text->debug_settings_;

  // Create font collection and perform layout
  textra_font_manager_options_t manager{};
  manager.struct_size = sizeof(manager);
  if (textra_skity_font_manager_callbacks_initialize(&manager)) return 2;
  textra_text_layout_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_SKITY;
  options.default_font_manager = &manager;
  auto region = LayoutJsonDocument(parsed_text.get(), options);

  std::string file_path_str(file_path);
  std::string base_name =
      file_path_str.substr(file_path_str.find_last_of("/\\") + 1);
  base_name = base_name.substr(0, base_name.find_last_of('.'));
  std::string output_file = base_name + ".png";

  textra_layout_region_metrics_t metrics{};
  metrics.struct_size = sizeof(metrics);
  if (textra_layout_region_get_metrics(region.get(), &metrics)) return 3;
  float bitmap_width = metrics.width;
  float bitmap_height = metrics.height;
  if (!parsed_text->layout_regions_.empty()) {
    const auto& config = parsed_text->layout_regions_.front();
    if (config.width_mode == TEXTRA_LAYOUT_MODE_DEFINITE)
      bitmap_width = config.width;
    if (config.height_mode == TEXTRA_LAYOUT_MODE_DEFINITE)
      bitmap_height = config.height;
  }
  bitmap_width = std::max(1.f, std::ceil(bitmap_width));
  bitmap_height = std::max(1.f, std::ceil(bitmap_height));
  // Create Bitmap canvas
  skity::Bitmap bitmap(bitmap_width, bitmap_height,
                       skity::AlphaType::kPremul_AlphaType,
                       skity::ColorType::kRGBA);

  std::shared_ptr<skity::Canvas> canvas =
      skity::Canvas::MakeSoftwareCanvas(&bitmap);
  canvas->DrawColor(skity::Color_WHITE);
  textra_canvas_t canvas_helper{};
  canvas_helper.struct_size = sizeof(canvas_helper);
  canvas_helper.native_canvas = skity_canvas_from_native(canvas.get());
  if (textra_skity_canvas_callbacks_initialize(&canvas_helper)) return 4;
  textra_layout_drawer_options_t draw{};
  draw.struct_size = sizeof(draw);
  draw.canvas = &canvas_helper;
  textra_layout_drawer_t* drawer = nullptr;
  if (textra_layout_drawer_create(&draw, &drawer)) return 4;
  auto status = textra_layout_drawer_draw_region(drawer, region.get());
  textra_layout_drawer_destroy(drawer);
  if (status) return 4;
  if (debug_settings.draw_line_rectangle_) {
    textra_paint_t* paint = nullptr;
    textra_paint_create(&paint);
    textra_paint_set_stroke_color(paint, TEXTRA_COLOR_RED);
    for (uint32_t i = 0; i < metrics.line_count; ++i) {
      textra_text_line_metrics_t line{};
      textra_text_line_get_metrics(region.get(), i, &line);
      const auto& r = line.bounds;
      canvas_helper.callbacks->draw_rect(canvas_helper.native_canvas, r.left,
                                         r.top, r.right, r.bottom, paint);
    }
    textra_paint_destroy(paint);
  }
  canvas_helper.callbacks->destroy(canvas_helper.native_canvas);
  // Save as PNG file
  if (!textra_demo::WriteSkityPng(bitmap, output_file.c_str())) {
    throw std::runtime_error("Failed to write PNG: " + output_file);
  }
  std::cout << "Output file: '" << output_file << "'" << std::endl;
}
