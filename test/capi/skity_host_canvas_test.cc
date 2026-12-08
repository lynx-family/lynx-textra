// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>
#include <textra/platform/textra_capi_skity.h>
#include <textra/textra.h>

#include <memory>
#include <skity/graphic/bitmap.hpp>
#include <skity/hpp/skity_bridge.hpp>
#include <skity/render/canvas.hpp>

#include "src/capi/textra_paint_internal.h"
#include "src/textlayout/backend_resources.h"
#include "test/capi/backend_operations_test_support.h"
#include "test/capi/canvas_operations_test_support.h"
#include "test/capi/capi_handle_test_support.h"

namespace {
class SkityHostCanvasTest : public testing::Test {
 protected:
  void SetUp() override {
    native_ = skity::Canvas::MakeSoftwareCanvas(&bitmap_);
    ASSERT_NE(native_, nullptr);
    native_->DrawColor(0xffffffff);
    native_handle_.reset(skity_canvas_from_native(native_.get()));
    canvas_.struct_size = sizeof(canvas_);
    canvas_.backend = TEXTRA_RENDERING_BACKEND_SKITY;
    canvas_.native_canvas = native_handle_.get();
    canvas_.callbacks = &textra_skity_impl_canvas_api;
    ASSERT_EQ(textra_host::CreateHandle(style_, textra_style_create),
              TEXTRA_STATUS_OK);
  }

  skity::Bitmap bitmap_{64, 64};
  std::shared_ptr<skity::Canvas> native_;
  std::unique_ptr<skity_canvas_s, decltype(&skity_canvas_destroy)>
      native_handle_{nullptr, skity_canvas_destroy};
  textra_canvas_t canvas_{};
  textra_host::Style style_;
};

TEST_F(SkityHostCanvasTest, RoundedBorderAndFillSurvivePaintChanges) {
  ASSERT_EQ(textra_style_set_foreground_color(style_.get(), 0),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_text_stroke(style_.get(), 0xff000000, 4),
            TEXTRA_STATUS_OK);
  textra_test_canvas_paint_options_t paint{sizeof(paint), style_.get(), 0};
  const textra_rect_t rect{4, 4, 60, 60};
  ASSERT_EQ(textra_test_canvas_draw_round_rect(&canvas_, &rect, 8, &paint),
            TEXTRA_STATUS_OK);
  native_->Flush();
  EXPECT_EQ(bitmap_.GetPixel(32, 4), 0xff000000u);
  EXPECT_EQ(bitmap_.GetPixel(4, 4), 0xffffffffu);
  EXPECT_EQ(bitmap_.GetPixel(32, 32), 0xffffffffu);

  ASSERT_EQ(textra_style_set_foreground_color(style_.get(), 0xff00ff00),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_test_canvas_draw_round_rect(&canvas_, &rect, 8, &paint),
            TEXTRA_STATUS_OK);
  native_->Flush();
  EXPECT_EQ(bitmap_.GetPixel(32, 4), 0xff000000u);
  EXPECT_EQ(bitmap_.GetPixel(32, 32), 0xff00ff00u);
}

TEST_F(SkityHostCanvasTest, CircleDrawsFillAndStroke) {
  ASSERT_EQ(textra_style_set_foreground_color(style_.get(), 0xffff0000),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_text_stroke(style_.get(), 0xff0000ff, 4),
            TEXTRA_STATUS_OK);
  textra_test_canvas_paint_options_t paint{sizeof(paint), style_.get(), 0};
  ASSERT_EQ(textra_test_canvas_draw_circle(&canvas_, 32, 32, 16, &paint),
            TEXTRA_STATUS_OK);
  native_->Flush();
  EXPECT_EQ(bitmap_.GetPixel(32, 32), 0xffff0000u);
  EXPECT_EQ(bitmap_.GetPixel(48, 32), 0xff0000ffu);
  EXPECT_EQ(bitmap_.GetPixel(0, 0), 0xffffffffu);
}
}  // namespace

TEST_F(SkityHostCanvasTest, FollowingSolidDrawHasNoPreviousGradient) {
  uint32_t colors[] = {0xffff0000u, 0xff0000ffu};
  float positions[] = {0, 1};
  textra_resolved_gradient_t gradient{};
  gradient.struct_size = sizeof(gradient);
  gradient.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  gradient.start = {0, 0};
  gradient.end = {64, 0};
  gradient.colors = colors;
  gradient.positions = positions;
  gradient.stop_count = 2;
  textra_paint_t view{};

  view.gradient = &gradient;
  ASSERT_EQ(canvas_.callbacks->draw_rect(nullptr, canvas_.native_canvas, 0, 0,
                                         64, 64, &view),
            TEXTRA_STATUS_OK);
  native_->Flush();
  EXPECT_NE(bitmap_.GetPixel(32, 32), 0xff00ff00u);
  view.gradient = nullptr;
  view.fill_color = 0xff00ff00u;
  ASSERT_EQ(canvas_.callbacks->draw_rect(nullptr, canvas_.native_canvas, 0, 0,
                                         64, 64, &view),
            TEXTRA_STATUS_OK);
  native_->Flush();
  EXPECT_EQ(bitmap_.GetPixel(32, 32), 0xff00ff00u);
}

TEST_F(SkityHostCanvasTest, DrawPreservesHostForegroundPriority) {
  ASSERT_EQ(textra_style_set_foreground_color(style_.get(), 0xffff0000),
            TEXTRA_STATUS_OK);
  auto host = skity_paint_create();
  ASSERT_NE(host, nullptr);
  skity_paint_set_color(host, 0xff00ff00);
  textra_host_paint_options_t host_options{};
  host_options.struct_size = sizeof(host_options);
  host_options.paint = host;
  host_options.destroy = [](void*, void* p) {
    skity_paint_destroy(static_cast<skity_paint>(p));
  };
  textra_host_paint_t* handle = nullptr;
  ASSERT_EQ(textra_host_paint_create(&host_options, &handle), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_foreground_paint(style_.get(), handle),
            TEXTRA_STATUS_OK);
  textra_host_paint_destroy(handle);
  textra_test_canvas_paint_options_t paint{sizeof(paint), style_.get(), 0};
  textra_rect_t rect{0, 0, 64, 64};
  ASSERT_EQ(textra_test_canvas_draw_round_rect(&canvas_, &rect, 4, &paint),
            TEXTRA_STATUS_OK);
  native_->Flush();
  EXPECT_EQ(bitmap_.GetPixel(32, 32), 0xff00ff00u);
}

TEST_F(SkityHostCanvasTest, UndefinedFillKeepsSdkDefault) {
  auto painter = ttoffice::tttext::TestCreatePaint(&canvas_);
  textra_paint_t view{};

  view = *painter.get();
  EXPECT_EQ(view.fill_color, TEXTRA_COLOR_TRANSPARENT);
  ASSERT_EQ(canvas_.callbacks->draw_rect(nullptr, canvas_.native_canvas, 0, 0,
                                         64, 64, &view),
            TEXTRA_STATUS_OK);
  native_->Flush();
  EXPECT_EQ(bitmap_.GetPixel(32, 32), 0xff000000u);
}

TEST(SkityPaintTest, EachDrawPaintUsesItsOwnProperties) {
  textra_paint_t view{};

  view.fill_color = 0xff00ff00u;
  auto first = textra_skity_impl_build_resolved_paint(&view);
  ASSERT_NE(first, nullptr);
  std::unique_ptr<skity_paint_s, decltype(&skity_paint_destroy)> first_owner(
      first, skity_paint_destroy);
  view.fill_color = 0xffff0000u;
  auto second = textra_skity_impl_build_resolved_paint(&view);
  ASSERT_NE(second, nullptr);
  std::unique_ptr<skity_paint_s, decltype(&skity_paint_destroy)> second_owner(
      second, skity_paint_destroy);
  EXPECT_NE(first, second);
  EXPECT_EQ(skity_paint_get_color(first), 0xff00ff00u);
  EXPECT_EQ(skity_paint_get_color(second), 0xffff0000u);
  EXPECT_GT(skity_paint_get_stroke_miter(first), 0);
}
