// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <stdlib.h>
#include <string.h>

#include "src/capi/textra_font_descriptor_internal.h"
#include "src/capi/textra_shape_style_internal.h"

enum ShapeStyleHashState {
  kHashUninitialized = 0,
  kHashInitializing = 1,
  kHashInitialized = 2,
};

void UpdateShapeStyleHash(TextraShapeStyle* style) {
  float size = style->text_size * style->text_scale;
  uint32_t bits = 0;
  if (size != 0) memcpy(&bits, &size, sizeof(bits));
  uint64_t hash = textra_font_descriptor_hash(&style->font_descriptor);
  style->hash = (hash ^ bits) * UINT64_C(1099511628211);
}

TextraShapeStyle* GetDefaultShapeStyle(void) {
  static TextraShapeStyle style = {
      .references = 0,
      .font_descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER,
      .text_size = 40.0f / 3,
      .text_scale = 1,
      .hash = 0,
      .hash_state = kHashUninitialized,
  };
  if (__atomic_load_n(&style.hash_state, __ATOMIC_ACQUIRE) !=
      kHashInitialized) {
    uint32_t expected = kHashUninitialized;
    if (__atomic_compare_exchange_n(&style.hash_state, &expected,
                                    kHashInitializing, 0, __ATOMIC_ACQ_REL,
                                    __ATOMIC_ACQUIRE)) {
      UpdateShapeStyleHash(&style);
      __atomic_store_n(&style.hash_state, kHashInitialized, __ATOMIC_RELEASE);
    } else {
      while (__atomic_load_n(&style.hash_state, __ATOMIC_ACQUIRE) !=
             kHashInitialized) {
      }
    }
  }
  return &style;
}

void RefShapeStyle(TextraShapeStyle* style) {
  if (style && __atomic_load_n(&style->references, __ATOMIC_RELAXED)) {
    __atomic_fetch_add(&style->references, 1, __ATOMIC_RELAXED);
  }
}

void UnrefShapeStyle(TextraShapeStyle* style) {
  if (!style || !__atomic_load_n(&style->references, __ATOMIC_RELAXED) ||
      __atomic_fetch_sub(&style->references, 1, __ATOMIC_ACQ_REL) != 1) {
    return;
  }
  textra_font_descriptor_reset(&style->font_descriptor);
  free(style);
}

textra_status_t EnsureUniqueShapeStyle(TextraShapeStyle** style) {
  if (__atomic_load_n(&(*style)->references, __ATOMIC_ACQUIRE) == 1) {
    return TEXTRA_STATUS_OK;
  }
  TextraShapeStyle* copy = malloc(sizeof(*copy));
  if (!copy) return TEXTRA_STATUS_OUT_OF_MEMORY;
  copy->references = 1;
  copy->text_size = (*style)->text_size;
  copy->text_scale = (*style)->text_scale;
  copy->hash = (*style)->hash;
  copy->hash_state = kHashInitialized;
  copy->font_descriptor =
      (textra_font_descriptor_t)TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  textra_status_t status =
      CopyFontDescriptor(&copy->font_descriptor, &(*style)->font_descriptor);
  if (status) {
    free(copy);
    return status;
  }
  TextraShapeStyle* old = *style;
  *style = copy;
  UnrefShapeStyle(old);
  return TEXTRA_STATUS_OK;
}

textra_status_t SetShapeStyleFontDescriptor(
    TextraShapeStyle** style, const textra_font_descriptor_t* descriptor) {
  textra_font_descriptor_t next = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  textra_status_t status = CopyFontDescriptor(&next, descriptor);
  if (status) return status;
  TextraShapeStyle* target = *style;
  if (__atomic_load_n(&target->references, __ATOMIC_ACQUIRE) != 1) {
    target = malloc(sizeof(*target));
    if (!target) {
      textra_font_descriptor_reset(&next);
      return TEXTRA_STATUS_OUT_OF_MEMORY;
    }
    target->references = 1;
    target->text_size = (*style)->text_size;
    target->text_scale = (*style)->text_scale;
    target->hash_state = kHashInitialized;
    target->font_descriptor = next;
    UpdateShapeStyleHash(target);
    TextraShapeStyle* old = *style;
    *style = target;
    UnrefShapeStyle(old);
  } else {
    textra_font_descriptor_t old = target->font_descriptor;
    target->font_descriptor = next;
    UpdateShapeStyleHash(target);
    textra_font_descriptor_reset(&old);
  }
  return TEXTRA_STATUS_OK;
}

textra_bool_t ShapeStylesEqual(const TextraShapeStyle* left,
                               const TextraShapeStyle* right) {
  return left == right ||
         (left->hash == right->hash &&
          left->text_size * left->text_scale ==
              right->text_size * right->text_scale &&
          textra_font_descriptor_equal(&left->font_descriptor,
                                       &right->font_descriptor));
}
