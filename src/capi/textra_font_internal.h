// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_FONT_INTERNAL_H_
#define SRC_CAPI_TEXTRA_FONT_INTERNAL_H_

#include <textra/textra_font.h>

#include "src/capi/textra_typeface_internal.h"

struct textra_font {
  uint32_t struct_size;
  textra_typeface_t* typeface;
  float font_size;
  textra_backend_font_api_t callbacks;
  void* userdata;
  void* native_font;
  textra_bool_t subpixel;
  float scale_x;
  uint32_t references;
};

TEXTRA_EXTERN_C_BEGIN

// Builds borrowed matching fields only; no native resource or reference is
// created. Stack records must not be ref/unrefed or passed to font callbacks.
textra_font_t MakeFontKey(textra_typeface_t* face, float font_size);
textra_font_t* CreateFontFromKey(const textra_font_t* key);

TEXTRA_EXTERN_C_END

#endif  // SRC_CAPI_TEXTRA_FONT_INTERNAL_H_
