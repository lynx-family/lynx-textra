// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>
#include "src/textlayout/font_descriptor_internal.h"
#include "src/textlayout/style/style.h"

#include "src/textlayout/tt_shaper.h"
#include "src/textlayout/utils/float_comparison.h"

using namespace ttoffice::tttext;

TEST(StyleTest, AttributeSetterGetterAndFlag) {
#define SET_ATTRIBUTE_AND_CHECK_RESULT(ATTRIBUTE_NAME, COMPARE)          \
  {                                                                      \
    /* Arrange */                                                        \
    ttoffice::tttext::Style style;                                       \
    EXPECT_FALSE(style.HasStyleAttribute(                                \
        ttoffice::tttext::Style::ATTRIBUTE_NAME##Flag));                 \
    /* Act and Assert */                                                 \
    style.Set##ATTRIBUTE_NAME(                                           \
        ttoffice::tttext::Style::DefaultStyle().Get##ATTRIBUTE_NAME());  \
    EXPECT_TRUE(style.HasStyleAttribute(                                 \
        ttoffice::tttext::Style::ATTRIBUTE_NAME##Flag));                 \
    EXPECT_TRUE(COMPARE(                                                 \
        style.Get##ATTRIBUTE_NAME(),                                     \
        ttoffice::tttext::Style::DefaultStyle().Get##ATTRIBUTE_NAME())); \
  }

  SET_ATTRIBUTE_AND_CHECK_RESULT(
      FontDescriptor, [](const auto& left, const auto& right) {
        return textra_font_descriptor_equal(&left, &right);
      });
  SET_ATTRIBUTE_AND_CHECK_RESULT(TextSize, ttoffice::FloatsEqual);
  SET_ATTRIBUTE_AND_CHECK_RESULT(TextScale, ttoffice::FloatsEqual);
  SET_ATTRIBUTE_AND_CHECK_RESULT(ForegroundColor, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(BackgroundColor, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(DecorationColor, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(DecorationType, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(DecorationStyle, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(DecorationThicknessMultiplier,
                                 ttoffice::FloatsEqual);
  SET_ATTRIBUTE_AND_CHECK_RESULT(DecorationElementLength,
                                 ttoffice::FloatsEqual);
  SET_ATTRIBUTE_AND_CHECK_RESULT(DecorationGapLength, ttoffice::FloatsEqual);
  SET_ATTRIBUTE_AND_CHECK_RESULT(DecorationSideMargin, ttoffice::FloatsEqual);
  SET_ATTRIBUTE_AND_CHECK_RESULT(Bold, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(Italic, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(VerticalAlignment, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(WordSpacing, ttoffice::FloatsEqual);
  SET_ATTRIBUTE_AND_CHECK_RESULT(LetterSpacing, ttoffice::FloatsEqual);
  SET_ATTRIBUTE_AND_CHECK_RESULT(ForegroundPainter, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(BackgroundPainter, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(WordBreak, std::equal_to<>{});
  SET_ATTRIBUTE_AND_CHECK_RESULT(BaselineOffset, ttoffice::FloatsEqual);
  SET_ATTRIBUTE_AND_CHECK_RESULT(TextSkew, ttoffice::FloatsEqual);
  {
    ttoffice::tttext::Style style;
    EXPECT_FALSE(
        style.HasStyleAttribute(ttoffice::tttext::Style::TextStrokeStyleFlag));
    style.SetTextStrokeValue(
        ttoffice::tttext::Style::DefaultStyle().GetTextStrokeValue());
    EXPECT_TRUE(
        style.HasStyleAttribute(ttoffice::tttext::Style::TextStrokeStyleFlag));
    EXPECT_TRUE(std::equal_to<>{}(
        style.GetTextStrokeValue(),
        ttoffice::tttext::Style::DefaultStyle().GetTextStrokeValue()));
    style.SetTextStrokeStyle(TEXTRA_COLOR_RED, 25);
    EXPECT_TRUE(std::equal_to<>{}(style.GetTextStrokeColor(),
                                  TEXTRA_COLOR_RED));
    EXPECT_TRUE(ttoffice::FloatsEqual(style.GetTextStrokeWidth(), 25.f));
  }
  // SET_ATTRIBUTE_AND_CHECK_RESULT(TextShadowList, /* no operator== */);
}

TEST(StyleTest, ChangingSomeAttributesResetsShapeStyle) {
  const auto check_shape_style_changed = [](auto change_attribute) {
    ttoffice::tttext::Style style;
    ShapeStyle old_shape_style = style.GetShapeStyle();
    change_attribute(style);
    EXPECT_FALSE(style.GetShapeStyle() == old_shape_style);
  };
  check_shape_style_changed([](auto& style) {
    FontDescriptor descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
    textra_font_descriptor_add_family(&descriptor, "test", 4, TEXTRA_TRUE);
    descriptor.font_style = {700, 5, 0};
    style.SetFontDescriptor(descriptor);
    textra_font_descriptor_reset(&descriptor);
  });
  check_shape_style_changed([](auto& style) { style.SetTextSize(1.f); });
  // Note: Bold and Italic are currently ignored by ttoffice::tttext::Style.
  // check_shape_style_changed(
  //     [](auto& style) { style.SetBold(!style.GetBold()); });
  // check_shape_style_changed(
  //     [](auto& style) { style.SetItalic(!style.GetItalic()); });
}

TEST(StyleTest, Reset) {
  ttoffice::tttext::Style style;
  style.SetBackgroundColor(textra_color_t(TEXTRA_COLOR_BLUE));
  EXPECT_TRUE(
      style.HasStyleAttribute(ttoffice::tttext::Style::BackgroundColorFlag));
  style.Reset();
  EXPECT_FALSE(
      style.HasStyleAttribute(ttoffice::tttext::Style::BackgroundColorFlag));
}

TEST(StyleTest, FontFeaturesDistinguishShapingAndReset) {
  ttoffice::tttext::Style style;
  auto original = style.GetShapeStyle();
  auto descriptor = style.GetFontDescriptor();
  std::unique_ptr<FontDescriptor, decltype(&textra_font_descriptor_reset)>
      descriptor_cleanup(&descriptor, textra_font_descriptor_reset);
  const textra_font_feature_t features[] = {{{'l', 'i', 'g', 'a'}, 0},
                                            {{'c', 'v', '0', '1'}, 2}};
  ASSERT_EQ(textra_font_descriptor_set_font_features(&descriptor, features, 2),
            TEXTRA_STATUS_OK);
  style.SetFontDescriptor(descriptor);
  auto disabled = style.GetShapeStyle();
  EXPECT_FALSE(original == disabled);
  EXPECT_NE(std::hash<ShapeStyle>()(original),
            std::hash<ShapeStyle>()(disabled));
  EXPECT_EQ(style.GetFontDescriptor().features[1].value, 2);

  ttoffice::tttext::Style inherited = style;
  EXPECT_EQ(inherited.GetShapeStyle(), disabled);
  descriptor.features[0].value = 1;
  inherited.SetFontDescriptor(descriptor);
  EXPECT_FALSE(inherited.GetShapeStyle() == disabled);
  EXPECT_EQ(style.GetFontDescriptor().features[0].value, 0);

  textra_font_descriptor_set_font_features(&descriptor, nullptr, 0);
  inherited.SetFontDescriptor(descriptor);
  EXPECT_EQ(inherited.GetShapeStyle(), original);
}

TEST(StyleTest, FontFeatureVectorUsesAllTagBytesAndValues) {
  const textra_font_feature_t liga{{'l', 'i', 'g', 'a'}, 0};
  const textra_font_feature_t ligb{{'l', 'i', 'g', 'b'}, 0};
  const textra_font_feature_t enabled{{'l', 'i', 'g', 'a'}, 1};
  EXPECT_TRUE(textra_font_feature_equal(liga, liga));
  EXPECT_FALSE(textra_font_feature_equal(liga, ligb));
  EXPECT_FALSE(textra_font_feature_equal(liga, enabled));

  FontDescriptor descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;

  std::unique_ptr<FontDescriptor, decltype(&textra_font_descriptor_reset)>
      descriptor_cleanup(&descriptor, textra_font_descriptor_reset);
  const textra_font_feature_t features[] = {{{'l', 'i', 'g', 'a'}, 0},
                                            {{'l', 'i', 'g', 'a'}, 1}};
  ASSERT_EQ(textra_font_descriptor_set_font_features(&descriptor, features, 2),
            TEXTRA_STATUS_OK);
  FontDescriptor* copy = nullptr;
  ASSERT_EQ(textra_font_descriptor_clone(&descriptor, &copy), TEXTRA_STATUS_OK);
  std::unique_ptr<FontDescriptor, decltype(&textra_font_descriptor_destroy)>
      copy_owner(copy, textra_font_descriptor_destroy);
  EXPECT_TRUE(textra_font_descriptor_equal(&descriptor, copy));
  EXPECT_EQ(textra_font_descriptor_hash(&descriptor),
            textra_font_descriptor_hash(copy));
  copy->features[0] = {{'l', 'i', 'g', 'b'}, 0};
  EXPECT_FALSE(textra_font_descriptor_equal(&descriptor, copy));
  EXPECT_NE(textra_font_descriptor_hash(&descriptor),
            textra_font_descriptor_hash(copy));
  const textra_font_feature_t reordered[] = {features[1], features[0]};
  ASSERT_EQ(textra_font_descriptor_set_font_features(copy, reordered, 2),
            TEXTRA_STATUS_OK);
  EXPECT_FALSE(textra_font_descriptor_equal(&descriptor, copy));
}
