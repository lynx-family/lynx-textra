// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <gtest/gtest.h>

#include <limits>
#include <type_traits>

#include "src/capi/textra_run_delegate_internal.h"
#include "src/textlayout/backend_resources.h"

namespace tttext = ttoffice::tttext;

namespace {
struct State {
  float advance = 20;
  int destroyed = 0;
  textra_status_t status = TEXTRA_STATUS_OK;
};
textra_run_callbacks_t Callbacks() {
  textra_run_callbacks_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.measure = [](void* userdata, textra_run_metrics_t* metrics) {
    auto& state = *static_cast<State*>(userdata);
    metrics->ascent = -10;
    metrics->descent = 2;
    metrics->advance = state.advance;
    return state.status;
  };
  callbacks.destroy = [](void* userdata) {
    ++static_cast<State*>(userdata)->destroyed;
  };
  return callbacks;
}
TEST(RunDelegateCapi, CStorageCopiesCallbacksAndRetainsOneResource) {
  static_assert(std::is_standard_layout_v<textra_run_delegate_t>);
  static_assert(!std::is_polymorphic_v<textra_run_delegate_t>);
  State state;
  auto callbacks = Callbacks();
  textra_run_delegate_t* delegate = nullptr;
  ASSERT_EQ(textra_run_delegate_create(&callbacks, &state, &delegate),
            TEXTRA_STATUS_OK);
  callbacks.measure = nullptr;
  EXPECT_NE(delegate->callbacks.measure, nullptr);
  EXPECT_FLOAT_EQ(delegate->metrics.advance, 20);
  state.advance = 30;
  EXPECT_EQ(RefreshRunDelegate(delegate), TEXTRA_STATUS_OK);
  EXPECT_FLOAT_EQ(delegate->metrics.advance, 30);
  textra_run_delegate_ref(delegate);
  textra_run_delegate_destroy(delegate);
  EXPECT_EQ(state.destroyed, 0);
  textra_run_delegate_destroy(delegate);
  EXPECT_EQ(state.destroyed, 1);
}
TEST(RunDelegateCapi, SignedAdvanceSurvivesCreationAndRefresh) {
  State state;
  state.advance = -4;
  auto callbacks = Callbacks();
  textra_run_delegate_t* delegate = nullptr;
  ASSERT_EQ(textra_run_delegate_create(&callbacks, &state, &delegate),
            TEXTRA_STATUS_OK);
  auto owner = tttext::AdoptRunDelegateRef(delegate);
  EXPECT_FLOAT_EQ(delegate->metrics.advance, -4);
  state.advance = -2;
  EXPECT_EQ(RefreshRunDelegate(delegate), TEXTRA_STATUS_OK);
  EXPECT_FLOAT_EQ(delegate->metrics.advance, -2);
}
TEST(RunDelegateCapi, FailedCreationLeavesUserdataWithCaller) {
  State state;
  auto callbacks = Callbacks();
  textra_run_delegate_t* delegate = reinterpret_cast<textra_run_delegate_t*>(1);
  state.status = TEXTRA_STATUS_INTERNAL_ERROR;
  EXPECT_EQ(textra_run_delegate_create(&callbacks, &state, &delegate),
            TEXTRA_STATUS_INTERNAL_ERROR);
  EXPECT_EQ(delegate, nullptr);
  EXPECT_EQ(state.destroyed, 0);
  state.status = TEXTRA_STATUS_OK;
  state.advance = -std::numeric_limits<float>::infinity();
  EXPECT_EQ(textra_run_delegate_create(&callbacks, &state, &delegate),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(state.destroyed, 0);
}
TEST(RunDelegateCapi, InvalidRefreshDoesNotPublishNewMetrics) {
  State state;
  auto callbacks = Callbacks();
  textra_run_delegate_t* delegate = nullptr;
  ASSERT_EQ(textra_run_delegate_create(&callbacks, &state, &delegate),
            TEXTRA_STATUS_OK);
  auto owner = tttext::AdoptRunDelegateRef(delegate);
  for (float value : {-std::numeric_limits<float>::infinity(),
                      std::numeric_limits<float>::infinity(),
                      std::numeric_limits<float>::quiet_NaN()}) {
    state.advance = value;
    EXPECT_EQ(RefreshRunDelegate(delegate), TEXTRA_STATUS_INVALID_ARGUMENT);
    EXPECT_FLOAT_EQ(delegate->metrics.advance, 20);
  }
}
TEST(RunDelegateCapi, TruncatedOptionalFieldsAreNotRead) {
  State state;
  auto callbacks = Callbacks();
  callbacks.struct_size = offsetof(textra_run_callbacks_t, draw) + 1;
  textra_run_delegate_t* delegate = nullptr;
  ASSERT_EQ(textra_run_delegate_create(&callbacks, &state, &delegate),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(delegate->callbacks.draw, nullptr);
  EXPECT_EQ(delegate->callbacks.destroy, nullptr);
  textra_run_delegate_destroy(delegate);
  EXPECT_EQ(state.destroyed, 0);
  callbacks.struct_size = offsetof(textra_run_callbacks_t, measure) + 1;
  EXPECT_EQ(textra_run_delegate_create(&callbacks, &state, &delegate),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(delegate, nullptr);
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = 1;
  EXPECT_EQ(textra_run_delegate_create(&callbacks, &state, &delegate),
            TEXTRA_STATUS_UNSUPPORTED);
}
}  // namespace
