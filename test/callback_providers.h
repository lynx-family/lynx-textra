// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef TEST_CALLBACK_PROVIDERS_H_
#define TEST_CALLBACK_PROVIDERS_H_
#include <cassert>
#include <cstring>
#include <initializer_list>
#include <map>

#include "src/capi/textra_paint_internal.h"
#include "src/capi/textra_run_delegate_internal.h"
#include "src/textlayout/backend_resources.h"
#include "test/capi/backend_operations_test_support.h"
#include "test/capi/typeface_operations_test_support.h"
namespace ttoffice {
namespace tttext {
// Test behavior is separate from the malloc-owned C callback record.
class RunDelegate {
 public:
  virtual ~RunDelegate() = default;
  virtual float GetAscent() const = 0;
  virtual float GetDescent() const = 0;
  virtual float GetAdvance() const = 0;
  virtual void Draw(Canvas*, float, float) {}
  float GetYOffset() const {
    auto r = resource_.lock();
    return r ? r->y_offset : 0;
  }
  float GetXOffset() const {
    auto r = resource_.lock();
    return r ? r->x_offset : 0;
  }
  std::weak_ptr<textra_run_delegate_t> resource_;
};
template <typename T>
RunDelegateRef MakeTestRunDelegate(const std::shared_ptr<T>& source) {
  if (auto existing = source->resource_.lock()) return existing;
  auto* state = new std::shared_ptr<RunDelegate>(source);
  textra_run_callbacks_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.measure = [](void* data, textra_run_metrics_t* out) {
    auto& self = **static_cast<std::shared_ptr<RunDelegate>*>(data);
    out->ascent = self.GetAscent();
    out->descent = self.GetDescent();
    out->advance = self.GetAdvance();
    return TEXTRA_STATUS_OK;
  };
  callbacks.draw = [](void* data, Canvas* canvas, float x, float y) {
    (**static_cast<std::shared_ptr<RunDelegate>*>(data)).Draw(canvas, x, y);
    return TEXTRA_STATUS_OK;
  };
  callbacks.destroy = [](void* data) {
    delete static_cast<std::shared_ptr<RunDelegate>*>(data);
  };
  textra_run_delegate_t* raw = nullptr;
  if (textra_run_delegate_create(&callbacks, state, &raw)) {
    delete state;
    return {};
  }
  auto result = AdoptRunDelegateRef(raw);
  source->resource_ = result;
  return result;
}
template <typename T>
RunDelegateRef MakeTestRunDelegate(std::unique_ptr<T> source) {
  return MakeTestRunDelegate(std::shared_ptr<T>(std::move(source)));
}
class TestShape : public RunDelegate {
 public:
  TestShape(float width = 20, float height = 20)
      : width_(width), height_(height) {}
  float GetAscent() const override { return -height_; }
  float GetDescent() const override { return 0; }
  float GetAdvance() const override { return width_; }
  void Draw(Canvas* canvas, float x, float y) override {
    textra_paint_t* paint = nullptr;
    textra_paint_create(&paint);
    textra_paint_set_fill_color(paint, 0xff00ff00);
    canvas->callbacks->draw_rect(canvas->native_canvas, x, y, x + width_,
                                 y + height_, paint);
    textra_paint_destroy(paint);
  }

 private:
  float width_, height_;
};

inline FontDescriptorRef MakeTestFontDescriptor(
    std::initializer_list<const char*> families) {
  FontDescriptor* descriptor = nullptr;
  textra_font_descriptor_create(&descriptor);
  for (const char* name : families)
    textra_font_descriptor_add_family(
        descriptor, name, static_cast<uint32_t>(strlen(name)), TEXTRA_FALSE);
  descriptor->family_literal_count = 0;
  return FontDescriptorRef(descriptor, [](const FontDescriptor* value) {
    textra_font_descriptor_destroy(const_cast<FontDescriptor*>(value));
  });
}

// Test fixture bindings. Engine references always point at the
// non-polymorphic resource and dispatch exclusively through the C ABI tables.
inline const textra_backend_typeface_api_t& RetainedTestTypefaceCallbacks() {
  static const auto callbacks = [] {
    textra_backend_typeface_api_t api{};
    api.struct_size = sizeof(api);
    api.version = TEXTRA_ABI_VERSION;
    api.destroy = [](void*, void* native) {
      delete static_cast<TypefaceRef*>(native);
    };
    api.create_font = [](void*, void* object, float size,
                         void** out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(object);
      *out = textra_font_create(face.get(), size);
      return *out ? TEXTRA_STATUS_OK : TEXTRA_STATUS_OUT_OF_MEMORY;
    };
    api.font_callbacks.destroy = [](void*, void* font) {
      textra_font_unref(static_cast<textra_font_t*>(font));
    };
    api.font_callbacks.horizontal_advance = [](void*, const textra_font_t* font,
                                               uint16_t glyph,
                                               float* out) -> textra_status_t {
      auto* native = static_cast<textra_font_t*>(font->native_font);
      return native->callbacks.horizontal_advance
                 ? native->callbacks.horizontal_advance(native->userdata,
                                                        native, glyph, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.font_callbacks.horizontal_advances =
        [](void*, const textra_font_t* font, const uint16_t* glyphs,
           uint32_t count, float* out) -> textra_status_t {
      auto* native = static_cast<textra_font_t*>(font->native_font);
      return native->callbacks.horizontal_advances
                 ? native->callbacks.horizontal_advances(
                       native->userdata, native, glyphs, count, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.font_callbacks.width_bound = [](void*, const textra_font_t* font,
                                        uint16_t glyph,
                                        textra_rect_t* out) -> textra_status_t {
      auto* native = static_cast<textra_font_t*>(font->native_font);
      return native->callbacks.width_bound
                 ? native->callbacks.width_bound(native->userdata, native,
                                                 glyph, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.font_callbacks.width_bounds =
        [](void*, const textra_font_t* font, const uint16_t* glyphs,
           uint32_t count, textra_rect_t* out) -> textra_status_t {
      auto* native = static_cast<textra_font_t*>(font->native_font);
      return native->callbacks.width_bounds
                 ? native->callbacks.width_bounds(native->userdata, native,
                                                  glyphs, count, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.font_data = [](void*, void* native,
                       const void** out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(native);
      return face->callbacks.font_data
                 ? face->callbacks.font_data(face->userdata, face->native_font,
                                             out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.font_data_size = [](void*, void* native,
                            uint64_t* out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(native);
      return face->callbacks.font_data_size
                 ? face->callbacks.font_data_size(face->userdata,
                                                  face->native_font, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.font_index = [](void*, void* native, int32_t* out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(native);
      return face->callbacks.font_index
                 ? face->callbacks.font_index(face->userdata, face->native_font,
                                              out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.unichar_to_glyph = [](void*, void* native, uint32_t ch,
                              uint32_t selector,
                              uint16_t* out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(native);
      return face->callbacks.unichar_to_glyph
                 ? face->callbacks.unichar_to_glyph(
                       face->userdata, face->native_font, ch, selector, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.unichars_to_glyphs = [](void*, void* native, const uint32_t* chars,
                                uint32_t count,
                                uint16_t* out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(native);
      return face->callbacks.unichars_to_glyphs
                 ? face->callbacks.unichars_to_glyphs(
                       face->userdata, face->native_font, chars, count, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.units_per_em = [](void*, void* native,
                          uint32_t* out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(native);
      return face->callbacks.units_per_em
                 ? face->callbacks.units_per_em(face->userdata,
                                                face->native_font, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.font_callbacks.get_metrics =
        [](void*, const textra_font_t* font,
           textra_font_metrics_t* out) -> textra_status_t {
      auto* native = static_cast<textra_font_t*>(font->native_font);
      return native->callbacks.get_metrics
                 ? native->callbacks.get_metrics(native->userdata, native, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.font_callbacks.em_height =
        [](void*, const textra_font_t* font,
           textra_font_em_height_t* out) -> textra_status_t {
      auto* native = static_cast<textra_font_t*>(font->native_font);
      return native->callbacks.em_height
                 ? native->callbacks.em_height(native->userdata, native, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.font_style = [](void*, void* native,
                        textra_font_style_t* out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(native);
      return face->callbacks.font_style
                 ? face->callbacks.font_style(face->userdata, face->native_font,
                                              out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.get_native_font = [](void*, void* native,
                             const void** out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(native);
      return face->callbacks.get_native_font
                 ? face->callbacks.get_native_font(face->userdata,
                                                   face->native_font, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.supports_table_access = [](void*, void* native,
                                   textra_bool_t* out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(native);
      return face->callbacks.supports_table_access
                 ? face->callbacks.supports_table_access(face->userdata,
                                                         face->native_font, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    api.get_table_data = [](void*, void* native, uint32_t tag, uint64_t offset,
                            uint64_t length, void* data,
                            uint64_t* out) -> textra_status_t {
      const auto& face = *static_cast<TypefaceRef*>(native);
      return face->callbacks.get_table_data
                 ? face->callbacks.get_table_data(face->userdata,
                                                  face->native_font, tag,
                                                  offset, length, data, out)
                 : TEXTRA_STATUS_UNSUPPORTED;
    };
    return api;
  }();
  return callbacks;
}
// Test providers are C++ fixture objects. Retain their shared owner through
// the same C resource boundary used by the test font manager.
inline TypefaceRef UnwrapTestTypeface(TypefaceRef face) {
  while (face &&
         face->callbacks.destroy == RetainedTestTypefaceCallbacks().destroy)
    face = *static_cast<TypefaceRef*>(face->native_font);
  return face;
}
inline TypefaceRef UnwrapTestTypeface(const FontRef& font) {
  return font ? UnwrapTestTypeface(TypefaceRef(font, font->typeface)) : nullptr;
}
inline FontRef CreateTestFontRef(const TypefaceRef& face, float size) {
  if (!face || face->struct_size)
    return FontRef(textra_font_create(face.get(), size), textra_font_unref);
  static thread_local std::map<Typeface*, std::weak_ptr<Typeface>> resources;
  auto& slot = resources[face.get()];
  auto owner = slot.lock();
  if (!owner) {
    owner = AdoptTypefaceRef(CreateTypefaceResource(
        &RetainedTestTypefaceCallbacks(), nullptr, new TypefaceRef(face),
        face->unique_id, TEXTRA_RENDERING_BACKEND_SKITY));
    slot = owner;
  }
  auto* font = textra_font_create(owner.get(), size);
  return FontRef(font, [owner = std::move(owner)](textra_font_t* font) {
    textra_font_unref(font);
  });
}
// Wrap a legacy fixture provider in a uniquely owned C manager record.
inline FontManagerOwner WrapTestFontManager(
    const std::shared_ptr<FontManager>& manager) {
  if (!manager) return AdoptFontManager(nullptr);
  auto api = manager->callbacks;
  api.destroy = [](void*, void* object) {
    delete static_cast<std::shared_ptr<FontManager>*>(object);
  };
  if (api.count_families)
    api.count_families = [](void*, void* object,
                            int32_t* count) -> textra_status_t {
      const auto& source = *static_cast<std::shared_ptr<FontManager>*>(object);
      return source->callbacks.count_families(source->userdata,
                                              source->native_manager, count);
    };
  if (api.match_family_style)
    api.match_family_style = [](void*, void* object, const char* name,
                                const textra_font_style_t* style,
                                void** out) -> textra_status_t {
      const auto& source = *static_cast<std::shared_ptr<FontManager>*>(object);
      return source->callbacks.match_family_style(
          source->userdata, source->native_manager, name, style, out);
    };
  if (api.match_generic_family)
    api.match_generic_family = [](void*, void* object, const char* name,
                                  const textra_font_style_t* style,
                                  void** out) -> textra_status_t {
      const auto& source = *static_cast<std::shared_ptr<FontManager>*>(object);
      return source->callbacks.match_generic_family(
          source->userdata, source->native_manager, name, style, out);
    };
  if (api.match_family_style_literal)
    api.match_family_style_literal = [](void*, void* object, const char* name,
                                        const textra_font_style_t* style,
                                        void** out) -> textra_status_t {
      const auto& source = *static_cast<std::shared_ptr<FontManager>*>(object);
      return source->callbacks.match_family_style_literal(
          source->userdata, source->native_manager, name, style, out);
    };
  if (api.match_family_style_character)
    api.match_family_style_character =
        [](void*, void* object, const char* name,
           const textra_font_style_t* style, const char* const* languages,
           uint32_t count, uint32_t character, void** out) -> textra_status_t {
      const auto& source = *static_cast<std::shared_ptr<FontManager>*>(object);
      return source->callbacks.match_family_style_character(
          source->userdata, source->native_manager, name, style, languages,
          count, character, out);
    };
  if (api.make_from_file)
    api.make_from_file = [](void*, void* object, const char* path,
                            int32_t index, void** out) -> textra_status_t {
      const auto& source = *static_cast<std::shared_ptr<FontManager>*>(object);
      return source->callbacks.make_from_file(
          source->userdata, source->native_manager, path, index, out);
    };
  if (api.legacy_make_typeface)
    api.legacy_make_typeface = [](void*, void* object, const char* name,
                                  const textra_font_style_t* style,
                                  void** out) -> textra_status_t {
      const auto& source = *static_cast<std::shared_ptr<FontManager>*>(object);
      return source->callbacks.legacy_make_typeface(
          source->userdata, source->native_manager, name, style, out);
    };
  if (api.legacy_make_typeface_literal)
    api.legacy_make_typeface_literal = [](void*, void* object, const char* name,
                                          const textra_font_style_t* style,
                                          void** out) -> textra_status_t {
      const auto& source = *static_cast<std::shared_ptr<FontManager>*>(object);
      return source->callbacks.legacy_make_typeface_literal(
          source->userdata, source->native_manager, name, style, out);
    };
  if (api.create_typeface_from_native_font)
    api.create_typeface_from_native_font = [](void*, void* object,
                                              const void* font,
                                              void** out) -> textra_status_t {
      const auto& source = *static_cast<std::shared_ptr<FontManager>*>(object);
      return source->callbacks.create_typeface_from_native_font(
          source->userdata, source->native_manager, font, out);
    };
  if (api.get_native_font)
    api.get_native_font = [](void*, void* object, void* face,
                             const void** out) -> textra_status_t {
      const auto& source = *static_cast<std::shared_ptr<FontManager>*>(object);
      return source->callbacks.get_native_font(
          source->userdata, source->native_manager, face, out);
    };
  return AdoptFontManager(textra_font_manager_create_callback_resource(
      &api, &manager->typeface_callbacks, manager->userdata,
      new std::shared_ptr<FontManager>(manager), manager->backend));
}
template <class T>
class TypefaceProvider : public Typeface {
 public:
  template <class U>
  void BindProvider();
  explicit TypefaceProvider(uint32_t id) : Typeface{} {
    unique_id = id;
    references = 1;
    BindProvider<T>();
  }
  textra_font_style_t font_style_{400, 5, 0};
  bool SupportsTableAccess() const { return false; }
  size_t GetTableData(uint32_t, size_t, size_t, void*) const { return 0; }
  void OnCreateFontEmHeight(textra_font_em_height_t* out, float size) const {
    textra_font_metrics_t info = textra_font_metrics_make(0, 0, size);
    static_cast<const T*>(this)->OnCreateFontInfo(&info, size);
    out->ascent = -info.ascent;
    out->descent = info.descent;
  }
};
template <class T>
template <class U>
void TypefaceProvider<T>::BindProvider() {
  native_font = static_cast<Typeface*>(this);
  userdata = static_cast<U*>(this);
  static const auto table = [] {
    textra_backend_typeface_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.font_callbacks.horizontal_advance = [](void* u, const textra_font_t* font,
                                             uint16_t g,
                                             float* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* f = static_cast<U*>(u);
      (void)p;
      *out = f->GetHorizontalAdvance(g, z);
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.horizontal_advances =
        [](void* u, const textra_font_t* font, const uint16_t* g, uint32_t n,
           float* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* f = static_cast<U*>(u);
      (void)p;
      f->GetHorizontalAdvances(const_cast<uint16_t*>(g), n, out, z);
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.width_bound = [](void* u, const textra_font_t* font,
                                      uint16_t g,
                                      textra_rect_t* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* f = static_cast<U*>(u);
      (void)p;
      float r[4]{};
      f->GetWidthBound(r, g, z);
      *out = {r[0], r[1], r[0] + r[2], r[1] + r[3]};
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.width_bounds = [](void* u, const textra_font_t* font,
                                       const uint16_t* g, uint32_t n,
                                       textra_rect_t* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* f = static_cast<U*>(u);
      (void)p;
      float r[4]{};
      f->GetWidthBounds(r, const_cast<uint16_t*>(g), n, z);
      *out = {r[0], r[1], r[2], r[3]};
      return TEXTRA_STATUS_OK;
    };
    a.font_data = [](void* u, void* p, const void** out) -> textra_status_t {
      auto* f = static_cast<U*>(u);
      (void)p;
      *out = f->GetFontData();
      return TEXTRA_STATUS_OK;
    };
    a.font_data_size = [](void* u, void* p, uint64_t* out) -> textra_status_t {
      auto* f = static_cast<U*>(u);
      (void)p;
      *out = f->GetFontDataSize();
      return TEXTRA_STATUS_OK;
    };
    a.font_index = [](void* u, void* p, int32_t* out) -> textra_status_t {
      auto* f = static_cast<U*>(u);
      (void)p;
      *out = f->GetFontIndex();
      return TEXTRA_STATUS_OK;
    };
    a.unichar_to_glyph = [](void* u, void* p, uint32_t c, uint32_t s,
                            uint16_t* out) -> textra_status_t {
      auto* f = static_cast<U*>(u);
      (void)p;
      *out = f->UnicharToGlyph(c, s);
      return TEXTRA_STATUS_OK;
    };
    a.unichars_to_glyphs = [](void* u, void* p, const uint32_t* c, uint32_t n,
                              uint16_t* out) -> textra_status_t {
      auto* f = static_cast<U*>(u);
      (void)p;
      f->UnicharsToGlyphs(c, n, out);
      return TEXTRA_STATUS_OK;
    };
    a.units_per_em = [](void* u, void* p, uint32_t* out) -> textra_status_t {
      auto* f = static_cast<U*>(u);
      (void)p;
      *out = f->GetUnitsPerEm();
      return TEXTRA_STATUS_OK;
    };
    a.font_style = [](void* u, void* p,
                      textra_font_style_t* out) -> textra_status_t {
      auto* f = static_cast<U*>(u);
      (void)p;
      const auto& s = f->font_style_;
      *out = {s.weight, s.width, s.slant};
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.get_metrics =
        [](void* u, const textra_font_t* font,
           textra_font_metrics_t* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* f = static_cast<U*>(u);
      (void)p;
      textra_font_metrics_t i = textra_font_metrics_make(0, 0, z);
      f->OnCreateFontInfo(&i, z);
      out->top = i.top;
      out->ascent = i.ascent;
      out->descent = i.descent;
      out->bottom = i.bottom;
      out->leading = i.leading;
      out->font_size = i.font_size;
      return TEXTRA_STATUS_OK;
    };
    a.font_callbacks.em_height =
        [](void* u, const textra_font_t* font,
           textra_font_em_height_t* out) -> textra_status_t {
      void* p = font->typeface->native_font;
      float z = font->font_size;

      auto* f = static_cast<U*>(u);
      (void)p;
      textra_font_em_height_t i{sizeof(i), 0, 0};
      f->OnCreateFontEmHeight(&i, z);
      out->ascent = i.ascent;
      out->descent = i.descent;
      return TEXTRA_STATUS_OK;
    };
    a.supports_table_access = [](void* u, void* p,
                                 textra_bool_t* out) -> textra_status_t {
      auto* f = static_cast<U*>(u);
      (void)p;
      *out = f->SupportsTableAccess();
      return TEXTRA_STATUS_OK;
    };
    a.get_table_data = [](void* u, void* p, uint32_t tag, uint64_t offset,
                          uint64_t length, void* data,
                          uint64_t* out) -> textra_status_t {
      auto* f = static_cast<U*>(u);
      (void)p;
      *out = 0;
      if (offset <= SIZE_MAX && length <= SIZE_MAX)
        *out = f->GetTableData(tag, static_cast<size_t>(offset),
                               static_cast<size_t>(length), data);
      return TEXTRA_STATUS_OK;
    };
    a.get_native_font = [](void*, void* p,
                           const void** out) -> textra_status_t {
      *out = p;
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  callbacks = table;
}

template <class T>
class FontManagerProvider : public FontManager {
 public:
  template <class U>
  void BindProvider();
  FontManagerProvider() : FontManager{} { BindProvider<T>(); }
  TypefaceRef matchGenericFamily(const char*, const textra_font_style_t&) {
    return nullptr;
  }
  TypefaceRef matchFamilyStyleLiteral(const char* n,
                                      const textra_font_style_t& s) {
    return static_cast<T*>(this)->matchFamilyStyle(n, s);
  }
  TypefaceRef legacyMakeTypefaceLiteral(const char* n,
                                        textra_font_style_t s) const {
    return static_cast<const T*>(this)->legacyMakeTypeface(n, s);
  }
  TypefaceRef createTypefaceFromPlatformFont(const void* p) {
    return p ? RetainTypefaceRef(
                   const_cast<Typeface*>(static_cast<const Typeface*>(p)))
             : nullptr;
  }
  void* getPlatformFontFromTypeface(TypefaceRef f) { return f.get(); }
};
template <class T>
template <class U>
void FontManagerProvider<T>::BindProvider() {
  native_manager = static_cast<FontManager*>(this);
  typeface_callbacks = RetainedTestTypefaceCallbacks();
  static const auto table = [] {
    textra_backend_font_manager_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.count_families = [](void* u, void* p, int32_t* n) -> textra_status_t {
      *n = static_cast<U*>(static_cast<FontManager*>(p))->countFamilies();
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style = [](void*, void* p, const char* n,
                              const textra_font_style_t* s,
                              void** out) -> textra_status_t {
      auto f = static_cast<U*>(static_cast<FontManager*>(p))
                   ->matchFamilyStyle(
                       n, textra_font_style_t{s->weight, s->width, s->slant});
      *out = f ? new TypefaceRef(std::move(f)) : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.match_generic_family = [](void*, void* p, const char* n,
                                const textra_font_style_t* s,
                                void** out) -> textra_status_t {
      auto f = static_cast<U*>(static_cast<FontManager*>(p))
                   ->matchGenericFamily(
                       n, textra_font_style_t{s->weight, s->width, s->slant});
      *out = f ? new TypefaceRef(std::move(f)) : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style_literal = [](void*, void* p, const char* n,
                                      const textra_font_style_t* s,
                                      void** out) -> textra_status_t {
      auto f = static_cast<U*>(static_cast<FontManager*>(p))
                   ->matchFamilyStyleLiteral(
                       n, textra_font_style_t{s->weight, s->width, s->slant});
      *out = f ? new TypefaceRef(std::move(f)) : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.legacy_make_typeface = [](void*, void* p, const char* n,
                                const textra_font_style_t* s,
                                void** out) -> textra_status_t {
      auto f = static_cast<U*>(static_cast<FontManager*>(p))
                   ->legacyMakeTypeface(
                       n, textra_font_style_t{s->weight, s->width, s->slant});
      *out = f ? new TypefaceRef(std::move(f)) : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.legacy_make_typeface_literal = [](void*, void* p, const char* n,
                                        const textra_font_style_t* s,
                                        void** out) -> textra_status_t {
      auto f = static_cast<U*>(static_cast<FontManager*>(p))
                   ->legacyMakeTypefaceLiteral(
                       n, textra_font_style_t{s->weight, s->width, s->slant});
      *out = f ? new TypefaceRef(std::move(f)) : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.match_family_style_character =
        [](void*, void* p, const char* n, const textra_font_style_t* s,
           const char* const* l, uint32_t count, uint32_t c,
           void** out) -> textra_status_t {
      auto f = static_cast<U*>(static_cast<FontManager*>(p))
                   ->matchFamilyStyleCharacter(
                       n, textra_font_style_t{s->weight, s->width, s->slant},
                       const_cast<const char**>(l), static_cast<int>(count), c);
      *out = f ? new TypefaceRef(std::move(f)) : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.make_from_file = [](void*, void* p, const char* n, int32_t i,
                          void** out) -> textra_status_t {
      auto f =
          static_cast<U*>(static_cast<FontManager*>(p))->makeFromFile(n, i);
      *out = f ? new TypefaceRef(std::move(f)) : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.create_typeface_from_native_font = [](void*, void* p, const void* n,
                                            void** out) -> textra_status_t {
      auto f = static_cast<U*>(static_cast<FontManager*>(p))
                   ->createTypefaceFromPlatformFont(n);
      *out = f ? new TypefaceRef(std::move(f)) : nullptr;
      return TEXTRA_STATUS_OK;
    };
    a.get_native_font = [](void*, void* p, void* f,
                           const void** out) -> textra_status_t {
      *out = static_cast<U*>(static_cast<FontManager*>(p))
                 ->getPlatformFontFromTypeface(*static_cast<TypefaceRef*>(f));
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  callbacks = table;
}

template <class T>
class CanvasProvider : public Canvas {
 public:
  template <class U>
  void BindProvider();
  CanvasProvider() { BindProvider<T>(); }
  void DrawRoundRect(float, float, float, float, float, textra_paint_t*) {}
};
template <class T>
template <class U>
void CanvasProvider<T>::BindProvider() {
  struct_size = sizeof(Canvas);
  native_canvas = static_cast<Canvas*>(this);
  static const auto table = [] {
    textra_backend_canvas_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;
    a.start_paint = [](void* p) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))->StartPaint();
      return TEXTRA_STATUS_OK;
    };
    a.end_paint = [](void* p) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))->EndPaint();
      return TEXTRA_STATUS_OK;
    };
    a.save = [](void* p) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))->Save();
      return TEXTRA_STATUS_OK;
    };
    a.restore = [](void* p) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))->Restore();
      return TEXTRA_STATUS_OK;
    };
    a.translate = [](void* p, float dx, float dy) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))->Translate(dx, dy);
      return TEXTRA_STATUS_OK;
    };
    a.scale = [](void* p, float sx, float sy) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))->Scale(sx, sy);
      return TEXTRA_STATUS_OK;
    };
    a.rotate = [](void* p, float degrees) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))->Rotate(degrees);
      return TEXTRA_STATUS_OK;
    };
    a.skew = [](void* p, float sx, float sy) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))->Skew(sx, sy);
      return TEXTRA_STATUS_OK;
    };
    a.clip_rect = [](void* p, float left, float top, float right, float bottom,
                     uint32_t doAntiAlias) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->ClipRect(left, top, right, bottom, doAntiAlias != 0);
      return TEXTRA_STATUS_OK;
    };
    a.clear = [](void* p) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))->Clear();
      return TEXTRA_STATUS_OK;
    };
    a.clear_rect = [](void* p, float left, float top, float right,
                      float bottom) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->ClearRect(left, top, right, bottom);
      return TEXTRA_STATUS_OK;
    };
    a.fill_rect = [](void* p, float left, float top, float right, float bottom,
                     uint32_t color) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->FillRect(left, top, right, bottom, color);
      return TEXTRA_STATUS_OK;
    };
    a.draw_color = [](void* p, uint32_t color) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))->DrawColor(color);
      return TEXTRA_STATUS_OK;
    };
    a.draw_line = [](void* p, float x1, float y1, float x2, float y2,
                     const textra_paint_t* painter) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawLine(x1, y1, x2, y2, TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    a.draw_rect = [](void* p, float left, float top, float right, float bottom,
                     const textra_paint_t* painter) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawRect(left, top, right, bottom,
                     TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    a.draw_oval = [](void* p, float left, float top, float right, float bottom,
                     const textra_paint_t* painter) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawOval(left, top, right, bottom,
                     TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    a.draw_circle = [](void* p, float x, float y, float radius,
                       const textra_paint_t* painter) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawCircle(x, y, radius, TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    a.draw_arc = [](void* p, float left, float top, float right, float bottom,
                    float startAngle, float sweepAngle, uint32_t useCenter,
                    const textra_paint_t* painter) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawArc(left, top, right, bottom, startAngle, sweepAngle,
                    useCenter != 0, TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    a.draw_path = [](void* p, const textra_path_t* path,
                     const textra_paint_t* painter) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawPath(path, TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    a.draw_arc_to = [](void* p, float start_x, float start_y, float mid_x,
                       float mid_y, float end_x, float end_y, float radius,
                       const textra_paint_t* painter) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawArcTo(start_x, start_y, mid_x, mid_y, end_x, end_y, radius,
                      TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    a.draw_text = [](void* p, const textra_font_t* font, const char* text,
                     uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter) -> textra_status_t {
      if (!font || !painter) return TEXTRA_STATUS_INVALID_ARGUMENT;
      auto resolved_paint = *painter;
      resolved_paint.text_size = font->font_size;
      painter = &resolved_paint;
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawText(font->typeface, text, text_bytes, x, y,
                     TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    a.draw_glyphs = [](void* p, const textra_font_t* font, uint32_t glyph_count,
                       const uint16_t* glyphs,
                       textra_write_direction_t direction, float origin_x,
                       float origin_y, const float* x, const float* y,
                       const textra_paint_t* painter) -> textra_status_t {
      if (!font || !painter) return TEXTRA_STATUS_INVALID_ARGUMENT;
      auto resolved_paint = *painter;
      resolved_paint.text_size = font->font_size;
      painter = &resolved_paint;
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawGlyphs(font->typeface, glyph_count, glyphs, direction, origin_x,
                       origin_y, const_cast<float*>(x), const_cast<float*>(y),
                       TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    a.draw_image = [](void* p, const char* src, float left, float top,
                      float right, float bottom,
                      const textra_paint_t* painter) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawImage(src, left, top, right, bottom,
                      TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    a.draw_image_rect = [](void* p, const char* src, float src_left,
                           float src_top, float src_right, float src_bottom,
                           float dst_left, float dst_top, float dst_right,
                           float dst_bottom, const textra_paint_t* painter,
                           uint32_t srcRectPercent) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawImageRect(src, src_left, src_top, src_right, src_bottom,
                          dst_left, dst_top, dst_right, dst_bottom,
                          TestPaintFromProperties(painter).get(),
                          srcRectPercent != 0);
      return TEXTRA_STATUS_OK;
    };
    a.draw_round_rect = [](void* p, float left, float top, float right,
                           float bottom, float radius,
                           const textra_paint_t* painter) -> textra_status_t {
      static_cast<U*>(static_cast<Canvas*>(p))
          ->DrawRoundRect(left, top, right, bottom, radius,
                          TestPaintFromProperties(painter).get());
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  callbacks = &table;
}
class TestFontMgr : public FontManagerProvider<TestFontMgr> {
 public:
  explicit TestFontMgr(std::vector<TypefaceRef> typeface_lst)
      : typeface_lst_(std::move(typeface_lst)) {}
  int countFamilies() const { return static_cast<int>(typeface_lst_.size()); }
  TypefaceRef matchFamilyStyle(const char* familyName,
                               const textra_font_style_t& style) {
    assert(countFamilies() > 0);
    return typeface_lst_[0];
  }
  TypefaceRef matchFamilyStyleCharacter(const char* familyName,
                                        const textra_font_style_t& style,
                                        const char** bcp47, int bcp47Count,
                                        uint32_t character) {
    for (auto typeface : typeface_lst_) {
      if (textra_typeface_unichar_to_glyph(typeface.get(), character, 0) != 0) {
        return typeface;
      }
    }
    return nullptr;
  }
  TypefaceRef makeFromFile(const char* path, int ttcIndex) { return nullptr; }
  TypefaceRef legacyMakeTypeface(const char* familyName,
                                 textra_font_style_t style) const {
    return typeface_lst_[0];
  }
  TypefaceRef createTypefaceFromPlatformFont(const void* platform_font) {
    return nullptr;
  }
  void* getPlatformFontFromTypeface(TypefaceRef typeface) {
    return typeface.get();
  }

 private:
  std::vector<TypefaceRef> typeface_lst_;
};

}  // namespace tttext
}  // namespace ttoffice
#endif
