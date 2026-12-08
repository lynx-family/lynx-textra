// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "src/capi/textra_text_context_internal.h"
textra_status_t TEXTRA_CALL
textra_text_context_create(textra_text_context_t** out_context) {
  if (!out_context) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_context = malloc(sizeof(**out_context));
  if (!*out_context) return TEXTRA_STATUS_OUT_OF_MEMORY;
  const textra_text_context_t initial = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  **out_context = initial;
  return TEXTRA_STATUS_OK;
}

void TEXTRA_CALL textra_text_context_destroy(textra_text_context_t* context) {
  free(context);
}

typedef struct GlobalOption {
  char* key;
  char* value;
  struct GlobalOption* next;
} GlobalOption;
static GlobalOption* g_global_options;
static atomic_flag g_global_options_lock = ATOMIC_FLAG_INIT;
static void LockGlobalOptions(void) {
  while (atomic_flag_test_and_set_explicit(&g_global_options_lock,
                                           memory_order_acquire)) {
  }
}

static void UnlockGlobalOptions(void) {
  atomic_flag_clear_explicit(&g_global_options_lock, memory_order_release);
}

static char* CopyString(const char* value) {
  size_t size = strlen(value) + 1;
  char* result = malloc(size);
  if (result) memcpy(result, value, size);
  return result;
}

textra_status_t TEXTRA_CALL textra_text_context_set_global_options(
    const char* const* keys, const char* const* values, uint32_t count) {
  if (count && (!keys || !values)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_status_t status = TEXTRA_STATUS_OK;
  LockGlobalOptions();
  for (uint32_t i = 0; i < count; ++i) {
    if (!keys[i] || !values[i]) continue;
    GlobalOption* entry = g_global_options;
    while (entry && strcmp(entry->key, keys[i])) entry = entry->next;
    char* value = CopyString(values[i]);
    if (!value) {
      status = TEXTRA_STATUS_OUT_OF_MEMORY;
      break;
    }
    if (entry) {
      free(entry->value);
      entry->value = value;
    } else {
      entry = calloc(1, sizeof(*entry));
      if (entry) entry->key = CopyString(keys[i]);
      if (!entry || !entry->key) {
        free(entry);
        free(value);
        status = TEXTRA_STATUS_OUT_OF_MEMORY;
        break;
      }
      entry->value = value;
      entry->next = g_global_options;
      g_global_options = entry;
    }
  }
  UnlockGlobalOptions();
  return status;
}

textra_status_t TEXTRA_CALL textra_text_context_copy_global_option(
    const char* key, const char* default_value, char* buffer, uint32_t capacity,
    uint32_t* out_size) {
  if (!key || !out_size || (!buffer && capacity))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  LockGlobalOptions();
  const GlobalOption* entry = g_global_options;
  while (entry && strcmp(entry->key, key)) entry = entry->next;
  const char* value = entry ? entry->value : default_value ? default_value : "";
  size_t size = strlen(value) + 1;
  textra_status_t status = TEXTRA_STATUS_OK;
  if (size > UINT32_MAX)
    status = TEXTRA_STATUS_OUT_OF_RANGE;
  else {
    *out_size = (uint32_t)size;
    if (buffer) {
      if (capacity < size)
        status = TEXTRA_STATUS_OUT_OF_RANGE;
      else
        memcpy(buffer, value, size);
    }
  }
  UnlockGlobalOptions();
  return status;
}
