#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <textra/textra.h>

#include "android_skity_render.hpp"
#include "demos/skity/cpp_font_manager.h"

class AndroidGLExample : public Renderer {
 public:
  AndroidGLExample() {
    auto font_manager = textra_demo::CreateCppSkityFontManager(
        skity::FontManager::RefDefault());
    textra_text_layout_options_t options{};
    options.struct_size = sizeof(options);
    options.backend = TEXTRA_RENDERING_BACKEND_SKITY;
    options.default_font_manager = &font_manager;
    if (textra_text_layout_create(&options, &text_layout_)) {
      font_manager.manager_callbacks->destroy(font_manager.userdata,
                                              font_manager.font_manager);
      return;
    }
    textra_paragraph_options_t paragraph_options{};
    paragraph_options.struct_size = sizeof(paragraph_options);
    textra_paragraph_create(&paragraph_options, &paragraph_);
    textra_style_t* style = nullptr;
    textra_style_create(&style);
    textra_style_set_foreground_color(style, TEXTRA_COLOR_BLACK);
    textra_style_set_text_size(style, 60);
    const char text[] = "第11章, test font weight, 😄🇨🇳";
    textra_paragraph_add_text_run(paragraph_, style, text, sizeof(text) - 1);
    textra_style_destroy(style);
    textra_text_context_create(&context_);
    textra_layout_region_options_t region{};
    region.struct_size = sizeof(region);
    region.width = 1000;
    region.height = 1000;
    region.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
    region.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
    textra_layout_region_create(&region, &region_);
    textra_layout_flow_t flow;
    textra_text_layout_layout(text_layout_, paragraph_, region_, context_,
                              &flow);
  };
  ~AndroidGLExample() override {
    textra_layout_region_destroy(region_);
    textra_text_context_destroy(context_);
    textra_paragraph_destroy(paragraph_);
    textra_text_layout_destroy(text_layout_);
  }

 protected:
  void onDraw(skity::Canvas* canvas) override {
    if (!region_) return;
    auto bridge = skity_canvas_from_native(canvas);
    textra_canvas_t record{};
    record.struct_size = sizeof(record);
    record.native_canvas = bridge;
    if (!textra_skity_canvas_callbacks_initialize(&record)) {
      textra_layout_drawer_options_t options{};
      options.struct_size = sizeof(options);
      options.canvas = &record;
      textra_layout_drawer_t* drawer = nullptr;
      if (!textra_layout_drawer_create(&options, &drawer)) {
        textra_layout_drawer_draw_region(drawer, region_);
        textra_layout_drawer_destroy(drawer);
      }
    }
    skity_canvas_destroy(bridge);
  }

 private:
  textra_text_context_t* context_ = nullptr;
  textra_text_layout_t* text_layout_ = nullptr;
  textra_paragraph_t* paragraph_ = nullptr;
  textra_layout_region_t* region_ = nullptr;
};

jlong AndroidGLExample_nativeCreate(JNIEnv* env, jobject thiz, jint width,
                                    jint height, jint density,
                                    jobject asset_manager) {
  auto render = new AndroidGLExample();

  render->init(width, height, density);

  return (jlong)render;
}

int register_skity_jni_AndroidGLExample(JNIEnv* env) {
  static const JNINativeMethod methods[] = {
      {"nativeCreateGLRender", "(IIILandroid/content/res/AssetManager;)J",
       reinterpret_cast<void*>(AndroidGLExample_nativeCreate)},
  };

  const auto clazz = env->FindClass(SKITY_JNI_PKG "/SkityGLRender");
  return clazz ? env->RegisterNatives(clazz, methods, 1) : JNI_ERR;
}
