// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <gtest/gtest.h>

#include <memory>

#include "src/capi/textra_canvas_internal.h"
#include "src/capi/textra_internal.h"
#include "src/capi/textra_paint_internal.h"
#include "test/capi/canvas_paint_test_support.h"

namespace {
struct CanvasState {
  int canvas_destroyed = 0;
};
textra_backend_canvas_api_t MakeCallbacks() {
  textra_backend_canvas_api_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.destroy = [](void* data) {
    ++static_cast<CanvasState*>(data)->canvas_destroyed;
  };
  return callbacks;
}
textra_canvas_t MakeCanvas(CanvasState* state,
                           const textra_backend_canvas_api_t* callbacks) {
  textra_canvas_t canvas{};
  canvas.struct_size = sizeof(canvas);
  canvas.callbacks = callbacks;
  canvas.native_canvas = state;
  return canvas;
}
using PaintOwner =
    std::unique_ptr<textra_paint_t, decltype(&textra_paint_destroy)>;
PaintOwner MakePaint() {
  textra_paint_t* paint = nullptr;
  EXPECT_EQ(textra_paint_create(&paint), TEXTRA_STATUS_OK);
  return {paint, textra_paint_destroy};
}
}  // namespace

TEST(CanvasCallbacks, DrawerBorrowsTheExactCallerRecord) {
  CanvasState state;
  auto callbacks = MakeCallbacks();
  auto canvas = MakeCanvas(&state, &callbacks);
  textra_layout_drawer_options_t options{};
  options.struct_size = sizeof(options);
  options.canvas = &canvas;
  textra_layout_drawer_t* drawer = nullptr;
  ASSERT_EQ(textra_layout_drawer_create(&options, &drawer), TEXTRA_STATUS_OK);
  EXPECT_EQ(drawer->canvas, &canvas);
  auto replacement = callbacks;
  canvas.callbacks = &replacement;
  EXPECT_EQ(drawer->canvas->callbacks, &replacement);
  textra_layout_drawer_destroy(drawer);
  EXPECT_EQ(state.canvas_destroyed, 0);
  canvas.callbacks->destroy(canvas.native_canvas);
  EXPECT_EQ(state.canvas_destroyed, 1);
}

TEST(CanvasCallbacks, RejectsMissingOrUnsupportedCallbacks) {
  CanvasState state;
  auto callbacks = MakeCallbacks();
  auto canvas = MakeCanvas(&state, &callbacks);
  EXPECT_EQ(ValidateCanvas(&canvas), TEXTRA_STATUS_OK);
  callbacks.struct_size = 7;
  EXPECT_EQ(ValidateCanvas(&canvas), TEXTRA_STATUS_INVALID_ARGUMENT);
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = 0;
  EXPECT_EQ(ValidateCanvas(&canvas), TEXTRA_STATUS_INVALID_ARGUMENT);
  canvas.callbacks = nullptr;
  EXPECT_EQ(ValidateCanvas(&canvas), TEXTRA_STATUS_INVALID_ARGUMENT);
}

TEST(CanvasCallbacks, AcceptsOnlySameMajorThroughEngineMinor) {
  constexpr uint32_t kV10 = 1u << 16;
  constexpr uint32_t kV11 = kV10 + 1;
  EXPECT_TRUE(IsCompatibleAbiVersion(kV10, kV11));
  EXPECT_TRUE(IsCompatibleAbiVersion(kV11, kV11));
  EXPECT_FALSE(IsCompatibleAbiVersion(kV11, kV10));
  EXPECT_FALSE(IsCompatibleAbiVersion(kV11, 2u << 16));
  CanvasState state;
  auto callbacks = MakeCallbacks();
  auto canvas = MakeCanvas(&state, &callbacks);
  for (uint32_t invalid : {1u, 2u, 3u, 4u, TEXTRA_ABI_VERSION + 1u, 2u << 16}) {
    callbacks.version = invalid;
    EXPECT_EQ(ValidateCanvas(&canvas), TEXTRA_STATUS_UNSUPPORTED);
  }
  callbacks.version = TEXTRA_ABI_VERSION;
  EXPECT_EQ(ValidateCanvas(&canvas), TEXTRA_STATUS_OK);
}

TEST(CanvasCallbacks, CreationUsesEngineDefaultsWithoutNativeAllocation) {
  CanvasState state;
  auto callbacks = MakeCallbacks();
  auto canvas = MakeCanvas(&state, &callbacks);
  textra_paint_t* paint = nullptr;
  ASSERT_EQ(textra_canvas_create_paint(&canvas, &paint), TEXTRA_STATUS_OK);
  PaintOwner owner(paint, textra_paint_destroy);
  EXPECT_FLOAT_EQ(paint->text_size, 14);
  EXPECT_STREQ(paint->font_family, "pingfang");
  EXPECT_EQ(state.canvas_destroyed, 0);
}

TEST(CanvasCallbacks, CallbackSlotRespectsDeclaredTableSize) {
  CanvasState state;
  auto callbacks = MakeCallbacks();
  callbacks.draw_rect = [](void*, float, float, float, float,
                           const textra_paint_t*) { return TEXTRA_STATUS_OK; };
  auto canvas = MakeCanvas(&state, &callbacks);
  callbacks.struct_size = offsetof(textra_backend_canvas_api_t, draw_rect);
  EXPECT_EQ(TEXTRA_CANVAS_CALLBACK(&canvas, draw_rect), nullptr);
}

TEST(CanvasCallbacks, PaintObjectQueriesReadExplicitRecordsWithoutActiveScope) {
  int host = 0;
  textra_paint_t view{};

  textra_host_paint_t resource{};
  resource.object = &host;
  view.host = &resource;
  void* result = nullptr;
  EXPECT_EQ(textra_paint_get_host_object(&view, &result), TEXTRA_STATUS_OK);
  EXPECT_EQ(result, &host);

  EXPECT_EQ(textra_paint_get_host_object(nullptr, &result),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(result, nullptr);
}

TEST(CanvasCallbacks, ExplicitHostOverrideDoesNotChangePainterOrNestedDraw) {
  int first = 0;
  int second = 0;
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = &first;
  textra_host_paint_t* host = nullptr;
  ASSERT_EQ(textra_host_paint_create(&options, &host), TEXTRA_STATUS_OK);
  std::unique_ptr<textra_host_paint_t, decltype(&textra_host_paint_destroy)>
      owner(host, textra_host_paint_destroy);
  auto paint = MakePaint();
  ASSERT_EQ(textra_paint_set_host_paint(paint.get(), host), TEXTRA_STATUS_OK);
  options.paint = &second;
  textra_host_paint_t* override_host = nullptr;
  ASSERT_EQ(textra_host_paint_create(&options, &override_host),
            TEXTRA_STATUS_OK);
  std::unique_ptr<textra_host_paint_t, decltype(&textra_host_paint_destroy)>
      override_owner(override_host, textra_host_paint_destroy);
  TestCanvasPaint outer;
  InitializeTestCanvasPaint(&outer, paint.get(), nullptr, override_host);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      outer_owner(&outer, DestroyTestCanvasPaint);
  EXPECT_EQ(outer.value.host->object, &second);
  TestCanvasPaint inner;
  InitializeTestCanvasPaint(&inner, paint.get(), nullptr, nullptr);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      inner_owner(&inner, DestroyTestCanvasPaint);
  EXPECT_EQ(inner.value.host->object, &first);
  EXPECT_EQ(outer.value.host->object, &second);
  textra_paint_t properties{};

  properties = *paint.get();
  EXPECT_EQ(properties.host->object, &first);
}
