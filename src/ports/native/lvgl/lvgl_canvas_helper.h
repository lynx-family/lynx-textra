// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#pragma once
#include <vector>
#include <lvgl/src/draw/lv_draw.h>
#include <lvgl/src/misc/lv_matrix.h>
#include "src/textlayout/backend_resources.h"
namespace ttoffice {
namespace tttext {
namespace lvgl_canvas {
struct State {
  lv_layer_t* layer_ = nullptr;
  lv_matrix_t current_;
  std::vector<lv_matrix_t> stack_;
  std::vector<lv_area_t> clip_stack_;
};
Canvas MakeCanvas(lv_layer_t*);
}  // namespace lvgl_canvas
}  // namespace tttext
}  // namespace ttoffice
