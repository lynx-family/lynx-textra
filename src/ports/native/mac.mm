// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#import <AppKit/AppKit.h>

#include "src/textlayout/backend_resources.h"
#include "src/ports/native/ios/ios_font_manager.h"
#include "src/ports/native/mac/mac_canvas_base.h"
#include "src/ports/native/native_helpers.h"
using namespace ttoffice::tttext;
textra_font_manager_t* NativeMacOSFontManager(void) {
  return coretext_manager::Create(RenderingBackend::kMacOS);
}
textra_canvas_t NativeMacOSCanvas(void* target, textra_font_manager_t*) {
  return cg_canvas::MakeCanvas(static_cast<CGContextRef>(target));
}
textra_typeface_t* NativeMacOSTypeface(const void* font,
                                       textra_font_manager_t* manager) {
  return textra_font_manager_get_typeface_from_native(manager, font);
}
