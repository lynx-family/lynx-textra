#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include "src/textlayout/fontmgr_collection.h"
#include "src/textlayout/layout_drawer.h"
#include "src/textlayout/layout_region.h"
#include <textra/platform/skity/skity_canvas_helper.h>
#include <textra/platform/skity/skity_font_manager.h>
#include "src/ports/platform_helper.h"
#include "src/textlayout/text_layout.h"

#include "android_skity_render.hpp"
#include "demos/skity/cpp_font_manager.h"

using namespace tttext;
class AndroidGLExample : public Renderer {
 public:
  AndroidGLExample() {
    auto font_manager = textra_demo::CreateCppSkityFontManager(
        skity::FontManager::RefDefault());
    collection_.SetDefaultFontManager(std::move(font_manager));
    text_layout_ =
        std::make_unique<TextLayout>(&collection_, RenderingBackend::kSkity);
    paragraph_ = Paragraph::Create();
    ttoffice::tttext::Style style;
    style.SetFontDescriptor(DefaultFontDescriptor());
    style.SetForegroundColor(TEXTRA_COLOR_BLACK);
    style.SetTextSize(60);
    paragraph_->AddTextRun(&style, "第11章, test font weight, 😄🇨🇳");
    auto region = std::make_unique<LayoutRegion>(1000, 1000);
    text_layout_->LayoutEx(paragraph_.get(), region.get(), context_);
    region_ = std::move(region);
  };
  ~AndroidGLExample() override = default;

 protected:
  void onDraw(skity::Canvas* canvas) override {
    auto canvas_helper = CreateSkityCanvas(canvas);
    if (region_ && canvas_helper) {
      LayoutDrawer drawer(canvas_helper.get());
      drawer.DrawLayoutPage(region_.get());
    }
  }

 private:
  textra_text_context_t context_ = TEXTRA_TEXT_CONTEXT_INITIALIZER;
  FontmgrCollection collection_;
  std::unique_ptr<TextLayout> text_layout_;
  std::unique_ptr<Paragraph> paragraph_;
  std::unique_ptr<LayoutRegion> region_;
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
