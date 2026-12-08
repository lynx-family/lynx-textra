// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <gtest/gtest.h>

#include <cmath>
#include <memory>

#include "src/capi/textra_style_internal.h"
#include "src/textlayout/style/style.h"
#include "src/textlayout/style/style_manager.h"
#include "src/textlayout/tt_shaper.h"

namespace {
using StyleOwner =
    std::unique_ptr<textra_style_t, decltype(&textra_style_destroy)>;
StyleOwner CreateStyle() {
  textra_style_t* style = nullptr;
  EXPECT_EQ(textra_style_create(&style), TEXTRA_STATUS_OK);
  return {style, textra_style_destroy};
}
}  // namespace

TEST(StyleStorage, InitializesDefaultsWithoutPresence) {
  auto style = CreateStyle();
  ASSERT_TRUE(style);
  EXPECT_FLOAT_EQ(style->shape_style->text_size, 40.f / 3);
  EXPECT_FLOAT_EQ(style->shape_style->text_scale, 1);
  EXPECT_EQ(style->foreground_color, 0xff000000u);
  EXPECT_EQ(style->flags, 0u);
  EXPECT_EQ(style->vertical_alignment, TEXTRA_CHARACTER_ALIGNMENT_BASELINE);
  EXPECT_EQ(style->decoration_style, TEXTRA_LINE_STYLE_SOLID);
  EXPECT_EQ(style->word_break, TEXTRA_WORD_BREAK_NORMAL);
  EXPECT_EQ(style->foreground_gradient, nullptr);
  EXPECT_EQ(style->shape_style->font_descriptor.family_count, 0u);
  EXPECT_EQ(style->shadow_count, 0u);
}

TEST(StyleStorage, ExplicitDefaultAndZeroHavePresence) {
  auto style = CreateStyle();
  ASSERT_EQ(textra_style_set_text_size(style.get(), 0), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_bold(style.get(), false), TEXTRA_STATUS_OK);
  EXPECT_TRUE(style->flags & ttoffice::tttext::Style::TextSizeFlag);
  EXPECT_TRUE(style->flags & ttoffice::tttext::Style::BoldFlag);
  textra_bool_t present = false;
  ASSERT_EQ(textra_style_has_attribute(
                style.get(), TEXTRA_STYLE_ATTRIBUTE_TEXT_SIZE, &present),
            TEXTRA_STATUS_OK);
  EXPECT_TRUE(present);
  EXPECT_FLOAT_EQ(style->shape_style->text_size, 0);
}

TEST(StyleStorage, UnsetRestoresDefaultsAndClearsOnlySelectedFlag) {
  auto style = CreateStyle();
  textra_style_set_text_size(style.get(), 42);
  textra_style_set_foreground_color(style.get(), 0xff123456);
  ASSERT_EQ(textra_style_unset_attribute(style.get(),
                                         TEXTRA_STYLE_ATTRIBUTE_TEXT_SIZE),
            TEXTRA_STATUS_OK);
  EXPECT_FLOAT_EQ(style->shape_style->text_size, 40.f / 3);
  EXPECT_FALSE(style->flags & ttoffice::tttext::Style::TextSizeFlag);
  EXPECT_TRUE(style->flags & ttoffice::tttext::Style::ForegroundColorFlag);
  EXPECT_EQ(style->foreground_color, 0xff123456u);
}

TEST(StyleStorage, InvalidMutationLeavesValueAndPresenceUnchanged) {
  auto style = CreateStyle();
  EXPECT_EQ(textra_style_set_text_size(style.get(), NAN),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_style_set_text_scale(style.get(), 0),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_style_set_bold(style.get(), 2),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(style->flags, 0u);
  EXPECT_FLOAT_EQ(style->shape_style->text_size, 40.f / 3);
}

TEST(StyleStorage, CloneOwnsShadowArraysIndependently) {
  auto style = CreateStyle();
  textra_text_shadow_t shadow{0xff123456, 2, 3, 4};
  ASSERT_EQ(textra_style_set_text_shadows(style.get(), &shadow, 1),
            TEXTRA_STATUS_OK);
  textra_style_t* clone = nullptr;
  ASSERT_EQ(textra_style_clone(style.get(), &clone), TEXTRA_STATUS_OK);
  StyleOwner copy(clone, textra_style_destroy);
  EXPECT_NE(copy->shadows, style->shadows);
  style.reset();
  EXPECT_EQ(copy->shadow_count, 1u);
  EXPECT_EQ(copy->shadows[0].argb, shadow.argb);
  EXPECT_DOUBLE_EQ(copy->shadows[0].blur_radius, 4);
}

TEST(StyleStorage, CloneKeepsGradientAfterInputAndSourceDestruction) {
  auto style = CreateStyle();
  textra_gradient_stop_t stops[]{{0xffff0000, 0}, {0xff0000ff, 1}};
  textra_resolved_gradient_options_t options{};
  options.struct_size = sizeof(options);
  options.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  options.end.x = 10;
  options.stops = stops;
  options.stop_count = 2;
  textra_resolved_gradient_t* gradient = nullptr;
  ASSERT_EQ(textra_resolved_gradient_create(&options, &gradient),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_foreground_gradient(style.get(), gradient),
            TEXTRA_STATUS_OK);
  textra_resolved_gradient_destroy(gradient);
  textra_style_t* clone = nullptr;
  ASSERT_EQ(textra_style_clone(style.get(), &clone), TEXTRA_STATUS_OK);
  StyleOwner copy(clone, textra_style_destroy);
  style.reset();
  ASSERT_NE(copy->foreground_gradient, nullptr);
  EXPECT_EQ(copy->foreground_gradient->colors[0], 0xffff0000u);
}

TEST(StyleStorage, CopyIntoExistingValueAndSelfCopy) {
  auto source = CreateStyle();
  auto target = CreateStyle();
  textra_style_set_text_size(source.get(), 32);
  textra_style_set_text_skew(target.get(), 1);
  ASSERT_EQ(CopyStyle(target.get(), source.get()), TEXTRA_STATUS_OK);
  EXPECT_EQ(target->flags, source->flags);
  EXPECT_FLOAT_EQ(target->shape_style->text_size, 32);
  EXPECT_FLOAT_EQ(target->text_skew, 0);
  ASSERT_EQ(CopyStyle(target.get(), target.get()), TEXTRA_STATUS_OK);
  EXPECT_FLOAT_EQ(target->shape_style->text_size, 32);
}

TEST(StyleStorage, StrokeUsesExistingTenthUnitQuantization) {
  auto style = CreateStyle();
  ASSERT_EQ(textra_style_set_text_stroke(style.get(), 0xff123456, 1.26f),
            TEXTRA_STATUS_OK);
  uint32_t color = 0;
  float width = 0;
  ASSERT_EQ(textra_style_get_text_stroke(style.get(), &color, &width),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(color, 0xff123456u);
  EXPECT_FLOAT_EQ(width, 1.3f);
}

TEST(StyleStorage, ResetReleasesResourcesAndRestoresDefaults) {
  auto style = CreateStyle();
  textra_text_shadow_t shadow{0xff123456, 2, 3, 4};
  textra_style_set_text_shadows(style.get(), &shadow, 1);
  textra_style_set_text_size(style.get(), 50);
  ASSERT_EQ(textra_style_reset(style.get()), TEXTRA_STATUS_OK);
  EXPECT_EQ(style->shadows, nullptr);
  EXPECT_EQ(style->flags, 0u);
  EXPECT_FLOAT_EQ(style->shape_style->text_size, 40.f / 3);
}

TEST(StyleStorage, DescriptorCloneSurvivesSourceDestruction) {
  auto style = CreateStyle();
  textra_font_descriptor_t* descriptor = nullptr;
  ASSERT_EQ(textra_font_descriptor_create(&descriptor), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_font_descriptor_add_family(descriptor, "Inter", 5, false),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_font_descriptor(style.get(), descriptor),
            TEXTRA_STATUS_OK);
  textra_font_descriptor_destroy(descriptor);
  textra_style_t* clone = nullptr;
  ASSERT_EQ(textra_style_clone(style.get(), &clone), TEXTRA_STATUS_OK);
  StyleOwner copy(clone, textra_style_destroy);
  EXPECT_EQ(style->shape_style, copy->shape_style);
  style.reset();
  uint32_t count = 0;
  ASSERT_EQ(textra_font_descriptor_get_family_count(
                &copy->shape_style->font_descriptor, &count),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(count, 1u);
}

TEST(StyleStorage, HostPaintRetainedUntilLastStyleIsDestroyed) {
  auto source = CreateStyle();
  int destroyed = 0;
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = &destroyed;
  options.destroy = [](void*, void* value) { ++*static_cast<int*>(value); };
  textra_host_paint_t* paint = nullptr;
  ASSERT_EQ(textra_host_paint_create(&options, &paint), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_foreground_paint(source.get(), paint),
            TEXTRA_STATUS_OK);
  textra_host_paint_destroy(paint);
  textra_style_t* clone = nullptr;
  ASSERT_EQ(textra_style_clone(source.get(), &clone), TEXTRA_STATUS_OK);
  StyleOwner copy(clone, textra_style_destroy);
  source.reset();
  EXPECT_EQ(destroyed, 0);
  copy.reset();
  EXPECT_EQ(destroyed, 1);
}

TEST(StyleStorage, ResetPublishesDefaultsBeforeHostDestructorCallback) {
  auto style = CreateStyle();
  textra_style_set_text_size(style.get(), 50);
  struct State {
    textra_style_t* style;
    float observed_size = 0;
    textra_host_paint_t* observed_paint = nullptr;
  } state{style.get()};
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = &state;
  options.destroy = [](void*, void* value) {
    auto* state = static_cast<State*>(value);
    textra_style_get_text_size(state->style, &state->observed_size);
    textra_style_get_foreground_paint(state->style, &state->observed_paint);
  };
  textra_host_paint_t* paint = nullptr;
  ASSERT_EQ(textra_host_paint_create(&options, &paint), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_foreground_paint(style.get(), paint),
            TEXTRA_STATUS_OK);
  textra_host_paint_destroy(paint);
  ASSERT_EQ(textra_style_reset(style.get()), TEXTRA_STATUS_OK);
  EXPECT_FLOAT_EQ(state.observed_size, 40.f / 3);
  EXPECT_EQ(state.observed_paint, nullptr);
}

TEST(StyleStorage, ShapingBlockDetachesOnceForConsecutiveChanges) {
  auto source = CreateStyle();
  ASSERT_EQ(textra_style_set_text_size(source.get(), 20), TEXTRA_STATUS_OK);
  textra_style_t* clone = nullptr;
  ASSERT_EQ(textra_style_clone(source.get(), &clone), TEXTRA_STATUS_OK);
  StyleOwner copy(clone, textra_style_destroy);
  auto* shared = source->shape_style;
  EXPECT_EQ(shared, copy->shape_style);
  EXPECT_EQ(shared->references, 2u);
  ASSERT_EQ(textra_style_set_foreground_color(copy.get(), 0xff123456),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(shared, copy->shape_style);
  ASSERT_EQ(textra_style_set_text_size(copy.get(), 24), TEXTRA_STATUS_OK);
  auto* detached = copy->shape_style;
  EXPECT_NE(shared, detached);
  EXPECT_EQ(shared->references, 1u);
  EXPECT_EQ(detached->references, 1u);
  ASSERT_EQ(textra_style_set_text_scale(copy.get(), 2), TEXTRA_STATUS_OK);
  EXPECT_EQ(detached, copy->shape_style);
  EXPECT_FLOAT_EQ(source->shape_style->text_size, 20);
  EXPECT_FLOAT_EQ(source->shape_style->text_scale, 1);
  EXPECT_FLOAT_EQ(copy->shape_style->text_size, 24);
  EXPECT_FLOAT_EQ(copy->shape_style->text_scale, 2);
}

TEST(StyleStorage,
     ShapeKeyKeepsImmutableSnapshotAfterStyleMutationAndDestruction) {
  using namespace ttoffice::tttext;
  auto style = std::make_unique<Style>();
  style->SetTextSize(12);
  style->SetTextScale(2);
  ShapeKey key(U"abc", 3, &style->GetShapeStyle(), false);
  const auto hash = key(key);
  auto saved = key;
  style->SetTextSize(30);
  EXPECT_EQ(key, saved);
  EXPECT_EQ(key(key), hash);
  ShapeKey changed(U"abc", 3, &style->GetShapeStyle(), false);
  EXPECT_FALSE(key == changed);
  style.reset();
  EXPECT_FLOAT_EQ(key.style_.GetFontSize(), 24);
  EXPECT_EQ(key, saved);
  EXPECT_EQ(key(key), hash);
  ShapeStyle normalized(DefaultFontDescriptor(), 24);
  EXPECT_EQ(key.style_, normalized);
  EXPECT_EQ(std::hash<ShapeStyle>()(key.style_),
            std::hash<ShapeStyle>()(normalized));
}

TEST(StyleStorage, CachedFacadeDoesNotCauseAnUnnecessaryDetach) {
  ttoffice::tttext::Style style;
  style.SetTextSize(20);
  auto* block = style.GetImpl().shape_style;
  style.GetShapeStyle();
  EXPECT_EQ(block->references, 2u);
  style.SetTextSize(21);
  EXPECT_EQ(style.GetImpl().shape_style, block);
  EXPECT_EQ(block->references, 1u);
}

TEST(StyleStorage, DescriptorInputAndGetterRemainIndependentCopies) {
  auto style = CreateStyle();
  textra_font_descriptor_t descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  ASSERT_EQ(textra_font_descriptor_add_family(&descriptor, "Inter", 5, false),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_style_set_font_descriptor(style.get(), &descriptor),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_font_descriptor_clear_families(&descriptor),
            TEXTRA_STATUS_OK);
  textra_font_descriptor_t* output = nullptr;
  ASSERT_EQ(textra_style_get_font_descriptor(style.get(), &output),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_font_descriptor_clear_families(output), TEXTRA_STATUS_OK);
  EXPECT_EQ(style->shape_style->font_descriptor.family_count, 1u);
  textra_font_descriptor_destroy(output);
  textra_font_descriptor_reset(&descriptor);
}

TEST(StyleStorage, UnsettingFontAndResettingStylePreserveOldShapeKey) {
  using namespace ttoffice::tttext;
  Style style;
  textra_font_descriptor_t descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  ASSERT_EQ(textra_font_descriptor_add_family(&descriptor, "Inter", 5, false),
            TEXTRA_STATUS_OK);
  style.SetFontDescriptor(descriptor);
  ShapeKey key(U"abc", 3, &style.GetShapeStyle(), false);
  ASSERT_EQ(textra_style_unset_attribute(
                &style.GetImpl(), TEXTRA_STYLE_ATTRIBUTE_FONT_DESCRIPTOR),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(style.GetShapeStyle().GetFontDescriptor().family_count, 0u);
  EXPECT_EQ(key.style_.GetFontDescriptor().family_count, 1u);
  ASSERT_EQ(textra_style_reset(&style.GetImpl()), TEXTRA_STATUS_OK);
  EXPECT_EQ(key.style_.GetFontDescriptor().family_count, 1u);
  textra_font_descriptor_reset(&descriptor);
}

TEST(StyleStorage, SharedDescriptorRetainsTypefaceUntilLastSnapshotIsReleased) {
  int destroyed = 0;
  textra_backend_typeface_api_t api{};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.destroy = [](void* userdata, void*) { ++*static_cast<int*>(userdata); };
  auto* face = CreateTypefaceResource(&api, &destroyed, &destroyed, 0, 0);
  ASSERT_NE(face, nullptr);
  textra_font_descriptor_t descriptor = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  ASSERT_EQ(textra_font_descriptor_set_typeface_ref(&descriptor, face),
            TEXTRA_STATUS_OK);
  textra_typeface_unref(face);
  auto style = std::make_unique<ttoffice::tttext::Style>();
  style->SetFontDescriptor(descriptor);
  textra_font_descriptor_reset(&descriptor);
  {
    ttoffice::tttext::ShapeKey key(U"abc", 3, &style->GetShapeStyle(), false);
    auto saved = key;
    style->SetTextSize(24);
    style.reset();
    EXPECT_EQ(destroyed, 0);
    EXPECT_EQ(key, saved);
  }
  EXPECT_EQ(destroyed, 1);
}

TEST(StyleStorage, ManualSynthesisAndSkewDoNotDetachOrChangeShapeKey) {
  using namespace ttoffice::tttext;
  Style style;
  ShapeKey original(U"abc", 3, &style.GetShapeStyle(), false);
  const auto hash = original(original);
  auto* block = style.GetImpl().shape_style;
  style.SetTextSkew(0.3f);
  style.SetBold(true);
  style.SetItalic(true);
  EXPECT_EQ(block, style.GetImpl().shape_style);
  ShapeKey changed(U"abc", 3, &style.GetShapeStyle(), false);
  EXPECT_EQ(original, changed);
  EXPECT_EQ(changed(changed), hash);
}

TEST(StyleStorage, DefaultDrawingStyleRequiresNoSelectedRangeOverrides) {
  using ttoffice::tttext::kForegroundColor;
  using ttoffice::tttext::Range;
  using ttoffice::tttext::Style;
  using ttoffice::tttext::StyleManager;
  StyleManager manager;
  auto defaults = CreateStyle();
  ASSERT_EQ(textra_style_set_bold(defaults.get(), TEXTRA_TRUE),
            TEXTRA_STATUS_OK);
  manager.SetParagraphStyle(*defaults);
  const auto flags = Style::ForegroundColorFlag | Style::BoldFlag;
  const auto* style = manager.GetDefaultStyleIfUnstyled(flags);
  ASSERT_NE(style, nullptr);
  EXPECT_TRUE(style->bold);

  manager.SetBackgroundColor(TEXTRA_COLOR_RED, 2, 3);
  EXPECT_NE(manager.GetDefaultStyleIfUnstyled(flags), nullptr);
  manager.SaveStyle();
  manager.SetForegroundColor(TEXTRA_COLOR_RED, 2, 3);
  EXPECT_EQ(manager.GetDefaultStyleIfUnstyled(flags), nullptr);
  manager.RestoreStyle();
  EXPECT_NE(manager.GetDefaultStyleIfUnstyled(flags), nullptr);

  manager.SetForegroundColor(TEXTRA_COLOR_RED, 2, 3);
  manager.ClearStyleInRange(kForegroundColor, Range{2, 5});
  EXPECT_NE(manager.GetDefaultStyleIfUnstyled(flags), nullptr);
}

TEST(StyleStorage, DrawingRangesPreserveExplicitTransparentStrokePresence) {
  using ttoffice::tttext::Style;
  using ttoffice::tttext::StyleManager;
  using ttoffice::tttext::StyleRange;
  StyleManager manager;
  StyleRange range;
  manager.GetStyleRange(&range, 0, Style::TextStrokeStyleFlag);
  EXPECT_FALSE(range.GetStyle().GetImpl().flags & Style::TextStrokeStyleFlag);
  auto defaults = CreateStyle();
  ASSERT_EQ(textra_style_set_text_stroke(defaults.get(), 0, 1),
            TEXTRA_STATUS_OK);
  manager.SetParagraphStyle(*defaults);
  manager.GetStyleRange(&range, 0, Style::TextStrokeStyleFlag);
  EXPECT_TRUE(range.GetStyle().GetImpl().flags & Style::TextStrokeStyleFlag);
  EXPECT_EQ(static_cast<uint32_t>(range.GetStyle().GetImpl().text_stroke), 0u);
}
