// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <textra/platform/textra_capi_skity_coretext.h>

textra_status_t textra_test_coretext_initialize_from_c(
    textra_typeface_options_t* options);
textra_status_t textra_test_coretext_initialize_from_c(
    textra_typeface_options_t* options) {
  return textra_skity_coretext_typeface_callbacks_initialize(options);
}
