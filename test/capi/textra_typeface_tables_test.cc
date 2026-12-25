// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <textra/textra.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

#include "src/ports/platform_helper.h"
#include "src/ports/shaper/skshaper/harfbuzz_lib.h"
#include "src/ports/shaper/skshaper/script_run_iterator.h"
#include "src/ports/shaper/skshaper/sk_shaper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/text_layout.h"

#undef NDEBUG
#include <assert.h>

namespace {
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
textra_status_t TEXTRA_CALL FontStyleCallback(void*, void*,
                                              textra_font_style_t*) {
  return 0;
}
textra_status_t TEXTRA_CALL Supports(void* u, void*, textra_bool_t* out) {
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
std::shared_ptr<ttoffice::tttext::Typeface> Wrap(
    textra_backend_typeface_api_t& api, Provider& p) {
  textra_typeface_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_SKITY;
  options.callbacks = &api;
  options.userdata = &p;
  options.native_font = &p;
  return ttoffice::tttext::AdoptTypefaceRef(CreatePlatformTypeface(&options));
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
textra_status_t TEXTRA_CALL Advance(void*, const textra_font_t* font, uint16_t,
                                    float* out) {
  float size = font->font_size;

  *out = size;
  return 0;
}
textra_status_t TEXTRA_CALL Glyphs(void* u, void* p, const uint32_t* chars,
                                   uint32_t count, uint16_t* out) {
  for (uint32_t i = 0; i < count; ++i) Glyph(u, p, chars[i], 0, out + i);
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL Advances(void* u, const textra_font_t* font,
                                     const uint16_t* glyphs, uint32_t count,
                                     float* out) {
  for (uint32_t i = 0; i < count; ++i) Advance(u, font, glyphs[i], out + i);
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
void TestShaping(textra_backend_typeface_api_t api, bool has_table_callback) {
  tt::SkShaper::PurgeCaches();
  api.units_per_em = Units;
  api.unichar_to_glyph = Glyph;
  api.unichars_to_glyphs = Glyphs;
  api.font_callbacks.horizontal_advance = Advance;
  api.font_callbacks.horizontal_advances = Advances;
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
      tt::FontRef font(textra_font_create(face.get(), 16), textra_font_unref);
      tt::SkShaper::TrivialFontRunIterator fonts(font, 3);
      tt::UnicodeScriptRunIterator scripts(U"ABC", 3);
      shaper->shape(U"ABC", 3, &fonts, &scripts, true, 1000, &outputs[i]);
    }
    assert(i && has_table_callback ? (p.reads > 0 && p.whole_reads == 0)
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
  api.version = TEXTRA_ABI_VERSION;
  api.destroy = Destroy;
  api.font_style = FontStyleCallback;
  api.supports_table_access = Supports;
  api.get_table_data = Read;
  {
    // A table-only provider never needs whole-font callbacks. Tables are
    // copied.
    auto face = Wrap(api, p);
    api.get_table_data = nullptr;
    assert(textra_typeface_supports_table_access(face.get()));
    assert(textra_typeface_get_table_data(face.get(), 0x68656164, 99, 0,
                                          nullptr) == 5);
    char output[] = "xxxx";
    assert(textra_typeface_get_table_data(face.get(), 0x68656164, 1, 2,
                                          output) == 2);
    assert(std::memcmp(output, "abxx", 4) == 0);
    assert(textra_typeface_get_table_data(face.get(), 0x68656164, 4, 4,
                                          output) == 1);
    assert(textra_typeface_get_table_data(face.get(), 0x68656164, 5, 4,
                                          output) == 0);
    assert(textra_typeface_get_table_data(face.get(), 0x68656164, SIZE_MAX, 4,
                                          output) == 0);
    assert(textra_typeface_get_table_data(face.get(), 0, 0, 4, output) == 0);
    assert(textra_typeface_get_table_data(face.get(), 0x68656164, 0, 0,
                                          output) == 0);
    p.reported = 5;  // Reject a provider's oversized copied count.
    assert(textra_typeface_get_table_data(face.get(), 0x68656164, 0, 4,
                                          output) == 0);
    p.reported = UINT64_MAX;
    if (sizeof(size_t) < sizeof(uint64_t))
      assert(textra_typeface_get_table_data(face.get(), 0x68656164, 0, 0,
                                            nullptr) == 0);
    p.status = TEXTRA_STATUS_INTERNAL_ERROR;
    assert(!textra_typeface_supports_table_access(face.get()));
    assert(textra_typeface_get_font_data(face.get()) == nullptr);
    assert(textra_typeface_get_font_data_size(face.get()) == 0);
    assert(textra_typeface_get_table_data(face.get(), 0x68656164, 0, 0,
                                          nullptr) == 0);
    p.status = TEXTRA_STATUS_OK;
    p.supported = 0;
    assert(!textra_typeface_supports_table_access(face.get()));
    assert(p.whole_reads == 0 && p.destroyed == 0);
  }
  assert(p.destroyed == 1);
  api.get_table_data = Read;
  api.font_data = Whole;
  api.font_data_size = WholeSize;
  // Missing optional fields and partial pointers must not read the tail.
  {
    api.version = TEXTRA_ABI_VERSION;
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
    api.version = 0;
    assert(textra_font_descriptor_set_typeface(descriptor, &options) ==
           TEXTRA_STATUS_INVALID_ARGUMENT);
    for (uint32_t invalid : {1u, 2u, TEXTRA_ABI_VERSION + 1}) {
      api.version = invalid;
      assert(textra_font_descriptor_set_typeface(descriptor, &options) ==
             TEXTRA_STATUS_UNSUPPORTED);
    }
    api.version = 1u << 16;
    assert(textra_font_descriptor_set_typeface(descriptor, &options) ==
           TEXTRA_STATUS_OK);
    textra_font_descriptor_destroy(descriptor);
    auto face = Wrap(api, p);
    assert(!textra_typeface_supports_table_access(face.get()));
    assert(textra_typeface_get_table_data(face.get(), 0x68656164, 0, 0,
                                          nullptr) == 0);
    assert(textra_typeface_get_font_data_size(face.get()) == 12);
    assert(static_cast<const unsigned char*>(
               textra_typeface_get_font_data(face.get()))[1] == 1);
  }
  api.struct_size = offsetof(textra_backend_typeface_api_t, get_table_data) + 1;
  {
    auto face = Wrap(api, p);
    assert(!textra_typeface_supports_table_access(face.get()));
  }
  api.struct_size = sizeof(api);
  api.supports_table_access = nullptr;
  {
    auto face = Wrap(api, p);
    assert(!textra_typeface_supports_table_access(face.get()));
  }
  assert(p.destroyed == 5 && p.whole_reads == 1);
  api.version = TEXTRA_ABI_VERSION;
  api.supports_table_access = Supports;
  auto* hb_lib =
      const_cast<tt::HarfbuzzLib*>(tt::HarfbuzzLib::GetHarfbuzzLib());
  assert(hb_lib);
  const auto create_for_tables = hb_lib->f_hb_face_create_for_tables;
  TestShaping(api, create_for_tables != nullptr);
  hb_lib->f_hb_face_create_for_tables = nullptr;
  TestShaping(api, false);
  hb_lib->f_hb_face_create_for_tables = create_for_tables;
}
