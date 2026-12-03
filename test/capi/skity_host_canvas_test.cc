// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>
#include <textra/capi/host/capi_handle.h>
#include <textra/capi/host/skity_canvas_callbacks.h>

#include <memory>
#include <skity/graphic/bitmap.hpp>

namespace {
class SkityHostCanvasTest : public testing::Test {
 protected:
  void SetUp() override {
    native_ = skity::Canvas::MakeSoftwareCanvas(&bitmap_);
    ASSERT_NE(native_, nullptr);
    native_->DrawColor(0xffffffff);
    context_.canvas = native_.get();
    textra_canvas_options_t options{};
    options.struct_size = sizeof(options);
    options.backend = TEXTRA_RENDERING_BACKEND_SKITY;
    options.native_canvas = &context_;
    options.callbacks = &textra_host::SkityCanvasCallbacks();
    ASSERT_EQ(
        textra_host::CreateHandle(canvas_, textra_canvas_create, &options),
        TEXTRA_STATUS_OK);
    ASSERT_EQ(textra_host::CreateHandle(style_, textra_style_create),
              TEXTRA_STATUS_OK);
  }

  skity::Bitmap bitmap_{64, 64};
  std::unique_ptr<skity::Canvas> native_;
  textra_host::SkityCanvasContext context_;
  textra_host::Canvas canvas_;
  textra_host::Style style_;
};

TEST_F(SkityHostCanvasTest, RoundedBorderAndFillSurvivePaintChanges) {
  ASSERT_EQ(textra_style_set_foreground_color(style_.get(), 0),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_text_stroke(style_.get(), 0xff000000, 4),
            TEXTRA_STATUS_OK);
  textra_canvas_paint_options_t paint{sizeof(paint), style_.get(), 0};
  const textra_rect_t rect{4, 4, 60, 60};
  ASSERT_EQ(textra_canvas_draw_round_rect(canvas_.get(), &rect, 8, &paint),
            TEXTRA_STATUS_OK);
  native_->Flush();
  EXPECT_EQ(bitmap_.GetPixel(32, 4), 0xff000000u);
  EXPECT_EQ(bitmap_.GetPixel(4, 4), 0xffffffffu);
  EXPECT_EQ(bitmap_.GetPixel(32, 32), 0xffffffffu);

  ASSERT_EQ(textra_style_set_foreground_color(style_.get(), 0xff00ff00),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_canvas_draw_round_rect(canvas_.get(), &rect, 8, &paint),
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
  textra_canvas_paint_options_t paint{sizeof(paint), style_.get(), 0};
  ASSERT_EQ(textra_canvas_draw_circle(canvas_.get(), 32, 32, 16, &paint),
            TEXTRA_STATUS_OK);
  native_->Flush();
  EXPECT_EQ(bitmap_.GetPixel(32, 32), 0xffff0000u);
  EXPECT_EQ(bitmap_.GetPixel(48, 32), 0xff0000ffu);
  EXPECT_EQ(bitmap_.GetPixel(0, 0), 0xffffffffu);
}
}  // namespace
