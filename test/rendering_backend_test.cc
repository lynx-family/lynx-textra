// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <cstdio>
#include <cstdlib>

#include "src/ports/platform_helper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/style/style.h"
#include "src/textlayout/text_layout.h"
#include "src/textlayout/tt_shaper.h"

#define CHECK(condition)            \
  do {                              \
    if (!(condition)) std::abort(); \
  } while (0)

int main() {
  using namespace ttoffice::tttext;
  auto manager = ttoffice::tttext::AdoptFontManager(
      CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr));
  FontmgrCollection fonts(std::move(manager));
  auto native = TTShaper::CreateShaper(&fonts, RenderingBackend::kMacOS);
  auto self =
      TTShaper::CreateShaper(&fonts, RenderingBackend::kMacOSSelfRendering);
  CHECK(native && self);
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  native->SetContext(context);
  self->SetContext(context);
  TextLayout::ClearShapeCache();
  ShapeStyle style(DefaultFontDescriptor(), 20);
  auto a = native->ShapeText(U"office ffi", 10, &style, false);
  auto b = self->ShapeText(U"office ffi", 10, &style, false);
  CHECK(a && b && a != b);
  CHECK(a == native->ShapeText(U"office ffi", 10, &style, false));
  CHECK(b == self->ShapeText(U"office ffi", 10, &style, false));
  // A C provider and a C++ adapter may share a backend but own different
  // typefaces. Independent collection generations must not exchange results.
  FontmgrCollection independent(AdoptFontManager(
      CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr)));
  auto other = TTShaper::CreateShaper(&independent, RenderingBackend::kMacOS);
  other->SetContext(context);
  CHECK(a != other->ShapeText(U"office ffi", 10, &style, false));
  auto copy = TTShaper::CreateShaper(&fonts, RenderingBackend::kMacOS);
  copy->SetContext(context);
  CHECK(a == copy->ShapeText(U"office ffi", 10, &style, false));
  fonts.disableFontFallback();
  auto changed = TTShaper::CreateShaper(&fonts, RenderingBackend::kMacOS);
  changed->SetContext(context);
  CHECK(a != changed->ShapeText(U"office ffi", 10, &style, false));
  CHECK(!TTShaper::CreateShaper(&fonts, RenderingBackend::kInvalid));
  CHECK(!TextLayout::Preload(RenderingBackend::kInvalid));
  // Disabling the shape cache must still reuse the immutable native face.
  // The returned font must remain valid after its shaper is destroyed.
  context.features.values[TEXTRA_FEATURE_DISABLE_SHAPE_CACHE] = true;
  auto first = native->ShapeText(U"office ffi", 10, &style, false);
  auto second = native->ShapeText(U"office ffi", 10, &style, false);
  CHECK(first && second && first != second);
  auto retained_font = first->Font(0);
  CHECK(retained_font && second->Font(0));
  CHECK(retained_font->typeface == second->Font(0)->typeface);
  for (uint32_t i = 1; i < first->GlyphCount(); ++i)
    CHECK(first->Font(i) == retained_font);
  // Manual synthesis is drawing-only and reuses the same shaping result.
  Style explicit_style;
  explicit_style.SetTextSize(20);
  explicit_style.SetBold(true);
  explicit_style.SetItalic(true);
  Style plain_style;
  plain_style.SetTextSize(20);
  context.features.values[TEXTRA_FEATURE_DISABLE_SHAPE_CACHE] = false;
  for (auto* shaper : {native.get(), self.get()}) {
    auto plain = shaper->ShapeText(U"office ffi", 10,
                                   &plain_style.GetShapeStyle(), false);
    auto manual = shaper->ShapeText(U"office ffi", 10,
                                    &explicit_style.GetShapeStyle(), false);
    CHECK(plain && plain == manual);
    for (uint32_t i = 0; i < plain->GlyphCount(); ++i) {
      CHECK(!plain->Font(i)->fake_bold);
      CHECK(!plain->Font(i)->fake_italic);
    }
  }
  native.reset();
  CHECK(textra_font_get_metrics(retained_font.get())->font_size == 20);
  // A cached native font must not require the collection or manager to live.
  FontRef surviving;
  {
    FontmgrCollection owned(AdoptFontManager(
        CreatePlatformFontManager(GetDefaultRenderingBackend(), nullptr)));
    auto shaper = TTShaper::CreateShaper(&owned, RenderingBackend::kMacOS);
    CHECK(shaper);
    shaper->SetContext(context);
    auto result = shaper->ShapeText(U"office", 6, &style, false);
    CHECK(result && result->Font(0));
    surviving = result->Font(0);
  }
  TextLayout::ClearShapeCache();
  CHECK(textra_font_get_metrics(surviving.get())->font_size == 20);
  std::puts("Rendering backend cache isolation tests passed");
}
