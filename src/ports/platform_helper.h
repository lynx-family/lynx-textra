// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef SRC_PORTS_PLATFORM_HELPER_H_
#define SRC_PORTS_PLATFORM_HELPER_H_

#include <textra/textra_platform.h>

#include "src/capi/textra_platform_internal.h"

TEXTRA_EXTERN_C_BEGIN
int IsCallbackBackend(textra_rendering_backend_t backend);
int IsRenderingBackendAvailable(textra_rendering_backend_t backend);
/* Returns one owned C reference. NULL options select the native manager. */
textra_font_manager_t* CreatePlatformFontManager(
    textra_rendering_backend_t backend,
    const textra_font_manager_options_t* options);
/* Internal convenience for legacy engine demos. The caller owns the allocated
 * record and releases it with DestroyPlatformCanvas. Public C callers supply
 * their own record to textra_native_canvas_callbacks_initialize instead. */
textra_canvas_t* CreatePlatformCanvasFromOptions(
    const textra_canvas_options_t* options, textra_font_manager_t* manager);
textra_canvas_t* CreatePlatformCanvas(textra_rendering_backend_t backend,
                                      void* target,
                                      textra_font_manager_t* manager);
void DestroyPlatformCanvas(textra_canvas_t* canvas);
/* Both factories return one owned C reference. manager is borrowed. */
textra_typeface_t* ImportPlatformTypeface(textra_rendering_backend_t backend,
                                          const void* font,
                                          textra_font_manager_t* manager);
textra_typeface_t* CreatePlatformTypeface(
    const textra_typeface_options_t* options);
TEXTRA_EXTERN_C_END
#endif  // SRC_PORTS_PLATFORM_HELPER_H_
