// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <stdlib.h>
#include <string.h>
#include <textra/textra_font_descriptor.h>

#include "src/capi/textra_font_descriptor_internal.h"
#include "src/capi/textra_platform_internal.h"

static int ValidFamily(const char* text, uint32_t length) {
  if (!text || !length) return 0;
  for (uint32_t i = 0; i < length;) {
    uint32_t codepoint = (unsigned char)text[i++];
    if (!codepoint) return 0;
    if (codepoint < 0x80) continue;
    uint32_t count, minimum;
    if (codepoint >= 0xc2 && codepoint <= 0xdf) {
      count = 1;
      minimum = 0x80;
      codepoint &= 0x1f;
    } else if (codepoint >= 0xe0 && codepoint <= 0xef) {
      count = 2;
      minimum = 0x800;
      codepoint &= 0x0f;
    } else if (codepoint >= 0xf0 && codepoint <= 0xf4) {
      count = 3;
      minimum = 0x10000;
      codepoint &= 7;
    } else
      return 0;
    if (count > length - i) return 0;
    while (count--) {
      unsigned char byte = (unsigned char)text[i++];
      if ((byte & 0xc0) != 0x80) return 0;
      codepoint = (codepoint << 6) | (byte & 0x3f);
    }
    if (codepoint < minimum || codepoint > 0x10ffff ||
        (codepoint >= 0xd800 && codepoint <= 0xdfff))
      return 0;
  }
  return 1;
}

textra_status_t TEXTRA_CALL
textra_font_descriptor_create(textra_font_descriptor_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = malloc(sizeof(**out));
  if (!*out) return TEXTRA_STATUS_OUT_OF_MEMORY;
  **out = (textra_font_descriptor_t)TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_font_descriptor_clear_families(textra_font_descriptor_t* descriptor) {
  if (!descriptor) return TEXTRA_STATUS_INVALID_ARGUMENT;
  for (uint32_t i = 0; i < descriptor->family_count; ++i)
    free(descriptor->families[i].name);
  free(descriptor->families);
  descriptor->families = NULL;
  descriptor->family_count = descriptor->family_literal_count = 0;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_font_descriptor_reset(textra_font_descriptor_t* descriptor) {
  if (!descriptor) return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_font_descriptor_t old = *descriptor;
  *descriptor = (textra_font_descriptor_t)TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  textra_font_descriptor_clear_families(&old);
  free(old.features);
  textra_typeface_unref(old.typeface);
  return TEXTRA_STATUS_OK;
}

void TEXTRA_CALL
textra_font_descriptor_destroy(textra_font_descriptor_t* descriptor) {
  if (!descriptor) return;
  textra_font_descriptor_reset(descriptor);
  free(descriptor);
}

textra_status_t TEXTRA_CALL textra_font_descriptor_add_family(
    textra_font_descriptor_t* descriptor, const char* utf8, uint32_t length,
    textra_bool_t literal) {
  if (!descriptor || !utf8 || literal > 1)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (!length) return TEXTRA_STATUS_OK;
  if (!ValidFamily(utf8, length)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (descriptor->family_count == UINT32_MAX || length == UINT32_MAX ||
      (size_t)descriptor->family_count + 1 >
          SIZE_MAX / sizeof(*descriptor->families))
    return TEXTRA_STATUS_OUT_OF_MEMORY;
  char* name = malloc((size_t)length + 1);
  if (!name) return TEXTRA_STATUS_OUT_OF_MEMORY;
  memcpy(name, utf8, length);
  name[length] = 0;
  textra_font_family_t* families =
      realloc(descriptor->families,
              ((size_t)descriptor->family_count + 1) * sizeof(*families));
  if (!families) {
    free(name);
    return TEXTRA_STATUS_OUT_OF_MEMORY;
  }
  descriptor->families = families;
  families[descriptor->family_count++] =
      (textra_font_family_t){name, length, literal};
  descriptor->family_literal_count = descriptor->family_count;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_font_descriptor_get_family_count(
    const textra_font_descriptor_t* descriptor, uint32_t* out) {
  if (!descriptor || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = descriptor->family_count;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_font_descriptor_copy_family(
    const textra_font_descriptor_t* descriptor, uint32_t index, char* buffer,
    uint32_t capacity, uint32_t* out_size, textra_bool_t* out_literal) {
  if (!descriptor || !out_size || !out_literal || (!buffer && capacity))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (index >= descriptor->family_count) return TEXTRA_STATUS_OUT_OF_RANGE;
  const textra_font_family_t* family = &descriptor->families[index];
  *out_size = family->length;
  if (!buffer && !capacity) {
    *out_literal = family->literal;
    return TEXTRA_STATUS_OK;
  }
  if (!buffer) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (capacity < *out_size) return TEXTRA_STATUS_BUFFER_TOO_SMALL;
  memcpy(buffer, family->name, *out_size);
  *out_literal = family->literal;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_font_descriptor_set_font_style(
    textra_font_descriptor_t* descriptor, const textra_font_style_t* style) {
  if (!descriptor || !style || style->weight < TEXTRA_FONT_WEIGHT_INVISIBLE ||
      style->weight > TEXTRA_FONT_WEIGHT_EXTRA_BLACK ||
      style->width < TEXTRA_FONT_WIDTH_ULTRA_CONDENSED ||
      style->width > TEXTRA_FONT_WIDTH_ULTRA_EXPANDED)
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (style->slant > TEXTRA_FONT_SLANT_OBLIQUE)
    return TEXTRA_STATUS_UNSUPPORTED;
  descriptor->font_style = *style;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_font_descriptor_get_font_style(
    const textra_font_descriptor_t* descriptor, textra_font_style_t* out) {
  if (!descriptor || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = descriptor->font_style;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_font_descriptor_set_font_features(
    textra_font_descriptor_t* descriptor, const textra_font_feature_t* features,
    uint32_t count) {
  if (!descriptor || (!features && count))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  size_t bytes = (size_t)count * sizeof(*features);
  if (count && bytes / count != sizeof(*features))
    return TEXTRA_STATUS_OUT_OF_MEMORY;
  for (uint32_t i = 0; i < count; ++i)
    for (uint32_t j = 0; j < 4; ++j)
      if ((unsigned char)features[i].tag[j] < 0x20 ||
          (unsigned char)features[i].tag[j] > 0x7e)
        return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_font_feature_t* copy =
      count ? malloc((size_t)count * sizeof(*copy)) : NULL;
  if (count && !copy) return TEXTRA_STATUS_OUT_OF_MEMORY;
  if (count) memcpy(copy, features, (size_t)count * sizeof(*copy));
  free(descriptor->features);
  descriptor->features = copy;
  descriptor->feature_count = count;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_font_descriptor_get_font_feature_count(
    const textra_font_descriptor_t* descriptor, uint32_t* out) {
  if (!descriptor || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = descriptor->feature_count;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL textra_font_descriptor_get_font_feature(
    const textra_font_descriptor_t* descriptor, uint32_t index,
    textra_font_feature_t* out) {
  if (!descriptor || !out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (index >= descriptor->feature_count) return TEXTRA_STATUS_OUT_OF_RANGE;
  *out = descriptor->features[index];
  return TEXTRA_STATUS_OK;
}

textra_status_t CopyFontDescriptor(textra_font_descriptor_t* target,
                                   const textra_font_descriptor_t* source) {
  if (!target || !source) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (target == source) return TEXTRA_STATUS_OK;
  textra_font_descriptor_t copy = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  textra_status_t status;
  copy.font_style = source->font_style;
  copy.platform_font = source->platform_font;
  for (uint32_t i = 0; i < source->family_count; ++i) {
    status = textra_font_descriptor_add_family(&copy, source->families[i].name,
                                               source->families[i].length,
                                               source->families[i].literal);
    if (status) goto fail;
  }
  copy.family_literal_count = source->family_literal_count;
  status = textra_font_descriptor_set_font_features(&copy, source->features,
                                                    source->feature_count);
  if (status) goto fail;
  copy.typeface = source->typeface;
  textra_typeface_ref(copy.typeface);
  textra_font_descriptor_reset(target);
  *target = copy;
  return TEXTRA_STATUS_OK;
fail:
  textra_font_descriptor_reset(&copy);
  return status;
}

textra_status_t TEXTRA_CALL textra_font_descriptor_clone(
    const textra_font_descriptor_t* source, textra_font_descriptor_t** out) {
  if (!out) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out = NULL;
  if (!source) return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_status_t status = textra_font_descriptor_create(out);
  if (!status) status = CopyFontDescriptor(*out, source);
  if (status) {
    textra_font_descriptor_destroy(*out);
    *out = NULL;
  }
  return status;
}

textra_status_t TEXTRA_CALL textra_font_descriptor_set_typeface_ref(
    textra_font_descriptor_t* descriptor, textra_typeface_t* face) {
  if (!descriptor) return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_typeface_ref(face);
  textra_typeface_t* old = descriptor->typeface;
  descriptor->typeface = face;
  descriptor->platform_font =
      !face ? 0
      : face->backend == TEXTRA_RENDERING_BACKEND_ANDROID
          ? face->unique_id
          : (uint64_t)(uintptr_t)(UsesNativeFontTokens(face->backend)
                                      ? textra_typeface_get_native_font(face)
                                      : face);
  textra_typeface_unref(old);
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_font_descriptor_get_typeface(const textra_font_descriptor_t* descriptor,
                                    textra_typeface_t** out_typeface) {
  if (!out_typeface) return TEXTRA_STATUS_INVALID_ARGUMENT;
  *out_typeface = NULL;
  if (!descriptor) return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_typeface_ref(descriptor->typeface);
  *out_typeface = descriptor->typeface;
  return TEXTRA_STATUS_OK;
}

textra_status_t TEXTRA_CALL
textra_font_descriptor_set_typeface(textra_font_descriptor_t* descriptor,
                                    const textra_typeface_options_t* options) {
  if (!descriptor) return TEXTRA_STATUS_INVALID_ARGUMENT;
  textra_typeface_t* face = NULL;
  if (options) {
    textra_status_t status = textra_typeface_create(options, &face);
    if (status) return status;
  }
  textra_status_t status =
      textra_font_descriptor_set_typeface_ref(descriptor, face);
  textra_typeface_unref(face);
  return status;
}

textra_bool_t TEXTRA_CALL
textra_font_descriptor_equal(const textra_font_descriptor_t* left,
                             const textra_font_descriptor_t* right) {
  if (left == right) return TEXTRA_TRUE;
  if (!left || !right || left->platform_font != right->platform_font ||
      left->font_style.weight != right->font_style.weight ||
      left->font_style.width != right->font_style.width ||
      left->font_style.slant != right->font_style.slant ||
      left->family_count != right->family_count ||
      left->family_literal_count != right->family_literal_count ||
      left->feature_count != right->feature_count)
    return TEXTRA_FALSE;
  for (uint32_t i = 0; i < left->family_count; ++i) {
    if (left->families[i].length != right->families[i].length ||
        memcmp(left->families[i].name, right->families[i].name,
               left->families[i].length) ||
        (i < left->family_literal_count &&
         left->families[i].literal != right->families[i].literal))
      return TEXTRA_FALSE;
  }
  for (uint32_t i = 0; i < left->feature_count; ++i)
    if (memcmp(left->features[i].tag, right->features[i].tag, 4) ||
        left->features[i].value != right->features[i].value)
      return TEXTRA_FALSE;
  return TEXTRA_TRUE;
}

static void HashBytes(uint64_t* hash, const void* bytes, size_t length) {
  const unsigned char* data = bytes;
  for (size_t i = 0; i < length; ++i) {
    *hash ^= data[i];
    *hash *= UINT64_C(1099511628211);
  }
}

uint64_t TEXTRA_CALL
textra_font_descriptor_hash(const textra_font_descriptor_t* descriptor) {
  uint64_t hash = UINT64_C(14695981039346656037);
  if (!descriptor) return hash;
// Mix scalar values directly; byte loops are costly in size-optimized builds.
#define HASH_FIELD(field) \
  hash = (hash ^ (uint64_t)descriptor->field) * UINT64_C(1099511628211)
  HASH_FIELD(platform_font);
  HASH_FIELD(font_style.weight);
  HASH_FIELD(font_style.width);
  HASH_FIELD(font_style.slant);
  HASH_FIELD(family_count);
  HASH_FIELD(family_literal_count);
  HASH_FIELD(feature_count);
  for (uint32_t i = 0; i < descriptor->family_count; ++i) {
    HashBytes(&hash, &descriptor->families[i].length,
              sizeof(descriptor->families[i].length));
    HashBytes(&hash, descriptor->families[i].name,
              descriptor->families[i].length);
    if (i < descriptor->family_literal_count)
      HashBytes(&hash, &descriptor->families[i].literal,
                sizeof(descriptor->families[i].literal));
  }
  for (uint32_t i = 0; i < descriptor->feature_count; ++i) {
    HashBytes(&hash, descriptor->features[i].tag, 4);
    HashBytes(&hash, &descriptor->features[i].value,
              sizeof(descriptor->features[i].value));
  }
#undef HASH_FIELD
  return hash;
}
