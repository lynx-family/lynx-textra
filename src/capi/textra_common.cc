// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/capi/textra_enum_checks.h"

using namespace textra_capi;

void TEXTRA_CALL textra_paragraph_destroy(textra_paragraph_t* paragraph) {
  Release(paragraph);
}

void TEXTRA_CALL textra_layout_region_destroy(textra_layout_region_t* region) {
  delete region;
}

void TEXTRA_CALL
textra_layout_position_destroy(textra_layout_position_t* position) {
  delete position;
}

void TEXTRA_CALL textra_text_layout_destroy(textra_text_layout_t* layout) {
  delete layout;
}

void TEXTRA_CALL textra_layout_drawer_destroy(textra_layout_drawer_t* drawer) {
  delete drawer;
}

uint32_t TEXTRA_CALL textra_get_abi_version_major(void) {
  return TEXTRA_ABI_VERSION_MAJOR;
}

uint32_t TEXTRA_CALL textra_get_abi_version_minor(void) {
  return TEXTRA_ABI_VERSION_MINOR;
}

const char* TEXTRA_CALL textra_status_get_message(textra_status_t status) {
  static const char* const messages[] = {"OK",
                                         "Invalid argument",
                                         "Out of memory",
                                         "Unsupported",
                                         "Invalid state",
                                         "Out of range",
                                         "Buffer too small",
                                         "Busy",
                                         "Not found",
                                         "Backend mismatch",
                                         "Internal error"};
  return status >= 0 && status <= TEXTRA_STATUS_INTERNAL_ERROR
             ? messages[status]
             : "Unknown status";
}
