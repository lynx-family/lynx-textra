// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
// Verify private C factories with the native graphics SDK. Concrete backend
// implementation headers must never be needed here.
#include "src/ports/platform_helper.h"

#import <AppKit/AppKit.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <textra/textra.h>

#include <cstdio>
#include <cstdlib>

#include "src/capi/textra_text_context_internal.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/fontmgr_collection.h"
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/text_layout.h"
#include "test/capi/backend_operations_test_support.h"

#define CHECK(condition)                                                   \
  do {                                                                     \
    if (!(condition)) {                                                    \
      std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
      std::abort();                                                        \
    }                                                                      \
  } while (0)

int main() {
  using ttoffice::tttext::RenderingBackend;
  static_assert(sizeof(RenderingBackend) == sizeof(textra_rendering_backend_t));
  static_assert(static_cast<uint32_t>(RenderingBackend::kSkityCoreText) ==
                TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT);
  for (auto preferred : {RenderingBackend::kSkia, RenderingBackend::kSkity}) {
    const auto selected = static_cast<ttoffice::tttext::RenderingBackend>(
        textra_get_self_rendering_backend(
            static_cast<textra_rendering_backend_t>(preferred)));
    CHECK(textra_get_self_rendering_backend(
              static_cast<textra_rendering_backend_t>(preferred)) ==
          static_cast<textra_rendering_backend_t>(selected));
    CHECK(selected == (IsRenderingBackendAvailable(
                           static_cast<textra_rendering_backend_t>(preferred))
                           ? preferred
                           : RenderingBackend::kSkityCoreText));
    auto fonts = ttoffice::tttext::AdoptFontManager(
        CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr));
    ttoffice::tttext::FontmgrCollection collection(fonts);
    auto layout = ttoffice::tttext::TextLayout::Create(selected, &collection);
    CHECK(layout && layout->IsValid());
  }
  CHECK(static_cast<ttoffice::tttext::RenderingBackend>(
            textra_get_self_rendering_backend(
                static_cast<textra_rendering_backend_t>(
                    RenderingBackend::kMacOS))) == RenderingBackend::kInvalid);
  auto manager = ttoffice::tttext::AdoptFontManager(
      CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr));
  auto native_font = CTFontCreateWithName(CFSTR("Helvetica"), 20, nullptr);
  auto typeface = ttoffice::tttext::AdoptTypefaceRef(ImportPlatformTypeface(
      GetDefaultRenderingBackend(), native_font, manager.get()));
  CHECK(typeface);
  CFRelease(native_font);
  ttoffice::tttext::FontRef font(textra_font_create(typeface.get(), 20),
                                 textra_font_unref);
  const auto* metrics = textra_font_get_metrics(font.get());
  CHECK(metrics->font_size == 20);
  CHECK(metrics->descent >= 0);

  unsigned char pixels[64 * 64 * 4]{};
  auto color_space = CGColorSpaceCreateDeviceRGB();
  auto native_canvas = CGBitmapContextCreate(
      pixels, 64, 64, 8, 64 * 4, color_space, kCGImageAlphaPremultipliedLast);
  CGColorSpaceRelease(color_space);
  CHECK(native_canvas);
  auto canvas = ttoffice::tttext::CanvasOwner(
      CreatePlatformCanvas(GetDefaultRenderingBackend(), native_canvas,
                           nullptr),
      DestroyPlatformCanvas);
  CHECK(canvas);
  CHECK(TEXTRA_CANVAS_CALLBACK(canvas.get(), draw_color)(
            canvas->native_canvas, 0xffff0000u) == TEXTRA_STATUS_OK);
  CHECK(pixels[0] == 255 && pixels[1] == 0 && pixels[2] == 0 &&
        pixels[3] == 255);
  canvas.reset();
  // Destroying the adapter must not release a borrowed CGContext.
  CGContextSetRGBFillColor(native_canvas, 0, 1, 0, 1);
  CGContextFillRect(native_canvas, CGRectMake(0, 0, 64, 64));
  CHECK(pixels[0] == 0 && pixels[1] == 255);
  CGContextRelease(native_canvas);
  for (auto backend :
       {RenderingBackend::kMacOS, RenderingBackend::kMacOSSelfRendering}) {
    CHECK(IsRenderingBackendAvailable(
        static_cast<textra_rendering_backend_t>(backend)));
    CHECK(ttoffice::tttext::TextLayout::Preload(backend));
    auto fonts = ttoffice::tttext::AdoptFontManager(
        CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr));
    ttoffice::tttext::FontmgrCollection collection(fonts);
    auto layout = ttoffice::tttext::TextLayout::Create(backend, &collection);
    CHECK(layout && layout->IsValid());
    auto paragraph = ttoffice::tttext::Paragraph::Create(
        ttoffice::tttext::ParagraphType::kSingleLine);
    paragraph->AddTextRun(nullptr, "Backend ligatures ffi", 21);
    textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
    CHECK(layout->LayoutSingleLine(paragraph.get(), context));
  }
  ttoffice::tttext::FontmgrCollection empty_collection;
  CHECK(
      !ttoffice::tttext::TextLayout::Create(RenderingBackend::kMacOS, nullptr));
  CHECK(!ttoffice::tttext::TextLayout::Create(RenderingBackend::kInvalid,
                                              &empty_collection));
  std::puts("Public host platform adapter tests passed");
}
