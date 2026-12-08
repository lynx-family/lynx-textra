// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <gtest/gtest.h>
#include <textra/textra.h>

#include <cmath>

#include "src/capi/textra_gradient_internal.h"

TEST(GradientStorage, CopiesInputAndClonesIndependently) {
  textra_gradient_stop_t stops[] = {{0xffff0000, 0}, {0xff0000ff, 1}};
  textra_resolved_gradient_options_t options{};
  options.struct_size = sizeof(options);
  options.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  options.end.x = 10;
  options.stops = stops;
  options.stop_count = 2;
  textra_resolved_gradient_t* value = nullptr;
  ASSERT_EQ(textra_resolved_gradient_create(&options, &value),
            TEXTRA_STATUS_OK);
  stops[0].argb = 0;
  EXPECT_EQ(value->colors[0], 0xffff0000u);
  textra_resolved_gradient_t* copy = nullptr;
  ASSERT_EQ(CloneResolvedGradient(value, &copy), TEXTRA_STATUS_OK);
  EXPECT_NE(value->colors, copy->colors);
  textra_resolved_gradient_destroy(value);
  EXPECT_EQ(copy->colors[0], 0xffff0000u);
  textra_resolved_gradient_destroy(copy);
}

TEST(GradientStorage, RejectsInvalidStopsAndKeepsOutputNull) {
  textra_gradient_stop_t stops[] = {{0xffff0000, 0}, {0xff0000ff, -1}};
  textra_resolved_gradient_options_t options{};
  options.struct_size = sizeof(options);
  options.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  options.end.x = 10;
  options.stops = stops;
  options.stop_count = 2;
  textra_resolved_gradient_t* value = nullptr;
  EXPECT_EQ(textra_resolved_gradient_create(&options, &value),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(value, nullptr);
  stops[1].position = NAN;
  EXPECT_EQ(textra_resolved_gradient_create(&options, &value),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(value, nullptr);
  options.struct_size = sizeof(uint32_t);
  EXPECT_EQ(textra_resolved_gradient_create(&options, &value),
            TEXTRA_STATUS_INVALID_ARGUMENT);
}
