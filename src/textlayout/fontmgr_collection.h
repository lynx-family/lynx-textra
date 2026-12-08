// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_TEXTLAYOUT_FONTMGR_COLLECTION_H_
#define SRC_TEXTLAYOUT_FONTMGR_COLLECTION_H_

#include <array>
#include <memory>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/textlayout/backend_resources.h"
#include "src/textlayout/font_descriptor_internal.h"

namespace ttoffice {
namespace tttext {
/**
 * @brief Manages multiple font managers for font matching and fallback.
 *
 * Given a FontDescriptor, finds the matching typeface by querying font managers
 * in the following priority order:
 * 1. Dynamic font manager (highest)
 * 2. Asset font manager
 * 3. Test font manager
 * 4. Default font manager (fallback; can be disabled)
 *
 * Caches resolved FontDescriptor to TypefaceRef mappings to optimize repeated
 * lookups.
 */
class FontmgrCollection {
  friend class TTShaper;

 public:
  FontmgrCollection() = default;
  FontmgrCollection(const FontmgrCollection&) = delete;
  FontmgrCollection& operator=(const FontmgrCollection&) = delete;
  FontmgrCollection(FontmgrCollection&&) = default;
  FontmgrCollection& operator=(FontmgrCollection&&) = default;
  explicit FontmgrCollection(FontManagerOwner default_font_mgr);

  static constexpr char kDefaultFontFamily[] = "sans-serif";
  size_t getFontManagersCount() const;

  void SetDefaultSystemFontFamily(std::string familyName) {
    DetachTypefaceCache();
    default_system_font_family_ = familyName;
  }

  std::vector<TypefaceRef> findTypefaces(const FontDescriptor& fd) const;

  TypefaceRef defaultFallback(Unichar unicode, textra_font_style_t fontStyle,
                              const std::string& locale) const;
  TypefaceRef defaultFallback() const;

  void disableFontFallback();
  void enableFontFallback();
  bool fontFallbackEnabled() const { return fEnableFontFallback; }

  void clearCaches();

  void SetAssetFontManager(FontManagerOwner fontManager) {
    DetachTypefaceCache();
    asset_font_manager_ = std::move(fontManager);
  }
  void SetDynamicFontManager(FontManagerOwner fontManager) {
    DetachTypefaceCache();
    dynamic_font_manager_ = std::move(fontManager);
  }
  void SetTestFontManager(FontManagerOwner fontManager) {
    DetachTypefaceCache();
    test_font_manager_ = std::move(fontManager);
  }
  void SetDefaultFontManager(FontManagerOwner fontManager) {
    DetachTypefaceCache();
    default_font_manager_ = std::move(fontManager);
  }
  FontManager* GetAssetFontManager() const { return asset_font_manager_.get(); }
  FontManager* GetDynamicFontManager() const {
    return dynamic_font_manager_.get();
  }
  FontManager* GetTestFontManager() const { return test_font_manager_.get(); }
  FontManager* GetDefaultFontManager() const {
    return default_font_manager_.get();
  }

 private:
  struct TypefaceCacheState {
    mutable std::shared_mutex mutex;
    uint64_t epoch = 0;
    std::unordered_map<FontDescriptorRef, std::vector<TypefaceRef>,
                       FontDescriptorHasher, FontDescriptorEqual>
        entries;
  };

  struct FontManagerOrder {
    std::array<FontManager*, 4> managers{};
    size_t count = 0;

    void push_back(FontManager* manager) { managers[count++] = manager; }
    size_t size() const { return count; }
    FontManager* const* begin() const { return managers.data(); }
    FontManager* const* end() const { return managers.data() + count; }
  };

  FontManagerOrder getFontManagerOrder() const;
  void DetachTypefaceCache();
  void ClearFontCaches();

  TypefaceRef matchTypeface(const std::string& familyName,
                            textra_font_style_t fontStyle,
                            bool literal = false) const;

  bool fEnableFontFallback = true;
  std::string default_system_font_family_ = kDefaultFontFamily;
  // The collection uniquely owns its managers. Shapers borrow this collection.
  // Cache keys retain only resolved typefaces and the resource-generation
  // token.
  std::shared_ptr<TypefaceCacheState> typeface_cache_ =
      std::make_shared<TypefaceCacheState>();
  std::vector<std::string> fDefaultFamilyNames;
  FontManagerOwner default_font_manager_{nullptr, textra_font_manager_destroy};
  FontManagerOwner asset_font_manager_{nullptr, textra_font_manager_destroy};
  FontManagerOwner dynamic_font_manager_{nullptr, textra_font_manager_destroy};
  FontManagerOwner test_font_manager_{nullptr, textra_font_manager_destroy};
};
}  // namespace tttext
}  // namespace ttoffice

#endif  // SRC_TEXTLAYOUT_FONTMGR_COLLECTION_H_
