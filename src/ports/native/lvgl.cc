// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <atomic>

#include "src/textlayout/backend_resources.h"
#include "src/ports/native/lvgl/lvgl_canvas_helper.h"
#include "src/ports/native/lvgl/lvgl_font_manager.h"
#include "src/ports/native/lvgl/lvgl_typeface.h"
#include "src/ports/native/native_helpers.h"

using namespace ttoffice::tttext;
textra_font_manager_t* NativeLVGLFontManager(void) {
  return lvgl_manager::Create();
}
textra_canvas_t NativeLVGLCanvas(void* target, textra_font_manager_t*) {
  return lvgl_canvas::MakeCanvas(static_cast<lv_layer_t*>(target));
}
textra_typeface_t* NativeLVGLTypeface(const void* font,
                                      textra_font_manager_t* manager) {
  return textra_font_manager_get_typeface_from_native(manager, font);
}
