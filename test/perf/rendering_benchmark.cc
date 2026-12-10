// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
#include "test/perf/rendering_benchmark.h"

#include <textra/layout_drawer.h>
#include <textra/layout_region.h>
#include <textra/platform_helper.h>
#include <textra/style.h>
#include <textra/text_layout.h>
#include <textra/text_line.h>
#include <textra/tttext_context.h>

#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

#ifdef TEXTRA_PERF_SKITY
#include <textra/platform/skity/skity_canvas_helper.h>

#include <skity/graphic/bitmap.hpp>
#endif
#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#endif
#ifdef __ANDROID__
#include <android/bitmap.h>

#include "src/ports/native/java/tttext_jni_proxy.h"
#endif

namespace {
using namespace ttoffice::tttext;  // NOLINT(build/namespaces)
using Clock = std::chrono::steady_clock;
constexpr int kWidth = 384;
constexpr int kHeight = 512;
double Micros(Clock::time_point a, Clock::time_point b) {
  return std::chrono::duration<double, std::micro>(b - a).count();
}
uint64_t Mix(uint64_t hash, uint64_t value) {
  return (hash ^ value) * 1099511628211ull;
}
}  // namespace

struct RenderingBenchmark::Impl {
  std::vector<uint8_t> pixels;
  std::unique_ptr<ICanvasHelper> canvas;
  std::unique_ptr<LayoutDrawer> drawer;
  std::unique_ptr<TextLayout> layout;
  std::unique_ptr<Paragraph> paragraph;
  std::unique_ptr<LayoutRegion> region;
  TTTextContext context;
  ttoffice::tttext::Style style;
  std::string text;
  bool rtl;
#ifdef TEXTRA_PERF_SKITY
  std::unique_ptr<skity::Bitmap> bitmap;
  std::unique_ptr<skity::Canvas> skity_canvas;
#endif
#ifdef __APPLE__
  CGContextRef cg = nullptr;
#endif
#ifdef __ANDROID__
  JNIEnv* env = nullptr;
  jobject java_bitmap = nullptr;
  jobject java_canvas = nullptr;
  jmethodID erase = nullptr;
#endif

  Impl(FontmgrCollection* fonts, RenderingBackend backend,
       const std::string& input, bool direction, bool disabled)
      : pixels(kWidth * kHeight * 4), text(input), rtl(direction) {
    context.EnableFeature(FeatureOption::kDisableShapeCache, disabled);
    style.SetTextSize(16);
    style.SetForegroundColor(TTColor::BLACK);
    layout = PlatformHelper::CreateTextLayout(backend, fonts);
#ifdef TEXTRA_PERF_SKITY
    if (backend == RenderingBackend::kSkity ||
        backend == RenderingBackend::kSkityCoreText) {
      bitmap = std::make_unique<skity::Bitmap>(
          kWidth, kHeight, skity::AlphaType::kPremul_AlphaType,
          skity::ColorType::kRGBA);
      skity_canvas = skity::Canvas::MakeSoftwareCanvas(bitmap.get());
      if (skity_canvas)
        canvas = std::make_unique<SkityCanvasHelper>(skity_canvas.get());
    }
#endif
#ifdef __APPLE__
    if (!canvas && (backend == RenderingBackend::kMacOS ||
                    backend == RenderingBackend::kIOS)) {
      auto space = CGColorSpaceCreateDeviceRGB();
      cg = CGBitmapContextCreate(pixels.data(), kWidth, kHeight, 8, kWidth * 4,
                                 space, kCGImageAlphaPremultipliedLast);
      CGColorSpaceRelease(space);
      if (cg) {
        CGContextTranslateCTM(cg, 0, kHeight);
        CGContextScaleCTM(cg, 1, -1);
        canvas = PlatformHelper::CreateCanvasHelper(backend, cg);
      }
    }
#endif
#ifdef __ANDROID__
    if (backend == RenderingBackend::kAndroid) {
      env = TTTextJNIProxy::GetInstance().GetCurrentJNIEnv();
      auto bitmap_class = env->FindClass("android/graphics/Bitmap");
      auto config_class = env->FindClass("android/graphics/Bitmap$Config");
      auto canvas_class = env->FindClass("android/graphics/Canvas");
      auto field = env->GetStaticFieldID(config_class, "ARGB_8888",
                                         "Landroid/graphics/Bitmap$Config;");
      auto config = env->GetStaticObjectField(config_class, field);
      auto create = env->GetStaticMethodID(
          bitmap_class, "createBitmap",
          "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;");
      java_bitmap = env->CallStaticObjectMethod(bitmap_class, create, kWidth,
                                                kHeight, config);
      auto constructor = env->GetMethodID(canvas_class, "<init>",
                                          "(Landroid/graphics/Bitmap;)V");
      java_canvas = env->NewObject(canvas_class, constructor, java_bitmap);
      erase = env->GetMethodID(bitmap_class, "eraseColor", "(I)V");
      if (!env->ExceptionCheck() && java_canvas)
        canvas = PlatformHelper::CreateCanvasHelper(
            backend, java_canvas, fonts->GetDefaultFontManager());
      env->DeleteLocalRef(config);
      env->DeleteLocalRef(bitmap_class);
      env->DeleteLocalRef(config_class);
      env->DeleteLocalRef(canvas_class);
    }
#endif
    if (canvas) drawer = std::make_unique<LayoutDrawer>(canvas.get());
  }
  ~Impl() {
    region.reset();
    paragraph.reset();
    drawer.reset();
    canvas.reset();
#ifdef __APPLE__
    if (cg) CGContextRelease(cg);
#endif
#ifdef __ANDROID__
    if (java_canvas) env->DeleteLocalRef(java_canvas);
    if (java_bitmap) env->DeleteLocalRef(java_bitmap);
#endif
  }
  bool Clear() {
#ifdef TEXTRA_PERF_SKITY
    if (bitmap) {
      std::memset(bitmap->GetPixelAddr(), 0xff, bitmap->RowBytes() * kHeight);
      return true;
    }
#endif
#ifdef __ANDROID__
    if (java_bitmap) {
      env->CallVoidMethod(java_bitmap, erase, static_cast<jint>(0xffffffff));
      return !env->ExceptionCheck();
    }
#endif
    std::memset(pixels.data(), 0xff, pixels.size());
    return true;
  }
  bool Draw() {
    canvas->StartPaint();
    drawer->DrawLayoutPage(region.get());
    canvas->EndPaint();
#ifdef __APPLE__
    if (cg) CGContextFlush(cg);
#endif
#ifdef __ANDROID__
    if (env && env->ExceptionCheck()) return false;
#endif
    return true;
  }
};

RenderingBenchmark::RenderingBenchmark(FontmgrCollection* fonts,
                                       RenderingBackend backend,
                                       const std::string& text, bool rtl,
                                       bool cache_disabled)
    : impl_(std::make_unique<Impl>(fonts, backend, text, rtl, cache_disabled)) {
}
RenderingBenchmark::~RenderingBenchmark() = default;
bool RenderingBenchmark::IsValid() const {
  return impl_->layout && impl_->canvas && impl_->drawer;
}
bool RenderingBenchmark::Measure(RenderingSample* sample) {
  auto& state = *impl_;
  if (!IsValid() || !state.Clear()) return false;
  const auto start = Clock::now();
  state.paragraph = Paragraph::Create();
  state.paragraph->GetParagraphStyle().SetWriteDirection(
      state.rtl ? WriteDirection::kRTL : WriteDirection::kLTR);
  state.paragraph->AddTextRun(&state.style, state.text.c_str());
  state.region = std::make_unique<LayoutRegion>(kWidth, kHeight);
  const auto setup = Clock::now();
  state.layout->Layout(state.paragraph.get(), state.region.get(),
                       state.context);
  const auto layout = Clock::now();
  if (!state.region->GetLineCount() || !state.Draw()) return false;
  const auto draw = Clock::now();
  state.region.reset();
  state.paragraph.reset();
  state.context.Reset();
  const auto end = Clock::now();
  *sample = {Micros(start, setup), Micros(setup, layout), Micros(layout, draw),
             Micros(draw, end), Micros(start, end)};
  return true;
}
bool RenderingBenchmark::Signature(uint64_t* geometry, uint64_t* pixels) {
  auto& state = *impl_;
  if (!IsValid() || !state.Clear()) return false;
  state.paragraph = Paragraph::Create();
  state.paragraph->GetParagraphStyle().SetWriteDirection(
      state.rtl ? WriteDirection::kRTL : WriteDirection::kLTR);
  state.paragraph->AddTextRun(&state.style, state.text.c_str());
  state.region = std::make_unique<LayoutRegion>(kWidth, kHeight);
  state.layout->Layout(state.paragraph.get(), state.region.get(),
                       state.context);
  if (!state.region->GetLineCount() || !state.Draw()) return false;
  *geometry = Mix(1469598103934665603ull, state.region->GetLineCount());
  for (uint32_t i = 0; i < state.region->GetLineCount(); ++i) {
    const auto* line = state.region->GetLine(i);
    for (float value :
         {line->GetLineLeft(), line->GetLineRight(), line->GetLineTop(),
          line->GetLineBaseLine(), line->GetLineBottom()})
      *geometry =
          Mix(*geometry, static_cast<uint64_t>(std::llround(value * 65536)));
    *geometry = Mix(*geometry, line->GetStartCharPos());
    *geometry = Mix(*geometry, line->GetEndCharPos());
  }
  const uint8_t* data = state.pixels.data();
  size_t size = state.pixels.size();
#ifdef TEXTRA_PERF_SKITY
  if (state.bitmap) {
    data = state.bitmap->GetPixelAddr();
    size = state.bitmap->RowBytes() * kHeight;
  }
#endif
#ifdef __ANDROID__
  void* locked = nullptr;
  if (state.java_bitmap) {
    if (AndroidBitmap_lockPixels(state.env, state.java_bitmap, &locked) != 0)
      return false;
    data = static_cast<const uint8_t*>(locked);
  }
#endif
  *pixels = 1469598103934665603ull;
  bool ink = false;
  for (size_t i = 0; i < size; ++i) {
    ink |= data[i] != 0xff;
    *pixels = Mix(*pixels, data[i]);
  }
#ifdef __ANDROID__
  if (locked) AndroidBitmap_unlockPixels(state.env, state.java_bitmap);
#endif
  state.region.reset();
  state.paragraph.reset();
  state.context.Reset();
  return ink;
}
