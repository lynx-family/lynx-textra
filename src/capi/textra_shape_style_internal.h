// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_SHAPE_STYLE_INTERNAL_H_
#define SRC_CAPI_TEXTRA_SHAPE_STYLE_INTERNAL_H_

#include "src/capi/textra_font_descriptor_internal.h"

typedef struct TextraShapeStyle {
  // Zero denotes the immutable default; one is writable; more than one is
  // shared.
  uint32_t references;
  textra_font_descriptor_t font_descriptor;
  float text_size;
  float text_scale;
  uint64_t hash;
  uint32_t hash_state;
} TextraShapeStyle;

TEXTRA_EXTERN_C_BEGIN

TextraShapeStyle* GetDefaultShapeStyle(void);
void RefShapeStyle(TextraShapeStyle* style);
void UnrefShapeStyle(TextraShapeStyle* style);
textra_status_t EnsureUniqueShapeStyle(TextraShapeStyle** style);
textra_status_t SetShapeStyleFontDescriptor(
    TextraShapeStyle** style, const textra_font_descriptor_t* descriptor);
// Call only on a uniquely owned block after changing shaping fields.
void UpdateShapeStyleHash(TextraShapeStyle* style);
textra_bool_t ShapeStylesEqual(const TextraShapeStyle* left,
                               const TextraShapeStyle* right);

TEXTRA_EXTERN_C_END

#endif  // SRC_CAPI_TEXTRA_SHAPE_STYLE_INTERNAL_H_
