// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include "src/textlayout/backend_resources.h"
#include "src/ports/native/ark_graphics/ag_canvas_helper.h"
#include "src/ports/native/ark_graphics/ag_font_manager.h"
#include "src/ports/native/native_helpers.h"
using namespace ttoffice::tttext;
textra_font_manager_t* NativeOHOSFontManager(void) {
  return ag_manager::Create();
}
textra_canvas_t NativeOHOSCanvas(void* target, textra_font_manager_t*) {
  return ag_canvas::MakeCanvas(target);
}
textra_typeface_t* NativeOHOSTypeface(const void* font,
                                      textra_font_manager_t* manager) {
  return textra_font_manager_get_typeface_from_native(manager, font);
}
