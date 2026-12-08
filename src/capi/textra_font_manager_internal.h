// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_FONT_MANAGER_INTERNAL_H_
#define SRC_CAPI_TEXTRA_FONT_MANAGER_INTERNAL_H_

#include <textra/textra_font_manager.h>

#include "src/capi/textra_font_internal.h"

struct textra_font_manager_cache;
struct textra_font_manager {
  uint32_t struct_size;
  textra_rendering_backend_t backend;

  textra_backend_font_manager_api_t callbacks;
  textra_backend_typeface_api_t typeface_callbacks;
  void* userdata;
  void* native_manager;
  /* Textra-owned lifetime state. Do not copy or modify after construction. */
  textra_bool_t destroying;
  struct textra_font_manager_cache* cache;
  textra_bool_t owns_manager;
};

TEXTRA_EXTERN_C_BEGIN

// Gets a measurement font from a typeface, size and subpixel setting. The key
// is borrowed; the result transfers one C font reference to the caller.
textra_font_t* GetManagedFont(textra_font_manager_t* manager,
                              const textra_font_t* key);

TEXTRA_EXTERN_C_END

#endif  // SRC_CAPI_TEXTRA_FONT_MANAGER_INTERNAL_H_
