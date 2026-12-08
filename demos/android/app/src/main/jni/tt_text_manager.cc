// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "tt_text_manager.h"

#include "src/ports/platform_helper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/text_layout.h"

TTTextManager::TTTextManager()
    : font_collection_(ttoffice::tttext::AdoptFontManager(
          CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr))) {
  layout_ = std::make_unique<TextLayout>(&font_collection_,
                                         RenderingBackend::kAndroid);
  context_ = std::make_unique<textra_text_context_t>();
  context_->SetSkipSpacingBeforeFirstLine(false);
  context_->SetLastLineCanOverflow(false);
}
void TTTextManager::CreateParagraph() {
  paragraph = Paragraph::Create();
  auto& ppr = paragraph->GetParagraphStyle();
  ppr.SetHorizontalAlign(ParagraphHorizontalAlignment::kLeft);
  region_ = nullptr;
}
void TTTextManager::AddText(const char* content, float font_size,
                            uint32_t color) {
  ttoffice::tttext::Style run_pr;
  run_pr.SetTextSize(font_size);
  run_pr.SetForegroundColor(textra_color_t(color));
  paragraph->AddTextRun(&run_pr, content);
}

LayoutRegion* TTTextManager::LayoutContent(float height) {
  context_->Reset();
  region_ = std::make_unique<LayoutRegion>(500, height, LayoutMode::kDefinite,
                                           LayoutMode::kAtMost);
  layout_->Layout(paragraph.get(), region_.get(), *context_);
  return region_.get();
}
