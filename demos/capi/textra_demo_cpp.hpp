// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
#ifndef DEMOS_CAPI_TEXTRA_DEMO_CPP_HPP_
#define DEMOS_CAPI_TEXTRA_DEMO_CPP_HPP_

#include <textra/textra.h>

#include <cmath>
#include <cstring>
#include <memory>

#include "textra_demo.h"

namespace textra_demo {
// Independent C++ client of the public C API, used to compare the C demo.
inline bool RenderCpp(textra_rendering_backend_t backend,
                      textra_canvas_t* canvas, uint32_t sample_index,
                      float width, float height, textra_demo_metrics_t* metrics,
                      bool rounded = false, float font_size = 24,
                      const textra_typeface_options_t* face = nullptr) {
  textra_text_layout_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = backend;
  textra_text_layout_t* raw_engine = nullptr;
  if (textra_text_layout_create(&options, &raw_engine)) return false;
  std::unique_ptr<textra_text_layout_t, decltype(&textra_text_layout_destroy)>
      engine(raw_engine, textra_text_layout_destroy);
  const auto& sample = textra_demo_cases[sample_index];
  textra_paragraph_options_t paragraph_options{};
  paragraph_options.struct_size = sizeof(paragraph_options);
  paragraph_options.type = sample.single_line
                               ? TEXTRA_PARAGRAPH_TYPE_SINGLE_LINE
                               : TEXTRA_PARAGRAPH_TYPE_GENERAL;
  textra_paragraph_t* raw_paragraph = nullptr;
  if (textra_paragraph_create(&paragraph_options, &raw_paragraph)) return false;
  std::unique_ptr<textra_paragraph_t, decltype(&textra_paragraph_destroy)>
      paragraph(raw_paragraph, textra_paragraph_destroy);
  textra_style_t* raw_style = nullptr;
  if (textra_style_create(&raw_style)) return false;
  std::unique_ptr<textra_style_t, decltype(&textra_style_destroy)> style(
      raw_style, textra_style_destroy);
  if (face) {
    textra_font_descriptor_t* descriptor = nullptr;
    if (textra_font_descriptor_create(&descriptor)) return false;
    const auto status = textra_font_descriptor_set_typeface(descriptor, face);
    const auto style_status =
        status ? status
               : textra_style_set_font_descriptor(raw_style, descriptor);
    textra_font_descriptor_destroy(descriptor);
    if (style_status) return false;
  }
  if (textra_style_set_text_size(raw_style, font_size) ||
      textra_style_set_foreground_color(raw_style, 0xff203040) ||
      textra_style_set_bold(raw_style, sample.bold) ||
      textra_style_set_italic(raw_style, sample.italic) ||
      textra_paragraph_add_text_run(raw_paragraph, raw_style, sample.text,
                                    static_cast<uint32_t>(strlen(sample.text))))
    return false;
  textra_text_context_t* raw_context = nullptr;
  if (textra_text_context_create(&raw_context)) return false;
  std::unique_ptr<textra_text_context_t, decltype(&textra_text_context_destroy)>
      context(raw_context, textra_text_context_destroy);
  if (textra_text_context_set_feature(
          raw_context, TEXTRA_FEATURE_ANDROID_METRICS_ROUND, rounded))
    return false;
  textra_layout_drawer_options_t draw{};
  draw.struct_size = sizeof(draw);
  draw.canvas = canvas;
  textra_layout_drawer_t* raw_drawer = nullptr;
  if (textra_layout_drawer_create(&draw, &raw_drawer)) return false;
  std::unique_ptr<textra_layout_drawer_t,
                  decltype(&textra_layout_drawer_destroy)>
      drawer(raw_drawer, textra_layout_drawer_destroy);
  if (sample.single_line) {
    textra_paragraph_metrics_t m{};
    m.struct_size = sizeof(m);
    if (textra_text_layout_layout_single_line(raw_engine, raw_paragraph,
                                              raw_context) ||
        textra_paragraph_get_metrics(raw_paragraph, &m))
      return false;
    *metrics = {m.width, m.height, 1};
    return !textra_layout_drawer_draw_single_line(raw_drawer, raw_paragraph, 0,
                                                  0);
  }
  textra_layout_region_options_t region_options{};
  region_options.struct_size = sizeof(region_options);
  region_options.width = width;
  region_options.height = height;
  region_options.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  region_options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  textra_layout_region_t* raw_region = nullptr;
  if (textra_layout_region_create(&region_options, &raw_region)) return false;
  std::unique_ptr<textra_layout_region_t,
                  decltype(&textra_layout_region_destroy)>
      region(raw_region, textra_layout_region_destroy);
  textra_layout_flow_t flow;
  textra_layout_region_metrics_t m{};
  m.struct_size = sizeof(m);
  if (textra_text_layout_layout(raw_engine, raw_paragraph, raw_region,
                                raw_context, &flow) ||
      flow != TEXTRA_LAYOUT_FLOW_NORMAL ||
      textra_layout_region_get_metrics(raw_region, &m))
    return false;
  *metrics = {m.width, m.height, m.line_count};
  return !textra_layout_drawer_draw_region(raw_drawer, raw_region);
}
inline bool EqualMetrics(const textra_demo_metrics_t& a,
                         const textra_demo_metrics_t& b) {
  return a.lines == b.lines && std::abs(a.width - b.width) < 0.001f &&
         std::abs(a.height - b.height) < 0.001f;
}
}  // namespace textra_demo
#endif  // DEMOS_CAPI_TEXTRA_DEMO_CPP_HPP_
