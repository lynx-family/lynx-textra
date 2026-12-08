// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "textra_test.h"

#include <textra/textra.h>

#include "src/ports/platform_helper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/fontmgr_collection.h"
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/style/style.h"
#include "src/textlayout/text_layout.h"

void TextraBuildParagraph(void* ctx, const std::string& content) {
  auto context = (TextraContext*)ctx;
  context->context_ = std::make_unique<textra_text_context_t>();
  auto font_manager = ttoffice::tttext::AdoptFontManager(
      CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr));
  context->fonts_ = std::make_unique<tttext::FontmgrCollection>(font_manager);
  context->layout_ = std::make_unique<tttext::TextLayout>(
      context->fonts_.get(), tttext::RenderingBackend::kOHOS);
  context->paragraph_ = tttext::Paragraph::Create();
  tttext::Style style;
  style.SetTextSize(24);
  style.SetForegroundColor(textra_color_t(0xFFFF0000));
  context->paragraph_->AddTextRun(&style, content.c_str());
}
void TextraLayoutParagraph(void* ctx, double width) {
  auto context = (TextraContext*)ctx;
  context->region_ =
      std::make_unique<tttext::LayoutRegion>(width, tttext::LAYOUT_MAX_UNITS);
  context->layout_->Layout(context->paragraph_.get(), context->region_.get(),
                           *(context->context_));
}
void TextraDrawParagraph(void* ctx, OH_Drawing_Canvas* canvas) {
  auto context = (TextraContext*)ctx;
  if (context == nullptr || context->region_ == nullptr || canvas == nullptr)
    return;
  auto textra_canvas = ttoffice::tttext::CanvasOwner(
      CreatePlatformCanvas(GetDefaultRenderingBackend(), canvas, nullptr),
      DestroyPlatformCanvas);
  ttoffice::tttext::CanvasTranslate(textra_canvas.get(), 0, 0);
  tttext::LayoutDrawer drawer(textra_canvas.get());
  drawer.DrawLayoutPage(context->region_.get());
}
