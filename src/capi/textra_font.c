// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <textra/textra_font.h>
#include <textra/textra_typeface.h>

#include "src/capi/textra_font_internal.h"

textra_font_t* TEXTRA_CALL textra_font_create(textra_typeface_t* face,
                                              float font_size) {
  const textra_font_t key = MakeFontKey(face, font_size);
  return CreateFontFromKey(&key);
}

textra_font_t MakeFontKey(textra_typeface_t* face, float font_size) {
  textra_font_t key = {0};
  key.scale_x = 1;
  key.typeface = face;
  key.font_size = font_size;
  return key;
}

textra_font_t* CreateFontFromKey(const textra_font_t* key) {
  textra_typeface_t* face = key ? key->typeface : NULL;
  if (!face || !key || !isfinite(key->font_size) || key->font_size < 0 ||
      !isfinite(key->scale_x) ||
      (!face->callbacks.create_font &&
       face->callbacks.font_callbacks.destroy)) {
    return NULL;
  }
  textra_font_t* font = calloc(1, sizeof(*font));
  if (!font) return NULL;
  font->struct_size = sizeof(*font);
  font->typeface = face;
  font->font_size = key->font_size;
  font->subpixel = key->subpixel;
  font->scale_x = key->scale_x;
  font->callbacks = face->callbacks.font_callbacks;
  font->userdata = face->userdata;
  font->native_font = face->native_font;
  font->references = 1;
  textra_typeface_ref(face);
  if (face->callbacks.create_font) {
    font->native_font = NULL;
    textra_status_t status = face->callbacks.create_font(
        face->userdata, face->native_font, key->font_size, &font->native_font);
    if (status || !font->native_font) {
      textra_font_unref(font);
      return NULL;
    }
  }
  return font;
}

textra_font_t* TEXTRA_CALL
textra_font_create_with_properties(textra_typeface_t* face, float font_size,
                                   textra_bool_t subpixel, float scale_x) {
  textra_font_t key = {0};
  key.typeface = face;
  key.font_size = font_size;
  key.subpixel = subpixel;
  key.scale_x = scale_x;
  return CreateFontFromKey(&key);
}

textra_typeface_t* TEXTRA_CALL
textra_font_get_typeface(const textra_font_t* font) {
  return font ? font->typeface : NULL;
}
float TEXTRA_CALL textra_font_get_size(const textra_font_t* font) {
  return font ? font->font_size : 0;
}
textra_bool_t TEXTRA_CALL textra_font_get_subpixel(const textra_font_t* font) {
  return font ? font->subpixel : TEXTRA_FALSE;
}
float TEXTRA_CALL textra_font_get_scale_x(const textra_font_t* font) {
  return font ? font->scale_x : 1;
}

void* TEXTRA_CALL textra_font_get_native_font(const textra_font_t* font) {
  return font ? font->native_font : NULL;
}

void* TEXTRA_CALL textra_font_get_native_typeface(const textra_font_t* font) {
  return font && font->typeface ? font->typeface->native_font : NULL;
}

void TEXTRA_CALL textra_font_ref(textra_font_t* font) {
  if (font) __atomic_fetch_add(&font->references, 1, __ATOMIC_RELAXED);
}

void TEXTRA_CALL textra_font_unref(textra_font_t* font) {
  if (!font || __atomic_fetch_sub(&font->references, 1, __ATOMIC_ACQ_REL) != 1)
    return;
  if (font->native_font && font->callbacks.destroy)
    font->callbacks.destroy(font->userdata, font->native_font);
  textra_typeface_unref(font->typeface);
  free(font);
}

textra_bool_t TEXTRA_CALL textra_font_equal(const textra_font_t* a,
                                            const textra_font_t* b) {
  if (a == b) return TEXTRA_TRUE;
  return a && b && a->typeface == b->typeface && a->font_size == b->font_size &&
         a->scale_x == b->scale_x && a->subpixel == b->subpixel;
}

static uint64_t HashValue(uint64_t hash, uint64_t value) {
  return (hash ^ value) * UINT64_C(1099511628211);
}

static uint32_t FloatBits(float value) {
  uint32_t bits = 0;
  /* Equality treats positive and negative zero identically. */
  if (value != 0) memcpy(&bits, &value, sizeof(bits));
  return bits;
}

uint64_t TEXTRA_CALL textra_font_hash(const textra_font_t* font) {
  if (!font) return 0;
  uint64_t hash =
      HashValue(UINT64_C(14695981039346656037), (uintptr_t)font->typeface);
  hash = HashValue(hash, FloatBits(font->font_size));
  hash = HashValue(hash, FloatBits(font->scale_x));
  return HashValue(hash, font->subpixel);
}
