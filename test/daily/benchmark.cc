// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
#include "test/daily/benchmark.h"

#include <textra/fontmgr_collection.h>

#include "test/daily/rendering_benchmark.h"
#ifdef __APPLE__
#include <textra/platform/skity/skity_font_manager_coretext.h>
#endif
#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include <textra/platform/skity/skity_typeface_helper.h>
#include <textra/platform_helper.h>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {
using namespace ttoffice::tttext;  // NOLINT(build/namespaces)
class FixedFonts final : public IFontManager {
 public:
  explicit FixedFonts(std::vector<TypefaceRef> faces)
      : faces_(std::move(faces)) {}
  int countFamilies() const override { return static_cast<int>(faces_.size()); }
  TypefaceRef matchFamilyStyle(const char[], const FontStyle&) override {
    return faces_.front();
  }
  TypefaceRef matchFamilyStyleCharacter(const char[], const FontStyle&,
                                        const char*[], int,
                                        uint32_t ch) override {
    for (const auto& face : faces_)
      if (face->UnicharToGlyph(ch)) return face;
    return nullptr;
  }
  TypefaceRef makeFromFile(const char[], int) override { return nullptr; }
  TypefaceRef legacyMakeTypeface(const char[], FontStyle) const override {
    return faces_.front();
  }

 private:
  std::vector<TypefaceRef> faces_;
};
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
  RenderingBackend backend = RenderingBackend::kInvalid;
  if (name == "macos")
    backend = RenderingBackend::kMacOS;
  else if (name == "ios")
    backend = RenderingBackend::kIOS;
  else if (name == "android")
    backend = RenderingBackend::kAndroid;
  else if (name == "skity")
    backend = RenderingBackend::kSkity;
  else if (name == "skity_coretext")
    backend = RenderingBackend::kSkityCoreText;
  if (backend == RenderingBackend::kInvalid) return 2;
  FontManagerRef manager;
  if (name == "skity") {
    if (!metadata.HasMember("font_root") || !metadata.HasMember("font_files"))
      return 2;
    std::vector<TypefaceRef> faces;
    for (const auto& file : metadata["font_files"].GetArray()) {
      const auto path = std::string(metadata["font_root"].GetString()) + "/" +
                        file.GetString();
      auto face = skity::Typeface::MakeFromFile(path.c_str());
      if (!face) return 3;
      faces.push_back(
          std::make_shared<skity::textlayout::SkityTypefaceHelper>(face));
    }
    if (faces.empty()) return 3;
    if (std::string(request["case"]["primary"].GetString()) == "han")
      std::swap(faces[0], faces[1]);
    manager = std::make_shared<FixedFonts>(std::move(faces));
  }
#ifdef __APPLE__
  if (name == "skity_coretext")
    manager = std::make_shared<SkityFontManagerCoreText>();
#endif
  if (!manager) manager = PlatformHelper::CreateFontManager(backend);
  if (!manager) return 4;
  FontmgrCollection fonts(manager);
  RenderingBenchmark benchmark(
      &fonts, backend, request["case"]["text"].GetString(),
      request["case"]["rtl"].GetBool(), request["cache_disabled"].GetBool());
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
