// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_PLATFORM_INTERNAL_H_
#define SRC_CAPI_TEXTRA_PLATFORM_INTERNAL_H_
#include <textra/textra.h>

#include "src/capi/textra_font_manager_internal.h"

/* Private C-linkage helpers; hidden even when a host uses default visibility.
 */
#if defined(__GNUC__) || defined(__clang__)
#define TEXTRA_CAPI_INTERNAL __attribute__((visibility("hidden")))
#else
#define TEXTRA_CAPI_INTERNAL
#endif
TEXTRA_EXTERN_C_BEGIN
TEXTRA_CAPI_INTERNAL textra_status_t TEXTRA_CALL
textra_typeface_create(const textra_typeface_options_t*, textra_typeface_t**);
TEXTRA_CAPI_INTERNAL textra_rendering_backend_t
GetDefaultRenderingBackend(void);
TEXTRA_CAPI_INTERNAL int UsesNativeFontTokens(
    textra_rendering_backend_t backend);
/* SDK import only. Transfers one C resource reference on success. */
TEXTRA_CAPI_INTERNAL textra_status_t
ImportNativeTypeface(textra_rendering_backend_t backend,
                     const void* native_font, textra_typeface_t** out_typeface);
TEXTRA_EXTERN_C_END
#undef TEXTRA_CAPI_INTERNAL
#endif  // SRC_CAPI_TEXTRA_PLATFORM_INTERNAL_H_
