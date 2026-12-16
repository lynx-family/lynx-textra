// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <textra/textra.h>

#include <cstring>
#include <memory>
#include <utility>

#include "gtest/gtest.h"
#include "src/capi/textra_font_descriptor_internal.h"
#include "src/capi/textra_typeface_internal.h"
namespace {
using DescriptorOwner =
    std::unique_ptr<textra_font_descriptor_t,
                    decltype(&textra_font_descriptor_destroy)>;
DescriptorOwner CreateDescriptor() {
  textra_font_descriptor_t* descriptor = nullptr;
  EXPECT_EQ(textra_font_descriptor_create(&descriptor), TEXTRA_STATUS_OK);
  return DescriptorOwner(descriptor, textra_font_descriptor_destroy);
}
TEST(FontDescriptor, DefaultsAndResetUseTheCRecord) {
  auto descriptor = CreateDescriptor();
  ASSERT_NE(descriptor, nullptr);
  EXPECT_EQ(descriptor->font_style.weight, 400);
  EXPECT_EQ(descriptor->font_style.width, 5u);
  EXPECT_EQ(descriptor->family_count, 0u);
  ASSERT_EQ(textra_font_descriptor_add_family(descriptor.get(), "Inter", 5,
                                              TEXTRA_TRUE),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_font_descriptor_reset(descriptor.get()), TEXTRA_STATUS_OK);
  EXPECT_EQ(descriptor->families, nullptr);
  EXPECT_EQ(descriptor->features, nullptr);
  EXPECT_EQ(descriptor->typeface, nullptr);
  EXPECT_EQ(descriptor->font_style.weight, 400);
}
TEST(FontDescriptor, FamiliesCopyBoundedBytesAndKeepOrder) {
  auto descriptor = CreateDescriptor();
  char name[]{'I', 'n', 't', 'e', 'r'};
  ASSERT_EQ(textra_font_descriptor_add_family(descriptor.get(), name,
                                              sizeof(name), TEXTRA_TRUE),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_font_descriptor_add_family(descriptor.get(), "sans-serif",
                                              10, TEXTRA_FALSE),
            TEXTRA_STATUS_OK);
  name[0] = 'X';
  EXPECT_STREQ(descriptor->families[0].name, "Inter");
  EXPECT_EQ(descriptor->family_count, 2u);
  EXPECT_EQ(descriptor->family_literal_count, 2u);
  char output[5]{};
  uint32_t size = 0;
  textra_bool_t literal = TEXTRA_FALSE;
  EXPECT_EQ(textra_font_descriptor_copy_family(descriptor.get(), 0, output,
                                               sizeof(output), &size, &literal),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(size, 5u);
  EXPECT_EQ(std::memcmp(output, "Inter", 5), 0);
  EXPECT_EQ(literal, TEXTRA_TRUE);
}
TEST(FontDescriptor, EmptyFamiliesPreserveFallbackOrder) {
  auto descriptor = CreateDescriptor();
  ASSERT_EQ(
      textra_font_descriptor_add_family(descriptor.get(), "", 0, TEXTRA_TRUE),
      TEXTRA_STATUS_OK);
  EXPECT_EQ(descriptor->family_count, 0u);
  ASSERT_EQ(textra_font_descriptor_add_family(descriptor.get(), "Inter", 5,
                                              TEXTRA_TRUE),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(
      textra_font_descriptor_add_family(descriptor.get(), "", 0, TEXTRA_FALSE),
      TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_font_descriptor_add_family(descriptor.get(), "sans-serif",
                                              10, TEXTRA_FALSE),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(descriptor->family_count, 2u);
  EXPECT_STREQ(descriptor->families[0].name, "Inter");
  EXPECT_STREQ(descriptor->families[1].name, "sans-serif");
  EXPECT_EQ(textra_font_descriptor_add_family(descriptor.get(), nullptr, 0,
                                              TEXTRA_TRUE),
            TEXTRA_STATUS_INVALID_ARGUMENT);
}
TEST(FontDescriptor, InvalidUtf8LeavesFamiliesUnchanged) {
  auto descriptor = CreateDescriptor();
  const char* invalid[]{"\xc0\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80",
                        "\xe4\xb8", "a\0b"};
  const uint32_t sizes[]{2, 3, 4, 2, 3};
  for (uint32_t i = 0; i < 5; ++i)
    EXPECT_EQ(textra_font_descriptor_add_family(descriptor.get(), invalid[i],
                                                sizes[i], TEXTRA_TRUE),
              TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(descriptor->family_count, 0u);
  EXPECT_EQ(textra_font_descriptor_add_family(descriptor.get(), "\xe4\xb8\xad",
                                              3, TEXTRA_TRUE),
            TEXTRA_STATUS_OK);
}
TEST(FontDescriptor, CloneOwnsFamiliesAndOrderedFeatures) {
  auto source = CreateDescriptor();
  ASSERT_EQ(
      textra_font_descriptor_add_family(source.get(), "Inter", 5, TEXTRA_TRUE),
      TEXTRA_STATUS_OK);
  textra_font_feature_t features[]{{{'l', 'i', 'g', 'a'}, 0},
                                   {{'l', 'i', 'g', 'a'}, -1}};
  ASSERT_EQ(textra_font_descriptor_set_font_features(source.get(), features, 2),
            TEXTRA_STATUS_OK);
  textra_font_descriptor_t* copy = nullptr;
  ASSERT_EQ(textra_font_descriptor_clone(source.get(), &copy),
            TEXTRA_STATUS_OK);
  DescriptorOwner clone(copy, textra_font_descriptor_destroy);
  EXPECT_NE(source->families, clone->families);
  EXPECT_NE(source->families[0].name, clone->families[0].name);
  EXPECT_NE(source->features, clone->features);
  EXPECT_TRUE(textra_font_descriptor_equal(source.get(), clone.get()));
  EXPECT_EQ(textra_font_descriptor_hash(source.get()),
            textra_font_descriptor_hash(clone.get()));
  source.reset();
  EXPECT_STREQ(clone->families[0].name, "Inter");
  EXPECT_EQ(clone->features[1].value, -1);
}
TEST(FontDescriptor, ScalarVariantsRemainDistinctCacheKeys) {
  const textra_font_descriptor_t defaults = TEXTRA_FONT_DESCRIPTOR_INITIALIZER;
  const uint64_t platform_fonts[]{0, 1, UINT64_C(1) << 48};
  const uint16_t weights[]{100, 400, 700};
  for (auto platform_font : platform_fonts) {
    for (auto weight : weights) {
      for (uint8_t width = 1; width <= 9; ++width) {
        for (uint8_t slant = 0; slant <= 2; ++slant) {
          auto descriptor = defaults;
          descriptor.platform_font = platform_font;
          descriptor.font_style = {weight, width, slant};
          textra_font_descriptor_t* copy = nullptr;
          ASSERT_EQ(textra_font_descriptor_clone(&descriptor, &copy),
                    TEXTRA_STATUS_OK);
          DescriptorOwner snapshot(copy, textra_font_descriptor_destroy);
          ASSERT_TRUE(
              textra_font_descriptor_equal(&descriptor, snapshot.get()));
          EXPECT_EQ(textra_font_descriptor_hash(&descriptor),
                    textra_font_descriptor_hash(snapshot.get()));
          // These representative scalar changes must not collapse to the
          // default key, including platform tokens that differ in high bits.
          if (!textra_font_descriptor_equal(&descriptor, &defaults)) {
            EXPECT_NE(textra_font_descriptor_hash(&descriptor),
                      textra_font_descriptor_hash(&defaults));
          }
        }
      }
    }
  }
}

TEST(FontDescriptor, HashKeepsFamilyKindsAndFeatureOrder) {
  auto descriptor = CreateDescriptor();
  ASSERT_EQ(textra_font_descriptor_add_family(descriptor.get(), "sans-serif",
                                              10, TEXTRA_FALSE),
            TEXTRA_STATUS_OK);
  textra_font_feature_t features[]{{{'l', 'i', 'g', 'a'}, -1},
                                   {{'k', 'e', 'r', 'n'}, 1}};
  ASSERT_EQ(
      textra_font_descriptor_set_font_features(descriptor.get(), features, 2),
      TEXTRA_STATUS_OK);
  textra_font_descriptor_t* copy = nullptr;
  ASSERT_EQ(textra_font_descriptor_clone(descriptor.get(), &copy),
            TEXTRA_STATUS_OK);
  DescriptorOwner snapshot(copy, textra_font_descriptor_destroy);
  const auto hash = textra_font_descriptor_hash(descriptor.get());
  EXPECT_EQ(hash, textra_font_descriptor_hash(snapshot.get()));
  snapshot->families[0].literal = TEXTRA_TRUE;
  EXPECT_FALSE(textra_font_descriptor_equal(descriptor.get(), snapshot.get()));
  EXPECT_NE(hash, textra_font_descriptor_hash(snapshot.get()));
  snapshot->families[0].literal = TEXTRA_FALSE;
  std::swap(snapshot->features[0], snapshot->features[1]);
  EXPECT_FALSE(textra_font_descriptor_equal(descriptor.get(), snapshot.get()));
  EXPECT_NE(hash, textra_font_descriptor_hash(snapshot.get()));
  std::swap(snapshot->features[0], snapshot->features[1]);
  snapshot->features[0].value = 0;
  EXPECT_FALSE(textra_font_descriptor_equal(descriptor.get(), snapshot.get()));
  EXPECT_NE(hash, textra_font_descriptor_hash(snapshot.get()));
}

TEST(FontDescriptor, FailedFeatureReplacementPreservesTheOldList) {
  auto descriptor = CreateDescriptor();
  textra_font_feature_t feature{{'l', 'i', 'g', 'a'}, 0};
  ASSERT_EQ(
      textra_font_descriptor_set_font_features(descriptor.get(), &feature, 1),
      TEXTRA_STATUS_OK);
  feature.tag[3] = '\0';
  EXPECT_EQ(
      textra_font_descriptor_set_font_features(descriptor.get(), &feature, 1),
      TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(descriptor->features[0].tag[3], 'a');
  EXPECT_EQ(descriptor->feature_count, 1u);
}
TEST(FontDescriptor, IdentityIncludesOrderStyleAndFamilyKinds) {
  auto source = CreateDescriptor();
  ASSERT_EQ(
      textra_font_descriptor_add_family(source.get(), "A", 1, TEXTRA_TRUE),
      TEXTRA_STATUS_OK);
  ASSERT_EQ(
      textra_font_descriptor_add_family(source.get(), "B", 1, TEXTRA_FALSE),
      TEXTRA_STATUS_OK);
  auto changed = *source;
  changed.family_literal_count = 0;
  EXPECT_FALSE(textra_font_descriptor_equal(source.get(), &changed));
  EXPECT_NE(textra_font_descriptor_hash(source.get()),
            textra_font_descriptor_hash(&changed));
  changed = *source;
  changed.font_style.weight = 700;
  EXPECT_FALSE(textra_font_descriptor_equal(source.get(), &changed));
  EXPECT_NE(textra_font_descriptor_hash(source.get()),
            textra_font_descriptor_hash(&changed));
  auto reversed = CreateDescriptor();
  ASSERT_EQ(
      textra_font_descriptor_add_family(reversed.get(), "B", 1, TEXTRA_FALSE),
      TEXTRA_STATUS_OK);
  ASSERT_EQ(
      textra_font_descriptor_add_family(reversed.get(), "A", 1, TEXTRA_TRUE),
      TEXTRA_STATUS_OK);
  EXPECT_FALSE(textra_font_descriptor_equal(source.get(), reversed.get()));
}
TEST(FontDescriptor, CloneRetainsTheExplicitTypeface) {
  int destroyed = 0;
  auto descriptor = CreateDescriptor();
  textra_backend_typeface_api_t api{};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.destroy = [](void* userdata, void*) { ++*static_cast<int*>(userdata); };
  descriptor->typeface = CreateTypefaceResource(&api, &destroyed, &destroyed, 0,
                                                TEXTRA_RENDERING_BACKEND_SKITY);
  ASSERT_NE(descriptor->typeface, nullptr);
  textra_font_descriptor_t* copy = nullptr;
  ASSERT_EQ(textra_font_descriptor_clone(descriptor.get(), &copy),
            TEXTRA_STATUS_OK);
  DescriptorOwner clone(copy, textra_font_descriptor_destroy);
  descriptor.reset();
  EXPECT_EQ(destroyed, 0);
  clone.reset();
  EXPECT_EQ(destroyed, 1);
}
TEST(FontDescriptor, ExistingTypefaceBindingAndQueryRetainTheirReferences) {
  int destroyed = 0;
  auto descriptor = CreateDescriptor();
  textra_backend_typeface_api_t api{};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.destroy = [](void* userdata, void*) { ++*static_cast<int*>(userdata); };
  auto* face = CreateTypefaceResource(&api, &destroyed, &destroyed, 0,
                                      TEXTRA_RENDERING_BACKEND_SKITY);
  ASSERT_NE(face, nullptr);
  ASSERT_EQ(textra_font_descriptor_set_typeface_ref(descriptor.get(), face),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_font_descriptor_set_typeface_ref(descriptor.get(), face),
            TEXTRA_STATUS_OK);
  textra_typeface_unref(face);
  textra_typeface_t* queried = nullptr;
  ASSERT_EQ(textra_font_descriptor_get_typeface(descriptor.get(), &queried),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(queried, face);
  EXPECT_EQ(textra_font_descriptor_set_typeface_ref(descriptor.get(), nullptr),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(descriptor->platform_font, 0u);
  EXPECT_EQ(destroyed, 0);
  textra_typeface_unref(queried);
  EXPECT_EQ(destroyed, 1);
}
TEST(FontDescriptor, ResetPublishesDefaultsBeforeProviderCleanup) {
  auto descriptor = CreateDescriptor();
  textra_backend_typeface_api_t api{};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.destroy = [](void* userdata, void*) {
    auto* descriptor = static_cast<textra_font_descriptor_t*>(userdata);
    EXPECT_EQ(descriptor->typeface, nullptr);
    EXPECT_EQ(descriptor->family_count, 0u);
    EXPECT_EQ(descriptor->font_style.weight, 400);
  };
  descriptor->typeface =
      CreateTypefaceResource(&api, descriptor.get(), descriptor.get(), 0,
                             TEXTRA_RENDERING_BACKEND_SKITY);
  ASSERT_NE(descriptor->typeface, nullptr);
  ASSERT_EQ(textra_font_descriptor_add_family(descriptor.get(), "Inter", 5,
                                              TEXTRA_TRUE),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_font_descriptor_reset(descriptor.get()), TEXTRA_STATUS_OK);
}
}  // namespace
