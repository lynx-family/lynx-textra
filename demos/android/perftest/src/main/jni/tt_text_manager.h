// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef DEMOS_ANDROID_PERFTEST_SRC_MAIN_JNI_TT_TEXT_MANAGER_H_
#define DEMOS_ANDROID_PERFTEST_SRC_MAIN_JNI_TT_TEXT_MANAGER_H_

#include <textra/textra.h>

#include <memory>

class TTTextManager {
 public:
  TTTextManager();
  ~TTTextManager();

  void CreateParagraph();
  void AddText(const char* content, float font_size, uint32_t color);
  textra_layout_region_t* LayoutContent(float height);
  textra_layout_region_t* GetRetgion() { return region_; }

 private:
  textra_text_layout_t* layout_ = nullptr;
  textra_paragraph_t* paragraph = nullptr;
  textra_text_context_t* context_ = nullptr;
  textra_layout_region_t* region_ = nullptr;
};

#endif  // DEMOS_ANDROID_PERFTEST_SRC_MAIN_JNI_TT_TEXT_MANAGER_H_
