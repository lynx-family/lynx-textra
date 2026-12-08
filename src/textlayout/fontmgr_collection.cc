// Copyright 2019 Google LLC.
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/fontmgr_collection.h"

#include <shared_mutex>

#include "src/capi/font_manager_cache.h"

#include "src/textlayout/tt_shaper.h"
#include "src/textlayout/utils/grapheme_utils.h"
#ifdef SK_SHAPER_HARFBUZZ_AVAILABLE
#include "src/ports/shaper/skshaper/sk_shaper.h"
#endif

namespace ttoffice {
namespace tttext {
namespace {
constexpr const char* kEmojiBcp47Tag = "und-Zsye";
}  // namespace

FontmgrCollection::FontmgrCollection(FontManagerOwner default_fontmgr)
    : fEnableFontFallback(true),
      fDefaultFamilyNames({std::string{kDefaultFontFamily}}) {
  SetDefaultFontManager(std::move(default_fontmgr));
}

size_t FontmgrCollection::getFontManagersCount() const {
  return this->getFontManagerOrder().size();
}

// Return the available font managers in the order they should be queried.
FontmgrCollection::FontManagerOrder FontmgrCollection::getFontManagerOrder()
    const {
  FontManagerOrder order;
  if (dynamic_font_manager_) {
    order.push_back(dynamic_font_manager_.get());
  }
  if (asset_font_manager_) {
    order.push_back(asset_font_manager_.get());
  }
  if (test_font_manager_) {
    order.push_back(test_font_manager_.get());
  }
  if (default_font_manager_ && fEnableFontFallback) {
    order.push_back(default_font_manager_.get());
  }
  return order;
}

std::vector<TypefaceRef> FontmgrCollection::findTypefaces(
    const FontDescriptor& fd) const {
  uint64_t cache_epoch = 0;
  // Look inside the font collections cache first
  {
    std::shared_lock lock(typeface_cache_->mutex);
    cache_epoch = typeface_cache_->epoch;
    auto found = typeface_cache_->entries.find(BorrowFontDescriptor(fd));
    if (found != typeface_cache_->entries.end()) {
      return found->second;
    }
  }

  const textra_font_style_t font_style(fd.font_style);
  std::vector<TypefaceRef> typefaces;
  bool has_css_generic = false;
  for (size_t index = 0; index < fd.family_count; ++index) {
    const auto& font_family = fd.families[index];
    const bool literal =
        index < fd.family_literal_count && fd.families[index].literal;
    const bool typed = index < fd.family_literal_count;
    if (typed && !literal) {
      has_css_generic = true;
      if (default_font_manager_ && fEnableFontFallback) {
        auto match = ([&]() -> TypefaceRef {
          const auto* source = default_font_manager_.get();
          const auto& source_style = font_style;
          const textra_font_style_t style{source_style.weight,
                                          source_style.width,
                                          source_style.slant};
          void* object = nullptr;
          const auto status = source->callbacks.match_generic_family(
              source->userdata, source->native_manager, font_family.name,
              &style, &object);
          return ttoffice::tttext::AdoptTypefaceRef(
              textra_font_manager_adopt_typeface(source, object, status));
        }());
        if (match) typefaces.emplace_back(std::move(match));
      }
      continue;
    }
    if (TypefaceRef match =
            matchTypeface(font_family.name, font_style, literal)) {
      typefaces.emplace_back(std::move(match));
    }
  }

  if (typefaces.empty()) {
    // Do not reintroduce a raw generic asset key through the all-missing
    // fallback. Named-only/legacy descriptors keep their existing behavior.
    auto match =
        has_css_generic
            ? (default_font_manager_ && fEnableFontFallback
                   ? ([&]() -> TypefaceRef {
                       const auto* source = default_font_manager_.get();
                       const auto& source_style = font_style;
                       const textra_font_style_t style{source_style.weight,
                                                       source_style.width,
                                                       source_style.slant};
                       void* object = nullptr;
                       const auto status =
                           source->callbacks.match_generic_family(
                               source->userdata, source->native_manager,
                               "sans-serif", &style, &object);
                       return ttoffice::tttext::AdoptTypefaceRef(
                           textra_font_manager_adopt_typeface(source, object,
                                                              status));
                     }())
                   : nullptr)
            : matchTypeface(default_system_font_family_, font_style);
    if (match) {
      typefaces.emplace_back(match);
    }
  }

  // A failed lookup can recover after fonts become available.
  if (typefaces.empty()) return typefaces;

  {
    std::unique_lock lock(typeface_cache_->mutex);
    if (cache_epoch != typeface_cache_->epoch) return typefaces;
    auto [found, inserted] = typeface_cache_->entries.emplace(
        CloneFontDescriptor(fd), std::move(typefaces));
    return found->second;
  }
}

TypefaceRef FontmgrCollection::matchTypeface(const std::string& familyName,
                                             textra_font_style_t fontStyle,
                                             bool literal) const {
  if (literal && familyName.empty()) return nullptr;
  for (const auto& manager : this->getFontManagerOrder()) {
    auto match =
        literal
            ? ([&]() -> TypefaceRef {
                const auto* source = manager;
                const auto& source_style = fontStyle;
                const textra_font_style_t style{source_style.weight,
                                                source_style.width,
                                                source_style.slant};
                void* object = nullptr;
                const auto status =
                    source->callbacks.match_family_style_literal(
                        source->userdata, source->native_manager,
                        familyName.c_str(), &style, &object);
                return ttoffice::tttext::AdoptTypefaceRef(
                    textra_font_manager_adopt_typeface(source, object, status));
              }())
            : ([&]() -> TypefaceRef {
                const auto* source = manager;
                const auto& source_style = fontStyle;
                const textra_font_style_t style{source_style.weight,
                                                source_style.width,
                                                source_style.slant};
                void* object = nullptr;
                const auto status = source->callbacks.match_family_style(
                    source->userdata, source->native_manager,
                    familyName.c_str(), &style, &object);
                return ttoffice::tttext::AdoptTypefaceRef(
                    textra_font_manager_adopt_typeface(source, object, status));
              }());
    if (match) {
      return match;
    }
  }

  for (const auto& manager : this->getFontManagerOrder()) {
    auto match =
        literal
            ? ([&]() -> TypefaceRef {
                const auto* source = manager;
                const auto& source_style = fontStyle;
                const textra_font_style_t style{source_style.weight,
                                                source_style.width,
                                                source_style.slant};
                void* object = nullptr;
                const auto status =
                    source->callbacks.legacy_make_typeface_literal(
                        source->userdata, source->native_manager,
                        familyName.c_str(), &style, &object);
                return ttoffice::tttext::AdoptTypefaceRef(
                    textra_font_manager_adopt_typeface(source, object, status));
              }())
            : ([&]() -> TypefaceRef {
                const auto* source = manager;
                const auto& source_style = fontStyle;
                const textra_font_style_t style{source_style.weight,
                                                source_style.width,
                                                source_style.slant};
                void* object = nullptr;
                const auto status = source->callbacks.legacy_make_typeface(
                    source->userdata, source->native_manager,
                    familyName.c_str(), &style, &object);
                return ttoffice::tttext::AdoptTypefaceRef(
                    textra_font_manager_adopt_typeface(source, object, status));
              }());
    if (match) {
      return match;
    }
  }

  return nullptr;
}

// Find ANY font in available font managers that resolves the unicode codepoint
TypefaceRef FontmgrCollection::defaultFallback(
    Unichar unicode, textra_font_style_t fontStyle, const std::string& locale) const {
  for (const auto& manager : this->getFontManagerOrder()) {
    // At most the requested locale and the emoji tag, both borrowed only for
    // this synchronous manager call. Keep each manager's original evaluation.
    const char* bcp47[2] = {};
    int bcp47_count = 0;
    if (!locale.empty()) {
      bcp47[bcp47_count++] = locale.c_str();
    }
    if ((IsCommonEmoji(unicode) || IsCombiningEnclosingKeycap(unicode)) &&
        locale != kEmojiBcp47Tag) {
      bcp47[bcp47_count++] = kEmojiBcp47Tag;
    }
    TypefaceRef typeface(([&]() -> TypefaceRef {
      const auto* source = manager;
      const auto& source_style = fontStyle;
      const textra_font_style_t style{source_style.weight,
                                      source_style.width,
                                      source_style.slant};
      void* object = nullptr;
      const auto status = source->callbacks.match_family_style_character(
          source->userdata, source->native_manager, nullptr, &style,
          bcp47_count == 0 ? nullptr : bcp47, bcp47_count, unicode, &object);
      return ttoffice::tttext::AdoptTypefaceRef(
          textra_font_manager_adopt_typeface(source, object, status));
    }()));
    if (typeface != nullptr) {
      return typeface;
    }
  }
  return nullptr;
}

TypefaceRef FontmgrCollection::defaultFallback() const {
  if (default_font_manager_ == nullptr) {
    return nullptr;
  }
  for (const std::string& familyName : fDefaultFamilyNames) {
    TypefaceRef match = ([&]() -> TypefaceRef {
      const auto* source = default_font_manager_.get();
      const auto& source_style = textra_font_style_t{400, 5, 0};
      const textra_font_style_t style{source_style.weight,
                                      source_style.width,
                                      source_style.slant};
      void* object = nullptr;
      const auto status = source->callbacks.match_family_style(
          source->userdata, source->native_manager, familyName.c_str(), &style,
          &object);
      return ttoffice::tttext::AdoptTypefaceRef(
          textra_font_manager_adopt_typeface(source, object, status));
    }());
    if (match) {
      return TypefaceRef(match);
    }
  }
  return nullptr;
}

void FontmgrCollection::disableFontFallback() {
  DetachTypefaceCache();
  fEnableFontFallback = false;
}
void FontmgrCollection::enableFontFallback() {
  DetachTypefaceCache();
  fEnableFontFallback = true;
}

void FontmgrCollection::ClearFontCaches() {
  const FontManager* managers[] = {
      default_font_manager_.get(), asset_font_manager_.get(),
      dynamic_font_manager_.get(), test_font_manager_.get()};
  for (const auto* manager : managers) {
    if (manager && manager->cache)
      reinterpret_cast<FontManagerCache*>(manager->cache)->Clear();
  }
}

void FontmgrCollection::DetachTypefaceCache() {
  typeface_cache_ = std::make_shared<TypefaceCacheState>();
  ClearFontCaches();
}

void FontmgrCollection::clearCaches() {
  ClearFontCaches();
  {
    std::unique_lock lock(typeface_cache_->mutex);
    typeface_cache_->entries.clear();
    ++typeface_cache_->epoch;
  }
#ifdef SK_SHAPER_HARFBUZZ_AVAILABLE
  SkShaper::PurgeCaches();
#endif
}
}  // namespace tttext
}  // namespace ttoffice
