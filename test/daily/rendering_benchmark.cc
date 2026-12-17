// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
#include "test/daily/rendering_benchmark.h"

#include <textra/platform/textra_capi_skity.h>

#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <skity/graphic/bitmap.hpp>
#include <skity/hpp/skity_bridge.hpp>
#include <skity/render/canvas.hpp>
#include <string>
#include <vector>
#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#endif
#ifdef __ANDROID__
#include <android/bitmap.h>

#include "test/daily/benchmark.h"
#endif

namespace {
using Clock = std::chrono::steady_clock;
constexpr int kWidth = 384;
constexpr int kHeight = 512;

template <typename T, void (*Destroy)(T*)>
using OwnedTextra = std::unique_ptr<T, decltype(Destroy)>;
double Micros(Clock::time_point a, Clock::time_point b) {
  return std::chrono::duration<double, std::micro>(b - a).count();
}
uint64_t Mix(uint64_t hash, uint64_t value) {
  return (hash ^ value) * 1099511628211ull;
}
}  // namespace

struct RenderingBenchmark::Impl {
  std::vector<uint8_t> pixels;
  textra_canvas_t canvas{};
  OwnedTextra<textra_layout_drawer_t, textra_layout_drawer_destroy> drawer{
      nullptr, textra_layout_drawer_destroy};
  OwnedTextra<textra_text_layout_t, textra_text_layout_destroy> layout{
      nullptr, textra_text_layout_destroy};
  OwnedTextra<textra_paragraph_t, textra_paragraph_destroy> paragraph{
      nullptr, textra_paragraph_destroy};
  OwnedTextra<textra_layout_region_t, textra_layout_region_destroy> region{
      nullptr, textra_layout_region_destroy};
  OwnedTextra<textra_text_context_t, textra_text_context_destroy> context{
      nullptr, textra_text_context_destroy};
  OwnedTextra<textra_style_t, textra_style_destroy> style{nullptr,
                                                          textra_style_destroy};
  OwnedTextra<textra_paragraph_style_t, textra_paragraph_style_destroy>
      paragraph_style{nullptr, textra_paragraph_style_destroy};
  std::string text;
  std::unique_ptr<skity::Bitmap> bitmap;
  std::unique_ptr<skity::Canvas> skity_canvas;
  std::unique_ptr<skity_canvas_s, decltype(&skity_canvas_destroy)> skity_handle{
      nullptr, skity_canvas_destroy};
#ifdef __APPLE__
  CGContextRef cg = nullptr;
#endif
#ifdef __ANDROID__
  JNIEnv* env = nullptr;
  jobject java_bitmap = nullptr;
  jobject java_canvas = nullptr;
  jmethodID erase = nullptr;
#endif

  Impl(textra_rendering_backend_t backend,
       const textra_font_manager_options_t* manager, const std::string& input,
       bool rtl, bool disabled)
      : pixels(kWidth * kHeight * 4), text(input) {
    textra_text_layout_options_t layout_options{};
    layout_options.struct_size = sizeof(layout_options);
    layout_options.backend = backend;
    layout_options.default_font_manager = manager;
    textra_text_layout_t* engine = nullptr;
    if (textra_text_layout_create(&layout_options, &engine)) {
      if (manager && manager->manager_callbacks->destroy)
        manager->manager_callbacks->destroy(manager->userdata,
                                            manager->font_manager);
      return;
    }
    layout.reset(engine);

    textra_text_context_t* text_context = nullptr;
    if (textra_text_context_create(&text_context)) return;
    context.reset(text_context);
    textra_style_t* text_style = nullptr;
    if (textra_style_create(&text_style)) return;
    style.reset(text_style);
    textra_paragraph_style_t* paragraph_options = nullptr;
    if (textra_paragraph_style_create(&paragraph_options)) return;
    paragraph_style.reset(paragraph_options);
    if (textra_text_context_set_feature(
            context.get(), TEXTRA_FEATURE_DISABLE_SHAPE_CACHE, disabled) ||
        textra_style_set_text_size(style.get(), 16) ||
        textra_style_set_foreground_color(style.get(), 0xff000000) ||
        textra_paragraph_style_set_write_direction(
            paragraph_style.get(),
            rtl ? TEXTRA_WRITE_DIRECTION_RTL : TEXTRA_WRITE_DIRECTION_LTR))
      return;

    canvas.struct_size = sizeof(canvas);
    canvas.backend = backend;
    if (backend == TEXTRA_RENDERING_BACKEND_SKITY ||
        backend == TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT) {
      bitmap = std::make_unique<skity::Bitmap>(
          kWidth, kHeight, skity::AlphaType::kPremul_AlphaType,
          skity::ColorType::kRGBA);
      skity_canvas = skity::Canvas::MakeSoftwareCanvas(bitmap.get());
      if (!skity_canvas) return;
      skity_handle.reset(skity_canvas_from_native(skity_canvas.get()));
      canvas.native_canvas = skity_handle.get();
      if (textra_skity_canvas_callbacks_initialize(&canvas)) return;
      // Both Skity variants use the same raster callbacks.
      canvas.backend = backend;
    }
#ifdef __APPLE__
    if (backend == TEXTRA_RENDERING_BACKEND_MACOS ||
        backend == TEXTRA_RENDERING_BACKEND_IOS) {
      auto space = CGColorSpaceCreateDeviceRGB();
      cg = CGBitmapContextCreate(pixels.data(), kWidth, kHeight, 8, kWidth * 4,
                                 space, kCGImageAlphaPremultipliedLast);
      CGColorSpaceRelease(space);
      if (cg) {
        CGContextTranslateCTM(cg, 0, kHeight);
        CGContextScaleCTM(cg, 1, -1);
        canvas.native_canvas = cg;
      }
    }
#endif
#ifdef __ANDROID__
    if (backend == TEXTRA_RENDERING_BACKEND_ANDROID) {
      env = GetDailyJNIEnv();
      if (!env) return;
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
        canvas.native_canvas = java_canvas;
      env->DeleteLocalRef(config);
      env->DeleteLocalRef(bitmap_class);
      env->DeleteLocalRef(config_class);
      env->DeleteLocalRef(canvas_class);
    }
#endif
    if (!canvas.native_canvas) return;
    if (!canvas.callbacks && textra_native_canvas_callbacks_initialize(&canvas))
      return;
    const textra_layout_drawer_options_t drawer_options{
        sizeof(drawer_options), &canvas, nullptr, nullptr};
    textra_layout_drawer_t* layout_drawer = nullptr;
    if (!textra_layout_drawer_create(&drawer_options, &layout_drawer))
      drawer.reset(layout_drawer);
  }
  ~Impl() {
    region.reset();
    context.reset();
    paragraph.reset();
    drawer.reset();
    if (canvas.callbacks && canvas.callbacks->destroy)
      canvas.callbacks->destroy(canvas.native_canvas);
#ifdef __APPLE__
    if (cg) CGContextRelease(cg);
#endif
#ifdef __ANDROID__
    if (java_canvas) env->DeleteLocalRef(java_canvas);
    if (java_bitmap) env->DeleteLocalRef(java_bitmap);
#endif
  }
  bool Clear() {
    if (bitmap) {
      std::memset(bitmap->GetPixelAddr(), 0xff, bitmap->RowBytes() * kHeight);
      return true;
    }
#ifdef __ANDROID__
    if (java_bitmap) {
      env->CallVoidMethod(java_bitmap, erase, static_cast<jint>(0xffffffff));
      return !env->ExceptionCheck();
    }
#endif
    std::memset(pixels.data(), 0xff, pixels.size());
    return true;
  }
  bool SetupFrame() {
    const textra_paragraph_options_t paragraph_options{
        sizeof(paragraph_options), TEXTRA_PARAGRAPH_TYPE_GENERAL};
    textra_paragraph_t* next_paragraph = nullptr;
    if (textra_paragraph_create(&paragraph_options, &next_paragraph))
      return false;
    paragraph.reset(next_paragraph);
    if (textra_paragraph_set_paragraph_style(paragraph.get(),
                                             paragraph_style.get()) ||
        textra_paragraph_add_text_run(paragraph.get(), style.get(), text.data(),
                                      static_cast<uint32_t>(text.size())))
      return false;
    textra_layout_region_options_t region_options{};
    region_options.struct_size = sizeof(region_options);
    region_options.width = kWidth;
    region_options.height = kHeight;
    region_options.width_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
    region_options.height_mode = TEXTRA_LAYOUT_MODE_DEFINITE;
    textra_layout_region_t* next_region = nullptr;
    if (textra_layout_region_create(&region_options, &next_region))
      return false;
    region.reset(next_region);
    return true;
  }

  bool Layout() {
    textra_layout_flow_t flow;
    return !textra_text_layout_layout(layout.get(), paragraph.get(),
                                      region.get(), context.get(), &flow);
  }

  bool Draw(uint32_t* line_count) {
    textra_layout_region_metrics_t metrics{};
    metrics.struct_size = sizeof(metrics);
    if (textra_layout_region_get_metrics(region.get(), &metrics) ||
        !metrics.line_count ||
        textra_layout_drawer_draw_region(drawer.get(), region.get()))
      return false;
    *line_count = metrics.line_count;
#ifdef __APPLE__
    if (cg) CGContextFlush(cg);
#endif
#ifdef __ANDROID__
    if (env && env->ExceptionCheck()) return false;
#endif
    return true;
  }

  bool ResetFrame() {
    region.reset();
    const auto status = textra_text_context_reset(context.get());
    paragraph.reset();
    return status == TEXTRA_STATUS_OK;
  }
};

RenderingBenchmark::RenderingBenchmark(
    textra_rendering_backend_t backend,
    const textra_font_manager_options_t* manager, const std::string& text,
    bool rtl, bool cache_disabled)
    : impl_(std::make_unique<Impl>(backend, manager, text, rtl,
                                   cache_disabled)) {}

RenderingBenchmark::~RenderingBenchmark() = default;

bool RenderingBenchmark::IsValid() const { return impl_->drawer != nullptr; }

bool RenderingBenchmark::Measure(RenderingSample* sample) {
  auto& state = *impl_;
  if (!IsValid() || !state.Clear()) return false;
  const auto start = Clock::now();
  if (!state.SetupFrame()) return false;
  const auto setup = Clock::now();
  if (!state.Layout()) return false;
  const auto layout = Clock::now();
  uint32_t line_count;
  if (!state.Draw(&line_count)) return false;
  const auto draw = Clock::now();
  if (!state.ResetFrame()) return false;
  const auto end = Clock::now();
  *sample = {Micros(start, setup), Micros(setup, layout), Micros(layout, draw),
             Micros(draw, end), Micros(start, end)};
  return true;
}

bool RenderingBenchmark::Signature(uint64_t* geometry, uint64_t* pixels) {
  auto& state = *impl_;
  uint32_t line_count;
  if (!IsValid() || !state.Clear() || !state.SetupFrame() || !state.Layout() ||
      !state.Draw(&line_count))
    return false;
  *geometry = Mix(1469598103934665603ull, line_count);
  for (uint32_t i = 0; i < line_count; ++i) {
    textra_text_line_metrics_t metrics;
    textra_text_range_t range;
    if (textra_text_line_get_metrics(state.region.get(), i, &metrics) ||
        textra_text_line_get_char_range(state.region.get(), i, &range))
      return false;
    for (float value :
         {metrics.bounds.left, metrics.bounds.right, metrics.bounds.top,
          metrics.baseline, metrics.bounds.bottom})
      *geometry =
          Mix(*geometry, static_cast<uint64_t>(std::llround(value * 65536)));
    *geometry = Mix(*geometry, range.start);
    *geometry = Mix(*geometry, range.end);
  }
  const uint8_t* data = state.pixels.data();
  size_t size = state.pixels.size();
  if (state.bitmap) {
    data = state.bitmap->GetPixelAddr();
    size = state.bitmap->RowBytes() * kHeight;
  }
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
  return state.ResetFrame() && ink;
}
