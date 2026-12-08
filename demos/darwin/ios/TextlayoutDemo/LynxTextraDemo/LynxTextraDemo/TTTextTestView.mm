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
#include "src/ports/platform_helper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/fontmgr_collection.h"
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/layout_region.h"
#include "src/textlayout/paragraph.h"
#include "src/textlayout/style/style.h"
#include "src/textlayout/text_layout.h"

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
FontManagerOwner CreateAssetFontManager(std::unique_ptr<DemoAssetFonts> state,
                                        FontManager* native) {
  static const auto callbacks = [] {
    textra_backend_font_manager_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.destroy = [](void*, void* p) {
      auto* s = static_cast<DemoAssetFonts*>(p);
      for (auto& f : s->fonts) CFRelease(f.second);
      delete s;
    };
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
  options.font_manager = state.get();
  options.manager_callbacks = &callbacks;
  options.typeface_callbacks = &native->typeface_callbacks;
  auto result = AdoptFontManager(textra_font_manager_create_callback_resource(
      options.manager_callbacks, options.typeface_callbacks, options.userdata,
      options.font_manager, static_cast<uint32_t>(RenderingBackend::kIOS)));
  if (result) state.release();
  return result;
}
}  // namespace

@interface TTTextTestView () {
  std::unique_ptr<FontmgrCollection> font_collection_;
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
  auto fontmgr = ttoffice::tttext::AdoptFontManager(
      CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr));
  auto assets = std::make_unique<DemoAssetFonts>();
  [self registerFontWithName:@"Inter/Inter-VariableFont_opsz,wght.ttf"
                          to:assets.get()
                          as:"Inter"];
  [self registerFontWithName:@"Noto_Sans_CJK/NotoSansCJK-Regular.ttc"
                          to:assets.get()
                          as:"NotoSansCJK"];
  font_collection_ = std::make_unique<FontmgrCollection>(std::move(fontmgr));
  font_collection_->SetAssetFontManager(CreateAssetFontManager(
      std::move(assets), font_collection_->GetDefaultFontManager()));
  paragraph_test_ = std::make_unique<ParagraphTest>(RenderingBackend::kIOS,
                                                    font_collection_.get());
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

  // If JSON file name exists, use JSON file for testing
  if (jsonFileName_) {
    [self drawJsonTest:ios_canvas.get()];
  } else {
    // Otherwise use C++ test case
    paragraph_test_->TestWithId(ios_canvas.get(), self.frame.size.width,
                                testId_);
  }
}

- (void)drawJsonTest:(Canvas*)ios_canvas {
  // Read JSON file content
  NSString* jsonContent =
      [jsonDataManager_ getJsonContentForFile:jsonFileName_];
  if (!jsonContent) {
    return;
  }

  std::string jsonString = [jsonContent UTF8String];
  auto jsonDoc = ttoffice::tttext::ParseJsonStringIntoTTTextObject(jsonString);

  auto layoutRegion = ttoffice::tttext::LayoutJsonDocument(
      jsonDoc.get(), font_collection_.get(),
      ttoffice::tttext::RenderingBackend::kIOS);

  LayoutDrawer drawer(ios_canvas);
  drawer.DrawLayoutPage(layoutRegion.get());
}

@end
