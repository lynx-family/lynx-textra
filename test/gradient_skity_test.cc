// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>

#include <skity/graphic/bitmap.hpp>
#include <skity/render/canvas.hpp>
#include <skity/text/typeface.hpp>

#include "src/textlayout/backend_resources.h"
#include "test/capi/backend_operations_test_support.h"

using namespace ttoffice::tttext;

namespace {
class GradientSkityTest : public testing::Test {
 protected:
  GradientSkityTest()
      : bitmap_(160, 100),
        canvas_(skity::Canvas::MakeSoftwareCanvas(&bitmap_)),
        helper_(CreateSkityCanvas(canvas_.get())),
        painter_(TestCreatePaint()) {
    canvas_->DrawColor(0);
    gradient_.linear.angle = 90;
    gradient_.stops = {{TEXTRA_COLOR_RED, 0}, {TEXTRA_COLOR_BLUE, 1}};
    textra_paint_set_fill_color(painter_.get(), TEXTRA_COLOR_WHITE);
  }
  void Fill() {
    textra_paint_set_fill_gradient(painter_.get(),
                                   gradient_.Resolve({0, 0, 160, 100}).get());
    ttoffice::tttext::TestCanvasDrawRect(helper_.get(), 0, 0, 160, 100,
                                         painter_.get());
    canvas_->Flush();
  }
  textra_color_t Pixel(uint32_t x, uint32_t y) {
    return bitmap_.GetPixel(x, y);
  }
  skity::Bitmap bitmap_;
  std::shared_ptr<skity::Canvas> canvas_;
  CanvasOwner helper_{nullptr, DestroyPlatformCanvas};
  PaintOwner painter_{nullptr, textra_paint_destroy};
  TestGradient gradient_;
};
}  // namespace

TEST_F(GradientSkityTest, LinearAndFollowingSolidDoNotShareShader) {
  Fill();
  EXPECT_GT(textra_color_get_red(Pixel(20, 50)),
            textra_color_get_blue(Pixel(20, 50)));
  EXPECT_GT(textra_color_get_blue(Pixel(140, 50)),
            textra_color_get_red(Pixel(140, 50)));
  textra_paint_set_fill_gradient(painter_.get(), nullptr);
  textra_paint_set_fill_color(painter_.get(), TEXTRA_COLOR_GREEN);
  ttoffice::tttext::TestCanvasDrawRect(helper_.get(), 0, 0, 40, 100,
                                       painter_.get());
  canvas_->Flush();
  EXPECT_EQ(Pixel(20, 50), TEXTRA_COLOR_GREEN);
}

TEST_F(GradientSkityTest, RectFillAndSolidStrokeUseIndependentPaints) {
  textra_paint_set_fill_gradient(painter_.get(),
                                 gradient_.Resolve({0, 0, 160, 100}).get());
  textra_paint_set_stroke_color(painter_.get(), TEXTRA_COLOR_GREEN);
  textra_paint_set_stroke_width(painter_.get(), 4);
  ttoffice::tttext::TestCanvasDrawRect(helper_.get(), 10, 10, 150, 90,
                                       painter_.get());
  canvas_->Flush();
  EXPECT_EQ(Pixel(10, 50), TEXTRA_COLOR_GREEN);
  EXPECT_GT(textra_color_get_red(Pixel(20, 50)),
            textra_color_get_blue(Pixel(20, 50)));
  EXPECT_GT(textra_color_get_blue(Pixel(140, 50)),
            textra_color_get_red(Pixel(140, 50)));
}

TEST_F(GradientSkityTest, FillGradientDoesNotAffectLineStroke) {
  textra_paint_set_fill_gradient(painter_.get(),
                                 gradient_.Resolve({0, 0, 160, 100}).get());
  textra_paint_set_stroke_width(painter_.get(), 4);
  for (uint32_t color :
       {TEXTRA_COLOR_GREEN, 0x8000ff00u, TEXTRA_COLOR_TRANSPARENT}) {
    SCOPED_TRACE(color);
    canvas_->Clear(0);
    textra_paint_set_stroke_color(painter_.get(), color);
    ttoffice::tttext::TestCanvasDrawLine(helper_.get(), 10, 50, 150, 50,
                                         painter_.get());
    canvas_->Flush();
    EXPECT_EQ(Pixel(20, 50), color);
    EXPECT_EQ(Pixel(140, 50), color);
  }
}

TEST_F(GradientSkityTest, CustomNativePaintKeepsPriority) {
  auto font = skity::Typeface::MakeFromFile(
      FONT_ROOT "Inter/Inter-VariableFont_opsz,wght.ttf");
  ASSERT_TRUE(font);
  auto typeface = CreateSkityTypeface(font);
  uint16_t glyph = font->UnicharToGlyph('H');
  float x = 0, y = 0;
  textra_paint_set_text_size(painter_.get(), 64);
  textra_paint_set_stroke_color(painter_.get(), TEXTRA_COLOR_GREEN);
  textra_paint_set_stroke_width(painter_.get(), 4);
  textra_text_shadow_t shadow{TEXTRA_COLOR_GREEN, 0, 10, 2};
  textra_paint_set_shadows(painter_.get(), &shadow, 1);
  auto fill = gradient_.Resolve({0, 0, 160, 100});
  auto* painter = painter_.get();
  auto custom_canvas = CreateSkityCanvas(canvas_.get());
  for (auto style : {SKITY_PAINT_STYLE_FILL, SKITY_PAINT_STYLE_STROKE}) {
    SCOPED_TRACE(style);
    for (bool shader : {false, true}) {
      SCOPED_TRACE(shader);
      auto native_paint = skity_paint_create();
      ASSERT_NE(native_paint, nullptr);
      textra_host_paint_options_t options{};
      options.struct_size = sizeof(options);
      options.paint = native_paint;
      options.destroy = [](void*, void* p) {
        skity_paint_destroy(static_cast<skity_paint>(p));
      };
      textra_host_paint_t* host = nullptr;
      ASSERT_EQ(textra_host_paint_create(&options, &host), TEXTRA_STATUS_OK);
      std::unique_ptr<textra_host_paint_t, decltype(&textra_host_paint_destroy)>
          owner(host, textra_host_paint_destroy);
      textra_paint_set_host_paint(painter, host);
      skity_paint_set_color(native_paint, TEXTRA_COLOR_BLUE);
      skity_paint_set_style(native_paint, style);
      skity_paint_set_stroke_width(native_paint, 3);
      if (shader) {
        skity_point points[]{{{{0, 0, 0, 1}}}, {{{160, 0, 0, 1}}}};
        skity_color4f colors[]{{1, 0, 0, 1}, {0, 0, 1, 1}};
        float positions[]{0, 1};
        auto effect = skity_shader_create_linear(points, colors, positions, 2,
                                                 SKITY_TILE_MODE_CLAMP, 0);
        skity_paint_set_shader(native_paint, effect);
        skity_shader_destroy(effect);
      }
      textra_paint_set_fill_gradient(painter, nullptr);
      canvas_->Clear(0);
      ttoffice::tttext::TestCanvasDrawGlyphs(
          custom_canvas.get(), typeface.get(), 1, &glyph,
          TEXTRA_WRITE_DIRECTION_LTR, 15, 75, &x, &y, painter);
      canvas_->Flush();
      auto* pixels = bitmap_.GetPixelAddr();
      const auto size = bitmap_.RowBytes() * bitmap_.Height();
      std::vector<uint8_t> reference(pixels, pixels + size);
      ASSERT_TRUE(std::any_of(reference.begin(), reference.end(),
                              [](uint8_t value) { return value != 0; }));
      textra_paint_set_fill_gradient(painter, fill.get());
      canvas_->Clear(0);
      ttoffice::tttext::TestCanvasDrawGlyphs(
          custom_canvas.get(), typeface.get(), 1, &glyph,
          TEXTRA_WRITE_DIRECTION_LTR, 15, 75, &x, &y, painter);
      canvas_->Flush();
      EXPECT_TRUE(std::equal(reference.begin(), reference.end(), pixels));
      EXPECT_EQ(skity_paint_get_style(native_paint), style);
    }
  }
}

TEST_F(GradientSkityTest, RadialUsesEllipseMatrix) {
  gradient_.type = TEXTRA_GRADIENT_TYPE_RADIAL;
  gradient_.radial.radius_x = {60, false};
  gradient_.radial.radius_y = {30, false};
  Fill();
  EXPECT_GT(textra_color_get_red(Pixel(80, 50)), 230);
  EXPECT_GT(textra_color_get_blue(Pixel(139, 50)), 230);
  EXPECT_GT(textra_color_get_blue(Pixel(80, 79)), 230);
}

TEST_F(GradientSkityTest, RadialUsesNativeMinimumRadius) {
  gradient_.type = TEXTRA_GRADIENT_TYPE_RADIAL;
  gradient_.radial.center_y = {50.5f, false};
  for (float radius : {0.f, 0.5f}) {
    gradient_.radial.radius_x = {radius, false};
    gradient_.radial.radius_y = {radius, false};
    canvas_->DrawColor(0);
    Fill();
    EXPECT_NEAR(textra_color_get_red(Pixel(80, 50)), 128, 3);
    EXPECT_NEAR(textra_color_get_blue(Pixel(80, 50)), 128, 3);
  }
}

TEST_F(GradientSkityTest, ConicUsesTopOriginAndStopAlpha) {
  gradient_.type = TEXTRA_GRADIENT_TYPE_CONIC;
  gradient_.stops[0].argb = 0x80ff0000;
  gradient_.stops[1].argb = 0x800000ff;
  Fill();
  EXPECT_GT(textra_color_get_red(Pixel(81, 15)),
            textra_color_get_blue(Pixel(81, 15)));
  EXPECT_GT(textra_color_get_blue(Pixel(30, 50)),
            textra_color_get_red(Pixel(30, 50)));
  EXPECT_NEAR(textra_color_get_alpha(Pixel(81, 15)), 128, 1);
}

TEST_F(GradientSkityTest, ConicInterpolatesColorBeforeApplyingAlpha) {
  gradient_.type = TEXTRA_GRADIENT_TYPE_CONIC;
  gradient_.stops[0].argb = 0x40ff0000;
  Fill();
  auto color = Pixel(80, 80);
  EXPECT_NEAR(textra_color_get_red(color), textra_color_get_blue(color), 3);
  EXPECT_NEAR(textra_color_get_alpha(color), 160, 2);
}

TEST_F(GradientSkityTest, GlyphOriginDoesNotMoveGradientAndStrokeStaysSolid) {
  auto font = skity::Typeface::MakeFromFile(
      FONT_ROOT "Inter/Inter-VariableFont_opsz,wght.ttf");
  ASSERT_TRUE(font);
  auto typeface = CreateSkityTypeface(font);
  uint16_t glyphs[2]{font->UnicharToGlyph('H'), font->UnicharToGlyph('H')};
  float x[2]{0, 90}, y[2]{0, 0};
  textra_paint_set_text_size(painter_.get(), 64);
  textra_paint_set_stroke_color(painter_.get(), TEXTRA_COLOR_GREEN);
  textra_paint_set_stroke_width(painter_.get(), 2);
  textra_paint_set_fill_gradient(painter_.get(),
                                 gradient_.Resolve({0, 0, 160, 100}).get());
  ttoffice::tttext::TestCanvasDrawGlyphs(helper_.get(), typeface.get(), 2,
                                         glyphs, TEXTRA_WRITE_DIRECTION_LTR, 15,
                                         75, x, y, painter_.get());
  canvas_->Flush();
  int red = 0, blue = 0, green = 0;
  for (uint32_t y = 0; y < 100; ++y) {
    for (uint32_t x = 0; x < 160; ++x) {
      const auto c = Pixel(x, y);
      if (textra_color_get_alpha(c) < 128) continue;
      if (textra_color_get_red(c) > textra_color_get_blue(c) + 30) ++red;
      if (textra_color_get_blue(c) > textra_color_get_red(c) + 30) ++blue;
      if (textra_color_get_green(c) > 200) ++green;
    }
  }
  EXPECT_GT(red, 100);
  EXPECT_GT(blue, 100);
  EXPECT_GT(green, 100);
}
