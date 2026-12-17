// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
#include "test/daily/benchmark.h"

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include <textra/platform/textra_capi_skity.h>

#include <skity/hpp/skity_bridge.hpp>
#include <skity/text/typeface.hpp>

#ifdef __APPLE__
#include <TargetConditionals.h>
#if TARGET_OS_IOS
#include <textra/platform/textra_capi_skity_coretext.h>
#endif
#endif

#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "test/daily/rendering_benchmark.h"

namespace {
using FixedFonts = std::vector<std::shared_ptr<skity::Typeface>>;

textra_status_t WrapTypeface(const std::shared_ptr<skity::Typeface>& face,
                             void** out) {
  auto handle = skity_typeface_from_native(face.get());
  if (!handle) return TEXTRA_STATUS_OUT_OF_MEMORY;
  return textra_skity_impl_wrap_typeface(handle, out);
}

textra_font_manager_options_t FixedFontManager(FixedFonts* fonts) {
  static const auto callbacks = [] {
    textra_backend_font_manager_api_t api{};
    api.struct_size = sizeof(api);
    api.version = TEXTRA_ABI_VERSION;
    api.count_families = [](void*, void* object, int32_t* count) {
      *count = static_cast<int32_t>(static_cast<FixedFonts*>(object)->size());
      return TEXTRA_STATUS_OK;
    };
    api.match_family_style = [](void*, void* object, const char*,
                                const textra_font_style_t*, void** out) {
      return WrapTypeface(static_cast<FixedFonts*>(object)->front(), out);
    };
    api.match_generic_family = api.match_family_style;
    api.match_family_style_literal = api.match_family_style;
    api.legacy_make_typeface = api.match_family_style;
    api.legacy_make_typeface_literal = api.match_family_style;
    api.match_family_style_character =
        [](void*, void* object, const char*, const textra_font_style_t*,
           const char* const*, uint32_t, uint32_t character, void** out) {
          *out = nullptr;
          for (const auto& face : *static_cast<FixedFonts*>(object)) {
            if (face->UnicharToGlyph(character)) return WrapTypeface(face, out);
          }
          return TEXTRA_STATUS_OK;
        };
    return api;
  }();
  return {sizeof(textra_font_manager_options_t), fonts, &callbacks,
          &textra_skity_impl_typeface_api, nullptr};
}

using Writer = rapidjson::Writer<rapidjson::StringBuffer>;
void String(Writer* out, const char* key, const std::string& value) {
  out->Key(key);
  out->String(value.c_str());
}
}  // namespace

// The legacy transport entry name is retained, but this host measures only the
// public SDK's layout/draw APIs. No engine source or object file is linked
// here.
int RunDailyBenchmark(const std::string& input, const std::string& meta,
                      std::string* response) {
  rapidjson::Document request, metadata;
  request.Parse(input.c_str());
  metadata.Parse(meta.c_str());
  if (request.HasParseError() || metadata.HasParseError() ||
      !request.IsObject() || !metadata.IsObject())
    return 2;
  for (const auto* key : {"request_id", "revision", "backend"})
    if (!request.HasMember(key) || !request[key].IsString()) return 2;
  for (const auto* key :
       {"revision", "benchmark", "dependencies", "fonts", "arch"})
    if (!metadata.HasMember(key) || !metadata[key].IsString()) return 2;
  for (const auto* key : {"warmup", "batches", "iterations"})
    if (!request.HasMember(key) || !request[key].IsInt() ||
        request[key].GetInt() < 1 || request[key].GetInt() > 100000)
      return 2;
  if (!request.HasMember("cache_disabled") ||
      !request["cache_disabled"].IsBool() || !request.HasMember("case") ||
      !request["case"].IsObject() || !request["case"].HasMember("text") ||
      !request["case"]["text"].IsString() || !request["case"].HasMember("id") ||
      !request["case"]["id"].IsString() ||
      !request["case"].HasMember("primary") ||
      !request["case"]["primary"].IsString() ||
      !request["case"].HasMember("rtl") || !request["case"]["rtl"].IsBool())
    return 2;
  const std::string name = request["backend"].GetString();
  textra_rendering_backend_t backend = TEXTRA_RENDERING_BACKEND_INVALID;
  if (name == "macos")
    backend = TEXTRA_RENDERING_BACKEND_MACOS;
  else if (name == "ios")
    backend = TEXTRA_RENDERING_BACKEND_IOS;
  else if (name == "android")
    backend = TEXTRA_RENDERING_BACKEND_ANDROID;
  else if (name == "skity")
    backend = TEXTRA_RENDERING_BACKEND_SKITY;
  else if (name == "skity_coretext")
    backend = TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT;
  if (backend == TEXTRA_RENDERING_BACKEND_INVALID) return 2;

  FixedFonts faces;
  textra_font_manager_options_t manager{};
  if (backend == TEXTRA_RENDERING_BACKEND_SKITY) {
    if (!metadata.HasMember("font_root") || !metadata["font_root"].IsString() ||
        !metadata.HasMember("font_files") || !metadata["font_files"].IsArray())
      return 2;
    for (const auto& file : metadata["font_files"].GetArray()) {
      if (!file.IsString()) return 2;
      const auto path = std::string(metadata["font_root"].GetString()) + "/" +
                        file.GetString();
      auto face = skity::Typeface::MakeFromFile(path.c_str());
      if (!face) return 3;
      faces.push_back(std::move(face));
    }
    if (faces.empty()) return 3;
    if (std::string(request["case"]["primary"].GetString()) == "han") {
      if (faces.size() < 2) return 3;
      std::swap(faces[0], faces[1]);
    }
    manager = FixedFontManager(&faces);
  }
#if defined(__APPLE__) && TARGET_OS_IOS
  if (backend == TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT) {
    manager.struct_size = sizeof(manager);
    if (textra_skity_coretext_font_manager_callbacks_initialize(&manager))
      return 4;
  }
#endif
  RenderingBenchmark benchmark(
      backend, manager.struct_size ? &manager : nullptr,
      request["case"]["text"].GetString(), request["case"]["rtl"].GetBool(),
      request["cache_disabled"].GetBool());
  uint64_t geometry = 0, pixels = 0;
  if (!benchmark.IsValid() || !benchmark.Signature(&geometry, &pixels))
    return 5;
  for (int i = 0; i < request["warmup"].GetInt(); ++i) {
    RenderingSample sample;
    if (!benchmark.Measure(&sample)) return 5;
  }
  rapidjson::StringBuffer buffer;
  Writer out(buffer);
  out.StartObject();
  out.Key("schema");
  out.Int(1);
  String(&out, "request_id", request["request_id"].GetString());
  String(&out, "revision", metadata["revision"].GetString());
  String(&out, "case", request["case"]["id"].GetString());
  out.Key("cache_disabled");
  out.Bool(request["cache_disabled"].GetBool());
  out.Key("identity");
  out.StartObject();
  String(&out, "backend", name);
  for (const auto* key : {"benchmark", "dependencies", "fonts", "arch"})
    String(&out, key, metadata[key].GetString());
  out.EndObject();
  out.Key("output");
  out.StartObject();
  String(&out, "geometry", std::to_string(geometry));
  String(&out, "pixels", std::to_string(pixels));
  out.EndObject();
  out.Key("batches");
  out.StartArray();
  for (int b = 0; b < request["batches"].GetInt(); ++b) {
    RenderingSample total;
    for (int i = 0; i < request["iterations"].GetInt(); ++i) {
      RenderingSample s;
      if (!benchmark.Measure(&s)) return 5;
      total.setup += s.setup;
      total.layout += s.layout;
      total.draw += s.draw;
      total.cleanup += s.cleanup;
      total.total += s.total;
    }
    out.StartObject();
    const double n = request["iterations"].GetInt();
    out.Key("setup");
    out.Double(total.setup / n);
    out.Key("layout");
    out.Double(total.layout / n);
    out.Key("draw");
    out.Double(total.draw / n);
    out.Key("cleanup");
    out.Double(total.cleanup / n);
    out.Key("total");
    out.Double(total.total / n);
    out.EndObject();
  }
  out.EndArray();
  out.EndObject();
  *response = buffer.GetString();
  return 0;
}
#ifndef TEXTRA_PERF_NO_MAIN
int main(int argc, char** argv) {
  if (argc != 2) return 2;
  std::ifstream file(argv[1]);
  const std::string metadata((std::istreambuf_iterator<char>(file)), {});
  std::string input;
  while (std::getline(std::cin, input)) {
    std::string response;
    const int code = RunDailyBenchmark(input, metadata, &response);
    if (code) return code;
    std::cout << response << std::endl;
  }
  return 0;
}
#endif
