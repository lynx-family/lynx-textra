// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <stdlib.h>
#include <textra/textra_font_manager.h>

#include "src/capi/font_manager_cache_internal.h"
#include "src/capi/textra_font_internal.h"
#include "src/capi/textra_platform_internal.h"

static struct textra_font_manager_cache* GetCache(
    textra_font_manager_t* manager) {
  if (manager->destroying) return NULL;
  if (!manager->cache) manager->cache = FontManagerCacheCreate();
  return manager->cache;
}

void TEXTRA_CALL textra_font_manager_destroy(textra_font_manager_t* manager) {
  if (!manager || manager->destroying) return;
  manager->destroying = TEXTRA_TRUE;
  struct textra_font_manager_cache* cache = manager->cache;
  manager->cache = NULL;
  // Detach before releasing entries: provider destructors may reenter.
  FontManagerCacheDestroy(cache);
  if (manager->owns_manager && manager->callbacks.destroy)
    manager->callbacks.destroy(manager->userdata, manager->native_manager);
  free(manager);
}

textra_font_t* GetManagedFont(textra_font_manager_t* manager,
                              const textra_font_t* key) {
  if (!manager || !key || !key->typeface) return NULL;
  textra_typeface_t* face = key->typeface;
  textra_font_t* font = FontManagerCacheFindFont(manager->cache, key);
  int cache_font =
      font || FontManagerCacheShouldCacheFont(GetCache(manager), face);
  if (font) return font;
  // Cached fonts describe measurement resources. Synthesis and horizontal
  // drawing transforms are applied to a borrowed font at draw time.
  textra_font_t base = *key;
  base.scale_x = 1;
  font = CreateFontFromKey(&base);
  if (!font || !cache_font) return font;
  // A provider callback may have inserted this key during same-thread reentry.
  textra_font_t* existing = FontManagerCacheFindFont(manager->cache, key);
  if (!existing) {
    struct textra_font_manager_cache* cache = GetCache(manager);
    FontManagerCacheAddFont(cache, font, TEXTRA_FALSE);
  }
  if (existing) {
    textra_font_unref(font);
    return existing;
  }
  return font;
}

textra_font_t* TEXTRA_CALL textra_font_manager_get_font_from_native(
    textra_font_manager_t* manager, const void* native_font, float font_size) {
  if (!manager || manager->destroying || !native_font) return NULL;
  const uint64_t native_hash =
      manager->typeface_callbacks.hash
          ? manager->typeface_callbacks.hash(manager->userdata, native_font)
          : 0;
  textra_font_t* font = FontManagerCacheFindNativeFont(
      manager->cache, manager, native_font, font_size, native_hash);
  if (font) return font;
  textra_typeface_t* face =
      textra_font_manager_get_typeface_from_native(manager, native_font);
  if (!face) return NULL;
  const textra_font_t key = MakeFontKey(face, font_size);
  font = GetManagedFont(manager, &key);
  textra_typeface_unref(face);
  if (!font) return NULL;
  // Provider callbacks may have inserted a matching font during reentry.
  textra_font_t* existing = FontManagerCacheFindNativeFont(
      manager->cache, manager, native_font, font_size, native_hash);
  if (existing) {
    textra_font_unref(font);
    return existing;
  }
  FontManagerCacheAddFont(GetCache(manager), font, TEXTRA_TRUE);
  return font;
}

textra_typeface_t* textra_font_manager_get_typeface_from_native(
    textra_font_manager_t* manager, const void* native_font) {
  if (!manager || !native_font ||
      !manager->callbacks.create_typeface_from_native_font)
    return NULL;
  void* native = NULL;
  textra_status_t status = manager->callbacks.create_typeface_from_native_font(
      manager->userdata, manager->native_manager, native_font, &native);
  return textra_font_manager_adopt_typeface(manager, native, status);
}
