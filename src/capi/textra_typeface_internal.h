// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_TYPEFACE_INTERNAL_H_
#define SRC_CAPI_TEXTRA_TYPEFACE_INTERNAL_H_

#include <textra/textra_typeface.h>

struct textra_typeface_cache;
struct textra_typeface {
  uint32_t struct_size;
  textra_rendering_backend_t backend;

  // Keep frequently accessed metadata together, ahead of the callback table.
  void* userdata;
  void* native_font;
  uint32_t unique_id;
  textra_font_style_t font_style;
  /* Cached platform-token hash, initialized before publication. Zero is valid. */
  uint64_t hash;
  /* Textra-owned lifetime/cache state. Do not copy or modify these fields. */
  uint32_t references;
  uint32_t cache_lock;
  textra_backend_typeface_api_t callbacks;
  const void* font_data;
  size_t font_data_size;
  textra_bool_t font_data_loaded;
  textra_bool_t font_data_size_loaded;
  struct textra_typeface_cache* cache;
};

static inline textra_bool_t TypefaceNeedsFakeBold(
    const textra_typeface_t* face, const textra_font_style_t* style) {
  return face && style && style->weight >= 600 &&
         (int32_t)style->weight - (int32_t)face->font_style.weight >= 200;
}
static inline textra_bool_t TypefaceNeedsFakeItalic(
    const textra_typeface_t* face, const textra_font_style_t* style) {
  return face && style && style->slant == TEXTRA_FONT_SLANT_ITALIC &&
         face->font_style.slant != TEXTRA_FONT_SLANT_ITALIC;
}

TEXTRA_EXTERN_C_BEGIN
// Success adopts the provider resource; failure leaves it with the caller.
textra_typeface_t* CreateTypefaceResource(
    const textra_backend_typeface_api_t* callbacks, void* userdata,
    void* native_font, uint32_t unique_id, textra_rendering_backend_t backend);
TEXTRA_EXTERN_C_END

#endif  // SRC_CAPI_TEXTRA_TYPEFACE_INTERNAL_H_
