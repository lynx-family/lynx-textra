// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <limits>
#include <vector>

#include "test_utils.h"

namespace {

constexpr uint32_t MakeFourByteTag(char a, char b, char c, char d) {
  return (static_cast<uint32_t>(static_cast<uint8_t>(a)) << 24) |
         (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 16) |
         (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 8) |
         static_cast<uint32_t>(static_cast<uint8_t>(d));
}

TEST(SkityTypefaceHelperTest, GetWidthBoundsOverwritesOutput) {
  std::array<GlyphID, 2> glyphs = {TFH_DEFAULT->UnicharToGlyph(U'A'),
                                   TFH_DEFAULT->UnicharToGlyph(U'g')};
  std::array<float, 4> bounds_from_positive_sentinel = {
      std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
      std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
  std::array<float, 4> bounds_from_negative_sentinel = {
      std::numeric_limits<float>::lowest(),
      std::numeric_limits<float>::lowest(),
      std::numeric_limits<float>::lowest(),
      std::numeric_limits<float>::lowest()};

  TFH_DEFAULT->GetWidthBounds(bounds_from_positive_sentinel.data(),
                              glyphs.data(), glyphs.size(), 20.f);
  TFH_DEFAULT->GetWidthBounds(bounds_from_negative_sentinel.data(),
                              glyphs.data(), glyphs.size(), 20.f);

  EXPECT_EQ(bounds_from_positive_sentinel, bounds_from_negative_sentinel);
  EXPECT_LT(bounds_from_positive_sentinel[1], bounds_from_positive_sentinel[3]);
}

TEST(SkityTypefaceHelperTest, SupportsTableAccessAndReadsHeadTable) {
  ASSERT_TRUE(TFH_DEFAULT->SupportsTableAccess());

  constexpr uint32_t kHeadTag = MakeFourByteTag('h', 'e', 'a', 'd');
  const size_t head_size = TFH_DEFAULT->GetTableData(
      kHeadTag, 0, std::numeric_limits<size_t>::max(), nullptr);
  ASSERT_GE(head_size, 54u);

  std::vector<uint8_t> head_bytes(head_size, 0);
  const size_t copied =
      TFH_DEFAULT->GetTableData(kHeadTag, 0, head_size, head_bytes.data());
  EXPECT_EQ(copied, head_size);
  // Standard OpenType 'head' magicNumber at offset 12 is 0x5F0F3CF5.
  EXPECT_EQ(head_bytes[12], 0x5Fu);
  EXPECT_EQ(head_bytes[13], 0x0Fu);
  EXPECT_EQ(head_bytes[14], 0x3Cu);
  EXPECT_EQ(head_bytes[15], 0xF5u);

  constexpr uint32_t kMissingTag = MakeFourByteTag('Z', 'Z', 'Z', 'Z');
  EXPECT_EQ(TFH_DEFAULT->GetTableData(
                kMissingTag, 0, std::numeric_limits<size_t>::max(), nullptr),
            0u);
}

}  // namespace
