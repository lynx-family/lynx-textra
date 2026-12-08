// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#import "TTTextView.h"

#include <textra/textra.h>

#include <memory>

@interface TTTextView ()

@end

@implementation TTTextView {
  textra_layout_region_t* region;
  textra_text_layout_t* layout;
  textra_text_context_t* context;
  textra_paragraph_t* paragraph;
  UIFont* font;
  CALayer* layer_;
  //  UIGraphicsImageRenderer *renderer;
  void* buffer;
  CGSize buffer_size;
}

- (instancetype)init {
  self = [super init];
  return self;
}

- (instancetype)initWithFrame:(CGRect)frame {
  self = [super initWithFrame:frame];
  if (self) {
  }
  return self;
}

- (instancetype)initWithCoder:(NSCoder*)coder {
  self = [super initWithCoder:coder];
  return self;
}

- (void)dealloc {
  free(buffer);
  textra_layout_region_destroy(region);
  textra_text_context_destroy(context);
  textra_paragraph_destroy(paragraph);
  textra_text_layout_destroy(layout);
}

- (CGContextRef)createBitmapContext {
  size_t bytesPerPixel = 4;  // Usually RGBA format
  size_t bytesPerRow = bytesPerPixel * buffer_size.width;
  size_t bitsPerComponent = 8;  // 8 bits per color component

  CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
  CGContextRef context = CGBitmapContextCreate(
      buffer, buffer_size.width, buffer_size.height, bitsPerComponent,
      bytesPerRow, colorSpace, kCGImageAlphaPremultipliedLast);

  CGColorSpaceRelease(colorSpace);

  return context;
}

- (void)createParagraph {
  textra_layout_region_destroy(region);
  region = nullptr;
  textra_text_context_reset(context);
  textra_paragraph_destroy(paragraph);
  textra_paragraph_options_t options{};
  options.struct_size = sizeof(options);
  textra_paragraph_create(&options, &paragraph);
  textra_paragraph_style_t* style = nullptr;
  textra_paragraph_style_create(&style);
  textra_paragraph_style_set_horizontal_alignment(
      style, TEXTRA_HORIZONTAL_ALIGNMENT_LEFT);
  textra_paragraph_set_paragraph_style(paragraph, style);
  textra_paragraph_style_destroy(style);
}

- (void)addTextRunWithContent:(const char*)text
                        color:(uint32_t)color
                     fontSize:(uint32_t)size {
  textra_style_t* style = nullptr;
  textra_style_create(&style);
  textra_font_descriptor_t* descriptor = nullptr;
  textra_font_descriptor_create(&descriptor);
  textra_typeface_options_t face{};
  face.struct_size = sizeof(face);
  face.backend = TEXTRA_RENDERING_BACKEND_IOS;
  face.native_font = (__bridge void*)font;
  textra_font_descriptor_set_typeface(descriptor, &face);
  textra_style_set_font_descriptor(style, descriptor);
  textra_style_set_text_size(style, size);
  textra_style_set_foreground_color(style, color);
  textra_paragraph_add_text_run(paragraph, style, text,
                                static_cast<uint32_t>(strlen(text)));
  textra_font_descriptor_destroy(descriptor);
  textra_style_destroy(style);
}

- (void)layoutWithContent {
  textra_text_context_reset(context);
  textra_layout_region_destroy(region);
  region = nullptr;
  textra_layout_region_options_t options{};
  options.struct_size = sizeof(options);
  options.width = self.bounds.size.width;
  options.height = self.bounds.size.height;
  options.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
  textra_layout_region_create(&options, &region);
  textra_layout_flow_t flow;
  textra_text_layout_layout(layout, paragraph, region, context, &flow);
}

- (void)layoutSubviews {
  [super layoutSubviews];
  self.backgroundColor = [UIColor grayColor];

  if (CGSizeEqualToSize(self.bounds.size, CGSizeZero)) {
    return;
  }

  if (region && CGSizeEqualToSize(self.bounds.size, buffer_size)) return;
  if (!layout) {
    textra_text_layout_options_t options{};
    options.struct_size = sizeof(options);
    options.backend = TEXTRA_RENDERING_BACKEND_IOS;
    textra_text_layout_create(&options, &layout);
    textra_text_context_create(&context);
  }
  font = [UIFont systemFontOfSize:24];
  layer_ = [CALayer layer];
  layer_.frame =
      CGRectMake(0, 0, self.bounds.size.width, self.bounds.size.height);

  buffer_size = CGSizeMake(self.bounds.size.width, 2000);
  free(buffer);
  buffer = calloc(buffer_size.height, 4 * buffer_size.width);

  //  renderer = [[UIGraphicsImageRenderer alloc]
  //  initWithSize:self.bounds.size]; renderer = [[UIGraphicsImageRenderer
  //  alloc] initWithSize:CGSizeMake(self.bounds.size.width, 1000)];
}

- (void)drawOnLayer {
  //  UIImage *image = [renderer
  //  imageWithActions:^(UIGraphicsImageRendererContext * _Nonnull context) {
  //    CGContextRef cgContext = context.CGContext;
  CGContextRef context = [self createBitmapContext];
  textra_canvas_t canvas{};
  canvas.struct_size = sizeof(canvas);
  canvas.backend = TEXTRA_RENDERING_BACKEND_IOS;
  canvas.native_canvas = context;
  if (!textra_native_canvas_callbacks_initialize(&canvas)) {
    textra_layout_drawer_options_t options{};
    options.struct_size = sizeof(options);
    options.canvas = &canvas;
    textra_layout_drawer_t* drawer = nullptr;
    if (!textra_layout_drawer_create(&options, &drawer)) {
      textra_layout_drawer_draw_region(drawer, region);
      textra_layout_drawer_destroy(drawer);
    }
    canvas.callbacks->destroy(canvas.native_canvas);
  }
  CGContextRelease(context);
  //  }];
}
// Only override drawRect: if you perform custom drawing.
// An empty implementation adversely affects performance during animation.
- (void)drawRect:(CGRect)rect {
  [super drawRect:rect];
  if (region == nullptr) return;
  textra_canvas_t canvas{};
  canvas.struct_size = sizeof(canvas);
  canvas.backend = TEXTRA_RENDERING_BACKEND_IOS;
  canvas.native_canvas = UIGraphicsGetCurrentContext();
  if (!textra_native_canvas_callbacks_initialize(&canvas)) {
    textra_layout_drawer_options_t options{};
    options.struct_size = sizeof(options);
    options.canvas = &canvas;
    textra_layout_drawer_t* drawer = nullptr;
    if (!textra_layout_drawer_create(&options, &drawer)) {
      textra_layout_drawer_draw_region(drawer, region);
      textra_layout_drawer_destroy(drawer);
    }
    canvas.callbacks->destroy(canvas.native_canvas);
  }
}

@end
