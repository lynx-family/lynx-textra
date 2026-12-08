// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>
#include <textra/platform/textra_capi_skia.h>

#include "include/core/SkBitmap.h"
#include "include/core/SkFontMgr.h"
#include "include/ports/SkFontMgr_empty.h"
#include "src/capi/textra_canvas_internal.h"
#include "src/capi/textra_paint_internal.h"
#include "src/textlayout/backend_resources.h"
#include "test/capi/backend_operations_test_support.h"
#include "test/capi/canvas_operations_test_support.h"
#include "test/capi/typeface_operations_test_support.h"

using namespace ttoffice::tttext;

namespace {
class GradientSkiaTest : public testing::Test {
 protected:
  void SetUp() override {
    bitmap_.allocN32Pixels(160, 100);
    bitmap_.eraseColor(SK_ColorTRANSPARENT);
    canvas_ = std::make_unique<SkCanvas>(bitmap_);
    helper_ = CreateSkiaCanvas(canvas_.get());
    painter_.reset(new textra_paint_t{});
    textra_paint_set_fill_color(painter_.get(), TEXTRA_COLOR_WHITE);
    gradient_.linear.angle = 90;
    gradient_.stops = {{TEXTRA_COLOR_RED, 0}, {TEXTRA_COLOR_BLUE, 1}};
  }
  void Fill(const std::array<float, 4>& bounds = {0, 0, 160, 100}) {
    textra_paint_set_fill_gradient(painter_.get(),
                                   gradient_.Resolve(bounds).get());
    ttoffice::tttext::TestCanvasDrawRect(helper_.get(), 0, 0, 160, 100,
                                         painter_.get());
  }
  TypefaceRef MakeTypeface() {
    auto manager = SkFontMgr_New_Custom_Empty();
    auto font = manager->makeFromFile(FONT_ROOT
                                      "Inter/Inter-VariableFont_opsz,wght.ttf");
    return CreateSkiaTypeface(std::move(font));
  }
  uint64_t Coverage() const {
    uint64_t sum = 0;
    for (int y = 0; y < 100; ++y)
      for (int x = 0; x < 160; ++x) sum += SkColorGetA(bitmap_.getColor(x, y));
    return sum;
  }
  SkColor Pixel(int x, int y) const { return bitmap_.getColor(x, y); }
  SkBitmap bitmap_;
  std::unique_ptr<SkCanvas> canvas_;
  CanvasOwner helper_{nullptr, DestroyPlatformCanvas};
  PaintOwner painter_{nullptr, textra_paint_destroy};
  TestGradient gradient_;
};
}  // namespace

TEST_F(GradientSkiaTest, LinearUsesBoundsAndFollowingSolidClearsShader) {
  Fill({10, 0, 140, 100});
  EXPECT_GT(SkColorGetR(Pixel(20, 50)), SkColorGetB(Pixel(20, 50)));
  EXPECT_GT(SkColorGetB(Pixel(140, 50)), SkColorGetR(Pixel(140, 50)));
  textra_paint_set_fill_gradient(painter_.get(), nullptr);
  textra_paint_set_fill_color(painter_.get(), TEXTRA_COLOR_GREEN);
  ttoffice::tttext::TestCanvasDrawRect(helper_.get(), 0, 0, 40, 100,
                                       painter_.get());
  EXPECT_EQ(Pixel(20, 50), TEXTRA_COLOR_GREEN);
}

TEST_F(GradientSkiaTest, RadialUsesEllipseMatrix) {
  gradient_.type = TEXTRA_GRADIENT_TYPE_RADIAL;
  gradient_.radial.radius_x = {60, false};
  gradient_.radial.radius_y = {30, false};
  Fill();
  EXPECT_GT(SkColorGetR(Pixel(80, 50)), 230);
  EXPECT_GT(SkColorGetB(Pixel(139, 50)), 230);
  EXPECT_GT(SkColorGetB(Pixel(80, 79)), 230);
}

TEST_F(GradientSkiaTest, RadialUsesNativeMinimumRadius) {
  gradient_.type = TEXTRA_GRADIENT_TYPE_RADIAL;
  gradient_.radial.center_y = {50.5f, false};
  for (float radius : {0.f, 0.5f}) {
    gradient_.radial.radius_x = {radius, false};
    gradient_.radial.radius_y = {radius, false};
    bitmap_.eraseColor(SK_ColorTRANSPARENT);
    Fill();
    EXPECT_NEAR(SkColorGetR(Pixel(80, 50)), 128, 3);
    EXPECT_NEAR(SkColorGetB(Pixel(80, 50)), 128, 3);
  }
}

TEST_F(GradientSkiaTest, ConicUsesTopOriginAndPreservesAlpha) {
  gradient_.type = TEXTRA_GRADIENT_TYPE_CONIC;
  gradient_.stops = {{0x80ff0000u, 0}, {0x800000ffu, 1}};
  Fill();
  EXPECT_GT(SkColorGetR(Pixel(81, 15)), SkColorGetB(Pixel(81, 15)));
  EXPECT_GT(SkColorGetB(Pixel(30, 50)), SkColorGetR(Pixel(30, 50)));
  EXPECT_NEAR(SkColorGetA(Pixel(81, 15)), 128, 1);
}

TEST_F(GradientSkiaTest, ConicRotatesStartAngleAroundCenter) {
  gradient_.type = TEXTRA_GRADIENT_TYPE_CONIC;
  gradient_.conic.start_angle = 90;
  Fill();
  EXPECT_GT(SkColorGetR(Pixel(140, 51)), 240);
  EXPECT_GT(SkColorGetB(Pixel(80, 10)), SkColorGetR(Pixel(80, 10)));
}

TEST_F(GradientSkiaTest, ConicInterpolatesColorBeforeApplyingAlpha) {
  gradient_.type = TEXTRA_GRADIENT_TYPE_CONIC;
  gradient_.stops[0].argb = 0x40ff0000u;
  Fill();
  EXPECT_NEAR(SkColorGetR(Pixel(80, 80)), SkColorGetB(Pixel(80, 80)), 3);
  EXPECT_NEAR(SkColorGetA(Pixel(80, 80)), 160, 2);
}

TEST_F(GradientSkiaTest, PreservesHardStopsAndIgnoresSolidFillAlpha) {
  gradient_.stops = {{TEXTRA_COLOR_RED, 0},
                     {TEXTRA_COLOR_RED, 0.5f},
                     {TEXTRA_COLOR_BLUE, 0.5f},
                     {TEXTRA_COLOR_BLUE, 1}};
  textra_paint_set_fill_color(painter_.get(), 0);
  Fill();
  EXPECT_EQ(Pixel(79, 50), TEXTRA_COLOR_RED);
  EXPECT_EQ(Pixel(80, 50), TEXTRA_COLOR_BLUE);
}

TEST_F(GradientSkiaTest, RectFillAndSolidStrokeUseIndependentPaints) {
  textra_paint_set_fill_gradient(painter_.get(),
                                 gradient_.Resolve({0, 0, 160, 100}).get());
  textra_paint_set_stroke_color(painter_.get(), TEXTRA_COLOR_GREEN);
  textra_paint_set_stroke_width(painter_.get(), 4);
  ttoffice::tttext::TestCanvasDrawRect(helper_.get(), 10, 10, 150, 90,
                                       painter_.get());
  EXPECT_EQ(Pixel(10, 50), TEXTRA_COLOR_GREEN);
  EXPECT_GT(SkColorGetR(Pixel(20, 50)), SkColorGetB(Pixel(20, 50)));
  EXPECT_GT(SkColorGetB(Pixel(140, 50)), SkColorGetR(Pixel(140, 50)));
  textra_paint_set_fill_gradient(painter_.get(), nullptr);
  textra_paint_set_fill_color(painter_.get(), TEXTRA_COLOR_TRANSPARENT);
  textra_paint_set_stroke_color(painter_.get(), TEXTRA_COLOR_RED);
  ttoffice::tttext::TestCanvasDrawRect(helper_.get(), 30, 10, 130, 90,
                                       painter_.get());
  EXPECT_EQ(Pixel(30, 50), TEXTRA_COLOR_RED);
}

TEST_F(GradientSkiaTest, GlyphOriginDoesNotMoveGradientAndStrokeStaysSolid) {
  auto typeface = MakeTypeface();
  uint16_t glyphs[2]{textra_typeface_unichar_to_glyph(typeface.get(), 'H', 0),
                     textra_typeface_unichar_to_glyph(typeface.get(), 'H', 0)};
  float x[2]{0, 90}, y[2]{0, 0};
  textra_paint_set_text_size(painter_.get(), 64);
  textra_paint_set_stroke_color(painter_.get(), TEXTRA_COLOR_GREEN);
  textra_paint_set_stroke_width(painter_.get(), 2);
  textra_paint_set_fill_gradient(painter_.get(),
                                 gradient_.Resolve({0, 0, 160, 100}).get());
  ttoffice::tttext::TestCanvasDrawGlyphs(helper_.get(), typeface.get(), 2,
                                         glyphs, TEXTRA_WRITE_DIRECTION_LTR, 15,
                                         75, x, y, painter_.get());
  int red = 0, blue = 0, green = 0;
  for (int y = 0; y < 100; ++y) {
    for (int x = 0; x < 160; ++x) {
      const auto color = Pixel(x, y);
      if (SkColorGetA(color) < 128) continue;
      if (SkColorGetR(color) > SkColorGetB(color) + 30) ++red;
      if (SkColorGetB(color) > SkColorGetR(color) + 30) ++blue;
      if (SkColorGetG(color) > 200) ++green;
    }
  }
  EXPECT_GT(red, 100);
  EXPECT_GT(blue, 100);
  EXPECT_GT(green, 100);
}

TEST_F(GradientSkiaTest, GradientPreservesSyntheticBoldCoverage) {
  auto typeface = MakeTypeface();
  uint16_t glyph = textra_typeface_unichar_to_glyph(typeface.get(), 'H', 0);
  float x = 0, y = 0;
  textra_paint_set_text_size(painter_.get(), 64);
  textra_paint_set_fill_gradient(painter_.get(),
                                 gradient_.Resolve({0, 0, 160, 100}).get());
  ttoffice::tttext::TestCanvasDrawGlyphs(helper_.get(), typeface.get(), 1,
                                         &glyph, TEXTRA_WRITE_DIRECTION_LTR, 15,
                                         75, &x, &y, painter_.get());
  const auto regular = Coverage();
  bitmap_.eraseColor(SK_ColorTRANSPARENT);
  painter_->fake_bold = TEXTRA_TRUE;
  ttoffice::tttext::TestCanvasDrawGlyphs(helper_.get(), typeface.get(), 1,
                                         &glyph, TEXTRA_WRITE_DIRECTION_LTR, 15,
                                         75, &x, &y, painter_.get());
  EXPECT_GT(Coverage(), regular * 1.05f);
}

TEST_F(GradientSkiaTest, SimpleTextUsesGradient) {
  auto typeface = MakeTypeface();
  textra_paint_set_text_size(painter_.get(), 64);
  textra_paint_set_fill_gradient(painter_.get(),
                                 gradient_.Resolve({15, 0, 90, 100}).get());
  ttoffice::tttext::TestCanvasDrawText(helper_.get(), typeface.get(), "HH", 2,
                                       15, 75, painter_.get());
  int red = 0, blue = 0;
  for (int y = 0; y < 100; ++y) {
    for (int x = 0; x < 160; ++x) {
      const auto color = Pixel(x, y);
      if (SkColorGetA(color) < 128) continue;
      if (SkColorGetR(color) > SkColorGetB(color) + 30) ++red;
      if (SkColorGetB(color) > SkColorGetR(color) + 30) ++blue;
    }
  }
  EXPECT_GT(red, 100);
  EXPECT_GT(blue, 100);
}

TEST_F(GradientSkiaTest, ShadowUsesItsOwnSolidColor) {
  auto typeface = MakeTypeface();
  uint16_t glyph = textra_typeface_unichar_to_glyph(typeface.get(), 'H', 0);
  float x = 0, y = 0;
  textra_paint_set_text_size(painter_.get(), 64);
  const textra_text_shadow_t shadow{TEXTRA_COLOR_GREEN, 0, 0, 4};
  textra_paint_set_shadows(painter_.get(), &shadow, 1);
  textra_paint_set_fill_gradient(painter_.get(),
                                 gradient_.Resolve({0, 0, 160, 100}).get());
  ttoffice::tttext::TestCanvasDrawGlyphs(helper_.get(), typeface.get(), 1,
                                         &glyph, TEXTRA_WRITE_DIRECTION_LTR, 15,
                                         75, &x, &y, painter_.get());
  int green = 0;
  for (int y = 0; y < 100; ++y) {
    for (int x = 0; x < 160; ++x) {
      const auto color = Pixel(x, y);
      if (SkColorGetA(color) > 16 &&
          SkColorGetG(color) > SkColorGetR(color) + 30 &&
          SkColorGetG(color) > SkColorGetB(color) + 30)
        ++green;
    }
  }
  EXPECT_GT(green, 100);
}

TEST_F(GradientSkiaTest, CustomNativePaintKeepsPriority) {
  SkPaint native_paint;
  native_paint.setColor(TEXTRA_COLOR_GREEN);
  textra_style_t* style = nullptr;
  ASSERT_EQ(textra_style_create(&style), TEXTRA_STATUS_OK);
  std::unique_ptr<textra_style_t, decltype(&textra_style_destroy)> style_owner(
      style, textra_style_destroy);
  textra_host_paint_options_t host_options{};
  host_options.struct_size = sizeof(host_options);
  host_options.paint = &native_paint;
  textra_host_paint_t* host = nullptr;
  ASSERT_EQ(textra_host_paint_create(&host_options, &host), TEXTRA_STATUS_OK);
  std::unique_ptr<textra_host_paint_t, decltype(&textra_host_paint_destroy)>
      host_owner(host, textra_host_paint_destroy);
  ASSERT_EQ(textra_style_set_foreground_paint(style, host), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_text_stroke(style, TEXTRA_COLOR_RED, 4),
            TEXTRA_STATUS_OK);
  textra_gradient_stop_t stops[]{{TEXTRA_COLOR_RED, 0}, {TEXTRA_COLOR_BLUE, 1}};
  textra_resolved_gradient_options_t gradient_options{};
  gradient_options.struct_size = sizeof(gradient_options);
  gradient_options.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  gradient_options.end = {160, 0};
  gradient_options.stops = stops;
  gradient_options.stop_count = 2;
  textra_resolved_gradient_t* gradient = nullptr;
  ASSERT_EQ(textra_resolved_gradient_create(&gradient_options, &gradient),
            TEXTRA_STATUS_OK);
  std::unique_ptr<textra_resolved_gradient_t,
                  decltype(&textra_resolved_gradient_destroy)>
      gradient_owner(gradient, textra_resolved_gradient_destroy);
  ASSERT_EQ(textra_style_set_foreground_gradient(style, gradient),
            TEXTRA_STATUS_OK);
  textra_canvas_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_SKIA;
  options.native_canvas = canvas_.get();
  options.callbacks = &textra_native::skia_backend::CanvasApi();
  textra_canvas_t* canvas = nullptr;
  ASSERT_EQ(
      (canvas = &options,
       options.callbacks ? ValidateCanvas(canvas)
                         : textra_native_canvas_callbacks_initialize(canvas)),
      TEXTRA_STATUS_OK);
  textra_test_canvas_paint_options_t paint{};
  paint.struct_size = sizeof(paint);
  paint.style = style;
  textra_rect_t rect{0, 0, 160, 100};
  ASSERT_EQ(textra_test_canvas_draw_rect(canvas, &rect, &paint),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(Pixel(10, 50), TEXTRA_COLOR_GREEN);
  EXPECT_EQ(Pixel(140, 50), TEXTRA_COLOR_GREEN);
  EXPECT_EQ(native_paint.getShader(), nullptr);
}

TEST_F(GradientSkiaTest, HostPaintOverrideUsesCapWithoutMutatingSdkPaint) {
  SkPaint native_paint;
  native_paint.setColor(SK_ColorGREEN);
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = &native_paint;
  textra_host_paint_t* host = nullptr;
  ASSERT_EQ(textra_host_paint_create(&options, &host), TEXTRA_STATUS_OK);
  std::unique_ptr<textra_host_paint_t, decltype(&textra_host_paint_destroy)>
      host_owner(host, textra_host_paint_destroy);
  textra_paint_t* paint = nullptr;
  ASSERT_EQ(textra_paint_create(&paint), TEXTRA_STATUS_OK);
  std::unique_ptr<textra_paint_t, decltype(&textra_paint_destroy)> owner(
      paint, textra_paint_destroy);
  ASSERT_EQ(textra_paint_set_fill_color(paint, SK_ColorRED), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_cap(paint, TEXTRA_PAINT_CAP_ROUND),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_host_paint(paint, host), TEXTRA_STATUS_OK);
  TestCanvasDrawRect(helper_.get(), 0, 0, 160, 100, paint);
  EXPECT_EQ(Pixel(20, 20), SK_ColorGREEN);
  textra_paint_t view{};

  view = *paint;
  const auto resolved = textra_native::skia_backend::Paint(&view);
  EXPECT_EQ(resolved.getStrokeCap(), SkPaint::kRound_Cap);
  EXPECT_EQ(native_paint.getStrokeCap(), SkPaint::kButt_Cap);
  ASSERT_EQ(textra_paint_set_host_paint(paint, nullptr), TEXTRA_STATUS_OK);
  TestCanvasDrawRect(helper_.get(), 0, 0, 160, 100, paint);
  EXPECT_EQ(Pixel(20, 20), SK_ColorRED);
}

TEST(SkiaPaintTest, EachDrawPaintUsesItsOwnProperties) {
  textra_paint_t view{};

  view.text_size = 14;
  textra_paint_set_fill_color(&view, SK_ColorGREEN);
  const auto first = textra_native::skia_backend::Paint(&view);
  textra_paint_set_fill_color(&view, SK_ColorRED);
  const auto second = textra_native::skia_backend::Paint(&view);
  EXPECT_EQ(first.getColor(), SK_ColorGREEN);
  EXPECT_EQ(second.getColor(), SK_ColorRED);
}
