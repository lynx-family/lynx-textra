// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
#ifndef TEST_DAILY_BENCHMARK_H_
#define TEST_DAILY_BENCHMARK_H_
#include <string>
#ifdef __ANDROID__
#include <jni.h>
JNIEnv* GetDailyJNIEnv();
#endif
int RunDailyBenchmark(const std::string& input, const std::string& metadata,
                      std::string* response);
#endif  // TEST_DAILY_BENCHMARK_H_
