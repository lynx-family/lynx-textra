// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PLATFORM_HARMONY_LYNXTEXTRA_SRC_MAIN_CPP_NATIVE_PARAGRAPH_H_
#define PLATFORM_HARMONY_LYNXTEXTRA_SRC_MAIN_CPP_NATIVE_PARAGRAPH_H_

#include <textra/textra.h>

#include <list>
#include <memory>

#include "harmony_run_delegate.h"

namespace ttoffice {
namespace tttext {
class NativeParagraph {
 public:
  NativeParagraph() {
    textra_paragraph_t* paragraph = nullptr;
    textra_paragraph_options_t options{};
    options.struct_size = sizeof(options);
    textra_paragraph_create(&options, &paragraph);
    paragraph_.reset(paragraph);
  }

  std::unique_ptr<textra_paragraph_t, decltype(&textra_paragraph_destroy)>
      paragraph_{nullptr, textra_paragraph_destroy};
  std::list<std::shared_ptr<HarmonyRunDelegate>> run_delegate_list_;
};
}  // namespace tttext
}  // namespace ttoffice
#endif  // PLATFORM_HARMONY_LYNXTEXTRA_SRC_MAIN_CPP_NATIVE_PARAGRAPH_H_
