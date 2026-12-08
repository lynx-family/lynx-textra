// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#import <UIKit/UIKit.h>

#include "src/textlayout/backend_resources.h"
#include "src/ports/native/ios/ios_canvas_base.h"
#include "src/ports/native/ios/ios_font_manager.h"
#include "src/ports/native/native_helpers.h"
using namespace ttoffice::tttext;
textra_font_manager_t* NativeIOSFontManager(void) {
  return coretext_manager::Create(RenderingBackend::kIOS);
}
textra_canvas_t NativeIOSCanvas(void* target, textra_font_manager_t*) {
  return cg_canvas::MakeCanvas(static_cast<CGContextRef>(target));
}
textra_typeface_t* NativeIOSTypeface(const void* font,
                                     textra_font_manager_t* manager) {
  return textra_font_manager_get_typeface_from_native(manager, font);
}
