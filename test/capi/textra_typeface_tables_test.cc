// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <textra/capi/textra.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

#include "src/capi/textra_backend_adapters.h"
#include "src/ports/shaper/skshaper/script_run_iterator.h"
#include "src/ports/shaper/skshaper/sk_shaper.h"

#undef NDEBUG
#include <assert.h>

namespace {
namespace backend = ttoffice::tttext::backend;
struct Provider {
  int destroyed = 0, reads = 0, whole_reads = 0;
  uint8_t supported = 1;
  bool empty_tables = false;
  textra_status_t status = TEXTRA_STATUS_OK;
  uint64_t reported = 0;
};
void TEXTRA_CALL Destroy(void* u, void*) {
  ++static_cast<Provider*>(u)->destroyed;
}
textra_status_t TEXTRA_CALL Style(void*, void*, textra_font_style_t*) {
  return 0;
}
textra_status_t TEXTRA_CALL Supports(void* u, void*, uint8_t* out) {
  auto& p = *static_cast<Provider*>(u);
  *out = p.supported;
  return p.status;
}
textra_status_t TEXTRA_CALL Read(void* u, void*, uint32_t tag, uint64_t offset,
                                 uint64_t length, void* data, uint64_t* out) {
  auto& p = *static_cast<Provider*>(u);
  ++p.reads;
  *out = 0;
  if (p.reported) {
    *out = p.reported;
    return p.status;
  }
  if (p.empty_tables) return TEXTRA_STATUS_OK;
  if (tag != 0x68656164) return p.status;  // head
  constexpr char table[] = "table";
  if (!data)
    *out = sizeof(table) - 1;
  else if (offset < sizeof(table) - 1) {
    *out = std::min<uint64_t>(length, sizeof(table) - 1 - offset);
    std::memcpy(data, table + offset, *out);
  }
  return p.status;
}
textra_status_t TEXTRA_CALL Whole(void* u, void*, const void** out) {
  ++static_cast<Provider*>(u)->whole_reads;
  static const unsigned char sfnt[12] = {0, 1, 0, 0};
  *out = sfnt;
  return 0;
}
textra_status_t TEXTRA_CALL WholeSize(void*, void*, uint64_t* out) {
  *out = 12;
  return 0;
}
std::shared_ptr<backend::CallbackTypeface> Wrap(
    textra_backend_typeface_api_t& api, Provider& p) {
  textra_typeface_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_SKITY;
  options.callbacks = &api;
  options.userdata = &p;
  options.native_font = &p;
  return backend::CreateTypeface(options);
}
namespace tt = ttoffice::tttext;
textra_status_t TEXTRA_CALL Units(void*, void*, uint32_t* out) {
  *out = 1000;
  return 0;
}
textra_status_t TEXTRA_CALL Glyph(void*, void*, uint32_t c, uint32_t,
                                  uint16_t* out) {
  *out = static_cast<uint16_t>(c);
  return 0;
}
textra_status_t TEXTRA_CALL Advance(void*, void*, uint16_t, float size,
                                    float* out) {
  *out = size;
  return 0;
}
textra_status_t TEXTRA_CALL Glyphs(void* u, void* p, const uint32_t* chars,
                                   uint32_t count, uint16_t* out) {
  for (uint32_t i = 0; i < count; ++i) Glyph(u, p, chars[i], 0, out + i);
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL Advances(void* u, void* p, const uint16_t* glyphs,
                                     uint32_t count, float size, float* out) {
  for (uint32_t i = 0; i < count; ++i) Advance(u, p, glyphs[i], size, out + i);
  return TEXTRA_STATUS_OK;
}
class Runs final : public tt::SkShaper::RunHandler {
 public:
  void beginLine() override {}
  void runInfo(const RunInfo&) override {}
  void commitRunInfo() override {}
  Buffer runBuffer(const RunInfo& info) override {
    glyphs.resize(info.glyphCount);
    advances.resize(info.glyphCount);
    clusters.resize(info.glyphCount);
    return {glyphs.data(), advances.data(), clusters.data()};
  }
  void commitRunBuffer(const RunInfo&) override {}
  void commitLine() override {}
  std::vector<tt::GlyphID> glyphs;
  std::vector<float> advances;
  std::vector<uint32_t> clusters;
};
void TestShaping(textra_backend_typeface_api_t api) {
  tt::SkShaper::PurgeCaches();
  api.units_per_em = Units;
  api.unichar_to_glyph = Glyph;
  api.unichars_to_glyphs = Glyphs;
  api.horizontal_advance = Advance;
  api.horizontal_advances = Advances;
  Runs outputs[2];
  Provider providers[2];
  for (int i = 0; i < 2; ++i) {
    auto& p = providers[i];
    p.empty_tables = true;
    p.supported = static_cast<uint8_t>(i);
    {
      auto face = Wrap(api, p);
      auto shaper = tt::SkShaper::MakeShapeDontWrapOrReorder();
      assert(shaper);
      tt::SkShaper::TrivialFontRunIterator fonts(tt::Font(face, 16), 3);
      tt::UnicodeScriptRunIterator scripts(U"ABC", 3);
      shaper->shape(U"ABC", 3, &fonts, &scripts, true, 1000, &outputs[i]);
    }
    assert(i ? (p.reads > 0 && p.whole_reads == 0)
             : (p.reads == 0 && p.whole_reads > 0));
    // HarfBuzz caches retain the provider after its caller releases the face.
    tt::SkShaper::PurgeCaches();
    assert(p.destroyed == 1);
  }
  assert((outputs[1].glyphs == std::vector<tt::GlyphID>{65, 66, 67}));
  assert(outputs[0].glyphs == outputs[1].glyphs);
  assert(outputs[0].advances == outputs[1].advances);
  assert(outputs[0].clusters == outputs[1].clusters);
}
}  // namespace

int main() {
  Provider p;
  textra_backend_typeface_api_t api{};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_TYPEFACE_API_VERSION;
  api.destroy = Destroy;
  api.font_style = Style;
  api.supports_table_access = Supports;
  api.get_table_data = Read;
  {
    // A table-only provider never needs whole-font callbacks. Tables are
    // copied.
    auto face = Wrap(api, p);
    api.get_table_data = nullptr;
    assert(face->SupportsTableAccess());
    assert(face->GetTableData(0x68656164, 99, 0, nullptr) == 5);
    char output[] = "xxxx";
    assert(face->GetTableData(0x68656164, 1, 2, output) == 2);
    assert(std::memcmp(output, "abxx", 4) == 0);
    assert(face->GetTableData(0x68656164, 4, 4, output) == 1);
    assert(face->GetTableData(0x68656164, 5, 4, output) == 0);
    assert(face->GetTableData(0x68656164, SIZE_MAX, 4, output) == 0);
    assert(face->GetTableData(0, 0, 4, output) == 0);
    assert(face->GetTableData(0x68656164, 0, 0, output) == 0);
    p.reported = 5;  // Reject a provider's oversized copied count.
    assert(face->GetTableData(0x68656164, 0, 4, output) == 0);
    p.reported = UINT64_MAX;
    if (sizeof(size_t) < sizeof(uint64_t))
      assert(face->GetTableData(0x68656164, 0, 0, nullptr) == 0);
    p.status = TEXTRA_STATUS_INTERNAL_ERROR;
    assert(!face->SupportsTableAccess());
    assert(face->GetFontData() == nullptr);
    assert(face->GetFontDataSize() == 0);
    assert(face->GetTableData(0x68656164, 0, 0, nullptr) == 0);
    p.status = TEXTRA_STATUS_OK;
    p.supported = 0;
    assert(!face->SupportsTableAccess());
    assert(p.whole_reads == 0 && p.destroyed == 0);
  }
  assert(p.destroyed == 1);
  api.get_table_data = Read;
  api.font_data = Whole;
  api.font_data_size = WholeSize;
  // V1/V2 tables and a partially present pointer must not opt in or read tail.
  for (uint32_t version : {1u, 2u}) {
    api.version = version;
    api.struct_size =
        offsetof(textra_backend_typeface_api_t, supports_table_access);
    textra_typeface_options_t options{};
    options.struct_size = sizeof(options);
    options.backend = TEXTRA_RENDERING_BACKEND_SKITY;
    options.native_font = &p;
    options.userdata = &p;
    options.callbacks = &api;
    textra_font_descriptor_t* descriptor = nullptr;
    assert(textra_font_descriptor_create(&descriptor) == TEXTRA_STATUS_OK);
    for (uint32_t invalid : {0u, TEXTRA_TYPEFACE_API_VERSION + 1}) {
      api.version = invalid;
      assert(textra_font_descriptor_set_typeface(descriptor, &options) ==
             TEXTRA_STATUS_UNSUPPORTED);
    }
    api.version = version;
    assert(textra_font_descriptor_set_typeface(descriptor, &options) ==
           TEXTRA_STATUS_OK);
    textra_font_descriptor_destroy(descriptor);
    auto face = Wrap(api, p);
    assert(!face->SupportsTableAccess());
    assert(face->GetTableData(0x68656164, 0, 0, nullptr) == 0);
    assert(face->GetFontDataSize() == 12);
    assert(static_cast<const unsigned char*>(face->GetFontData())[1] == 1);
  }
  api.struct_size = offsetof(textra_backend_typeface_api_t, get_table_data) + 1;
  {
    auto face = Wrap(api, p);
    assert(!face->SupportsTableAccess());
  }
  api.struct_size = sizeof(api);
  api.supports_table_access = nullptr;
  {
    auto face = Wrap(api, p);
    assert(!face->SupportsTableAccess());
  }
  assert(p.destroyed == 7 && p.whole_reads == 2);
  api.version = TEXTRA_TYPEFACE_API_VERSION;
  api.supports_table_access = Supports;
  TestShaping(api);
}
