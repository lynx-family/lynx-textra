// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
#ifndef TEST_DAILY_RENDERING_BENCHMARK_H_
#define TEST_DAILY_RENDERING_BENCHMARK_H_

#include <textra/textra.h>

#include <cstdint>
#include <memory>
#include <string>

struct RenderingSample {
  double setup = 0;
  double layout = 0;
  double draw = 0;
  double cleanup = 0;
  double total = 0;
};

// One synchronous CPU bitmap, canvas, engine and drawer per request. Repeated
// frames clear the bitmap outside timing and retain the engine's ShapeCache.
class RenderingBenchmark {
 public:
  RenderingBenchmark(textra_rendering_backend_t backend,
                     const textra_font_manager_options_t* manager,
                     const std::string& text, bool rtl, bool cache_disabled);
  ~RenderingBenchmark();
  bool IsValid() const;
  bool Measure(RenderingSample* sample);
  bool Signature(uint64_t* geometry, uint64_t* pixels);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
#endif  // TEST_DAILY_RENDERING_BENCHMARK_H_
