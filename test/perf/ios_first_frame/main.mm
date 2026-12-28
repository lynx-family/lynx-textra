// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#import <UIKit/UIKit.h>
#include <textra/textra.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
constexpr int kWidth = 384;
constexpr int kHeight = 512;

template <typename T, void (*Destroy)(T*)>
using OwnedTextra = std::unique_ptr<T, decltype(Destroy)>;
double Micros(Clock::time_point a, Clock::time_point b) {
  return std::chrono::duration<double, std::micro>(b - a).count();
}
uint64_t Mix(uint64_t hash, uint64_t value) {
  return (hash ^ value) * 1099511628211ull;
}

struct TextraFrame {
  textra_canvas_t canvas{};
  OwnedTextra<textra_layout_drawer_t, textra_layout_drawer_destroy> drawer{
      nullptr, textra_layout_drawer_destroy};
  OwnedTextra<textra_text_layout_t, textra_text_layout_destroy> layout{
      nullptr, textra_text_layout_destroy};
  OwnedTextra<textra_paragraph_t, textra_paragraph_destroy> paragraph{
      nullptr, textra_paragraph_destroy};
  OwnedTextra<textra_layout_region_t, textra_layout_region_destroy> region{
      nullptr, textra_layout_region_destroy};
  OwnedTextra<textra_text_context_t, textra_text_context_destroy> context{
      nullptr, textra_text_context_destroy};
  OwnedTextra<textra_style_t, textra_style_destroy> style{nullptr,
                                                          textra_style_destroy};
  OwnedTextra<textra_paragraph_style_t, textra_paragraph_style_destroy>
      paragraph_style{nullptr, textra_paragraph_style_destroy};
  std::string text;
  CGContextRef cg;
  TextraFrame(CGContextRef target, const char* input, bool rtl)
      : text(input), cg(target) {
    constexpr auto backend = TEXTRA_RENDERING_BACKEND_IOS;
    textra_text_layout_options_t layout_options{};
    layout_options.struct_size = sizeof(layout_options);
    layout_options.backend = backend;
    textra_text_layout_t* engine = nullptr;
    if (textra_text_layout_create(&layout_options, &engine)) abort();
    layout.reset(engine);

    textra_text_context_t* text_context = nullptr;
    if (textra_text_context_create(&text_context)) abort();
    context.reset(text_context);
    textra_style_t* text_style = nullptr;
    if (textra_style_create(&text_style)) abort();
    style.reset(text_style);
    textra_paragraph_style_t* paragraph_options = nullptr;
    if (textra_paragraph_style_create(&paragraph_options)) abort();
    paragraph_style.reset(paragraph_options);
    if (textra_text_context_set_feature(
            context.get(), TEXTRA_FEATURE_DISABLE_SHAPE_CACHE, false) ||
        textra_style_set_text_size(style.get(), 16) ||
        textra_style_set_foreground_color(style.get(), 0xff000000) ||
        textra_paragraph_style_set_write_direction(
            paragraph_style.get(),
            rtl ? TEXTRA_WRITE_DIRECTION_RTL : TEXTRA_WRITE_DIRECTION_LTR))
      abort();

    canvas.struct_size = sizeof(canvas);
    canvas.backend = backend;
    canvas.native_canvas = cg;
    if (textra_native_canvas_callbacks_initialize(&canvas)) abort();
    const textra_layout_drawer_options_t drawer_options{
        sizeof(drawer_options), &canvas, nullptr, nullptr};
    textra_layout_drawer_t* layout_drawer = nullptr;
    if (!textra_layout_drawer_create(&drawer_options, &layout_drawer))
      drawer.reset(layout_drawer);
  }
  ~TextraFrame() {
    region.reset();
    context.reset();
    paragraph.reset();
    drawer.reset();
    if (canvas.callbacks && canvas.callbacks->destroy)
      canvas.callbacks->destroy(canvas.native_canvas);
  }
  bool SetupFrame() {
    const textra_paragraph_options_t paragraph_options{
        sizeof(paragraph_options), TEXTRA_PARAGRAPH_TYPE_GENERAL};
    textra_paragraph_t* next_paragraph = nullptr;
    if (textra_paragraph_create(&paragraph_options, &next_paragraph))
      return false;
    paragraph.reset(next_paragraph);
    if (textra_paragraph_set_paragraph_style(paragraph.get(),
                                             paragraph_style.get()) ||
        textra_paragraph_add_text_run(paragraph.get(), style.get(), text.data(),
                                      static_cast<uint32_t>(text.size())))
      return false;
    textra_layout_region_options_t region_options{};
    region_options.struct_size = sizeof(region_options);
    region_options.width = kWidth;
    region_options.height = kHeight;
    region_options.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
    region_options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
    textra_layout_region_t* next_region = nullptr;
    if (textra_layout_region_create(&region_options, &next_region))
      return false;
    region.reset(next_region);
    return true;
  }

  bool Layout() {
    textra_layout_flow_t flow;
    return !textra_text_layout_layout(layout.get(), paragraph.get(),
                                      region.get(), context.get(), &flow) &&
           flow == TEXTRA_LAYOUT_FLOW_NORMAL;
  }

  bool Draw(uint32_t* line_count) {
    textra_layout_region_metrics_t metrics{};
    metrics.struct_size = sizeof(metrics);
    if (textra_layout_region_get_metrics(region.get(), &metrics) ||
        !metrics.line_count ||
        textra_layout_drawer_draw_region(drawer.get(), region.get()))
      return false;
    *line_count = metrics.line_count;
    CGContextFlush(cg);
    return true;
  }
};
}  // namespace

int main(int argc, char** argv) {
  @autoreleasepool {
    if (argc != 4) return 2;
    NSArray* cases = [NSJSONSerialization
        JSONObjectWithData:[NSData dataWithContentsOfFile:@(argv[1])]
                   options:0
                     error:nil][@"cases"];
    const int index = atoi(argv[2]);
    const int mode = atoi(argv[3]);
    if (index < 0 || static_cast<NSUInteger>(index) >= cases.count ||
        mode < 0 || mode > 3)
      return 2;
    std::vector<uint8_t> data(kWidth * kHeight * 4, 255);
    auto space = CGColorSpaceCreateDeviceRGB();
    auto cg = CGBitmapContextCreate(data.data(), kWidth, kHeight, 8, kWidth * 4,
                                    space, kCGImageAlphaPremultipliedLast);
    if (!cg) abort();
    CGContextTranslateCTM(cg, 0, kHeight);
    CGContextScaleCTM(cg, 1, -1);
    NSDictionary* c = cases[index];
    NSString* s = c[@"text"];
    bool rtl = [c[@"rtl"] boolValue];
    const char* name = [c[@"id"] UTF8String];
    const char* input = s.UTF8String;
    // Modes 0 and 1 use fixed prewarming. Modes 2 and 3 skip it.
    const bool tk = mode & 1;
    auto run = [&](NSString* s, const char* input, bool rtl, bool warm) {
      auto start = Clock::now(), init = start, setup = start, layout = start,
           draw = start;
      uint32_t lines = 0;
      uint64_t geo = 0;
      if (!tk) {
        TextraFrame b(cg, input, rtl);
        init = Clock::now();
        if (!b.drawer || !b.SetupFrame()) abort();
        setup = Clock::now();
        if (!b.Layout()) abort();
        layout = Clock::now();
        if (!b.Draw(&lines)) abort();
        draw = Clock::now();
        if (warm) return;
        for (unsigned i = 0; i < lines; i++) {
          textra_text_line_metrics_t m;
          textra_text_range_t range;
          if (textra_text_line_get_metrics(b.region.get(), i, &m) ||
              textra_text_line_get_char_range(b.region.get(), i, &range))
            abort();
          for (float v : {m.bounds.left, m.bounds.right, m.bounds.top,
                          m.baseline, m.bounds.bottom})
            geo = Mix(geo, llround(v * 65536));
          geo = Mix(Mix(geo, range.start), range.end);
        }
      } else {
        NSLayoutManager* lm = [NSLayoutManager new];
        NSTextStorage* ts = [NSTextStorage new];
        NSTextContainer* tc =
            [[NSTextContainer alloc] initWithSize:CGSizeMake(kWidth, kHeight)];
        tc.lineFragmentPadding = 0;
        [ts addLayoutManager:lm];
        [lm addTextContainer:tc];
        NSMutableParagraphStyle* ps = [NSMutableParagraphStyle new];
        ps.baseWritingDirection =
            rtl ? NSWritingDirectionRightToLeft : NSWritingDirectionLeftToRight;
        ps.alignment = NSTextAlignmentLeft;
        NSDictionary* attr = @{
          NSFontAttributeName : [UIFont systemFontOfSize:16],
          NSParagraphStyleAttributeName : ps,
          NSForegroundColorAttributeName : UIColor.blackColor
        };
        init = Clock::now();
        NSAttributedString* str =
            [[NSAttributedString alloc] initWithString:s attributes:attr];
        [ts setAttributedString:str];
        setup = Clock::now();
        [lm ensureLayoutForTextContainer:tc];
        NSRange range = [lm glyphRangeForTextContainer:tc];
        layout = Clock::now();
        UIGraphicsPushContext(cg);
        [lm drawGlyphsForGlyphRange:range atPoint:CGPointZero];
        UIGraphicsPopContext();
        CGContextFlush(cg);
        draw = Clock::now();
        if (warm) return;
        if (!range.length || NSMaxRange(range) != lm.numberOfGlyphs) abort();
        for (NSUInteger i = 0; i < range.length;) {
          NSRange frag;
          [lm lineFragmentRectForGlyphAtIndex:i effectiveRange:&frag];
          if (NSMaxRange(frag) <= i) abort();
          i = NSMaxRange(frag);
          lines++;
        }
      }
      uint64_t pix = 1;
      bool ink = false;
      for (auto v : data) {
        pix = Mix(pix, v);
        if (v != 255) ink = true;
      }
      if (!ink) abort();
      printf("%s %.2f %.2f %.2f %.2f %.2f %.2f %u %llu %llu\n", name,
             Micros(start, init), Micros(init, setup), Micros(setup, layout),
             Micros(layout, draw), Micros(start, layout), Micros(start, draw),
             lines, geo, pix);
    };
    auto t = Clock::now();
    if (mode < 2) {
      @autoreleasepool {
        // Include all system weights and their fallback lists in warmup.
        if (!tk && textra_text_layout_preload(TEXTRA_RENDERING_BACKEND_IOS))
          abort();
        NSString* seed =
            @"Welcome 欢迎 😀 مرحبا สวัสดี नमस्ते বাংলা தமிழ் שלום Καλημέρα Привет "
            @"こんにちは 안녕 ꦏ ꔀ ກ ᬓ ᚱ ཀ ᮊ";
        run(seed, seed.UTF8String, false, true);
        // ShapeCache is shared across engines within a process.
        if (!tk) textra_text_layout_clear_shape_cache();
      }
    }
    auto cost = mode < 2 ? Micros(t, Clock::now()) : 0.;
    memset(data.data(), 255, data.size());
    printf("%.2f ", cost);
    run(s, input, rtl, false);
    CGContextRelease(cg);
    CGColorSpaceRelease(space);
  }
}
