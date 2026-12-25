// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <textra/textra_font_manager.h>
#include <textra/textra_platform.h>

#include "src/capi/textra_font_internal.h"
#include "src/capi/textra_platform_internal.h"
#include "src/capi/textra_struct_utils.h"

struct textra_typeface_cache {
  float size;
  textra_bool_t has_metrics;
  textra_bool_t has_em_height;
  textra_font_metrics_t metrics;
  textra_font_em_height_t em_height;
  struct textra_typeface_cache* next;
};
static uint64_t next_id = 0x40000000u;

// Both tables contain only function pointers after the size/version header.
// Revisit the copy rule if either table or its nested font API changes.
typedef void(TEXTRA_CALL* CallbackSlot)(void);
enum { kCallbackHeaderSize = 2 * sizeof(uint32_t) };
_Static_assert(offsetof(textra_backend_typeface_api_t, destroy) ==
                       kCallbackHeaderSize &&
                   sizeof(textra_backend_font_api_t) ==
                       7 * sizeof(CallbackSlot) &&
                   sizeof(textra_backend_typeface_api_t) ==
                       kCallbackHeaderSize + 21 * sizeof(CallbackSlot),
               "Unexpected typeface callback layout");
_Static_assert(offsetof(textra_backend_font_manager_api_t, destroy) ==
                       kCallbackHeaderSize &&
                   sizeof(textra_backend_font_manager_api_t) ==
                       kCallbackHeaderSize + 11 * sizeof(CallbackSlot),
               "Unexpected font manager callback layout");

// The header is validated and the destination is zero-initialized.
static void CopyCallbacks(void* out, uint32_t capacity, const void* input) {
  uint32_t size = StructSize(input);
  if (size > capacity) size = capacity;
  size -= (size - kCallbackHeaderSize) % sizeof(CallbackSlot);
  memcpy(out, input, size);
  memcpy(out, &capacity, sizeof(capacity));
}

textra_typeface_t* TEXTRA_CALL CreateTypefaceResource(
    const textra_backend_typeface_api_t* callbacks, void* userdata,
    void* native_font, uint32_t unique_id, textra_rendering_backend_t backend) {
  if (!native_font || ValidateCallbackTable(callbacks) != TEXTRA_STATUS_OK)
    return NULL;
  textra_typeface_t* face = calloc(1, sizeof(*face));
  if (!face) return NULL;
  face->struct_size = sizeof(*face);
  face->backend = backend;
  CopyCallbacks(&face->callbacks, sizeof(face->callbacks), callbacks);
  face->userdata = userdata;
  face->native_font = native_font;
  uint64_t id =
      unique_id ? unique_id : __atomic_fetch_add(&next_id, 1, __ATOMIC_RELAXED);
  if (id > UINT32_MAX) {
    free(face);
    return NULL;
  }
  face->unique_id = (uint32_t)id;
  face->font_style = (textra_font_style_t){400, 5, 0};
  if (face->callbacks.font_style) {
    textra_font_style_t style = {400, 5, 0};
    if (!face->callbacks.font_style(userdata, native_font, &style) &&
        style.weight <= 1000 && style.width >= 1 && style.width <= 9 &&
        style.slant <= 2)
      face->font_style = style;
  }
  face->references = 1;
  if (face->callbacks.hash) {
    const void* token = native_font;
    if (face->callbacks.get_native_font) {
      token = NULL;
      face->callbacks.get_native_font(userdata, native_font, &token);
    }
    if (token)
      face->hash = face->callbacks.hash(userdata, token);
    else
      // Keep equality lookup when the provider cannot export a token.
      face->callbacks.hash = NULL;
  }
  return face;
}

void TEXTRA_CALL textra_typeface_ref(textra_typeface_t* face) {
  if (face) __atomic_fetch_add(&face->references, 1, __ATOMIC_RELAXED);
}

void TEXTRA_CALL textra_typeface_unref(textra_typeface_t* face) {
  if (!face || __atomic_fetch_sub(&face->references, 1, __ATOMIC_ACQ_REL) != 1)
    return;
  if (face->callbacks.destroy)
    face->callbacks.destroy(face->userdata, face->native_font);
  struct textra_typeface_cache* entry = face->cache;
  while (entry) {
    struct textra_typeface_cache* next = entry->next;
    free(entry);
    entry = next;
  }
  free(face);
}

static void LockCache(textra_typeface_t* face) {
  while (__atomic_exchange_n(&face->cache_lock, 1, __ATOMIC_ACQUIRE)) {
  }
}

static void UnlockCache(textra_typeface_t* face) {
  __atomic_store_n(&face->cache_lock, 0, __ATOMIC_RELEASE);
}

static struct textra_typeface_cache* GetCache(textra_typeface_t* face,
                                              float size) {
  struct textra_typeface_cache* entry = face->cache;
  while (entry && entry->size != size) entry = entry->next;
  if (!entry) {
    entry = calloc(1, sizeof(*entry));
    if (!entry) return NULL;
    entry->size = size;
    entry->metrics =
        (textra_font_metrics_t){sizeof(entry->metrics), 0, 0, 0, 0, 0, 0};
    entry->em_height.struct_size = sizeof(entry->em_height);
    entry->next = face->cache;
    face->cache = entry;
  }
  return entry;
}

const textra_font_metrics_t* TEXTRA_CALL
textra_font_get_metrics(const textra_font_t* font) {
  textra_typeface_t* face = font ? font->typeface : NULL;
  float size = font ? font->font_size : 0;
  static const textra_font_metrics_t empty = {sizeof(empty), 0, 0, 0, 0, 0, 0};
  if (!face || !isfinite(size) || size <= 0) return &empty;
  LockCache(face);
  struct textra_typeface_cache* entry = GetCache(face, size);
  if (entry && !entry->has_metrics && font->callbacks.get_metrics) {
    UnlockCache(face);
    textra_font_metrics_t value = {sizeof(value), 0, 0, 0, 0, 0, size};
    textra_status_t status =
        font->callbacks.get_metrics(font->userdata, font, &value);
    LockCache(face);
    if (!entry->has_metrics && !status && isfinite(value.top) &&
        isfinite(value.ascent) && isfinite(value.descent) &&
        isfinite(value.bottom) && isfinite(value.leading) &&
        isfinite(value.font_size) && value.font_size > 0 &&
        value.ascent <= value.descent) {
      entry->metrics = value;
      entry->has_metrics = TEXTRA_TRUE;
    }
  }
  const textra_font_metrics_t* out = entry ? &entry->metrics : &empty;
  UnlockCache(face);
  return out;
}

const textra_font_em_height_t* TEXTRA_CALL
textra_font_get_em_height(const textra_font_t* font) {
  textra_typeface_t* face = font ? font->typeface : NULL;
  float size = font ? font->font_size : 0;
  static const textra_font_em_height_t empty = {sizeof(empty), 0, 0};
  if (!face || !isfinite(size) || size <= 0) return &empty;
  const textra_font_metrics_t* metrics = NULL;
  if (!font->callbacks.em_height) metrics = textra_font_get_metrics(font);
  LockCache(face);
  struct textra_typeface_cache* entry = GetCache(face, size);
  if (entry && !entry->has_em_height) {
    UnlockCache(face);
    textra_font_em_height_t value = {sizeof(value), 0, 0};
    textra_status_t status = TEXTRA_STATUS_OK;
    if (metrics) {
      value.ascent = -metrics->ascent;
      value.descent = metrics->descent;
    } else
      status = font->callbacks.em_height(font->userdata, font, &value);
    LockCache(face);
    if (!entry->has_em_height && !status && isfinite(value.ascent) &&
        isfinite(value.descent)) {
      entry->em_height = value;
      entry->has_em_height = TEXTRA_TRUE;
    }
  }
  const textra_font_em_height_t* out = entry ? &entry->em_height : &empty;
  UnlockCache(face);
  return out;
}

static textra_status_t EmptyMatch(void* userdata, void* manager,
                                  const char* font,
                                  const textra_font_style_t* style,
                                  void** out_value) {
  (void)userdata;
  (void)manager;
  (void)font;
  (void)style;
  *out_value = NULL;
  return TEXTRA_STATUS_OK;
}

static textra_status_t EmptyCount(void* userdata, void* manager,
                                  int32_t* out_value) {
  (void)userdata;
  (void)manager;
  *out_value = 0;
  return TEXTRA_STATUS_OK;
}

static textra_status_t EmptyCharacter(void* userdata, void* manager,
                                      const char* font,
                                      const textra_font_style_t* style,
                                      const char* const* languages,
                                      uint32_t language_count,
                                      uint32_t character, void** out_value) {
  (void)languages;
  (void)language_count;
  (void)character;
  return EmptyMatch(userdata, manager, font, style, out_value);
}

static textra_status_t EmptyFile(void* userdata, void* manager,
                                 const char* font, int32_t collection_index,
                                 void** out_value) {
  (void)collection_index;
  return EmptyMatch(userdata, manager, font, NULL, out_value);
}

static textra_status_t EmptyImport(void* userdata, void* manager,
                                   const void* font, void** out_value) {
  (void)userdata;
  (void)manager;
  (void)font;
  *out_value = NULL;
  return TEXTRA_STATUS_UNSUPPORTED;
}

textra_font_manager_t* TEXTRA_CALL textra_font_manager_create_callback_resource(
    const textra_backend_font_manager_api_t* callbacks,
    const textra_backend_typeface_api_t* typeface_callbacks, void* userdata,
    void* native_manager, textra_rendering_backend_t backend) {
  if (ValidateCallbackTable(callbacks) != TEXTRA_STATUS_OK ||
      ValidateCallbackTable(typeface_callbacks) != TEXTRA_STATUS_OK)
    return NULL;
  textra_font_manager_t* manager = calloc(1, sizeof(*manager));
  if (!manager) return NULL;
  manager->struct_size = sizeof(*manager);
  manager->backend = backend;
  manager->owns_manager = TEXTRA_TRUE;
  manager->native_manager = native_manager;
  manager->userdata = userdata;
  CopyCallbacks(&manager->callbacks, sizeof(manager->callbacks), callbacks);
  CopyCallbacks(&manager->typeface_callbacks,
                sizeof(manager->typeface_callbacks), typeface_callbacks);
  textra_backend_font_manager_api_t* api = &manager->callbacks;
  if (!api->match_family_style) api->match_family_style = EmptyMatch;
  if (!api->count_families) api->count_families = EmptyCount;
  if (!api->match_generic_family)
    api->match_generic_family = api->match_family_style;
  if (!api->match_family_style_literal)
    api->match_family_style_literal = api->match_family_style;
  if (!api->legacy_make_typeface)
    api->legacy_make_typeface = api->match_family_style;
  if (!api->legacy_make_typeface_literal)
    api->legacy_make_typeface_literal = api->legacy_make_typeface;
  if (!api->match_family_style_character)
    api->match_family_style_character = EmptyCharacter;
  if (!api->make_from_file) api->make_from_file = EmptyFile;
  if (!api->create_typeface_from_native_font)
    api->create_typeface_from_native_font = EmptyImport;
  return manager;
}

const void* TEXTRA_CALL
textra_typeface_get_font_data(const textra_typeface_t* input) {
  if (!input || !input->callbacks.font_data) return NULL;
  textra_typeface_t* face = (textra_typeface_t*)input;
  LockCache(face);
  if (face->font_data_loaded) {
    const void* data = face->font_data;
    UnlockCache(face);
    return data;
  }
  UnlockCache(face);
  const void* value = NULL;
  textra_status_t status =
      face->callbacks.font_data(face->userdata, face->native_font, &value);
  LockCache(face);
  if (!status && !face->font_data_loaded) {
    face->font_data = value;
    face->font_data_loaded = TEXTRA_TRUE;
  }
  const void* data = face->font_data;
  UnlockCache(face);
  return data;
}

size_t TEXTRA_CALL
textra_typeface_get_font_data_size(const textra_typeface_t* input) {
  if (!input || !input->callbacks.font_data_size) return 0;
  textra_typeface_t* face = (textra_typeface_t*)input;
  LockCache(face);
  if (face->font_data_size_loaded) {
    size_t size = face->font_data_size;
    UnlockCache(face);
    return size;
  }
  UnlockCache(face);
  uint64_t value = 0;
  textra_status_t status =
      face->callbacks.font_data_size(face->userdata, face->native_font, &value);
  LockCache(face);
  if (!status && !face->font_data_size_loaded && value <= UINT32_MAX &&
      value <= SIZE_MAX) {
    face->font_data_size = (size_t)value;
    face->font_data_size_loaded = TEXTRA_TRUE;
  }
  size_t size = face->font_data_size;
  UnlockCache(face);
  return size;
}

textra_bool_t TEXTRA_CALL
textra_typeface_supports_table_access(const textra_typeface_t* face) {
  if (!face->callbacks.supports_table_access ||
      !face->callbacks.get_table_data) {
    return TEXTRA_FALSE;
  }
  textra_bool_t supported = TEXTRA_FALSE;
  return face->callbacks.supports_table_access(face->userdata,
                                               face->native_font, &supported) ==
             TEXTRA_STATUS_OK &&
         supported != 0;
}

size_t TEXTRA_CALL textra_typeface_get_table_data(const textra_typeface_t* face,
                                                  uint32_t tag, size_t offset,
                                                  size_t length, void* data) {
  if (!face->callbacks.get_table_data || !face->callbacks.supports_table_access)
    return 0;
  uint64_t copied = 0;
  if (face->callbacks.get_table_data(face->userdata, face->native_font, tag,
                                     offset, length, data,
                                     &copied) != TEXTRA_STATUS_OK ||
      copied > SIZE_MAX || (data && copied > length)) {
    return 0;
  }
  return (size_t)copied;
}

const void* TEXTRA_CALL
textra_typeface_get_native_font(const textra_typeface_t* face) {
  if (!face) return NULL;
  if (!face->callbacks.get_native_font) return face->native_font;
  const void* p = NULL;
  face->callbacks.get_native_font(face->userdata, face->native_font, &p);
  return p;
}

int UsesNativeFontTokens(textra_rendering_backend_t backend) {
  return backend == TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT ||
         backend == TEXTRA_RENDERING_BACKEND_LVGL ||
         backend == TEXTRA_RENDERING_BACKEND_ANDROID ||
         backend == TEXTRA_RENDERING_BACKEND_OHOS ||
         backend == TEXTRA_RENDERING_BACKEND_MACOS ||
         backend == TEXTRA_RENDERING_BACKEND_IOS ||
         backend == TEXTRA_RENDERING_BACKEND_MACOS_SELF_RENDERING ||
         backend == TEXTRA_RENDERING_BACKEND_IOS_SELF_RENDERING;
}

textra_typeface_t* TEXTRA_CALL
textra_font_manager_adopt_typeface(const textra_font_manager_t* manager,
                                   void* native, textra_status_t status) {
  if (!manager || !native) return NULL;
  textra_typeface_t* face =
      status ? NULL
             : CreateTypefaceResource(&manager->typeface_callbacks,
                                      manager->userdata, native, 0,
                                      manager->backend);
  if (!face) {
    if (manager->typeface_callbacks.destroy)
      manager->typeface_callbacks.destroy(manager->userdata, native);
    return NULL;
  }
  return face;
}

const void* TEXTRA_CALL textra_font_manager_get_native_font(
    textra_font_manager_t* manager, textra_typeface_t* face) {
  if (!manager || !face) return NULL;
  if (manager->callbacks.get_native_font) {
    const void* token = NULL;
    manager->callbacks.get_native_font(
        manager->userdata, manager->native_manager, face->native_font, &token);
    return token;
  }
  return textra_typeface_get_native_font(face);
}
