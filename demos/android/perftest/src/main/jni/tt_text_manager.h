// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef DEMOS_ANDROID_PERFTEST_SRC_MAIN_JNI_TT_TEXT_MANAGER_H_
#define DEMOS_ANDROID_PERFTEST_SRC_MAIN_JNI_TT_TEXT_MANAGER_H_

#include "src/textlayout/backend_resources.h"
#include "src/textlayout/font_descriptor_internal.h"
#include "src/textlayout/fontmgr_collection.h"
#include "src/textlayout/icu_wrapper.h"
#include "src/textlayout/layout_region.h"
#include "src/textlayout/paragraph.h"
#include "src/textlayout/style/paragraph_style.h"
#include "src/ports/platform_helper.h"
#include "src/textlayout/text_layout.h"
#include "src/capi/textra_text_context_internal.h"

#include <memory>

using namespace tttext;

class TTTextManager {
 public:
  TTTextManager();
  ~TTTextManager() = default;

  void CreateParagraph();
  void AddText(const char* content, float font_size, uint32_t color);
  LayoutRegion* LayoutContent(float height);
  FontManager* GetDefaultFontManager() {
    return font_collection_.GetDefaultFontManager();
  }
  LayoutRegion* GetRetgion() { return region_.get(); }

 private:
  FontmgrCollection font_collection_;
  std::unique_ptr<TextLayout> layout_;
  std::unique_ptr<Paragraph> paragraph;
  std::unique_ptr<textra_text_context_t> context_;
  std::unique_ptr<LayoutRegion> region_;
};

#endif  // DEMOS_ANDROID_PERFTEST_SRC_MAIN_JNI_TT_TEXT_MANAGER_H_
