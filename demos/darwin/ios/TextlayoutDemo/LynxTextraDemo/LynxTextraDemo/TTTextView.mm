// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#import "TTTextView.h"

#include <memory>

#include "paragraph_test.h"

@interface TTTextView () {
  textra_text_layout_t* layout_;
  textra_text_context_t* context_;
  textra_paragraph_t* paragraph_;
  textra_layout_region_t* layout_region_;
}
@end

@implementation TTTextView

- (instancetype)initWithFrame:(CGRect)frame {
  self = [super initWithFrame:frame];
  textra_text_layout_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_IOS;
  textra_text_layout_create(&options, &layout_);
  textra_text_context_create(&context_);
  return self;
}

- (void)dealloc {
  textra_layout_region_destroy(layout_region_);
  textra_text_context_destroy(context_);
  textra_paragraph_destroy(paragraph_);
  textra_text_layout_destroy(layout_);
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
  textra_layout_region_destroy(layout_region_);
  layout_region_ = nullptr;
  textra_text_context_reset(context_);
  textra_paragraph_destroy(paragraph_);
  textra_paragraph_options_t paragraph_options{};
  paragraph_options.struct_size = sizeof(paragraph_options);
  textra_paragraph_create(&paragraph_options, &paragraph_);
  textra_font_descriptor_t* descriptor = nullptr;
  textra_font_descriptor_create(&descriptor);
  textra_font_style_t font_style{500, 5, 0};
  textra_font_descriptor_set_font_style(descriptor, &font_style);
  textra_style_t* style = nullptr;
  textra_style_create(&style);
  textra_style_set_font_descriptor(style, descriptor);
  textra_style_set_text_size(style, 24);
  textra_paragraph_add_text_run(paragraph_, style, str,
                                static_cast<uint32_t>(strlen(str)));
  textra_style_destroy(style);
  textra_font_descriptor_destroy(descriptor);
  textra_layout_region_options_t options{};
  options.struct_size = sizeof(options);
  options.width = size.width;
  options.height = size.height;
  options.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  textra_layout_region_create(&options, &layout_region_);
  textra_layout_flow_t flow;
  textra_text_layout_layout(layout_, paragraph_, layout_region_, context_,
                            &flow);
}

// Only override drawRect: if you perform custom drawing.
// An empty implementation adversely affects performance during animation.
- (void)drawRect:(CGRect)rect {
  [super drawRect:rect];
  UIGraphicsGetCurrentContext();
  if (!layout_region_) return;
  textra_canvas_t canvas{};
  canvas.struct_size = sizeof(canvas);
  canvas.backend = TEXTRA_RENDERING_BACKEND_IOS;
  canvas.native_canvas = UIGraphicsGetCurrentContext();
  if (textra_native_canvas_callbacks_initialize(&canvas)) return;
  canvas.callbacks->draw_color(canvas.native_canvas, 0xFFFFFFFF);
  textra_layout_drawer_options_t options{};
  options.struct_size = sizeof(options);
  options.canvas = &canvas;
  textra_layout_drawer_t* drawer = nullptr;
  if (!textra_layout_drawer_create(&options, &drawer)) {
    textra_layout_drawer_draw_region(drawer, layout_region_);
    textra_layout_drawer_destroy(drawer);
  }
  canvas.callbacks->destroy(canvas.native_canvas);
}

- (void)layoutSubviews {
  //  auto safe_area = UIEdgeInsetsInsetRect(self.frame, self.safeAreaInsets);
  [self LayoutParagraphWithSize:self.frame.size];
}

+ (void)TestWithId:(int32_t)id
          onCanvas:(textra_canvas_t*)canvas
    fontCollection:(const textra_text_layout_options_t*)options {
  ParagraphTest paragraph_test(*options);
  paragraph_test.TestWithId(canvas, 500, id);
}
@end
