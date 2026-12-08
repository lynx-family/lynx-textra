// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef SRC_CAPI_TEXTRA_TEXT_CONTEXT_INTERNAL_H_
#define SRC_CAPI_TEXTRA_TEXT_CONTEXT_INTERNAL_H_
#include <string.h>
#include <textra/textra_text_context.h>
typedef struct TextraFeatureFlags {
  textra_bool_t values[7];
} TextraFeatureFlags;
struct textra_text_context {
  TextraFeatureFlags features;
  uint32_t run_index;
  uint32_t character_index;
  float layout_bottom;
  textra_paragraph_t* paragraph;
  textra_text_layout_t* engine;
  uint32_t position;
  textra_bool_t used, failed, bottom_explicit;
  uint64_t previous_region_id;
};
#define TEXTRA_TEXT_CONTEXT_INITIALIZER \
  {{{1, 0, 1, 0, 0, 0, 0}}, 0, 0, 0, NULL, NULL, 0, 0, 0, 0, 0}
static inline textra_bool_t TextraFeatureFlagsEqual(TextraFeatureFlags left,
                                                    TextraFeatureFlags right) {
  return memcmp(&left, &right, sizeof(left)) == 0;
}
static inline void ResetTextContext(textra_text_context_t* context) {
  context->run_index = 0;
  context->character_index = 0;
  context->layout_bottom = 0;
}
#endif  // SRC_CAPI_TEXTRA_TEXT_CONTEXT_INTERNAL_H_
