// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_PORTS_NATIVE_NATIVE_HELPERS_H_
#define SRC_PORTS_NATIVE_NATIVE_HELPERS_H_
#include <textra/textra_platform.h>
TEXTRA_EXTERN_C_BEGIN
textra_font_manager_t* NativeAndroidFontManager(void);
textra_canvas_t NativeAndroidCanvas(void* target,
                                    textra_font_manager_t* manager);
textra_typeface_t* NativeAndroidTypeface(const void* font,
                                         textra_font_manager_t* manager);
textra_font_manager_t* NativeIOSFontManager(void);
textra_canvas_t NativeIOSCanvas(void* target, textra_font_manager_t* manager);
textra_typeface_t* NativeIOSTypeface(const void* font,
                                     textra_font_manager_t* manager);
textra_font_manager_t* NativeMacOSFontManager(void);
textra_canvas_t NativeMacOSCanvas(void* target, textra_font_manager_t* manager);
textra_typeface_t* NativeMacOSTypeface(const void* font,
                                       textra_font_manager_t* manager);
textra_font_manager_t* NativeOHOSFontManager(void);
textra_canvas_t NativeOHOSCanvas(void* target, textra_font_manager_t* manager);
textra_typeface_t* NativeOHOSTypeface(const void* font,
                                      textra_font_manager_t* manager);
textra_font_manager_t* NativeLVGLFontManager(void);
textra_canvas_t NativeLVGLCanvas(void* target, textra_font_manager_t* manager);
textra_typeface_t* NativeLVGLTypeface(const void* font,
                                      textra_font_manager_t* manager);
TEXTRA_EXTERN_C_END
#endif  // SRC_PORTS_NATIVE_NATIVE_HELPERS_H_
