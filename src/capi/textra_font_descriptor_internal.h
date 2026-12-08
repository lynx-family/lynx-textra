// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_FONT_DESCRIPTOR_INTERNAL_H_
#define SRC_CAPI_TEXTRA_FONT_DESCRIPTOR_INTERNAL_H_

#include <textra/textra_font_descriptor.h>

/* Owned C storage. Families/features are copied by setters. Engine readers
 * borrow these arrays; styles and cache keys keep independent snapshots. */
typedef struct textra_font_family {
  char* name;
  uint32_t length;
  textra_bool_t literal;
} textra_font_family_t;
struct textra_font_descriptor {
  uint32_t struct_size;
  textra_font_family_t* families;
  uint32_t family_count;
  uint32_t family_literal_count;
  textra_font_style_t font_style;
  uint64_t platform_font;
  textra_font_feature_t* features;
  uint32_t feature_count;
  textra_typeface_t* typeface;
};
#define TEXTRA_FONT_DESCRIPTOR_INITIALIZER \
  {sizeof(textra_font_descriptor_t), NULL, 0, 0, {400, 5, 0}, 0, NULL, 0, NULL}

TEXTRA_EXTERN_C_BEGIN

// Target must be initialized. Failure leaves it unchanged.
textra_status_t CopyFontDescriptor(textra_font_descriptor_t* target,
                                   const textra_font_descriptor_t* source);

TEXTRA_EXTERN_C_END

#endif  // SRC_CAPI_TEXTRA_FONT_DESCRIPTOR_INTERNAL_H_
