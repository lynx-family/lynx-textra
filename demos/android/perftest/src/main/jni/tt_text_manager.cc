// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "tt_text_manager.h"

#include <cstring>

TTTextManager::TTTextManager() {
  textra_text_layout_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_ANDROID;
  textra_text_layout_create(&options, &layout_);
  textra_text_context_create(&context_);
}
TTTextManager::~TTTextManager() {
  textra_layout_region_destroy(region_);
  textra_text_context_destroy(context_);
  textra_paragraph_destroy(paragraph);
  textra_text_layout_destroy(layout_);
}
void TTTextManager::CreateParagraph() {
  textra_layout_region_destroy(region_);
  region_ = nullptr;
  textra_text_context_reset(context_);
  textra_paragraph_destroy(paragraph);
  textra_paragraph_options_t options{};
  options.struct_size = sizeof(options);
  textra_paragraph_create(&options, &paragraph);
  textra_paragraph_style_t* style = nullptr;
  textra_paragraph_style_create(&style);
  textra_paragraph_style_set_horizontal_alignment(
      style, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  textra_paragraph_set_paragraph_style(paragraph, style);
  textra_paragraph_style_destroy(style);
}
void TTTextManager::AddText(const char* content, float font_size,
                            uint32_t color) {
  textra_style_t* style = nullptr;
  textra_style_create(&style);
  textra_style_set_text_size(style, font_size);
  textra_style_set_foreground_color(style, color);
  textra_paragraph_add_text_run(paragraph, style, content,
                                static_cast<uint32_t>(std::strlen(content)));
  textra_style_destroy(style);
}
textra_layout_region_t* TTTextManager::LayoutContent(float height) {
  textra_text_context_reset(context_);
  textra_layout_region_destroy(region_);
  region_ = nullptr;
  textra_layout_region_options_t options{};
  options.struct_size = sizeof(options);
  options.width = 500;
  options.height = height;
  options.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  options.height_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
  textra_layout_region_create(&options, &region_);
  textra_layout_flow_t flow;
  textra_text_layout_layout(layout_, paragraph, region_, context_, &flow);
  return region_;
}
