// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#import "TTTextTestView.h"

#include <CoreText/CoreText.h>
#include <json_parser/json_parser.h>

#include <memory>
#include <unordered_map>

#import "JsonDataManager.h"
#include "paragraph_test.h"

namespace {
// Demo-only bundled-font aliases. Native font/canvas implementations stay
// private.
struct DemoAssetFonts {
  std::unordered_map<std::string, CTFontRef> fonts;
};
void AddAssetFont(DemoAssetFonts& state, const char* family, CTFontRef font) {
  auto& slot = state.fonts[family];
  if (slot) CFRelease(slot);
  slot = static_cast<CTFontRef>(CFRetain(font));
}
textra_font_manager_options_t CreateAssetFontManager(DemoAssetFonts* state) {
  static const auto callbacks = [] {
    textra_backend_font_manager_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void*) {};
    a.count_families = [](void*, void* p, int32_t* out) -> textra_status_t {
      *out = static_cast<DemoAssetFonts*>(p)->fonts.size();
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style = [](void*, void* p, const char* family,
                              const textra_font_style_t*,
                              void** out) -> textra_status_t {
      auto& fonts = static_cast<DemoAssetFonts*>(p)->fonts;
      auto i = fonts.find(family ? family : "");
      *out =
          i == fonts.end() ? nullptr : const_cast<void*>(CFRetain(i->second));
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style_literal = a.match_family_style;
    a.match_generic_family = [](void*, void*, const char*,
                                const textra_font_style_t*,
                                void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.legacy_make_typeface = a.match_generic_family;
    a.legacy_make_typeface_literal = a.match_generic_family;
    a.match_family_style_character = [](void*, void*, const char*,
                                        const textra_font_style_t*,
                                        const char* const*, uint32_t, uint32_t,
                                        void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.make_from_file = [](void*, void*, const char*, int32_t,
                          void** out) -> textra_status_t {
      *out = nullptr;
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  options.font_manager = state;
  options.manager_callbacks = &callbacks;
  static const auto typeface_callbacks = [] {
    textra_backend_typeface_api_t api{};
    api.struct_size = sizeof(api);
    api.version = TEXTRA_ABI_VERSION;
    api.destroy = [](void*, void* face) { CFRelease(face); };
    api.get_native_font = [](void*, void* face, const void** out) {
      *out = face;
      return TEXTRA_STATUS_OK;
    };
    api.font_style = [](void*, void* face, textra_font_style_t* out) {
      auto traits = CTFontGetSymbolicTraits(static_cast<CTFontRef>(face));
      *out = {traits & kCTFontBoldTrait ? 700 : 400, 5,
              static_cast<uint8_t>(traits & kCTFontItalicTrait ? 1 : 0)};
      return TEXTRA_STATUS_OK;
    };
    return api;
  }();
  options.typeface_callbacks = &typeface_callbacks;
  return options;
}
}  // namespace

@interface TTTextTestView () {
  std::unique_ptr<DemoAssetFonts> assets_;
  textra_font_manager_options_t asset_options_;
  textra_text_layout_options_t layout_options_;
  // For cpp test case
  std::unique_ptr<ParagraphTest> paragraph_test_;
  NSInteger testId_;
  // For json test case
  JsonDataManager* jsonDataManager_;
  NSString* jsonFileName_;
}
@end

@implementation TTTextTestView

- (void)registerFontWithName:(NSString*)fontFileName
                          to:(DemoAssetFonts*)fontmgr
                          as:(const char*)font_name {
  // 1. Get font file path
  NSString* fontPath = [[NSBundle mainBundle] pathForResource:fontFileName
                                                       ofType:nil];
  if (!fontPath) {
    NSLog(@"Cannot find typeface file: %@", fontFileName);
    return;
  }

  CGDataProviderRef cg_data = CGDataProviderCreateWithFilename(
      [fontPath cStringUsingEncoding:kCFStringEncodingUTF8]);
  if (!cg_data) return;
  auto graphics_font = CGFontCreateWithDataProvider(cg_data);
  CGDataProviderRelease(cg_data);
  if (!graphics_font) return;
  auto font = CTFontCreateWithGraphicsFont(graphics_font, 24, nullptr, nullptr);
  CGFontRelease(graphics_font);
  if (!font) return;
  AddAssetFont(*fontmgr, font_name, font);
  CFRelease(font);
}

- (instancetype)initWithFrame:(CGRect)frame {
  self = [super initWithFrame:frame];
  auto assets = std::make_unique<DemoAssetFonts>();
  [self registerFontWithName:@"Inter/Inter-VariableFont_opsz,wght.ttf"
                          to:assets.get()
                          as:"Inter"];
  [self registerFontWithName:@"Noto_Sans_CJK/NotoSansCJK-Regular.ttc"
                          to:assets.get()
                          as:"NotoSansCJK"];
  assets_ = std::move(assets);
  asset_options_ = CreateAssetFontManager(assets_.get());
  layout_options_ = {};
  layout_options_.struct_size = sizeof(layout_options_);
  layout_options_.backend = TEXTRA_RENDERING_BACKEND_IOS;
  layout_options_.asset_font_manager = &asset_options_;
  paragraph_test_ = std::make_unique<ParagraphTest>(layout_options_);
  testId_ = 0;
  jsonFileName_ = nil;
  jsonDataManager_ = [[JsonDataManager alloc] init];
  return self;
}

- (void)setTestId:(NSInteger)testId {
  testId_ = testId;
  jsonFileName_ = nil;
  [self setNeedsDisplay];
}

- (void)setJsonFileName:(NSString*)jsonFileName {
  jsonFileName_ = jsonFileName;
  testId_ = 0;
  [self setNeedsDisplay];
}

- (void)dealloc {
  paragraph_test_.reset();
  textra_text_layout_clear_shape_cache();
  for (auto& font : assets_->fonts) CFRelease(font.second);
}

// Only override drawRect: if you perform custom drawing.
// An empty implementation adversely affects performance during animation.
- (void)drawRect:(CGRect)rect {
  [super drawRect:rect];
  UIGraphicsGetCurrentContext();
  textra_canvas_t ios_canvas{};
  ios_canvas.struct_size = sizeof(ios_canvas);
  ios_canvas.backend = TEXTRA_RENDERING_BACKEND_IOS;
  ios_canvas.native_canvas = UIGraphicsGetCurrentContext();
  if (textra_native_canvas_callbacks_initialize(&ios_canvas)) return;
  ios_canvas.callbacks->draw_color(ios_canvas.native_canvas, 0xFFFFFFFF);

  // If JSON file name exists, use JSON file for testing
  if (jsonFileName_) {
    [self drawJsonTest:&ios_canvas];
  } else {
    // Otherwise use C++ test case
    paragraph_test_->TestWithId(&ios_canvas, self.frame.size.width, testId_);
  }
  ios_canvas.callbacks->destroy(ios_canvas.native_canvas);
}

- (void)drawJsonTest:(textra_canvas_t*)ios_canvas {
  // Read JSON file content
  NSString* jsonContent =
      [jsonDataManager_ getJsonContentForFile:jsonFileName_];
  if (!jsonContent) {
    return;
  }

  std::string jsonString = [jsonContent UTF8String];
  auto jsonDoc = ttoffice::tttext::ParseJsonStringIntoTTTextObject(jsonString);

  auto region =
      ttoffice::tttext::LayoutJsonDocument(jsonDoc.get(), layout_options_);
  textra_layout_drawer_options_t options{};
  options.struct_size = sizeof(options);
  options.canvas = ios_canvas;
  textra_layout_drawer_t* drawer = nullptr;
  if (!textra_layout_drawer_create(&options, &drawer)) {
    textra_layout_drawer_draw_region(drawer, region.get());
    textra_layout_drawer_destroy(drawer);
  }
}

@end
