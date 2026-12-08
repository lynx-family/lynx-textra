// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#import "TTTextView.h"

#include <memory>

#include "paragraph_test.h"
#include "src/capi/textra_text_context_internal.h"
#include "src/ports/platform_helper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/fontmgr_collection.h"
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/layout_region.h"
#include "src/textlayout/paragraph.h"
#include "src/textlayout/style/style.h"
#include "src/textlayout/text_layout.h"

@interface TTTextView () {
  std::unique_ptr<TextLayout> layout_;
  std::unique_ptr<textra_text_context_t> context_;
  std::unique_ptr<Paragraph> paragraph_;
  std::unique_ptr<LayoutRegion> layout_region_;
  std::unique_ptr<FontmgrCollection> font_collection_;
}
@end

@implementation TTTextView

- (instancetype)initWithFrame:(CGRect)frame {
  self = [super initWithFrame:frame];
  auto fontmgr = ttoffice::tttext::AdoptFontManager(
      CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr));
  font_collection_ = std::make_unique<FontmgrCollection>(std::move(fontmgr));
  layout_ = std::make_unique<TextLayout>(font_collection_.get(),
                                         RenderingBackend::kIOS);
  context_ = std::make_unique<textra_text_context_t>();
  paragraph_ = Paragraph::Create();
  return self;
}

- (void)dealloc {
}

- (void)LayoutParagraphWithSize:(CGSize)size {
  //  auto str =
  //      "如果上面加上一行。This is a line of English "
  //      "text.\n上面再加上一行。\n\"[ Chapter 1 ]\"هذا نص عربي لا معنى له ،
  //      فقط " "لأغراض الاختبار ، طالما أنه طويل بما فيه الكفاية ، فكل شيء آخر
  //      لا " "يهم.";
  //    auto str = "❄️ 冬日慵懒🤗🤗🤗测试中文能看到中文吗🤗🤗🤗";
  auto str = "عربي";
  //  auto str = "میں بہت بڑا مداح ہوں!";
  //  auto str = "❄️ 冬日慵懒";
  FontDescriptor fd = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  std::unique_ptr<FontDescriptor, decltype(&textra_font_descriptor_reset)>
      fd_cleanup(&fd, textra_font_descriptor_reset);
  fd.font_style = {500, 5, 0};
  tttext::Style style;
  style.SetFontDescriptor(fd);
  style.SetTextSize(24);
  paragraph_->AddTextRun(&style, str);
  layout_region_ = std::make_unique<LayoutRegion>(size.width, size.height);
  layout_->Layout(paragraph_.get(), layout_region_.get(), *context_);
}

// Only override drawRect: if you perform custom drawing.
// An empty implementation adversely affects performance during animation.
- (void)drawRect:(CGRect)rect {
  [super drawRect:rect];
  UIGraphicsGetCurrentContext();
  auto ios_canvas = ttoffice::tttext::CanvasOwner(
      CreatePlatformCanvas(GetDefaultRenderingBackend(),
                           UIGraphicsGetCurrentContext(), nullptr),
      DestroyPlatformCanvas);
  ttoffice::tttext::CanvasDrawColor(ios_canvas.get(), 0xFFFFFFFF);
  LayoutDrawer layout_drawer(ios_canvas.get());
  layout_drawer.DrawLayoutPage(layout_region_.get());
}

- (void)layoutSubviews {
  //  auto safe_area = UIEdgeInsetsInsetRect(self.frame, self.safeAreaInsets);
  [self LayoutParagraphWithSize:self.frame.size];
}

+ (void)TestWithId:(int32_t)id
          onCanvas:(Canvas*)canvas
    fontCollection:(FontmgrCollection*)font_collection {
  ParagraphTest paragraph_test(RenderingBackend::kIOSSelfRendering,
                               font_collection);
  paragraph_test.TestWithId(canvas, 500, id);
}
@end
