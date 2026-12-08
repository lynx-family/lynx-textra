// Copyright 2023 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "demos/darwin/macos/ttreaderdemo/paragraph_test.h"
#include "mtl_app.h"
#include "skity_adaptor.h"

class MTLExample : public example::MTLApp {
 public:
  MTLExample()
      : example::MTLApp(800, 600, "MTL Shape Example", {1.f, 1.f, 1.f, 1.f}),
        manager_(CreateSkityTestFontManager()) {}

  ~MTLExample() override {
    textra_text_layout_clear_shape_cache();
    manager_.manager_callbacks->destroy(manager_.userdata,
                                        manager_.font_manager);
  }

 protected:
  void OnUpdate(float) override {
    GetCanvas()->Save();
    GetCanvas()->DrawColor(0xFFFFFF00);
    auto bridge = skity_canvas_from_native(GetCanvas());
    textra_canvas_t canvas{};
    canvas.struct_size = sizeof(canvas);
    canvas.native_canvas = bridge;
    textra_skity_canvas_callbacks_initialize(&canvas);
    GetCanvas()->DrawColor(0xFFFFFFFF);
    skity::Paint paint;
    paint.SetFillColor(1.0, 0, 0, 1.0f);
    paint.SetStyle(skity::Paint::kFill_Style);
    textra_text_layout_options_t options{};
    options.struct_size = sizeof(options);
    options.backend = TEXTRA_RENDERING_BACKEND_SKITY;
    options.default_font_manager = &manager_;
    ParagraphTest paragraph_test_(options);
    paragraph_test_.TestWithId(&canvas, width_, test_id);
    skity_canvas_destroy(bridge);
    GetCanvas()->Restore();
    GetCanvas()->Flush();
  }

  void OnHandleKey(int key, int scancode, int action, int mods) override {
    switch (key) {
      case GLFW_KEY_RIGHT:
        test_id++;
        break;
      case GLFW_KEY_LEFT:
        test_id--;
        break;
      case GLFW_KEY_RIGHT_BRACKET:
        width_ += mods == GLFW_MOD_SHIFT ? 50 : 10;
        break;
      case GLFW_KEY_LEFT_BRACKET:
        width_ -= mods == GLFW_MOD_SHIFT ? 50 : 10;
        break;
      default:
        example::MTLApp::OnHandleKey(key, scancode, action, mods);
    }
    printf("test_id: %d\n", test_id);
  }

 private:
  uint32_t test_id = 37;
  float width_ = 500;
  textra_font_manager_options_t manager_;
};

int main(int, const char**) {
  MTLExample app;
  app.Run();
  return 0;
}
