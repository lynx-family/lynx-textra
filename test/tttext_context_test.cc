// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>

#include "src/capi/textra_text_context_internal.h"
#include "src/textlayout/layout_position.h"

using namespace ttoffice::tttext;
using namespace ::testing;

namespace ttoffice {
namespace tttext {

/**
 * @brief Use friend relationship to access private functions of
 * textra_text_context_t.
 */
class TTTextContextTest : public ::testing::Test {
 public:
  static std::pair<uint32_t, uint32_t> GetLayoutPosition(
      textra_text_context_t& context) {
    return std::make_pair(context.run_index, context.character_index);
  }
  static void Reset(textra_text_context_t& context) {
    ResetTextContext(&context);
  }
  static void SetLayoutPosition(textra_text_context_t& context,
                                uint32_t run_idx, uint32_t char_idx_in_run) {
    context.run_index = run_idx;
    context.character_index = char_idx_in_run;
  }
  static float GetLayoutBottom(textra_text_context_t& context) {
    return context.layout_bottom;
  }
  static void SetLayoutBottom(textra_text_context_t& context,
                              float layout_bottom) {
    context.layout_bottom = layout_bottom;
  }
};

TEST_F(TTTextContextTest, ConfigurationGettersAndSetters) {
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  EXPECT_EQ(context.features.values[0], true);
  EXPECT_EQ(context.features.values[1], false);

  context.features.values[0] = false;
  context.features.values[1] = true;

  EXPECT_EQ(context.features.values[0], false);
  EXPECT_EQ(context.features.values[1], true);
}

TEST_F(TTTextContextTest, Reset) {
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;

  const float new_layout_bottom = 20.f;
  TTTextContextTest::SetLayoutPosition(context, 5, 10);
  TTTextContextTest::SetLayoutBottom(context, new_layout_bottom);
  auto result = std::make_pair(context.run_index, context.character_index);
  EXPECT_EQ(result.first, 5);
  EXPECT_EQ(result.second, 10);
  EXPECT_EQ(TTTextContextTest::GetLayoutBottom(context), new_layout_bottom);

  TTTextContextTest::Reset(context);
  result = std::make_pair(context.run_index, context.character_index);
  EXPECT_EQ(result.first, 0);
  EXPECT_EQ(result.second, 0);
  EXPECT_EQ(TTTextContextTest::GetLayoutBottom(context), 0.f);
}

TEST_F(TTTextContextTest, ResetLayoutPosition) {
  textra_text_context_t context = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  auto result = std::make_pair(context.run_index, context.character_index);
  EXPECT_EQ(result.first, 0);
  EXPECT_EQ(result.second, 0);

  TTTextContextTest::SetLayoutPosition(context, 5, 10);
  result = std::make_pair(context.run_index, context.character_index);
  EXPECT_EQ(result.first, 5);
  EXPECT_EQ(result.second, 10);
}

}  // namespace tttext
}  // namespace ttoffice

TEST(LayoutPositionTest, PrevRunDoesNotUnderflow) {
  LayoutPosition zero(0, 7);
  zero.PrevRun();
  EXPECT_EQ(zero, LayoutPosition(0, 7));
  LayoutPosition position(3, 9);
  position.PrevRun(4);
  EXPECT_EQ(position, LayoutPosition(3, 9));
  position.PrevRun(0);
  EXPECT_EQ(position, LayoutPosition(3, 0));
  position.SetCharIdx(9);
  position.PrevRun(2);
  EXPECT_EQ(position, LayoutPosition(1, 0));
  position.PrevRun();
  EXPECT_EQ(position, LayoutPosition(0, 0));
}
