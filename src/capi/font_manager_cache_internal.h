// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_FONT_MANAGER_CACHE_INTERNAL_H_
#define SRC_CAPI_FONT_MANAGER_CACHE_INTERNAL_H_

#include <textra/textra_font_manager.h>

TEXTRA_EXTERN_C_BEGIN

// Private C entry points for the C++ cache. No C++ types cross this boundary.
struct textra_font_manager_cache* FontManagerCacheCreate(void);
void FontManagerCacheDestroy(struct textra_font_manager_cache* cache);
textra_font_t* FontManagerCacheFindFont(
    const struct textra_font_manager_cache* cache, const textra_font_t* key);
textra_bool_t FontManagerCacheShouldCacheFont(
    struct textra_font_manager_cache* cache, const textra_typeface_t* face);
void FontManagerCacheAddFont(struct textra_font_manager_cache* cache,
                             textra_font_t* font, textra_bool_t is_native);
textra_font_t* FontManagerCacheFindNativeFont(
    const struct textra_font_manager_cache* cache,
    textra_font_manager_t* manager, const void* native_font, float font_size,
    uint64_t native_hash);
TEXTRA_EXTERN_C_END

#endif  // SRC_CAPI_FONT_MANAGER_CACHE_INTERNAL_H_
