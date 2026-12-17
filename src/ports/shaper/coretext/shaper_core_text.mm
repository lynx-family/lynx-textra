// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/ports/shaper/coretext/shaper_core_text.h"

#include "src/ports/native/ios/typeface_coretext.h"
#include "src/ports/shaper/coretext/default_font_policy.h"
#include "src/ports/shaper/coretext/font_feature_settings.h"
#include "src/ports/shaper/coretext/shape_text_encoding.h"

#ifndef MIN
#import <objc/NSObjCRuntime.h>
#endif

#if TARGET_OS_IOS
#define USE_UIKIT
#elif TARGET_OS_MAC
#define USE_APPKIT
#endif

#ifdef USE_UIKIT
#import <UIKit/UIKit.h>
#endif

#ifdef USE_APPKIT
#import <AppKit/AppKit.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <optional>

#include "src/textlayout/backend_resources.h"
#include "src/textlayout/font_descriptor_internal.h"
#include "src/textlayout/fontmgr_collection.h"
#include "src/textlayout/icu_substitute/bidi/bidi_wrapper.h"
#include "src/textlayout/style/style.h"
#include "src/textlayout/utils/grapheme_utils.h"
#include "src/textlayout/utils/u_8_string.h"

namespace ttoffice {
namespace tttext {
namespace {
#ifdef USE_UIKIT
using coretext::DefaultFontSelection;
#endif
#ifdef USE_APPKIT
CFDictionaryRef GetLegacyFontCascadeAttributes() {
  static CFDictionaryRef attributes = []() -> CFDictionaryRef {
    const CFStringRef fallback_names[] = {
        CFSTR("PingFang SC"),        // Simplified Chinese
        CFSTR("Apple Color Emoji"),  // Emoji & Symbols
        CFSTR("Thonburi"),           // Thai
        CFSTR("Geeza Pro")           // Arabic
    };
    const CFIndex count = sizeof(fallback_names) / sizeof(fallback_names[0]);

    CFMutableArrayRef fallback_descriptors = CFArrayCreateMutable(
        kCFAllocatorDefault, count, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; i < count; ++i) {
      CTFontDescriptorRef desc =
          CTFontDescriptorCreateWithNameAndSize(fallback_names[i], 0.0);
      if (desc != nullptr) {
        CFArrayAppendValue(fallback_descriptors, desc);
        CFRelease(desc);
      }
    }

    CFStringRef keys[] = {kCTFontCascadeListAttribute};
    CFTypeRef values[] = {fallback_descriptors};
    CFDictionaryRef cached_attributes = CFDictionaryCreate(
        kCFAllocatorDefault, (const void**)keys, (const void**)values, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(fallback_descriptors);
    return cached_attributes;
  }();

  return attributes;
}
#endif

#ifdef USE_UIKIT
// A finite set of system weights, independent of caller UIFont instances and
// text sizes. The table is initialized once and shared by cascade and active
// CJK fallback. Size 14 is only used to obtain system UI descriptors; CoreText
// inherits the actual size (including Text/Display selection) from the parent.
const std::array<CGFloat, 9>& GetUIFontWeights() {
  static const std::array<CGFloat, 9> weights = {
      UIFontWeightUltraLight, UIFontWeightThin,   UIFontWeightLight,
      UIFontWeightRegular,    UIFontWeightMedium, UIFontWeightSemibold,
      UIFontWeightBold,       UIFontWeightHeavy,  UIFontWeightBlack};
  return weights;
}

size_t GetUIFontWeightIndex(CTFontRef font) {
  CGFloat weight = UIFontWeightRegular;
  CFDictionaryRef traits = CTFontCopyTraits(font);
  if (traits) {
    auto value = static_cast<CFNumberRef>(
        CFDictionaryGetValue(traits, kCTFontWeightTrait));
    if (value) CFNumberGetValue(value, kCFNumberCGFloatType, &weight);
    CFRelease(traits);
  }
  const auto& weights = GetUIFontWeights();
  size_t closest = 3;
  CGFloat distance = std::abs(weight - weights[closest]);
  for (size_t i = 0; i < weights.size(); ++i) {
    CGFloat candidate = std::abs(weight - weights[i]);
    if (candidate < distance) {
      closest = i;
      distance = candidate;
    }
  }
  return closest;
}

class SystemUIFontFallbacks {
 public:
  SystemUIFontFallbacks(const SystemUIFontFallbacks&) = delete;
  SystemUIFontFallbacks& operator=(const SystemUIFontFallbacks&) = delete;

  static const SystemUIFontFallbacks& GetInstance() {
    // Process lifetime: 9 system UI fonts and 9 x 4 fallback fonts, initialized
    // together by the first caller (normally TextService's generic background
    // warm).
    static const auto* instance = new SystemUIFontFallbacks();
    return *instance;
  }

  CFDictionaryRef Attributes(size_t weight_index) const {
    return entries_[weight_index].attributes;
  }
  // Returns a retained font. Sized derivatives are bounded per calling thread.
  CTFontRef CopyFont(DefaultFontSelection selection, size_t weight,
                     CGFloat size) const;

 private:
  struct Entry {
    CTFontRef system_font = nullptr;
    CTFontRef han_font = nullptr;
    CTFontRef emoji_font = nullptr;
    CTFontRef thai_font = nullptr;
    CTFontRef arabic_font = nullptr;
    CFDictionaryRef attributes = nullptr;
  };

  SystemUIFontFallbacks() {
    for (size_t weight = 0; weight < entries_.size(); ++weight) {
      @autoreleasepool {
        auto& entry = entries_[weight];
        UIFont* system_font =
            [UIFont systemFontOfSize:14 weight:GetUIFontWeights()[weight]];
        entry.system_font =
            static_cast<CTFontRef>(CFRetain((__bridge CTFontRef)system_font));
        const struct {
          CFStringRef text;
          CTFontRef* font;
        } samples[] = {
            {CFSTR("\u4E2D"), &entry.han_font},
            {CFSTR("\U0001F600"), &entry.emoji_font},
            {CFSTR("\u0E01"), &entry.thai_font},
            {CFSTR("\u0627"), &entry.arabic_font},
        };
        CFMutableArrayRef descriptors =
            CFArrayCreateMutable(nullptr, 4, &kCFTypeArrayCallBacks);
        if (!descriptors) continue;
        for (const auto& sample : samples) {
          *sample.font = CTFontCreateForString(
              (__bridge CTFontRef)system_font, sample.text,
              CFRangeMake(0, CFStringGetLength(sample.text)));
          CTFontDescriptorRef descriptor =
              *sample.font ? CTFontCopyFontDescriptor(*sample.font) : nullptr;
          if (!descriptor) break;
          CFArrayAppendValue(descriptors, descriptor);
          CFRelease(descriptor);
        }
        if (CFArrayGetCount(descriptors) == 4) {
          const void* keys[] = {kCTFontCascadeListAttribute};
          const void* values[] = {descriptors};
          entry.attributes = CFDictionaryCreate(
              nullptr, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
              &kCFTypeDictionaryValueCallBacks);
        }
        CFRelease(descriptors);
        if (!entry.attributes) {
          for (const auto& sample : samples) {
            if (*sample.font) CFRelease(*sample.font);
            *sample.font = nullptr;
          }
        }
      }
    }
  }
  std::array<Entry, 9> entries_{};
};

CFDictionaryRef GetSystemUIFontCascadeAttributes(size_t weight_index) {
  return SystemUIFontFallbacks::GetInstance().Attributes(weight_index);
}

CTFontRef SystemUIFontFallbacks::CopyFont(DefaultFontSelection selection,
                                          size_t weight, CGFloat size) const {
  TTASSERT(selection.script != UnicodeScript::kInherited &&
           weight < entries_.size());
  TTASSERT(size > 0 && std::isfinite(size));
  const auto& entry = entries_[weight];
  CTFontRef base = nullptr;
  if (selection.emoji) {
    base = entry.emoji_font;
  } else {
    switch (selection.script) {
      case UnicodeScript::kHan:
        base = entry.han_font;
        break;
      case UnicodeScript::kThai:
        base = entry.thai_font;
        break;
      case UnicodeScript::kArabic:
        base = entry.arabic_font;
        break;
      case UnicodeScript::kLatin:
        base = entry.system_font;
        break;
      default:
        break;
    }
  }
  if (!base) {
    base = entry.system_font;
    selection = {};
  }
  if (!base) return nullptr;
  if (selection.script != UnicodeScript::kUnknown &&
      size == CTFontGetSize(base)) {
    return static_cast<CTFontRef>(CFRetain(base));
  }
  struct FontCacheEntry {
    DefaultFontSelection selection{UnicodeScript::kLatin};
    size_t weight = 0;
    CGFloat size = 0;
    CTFontRef font = nullptr;
  };
  struct FontCache {
    std::array<FontCacheEntry, 32> entries{};
    size_t next = 0;
    ~FontCache() {
      for (auto& entry : entries) {
        if (entry.font) CFRelease(entry.font);
      }
    }
  };
  // No shared cache lock on the default-font shaping path. Retained results
  // remain valid when this thread evicts an entry or exits.
  static thread_local FontCache cache;
  for (const auto& cached : cache.entries) {
    if (cached.font && cached.selection == selection &&
        cached.weight == weight && cached.size == size) {
      return static_cast<CTFontRef>(CFRetain(cached.font));
    }
  }
  CTFontRef font = nullptr;
  if (selection.script == UnicodeScript::kUnknown && entry.attributes) {
    auto descriptor = CTFontCopyFontDescriptor(base);
    auto safe_descriptor =
        CTFontDescriptorCreateCopyWithAttributes(descriptor, entry.attributes);
    font = CTFontCreateWithFontDescriptor(safe_descriptor, size, nullptr);
    CFRelease(safe_descriptor);
    CFRelease(descriptor);
  } else {
    font = CTFontCreateCopyWithAttributes(base, size, nullptr, nullptr);
  }
  if (!font) return nullptr;
  auto& cached = cache.entries[cache.next];
  if (cached.font) CFRelease(cached.font);
  cached = {selection, weight, size, font};
  cache.next = (cache.next + 1) % cache.entries.size();
  return static_cast<CTFontRef>(CFRetain(font));
}

bool HasExplicitFont(const FontDescriptor& fd) {
  return fd.platform_font != 0 ||
         (fd.family_count != 0 &&
          std::any_of(fd.families, fd.families + fd.family_count,
                      [](const textra_font_family_t& family) {
                        return family.length != 0;
                      }));
}

bool SupportsDefaultFontPoolStyle(const FontDescriptor& fd, float size) {
  return fd.feature_count == 0 && size > 0 && std::isfinite(size) &&
         fd.font_style.slant == 0 && fd.font_style.width == 5;
}

size_t GetDefaultUIFontWeightIndex(const FontDescriptor& fd) {
  const auto weight = fd.font_style.weight;
  // Preserve regular weight for unsupported numeric weights.
  return weight >= 100 && weight <= 900 && weight % 100 == 0 ? weight / 100 - 1
                                                             : 3;
}

std::optional<size_t> GetDefaultFontPoolWeight(const FontDescriptor& fd,
                                               float size,
                                               CFDictionaryRef attributes) {
  if (!SupportsDefaultFontPoolStyle(fd, size)) return std::nullopt;
  if (!HasExplicitFont(fd)) return GetDefaultUIFontWeightIndex(fd);

  // A name also matches variants such as tabular digits. Compare the resolved
  // font with the system UIFont carrying the same cascade at the layout size.
  auto font = static_cast<CTFontRef>(
      CFDictionaryGetValue(attributes, kCTFontAttributeName));
  if (!font) return std::nullopt;
  const size_t weight = GetUIFontWeightIndex(font);
  auto system_font =
      SystemUIFontFallbacks::GetInstance().CopyFont({}, weight, size);
  if (!system_font) return std::nullopt;
  const bool matches = CFEqual(font, system_font);
  CFRelease(system_font);
  return matches ? std::optional<size_t>(weight) : std::nullopt;
}

CFAttributedStringRef CreateStringWithDefaultFonts(
    CFStringRef text, const EncodedShapeText& encoded,
    CFDictionaryRef attributes, const FontDescriptor& fd, float size) {
  const auto weight = GetDefaultFontPoolWeight(fd, size, attributes);
  if (!weight) {
    return CFAttributedStringCreate(nullptr, text, attributes);
  }
  const auto length = static_cast<CFIndex>(encoded.Utf16().size());
  auto result = CFAttributedStringCreateMutable(nullptr, 0);
  if (!result) return nullptr;
  CFAttributedStringReplaceString(result, CFRangeMake(0, 0), text);
  CFAttributedStringSetAttributes(result, CFRangeMake(0, length), attributes,
                                  false);
  const auto& pool = SystemUIFontFallbacks::GetInstance();
  auto apply = [&](DefaultFontSelection selection, CFIndex start, CFIndex end) {
    // CopyFont already reuses the bounded per-thread size cache.
    auto font = pool.CopyFont(selection, *weight, size);
    if (!font) return false;
    CFAttributedStringSetAttribute(result, CFRangeMake(start, end - start),
                                   kCTFontAttributeName, font);
    CFRelease(font);
    return true;
  };
  auto select_cluster = [&](CFIndex offset, CFIndex* end) {
    // Keep surrogate pairs, emoji sequences and combining marks together.
    auto range = CFStringGetRangeOfComposedCharactersAtIndex(text, offset);
    *end = range.location + range.length;
    TTASSERT(range.location == offset && *end > offset && *end <= length);
    return coretext::SelectDefaultFont(encoded.Text().substr(
        encoded.Map()[offset], encoded.Map()[*end] - encoded.Map()[offset]));
  };
  CFIndex start = 0;
  CFIndex offset = 0;
  DefaultFontSelection previous;
  UnicodeScript context_script = UnicodeScript::kLatin;
  bool complete = true;
  if (encoded.IsAscii()) {
    previous = {UnicodeScript::kLatin};
    offset = length;
  } else {
    // Leading punctuation/marks take the first non-neutral script. An emoji
    // is independently selected and must not become a punctuation font.
    for (CFIndex next = 0; next < length;) {
      auto selection = select_cluster(next, &next);
      if (!selection.emoji && selection.script != UnicodeScript::kCommon &&
          selection.script != UnicodeScript::kInherited) {
        context_script = selection.script;
        break;
      }
    }
  }
  while (offset < length) {
    CFIndex end = offset;
    auto selection = select_cluster(offset, &end);
    if (!selection.emoji && selection.script != UnicodeScript::kCommon &&
        selection.script != UnicodeScript::kInherited) {
      context_script = selection.script;
    }
    selection = coretext::ResolveDefaultFontContext(
        selection, context_script,
        encoded.Text().substr(encoded.Map()[offset],
                              encoded.Map()[end] - encoded.Map()[offset]));
    if (offset > start && selection != previous) {
      if (!apply(previous, start, offset)) {
        complete = false;
        break;
      }
      start = offset;
    }
    previous = selection;
    offset = end;
  }
  if (complete && length > 0) complete = apply(previous, start, length);
  if (!complete) {
    // Resolve the entire text uniformly if a script font cannot be created.
    // Partially assigned font attributes must not leak into shaping.
    complete = apply({}, 0, length);
  }
  if (!complete) {
    CFRelease(result);
    return nullptr;
  }
  return result;
}

#endif

CFAttributedStringRef CopyWithCanonicalClusters(
    CFAttributedStringRef source, const EncodedShapeText& encoded,
    std::vector<uint32_t>* index_map) {
  const auto text = CFAttributedStringGetString(source);
  const auto length = CFStringGetLength(text);
  const auto marks = CFCharacterSetGetPredefined(kCFCharacterSetNonBase);
  const auto characters =
      reinterpret_cast<const UniChar*>(encoded.Utf16().data());
  CFMutableAttributedStringRef normalized = nullptr;
  CFMutableStringRef cluster = nullptr;
  std::vector<CGGlyph> glyphs;
  std::vector<UniChar> cluster_chars;
  CFIndex copied_until = 0;
  CFRange mark;
  for (CFIndex offset = 0;
       offset < length &&
       CFStringFindCharacterFromSet(text, marks,
                                    CFRangeMake(offset, length - offset), 0,
                                    &mark);) {
    const auto range =
        CFStringGetRangeOfComposedCharactersAtIndex(text, mark.location);
    offset = range.location + range.length;
    const auto attributes =
        CFAttributedStringGetAttributes(source, range.location, nullptr);
    const auto font = static_cast<CTFontRef>(
        CFDictionaryGetValue(attributes, kCTFontAttributeName));
    if (!font) continue;

    glyphs.resize(range.length);
    if (CTFontGetGlyphsForCharacters(font, characters + range.location,
                                     glyphs.data(), range.length)) {
      continue;
    }
    if (!cluster) {
      cluster = CFStringCreateMutable(kCFAllocatorDefault, 0);
      if (!cluster) break;
    } else {
      CFStringReplaceAll(cluster, CFSTR(""));
    }
    CFStringAppendCharacters(cluster, characters + range.location,
                             range.length);
    CFStringNormalize(cluster, kCFStringNormalizationFormC);
    const auto cluster_length = CFStringGetLength(cluster);
    if (cluster_length == 0) continue;
    cluster_chars.resize(cluster_length);
    CFStringGetCharacters(cluster, CFRangeMake(0, cluster_length),
                          cluster_chars.data());
    if (cluster_length == range.length &&
        std::equal(cluster_chars.begin(), cluster_chars.end(),
                   characters + range.location)) {
      continue;
    }
    glyphs.resize(cluster_length);
    if (CTFontGetGlyphsForCharacters(font, cluster_chars.data(), glyphs.data(),
                                     cluster_length)) {
      if (!normalized) {
        normalized = CFAttributedStringCreateMutableCopy(
            kCFAllocatorDefault, 0, source);
      }
      if (normalized) {
        index_map->insert(index_map->end(), encoded.Map() + copied_until,
                          encoded.Map() + range.location);
        const auto start = static_cast<CFIndex>(index_map->size());
        CFAttributedStringReplaceString(
            normalized, CFRangeMake(start, range.length), cluster);
        CFAttributedStringSetAttributes(
            normalized, CFRangeMake(start, cluster_length), attributes, true);
        index_map->insert(index_map->end(), cluster_length,
                          encoded.Map()[range.location]);
        copied_until = offset;
      }
    }
  }
  if (cluster) CFRelease(cluster);
  if (normalized) {
    index_map->insert(index_map->end(), encoded.Map() + copied_until,
                      encoded.Map() + length + 1);
  }
  return normalized;
}

CFDictionaryRef GetSafeFontCascadeAttributes(CTFontRef font) {
#ifdef USE_UIKIT
  return GetSystemUIFontCascadeAttributes(GetUIFontWeightIndex(font));
#elif defined(USE_APPKIT)
  (void)font;
  return GetLegacyFontCascadeAttributes();
#endif
}

}  // namespace

ShaperCoreText::ShaperCoreText(FontmgrCollection& font_collection) noexcept
    : TTShaper(font_collection) {}

ShaperCoreText::~ShaperCoreText() = default;

ShaperCoreText::SafeFontCacheState& ShaperCoreText::GetSafeFontCacheState() {
  // This cache can be reached from app-load warm-up work before namespace-scope
  // C++ objects in this translation unit have finished initialization. Create
  // the whole state on first use and intentionally keep it for process life so
  // neither startup nor shutdown ordering can invalidate its containers.
  static SafeFontCacheState* state = new SafeFontCacheState();
  return *state;
}

void ShaperCoreText::SetSafeFontCacheMaxEntries(size_t max_entries) {
  auto& state = GetSafeFontCacheState();
  std::lock_guard<std::mutex> lock(state.mutex_);
  state.max_entries_ = max_entries;
  TrimSafeFontCacheLocked(state);
}

size_t ShaperCoreText::GetSafeFontCacheMaxEntries() {
  auto& state = GetSafeFontCacheState();
  std::lock_guard<std::mutex> lock(state.mutex_);
  return state.max_entries_;
}

void ShaperCoreText::TrimSafeFontCacheLocked(SafeFontCacheState& state) {
  while (state.cache_.size() > state.max_entries_) {
    const auto& oldest_key = state.lru_.back();
    auto iter = state.cache_.find(oldest_key);
    if (iter != state.cache_.end()) {
      if (iter->second.safe_font_ != nullptr) {
        CFRelease(iter->second.safe_font_);
      }
      state.cache_.erase(iter);
    }
    state.lru_.pop_back();
  }
}

CTFontRef ShaperCoreText::CreateSafeFontUnified(
    CTFontRef existing_font, const FontDescriptor& fd) const {
  TTASSERT(existing_font != nullptr);
  CFDictionaryRef attributes = GetSafeFontCascadeAttributes(existing_font);
  CFMutableDictionaryRef feature_attributes = nullptr;
  if (!(fd.feature_count == 0)) {
    feature_attributes =
        attributes
            ? CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, attributes)
            : CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
                                        &kCFTypeDictionaryKeyCallBacks,
                                        &kCFTypeDictionaryValueCallBacks);
    AddFontFeatureSettings(feature_attributes, fd);
    attributes = feature_attributes;
  } else if (!attributes) {
    return static_cast<CTFontRef>(CFRetain(existing_font));
  }

  CGFloat font_size = CTFontGetSize(existing_font);
  CTFontDescriptorRef current_desc = CTFontCopyFontDescriptor(existing_font);
  CTFontDescriptorRef safe_desc =
      CTFontDescriptorCreateCopyWithAttributes(current_desc, attributes);
  CTFontRef safe_font =
      CTFontCreateWithFontDescriptor(safe_desc, font_size, nullptr);

  CFRelease(current_desc);
  CFRelease(safe_desc);
  if (feature_attributes != nullptr) {
    CFRelease(feature_attributes);
  }
  return safe_font;
}

CTFontRef ShaperCoreText::GetOrCreateSafeFont(const FontDescriptor& fd,
                                              float text_size) const {
#ifdef USE_UIKIT
  if (!HasExplicitFont(fd) && SupportsDefaultFontPoolStyle(fd, text_size)) {
    return nullptr;
  }
#endif

  CachedSafeFontKey cache_key{BorrowFontDescriptor(fd), text_size};
  auto& state = GetSafeFontCacheState();
  {
    std::lock_guard<std::mutex> lock(state.mutex_);

    auto iter = state.cache_.find(cache_key);
    if (iter != state.cache_.end()) {
      state.lru_.splice(state.lru_.begin(), state.lru_, iter->second.lru_it_);
      iter->second.lru_it_ = state.lru_.begin();
      return static_cast<CTFontRef>(CFRetain(iter->second.safe_font_));
    }
  }

  CTFontRef base_font = nullptr;
  if (fd.platform_font != 0) {
#ifdef USE_APPKIT
    CTFontRef platform_font =
        reinterpret_cast<CTFontRef>(static_cast<uintptr_t>(fd.platform_font));
    base_font = CTFontCreateCopyWithAttributes(platform_font, text_size,
                                               nullptr, nullptr);
#endif
#ifdef USE_UIKIT
    UIFont* ui_font = (__bridge UIFont*)((void*)fd.platform_font);
    base_font = (__bridge_retained CTFontRef)
        [UIFont fontWithDescriptor:ui_font.fontDescriptor size:text_size];
#endif
  } else if (!(fd.family_count == 0)) {
    bool has_valid_font_family = false;
    for (uint32_t family_index = 0; family_index < fd.family_count;
         ++family_index) {
      if (fd.families[family_index].length) {
        has_valid_font_family = true;
        break;
      }
    }
    if (has_valid_font_family) {
      auto typefaces = font_collection_.findTypefaces(fd);
      if (!typefaces.empty()) {
        auto ct_typeface = static_cast<CTFontRef>(
            const_cast<void*>(textra_font_manager_get_native_font(
                font_collection_.GetDefaultFontManager(),
                (typefaces[0]).get())));
        base_font = CTFontCreateCopyWithAttributes(ct_typeface, text_size,
                                                   nullptr, nullptr);
      }
    }
  }

  if (base_font == nullptr) {
#ifdef USE_APPKIT
    base_font = CTFontCreateWithName(CFSTR("Helvetica"), text_size, nullptr);
#endif
#ifdef USE_UIKIT
    const auto font_weight =
        GetUIFontWeights()[GetDefaultUIFontWeightIndex(fd)];
    base_font =
        (__bridge_retained CTFontRef)[UIFont systemFontOfSize:text_size
                                                       weight:font_weight];
#endif
  }

  if (base_font == nullptr) {
    return nullptr;
  }

  CTFontRef safe_font = CreateSafeFontUnified(base_font, fd);
  CFRelease(base_font);
  if (safe_font == nullptr) {
    return nullptr;
  }

  std::lock_guard<std::mutex> lock(state.mutex_);

  auto iter = state.cache_.find(cache_key);
  if (iter != state.cache_.end()) {
    CFRelease(safe_font);
    state.lru_.splice(state.lru_.begin(), state.lru_, iter->second.lru_it_);
    iter->second.lru_it_ = state.lru_.begin();
    return static_cast<CTFontRef>(CFRetain(iter->second.safe_font_));
  }

  if (state.max_entries_ == 0) {
    return safe_font;
  }

  cache_key.font_descriptor_ = CloneFontDescriptor(fd);
  state.lru_.push_front(cache_key);
  state.cache_.emplace(cache_key,
                       CachedSafeFontEntry{safe_font, state.lru_.begin()});
  TrimSafeFontCacheLocked(state);
  return static_cast<CTFontRef>(CFRetain(safe_font));
}

void ShaperCoreText::ProcessBidirection(const char32_t* text, uint32_t length,
                                        WriteDirection write_direction,
                                        uint32_t* visual_map,
                                        uint32_t* logical_map,
                                        uint8_t* dir_vec) {
  BidiWrapper::GetInstance().SetPara(text, length, write_direction, dir_vec,
                                     visual_map, logical_map);
}

class CTShapingResult : public PlatformShapingResultReader {
 public:
  explicit CTShapingResult(uint32_t text_length) : text_length_(text_length) {}

 public:
  uint32_t GlyphCount() const override {
    return static_cast<uint32_t>(ct_glyphs_.size());
  }
  uint32_t TextCount() const override { return text_length_; }
  GlyphID ReadGlyphID(uint32_t idx) const override { return ct_glyphs_[idx]; }
  float ReadAdvanceX(uint32_t idx) const override {
    return ct_advances_[idx].width;
  }
  float ReadAdvanceY(uint32_t idx) const override {
    return ct_advances_[idx].height;
  }
  float ReadPositionX(uint32_t idx) const override {
    return ct_position_[idx].x;
  }
  float ReadPositionY(uint32_t idx) const override {
    return ct_position_[idx].y;
  }
  uint32_t ReadIndices(uint32_t idx) const override {
    return static_cast<uint32_t>(ct_indices_[idx]);
  }
  TypefaceRef ReadFontId(uint32_t idx) const override { return nullptr; }
  FontRef ReadFont(uint32_t idx) const override { return fonts_[idx]; }

  void AppendResult(const FontRef& font, CGGlyph* glyphs, CGSize* advances,
                    CFIndex* indices, CGPoint* position, int glyph_count,
                    bool is_rtl) {
    if (is_rtl) {
      ct_glyphs_.insert(ct_glyphs_.begin(), glyphs, glyphs + glyph_count);
      ct_advances_.insert(ct_advances_.begin(), advances,
                          advances + glyph_count);
      ct_indices_.insert(ct_indices_.begin(), indices, indices + glyph_count);
      fonts_.insert(fonts_.begin(), glyph_count, font);
      ct_position_.insert(ct_position_.begin(), position,
                          position + glyph_count);
    } else {
      ct_glyphs_.insert(ct_glyphs_.end(), glyphs, glyphs + glyph_count);
      ct_advances_.insert(ct_advances_.end(), advances, advances + glyph_count);
      ct_indices_.insert(ct_indices_.end(), indices, indices + glyph_count);
      fonts_.insert(fonts_.end(), glyph_count, font);
      ct_position_.insert(ct_position_.end(), position, position + glyph_count);
    }
  }

 public:
  std::vector<CGGlyph> ct_glyphs_;
  std::vector<CGSize> ct_advances_;
  std::vector<CFIndex> ct_indices_;
  std::vector<CGPoint> ct_position_;
  std::vector<FontRef> fonts_;
  uint32_t text_length_{0};
};
void ShaperCoreText::OnShapeText(const ShapeKey& key,
                                 ShapeResult* result) const {
  CFDictionaryRef attributes = GenerateAttributes(key);
  const EncodedShapeText encoded(key.text_, tmp_buf_, SHAPER_BUFF_SIZE);
  const auto* u16_char_map = encoded.Map();
  auto cfa = GenerateAttributeString(encoded, attributes, key.style_);
  if (!cfa) {
    CFRelease(attributes);
    return;
  }
  std::vector<uint32_t> normalized_map;
  if (!encoded.IsAscii()) {
    if (auto normalized =
            CopyWithCanonicalClusters(cfa, encoded, &normalized_map)) {
      CFRelease(cfa);
      cfa = normalized;
      u16_char_map = normalized_map.data();
    }
  }
  const auto utf16_length = CFAttributedStringGetLength(cfa);
  auto line = CTLineCreateWithAttributedString(cfa);
  CFRelease(cfa);
  CFRelease(attributes);
  if (!line) return;
  CFArrayRef array_ref = CTLineGetGlyphRuns(line);
  auto array_count = CFArrayGetCount(array_ref);

  CTShapingResult ct_result(u16_char_map[utf16_length]);
  for (auto k = 0; k < array_count; k++) {
    auto run = (CTRunRef)CFArrayGetValueAtIndex(array_ref, k);
    auto run_status = CTRunGetStatus(run);
    bool is_rtl = run_status & kCTRunStatusRightToLeft;
    auto glyph_count = CTRunGetGlyphCount(run);

    CFRange range = CTRunGetStringRange(run);
    if (glyph_count == 0 || range.location < 0 ||
        range.location >= utf16_length || range.length < 0 ||
        range.length > utf16_length - range.location) {
      continue;
    }
    CTFontRef font = (CTFontRef)CFDictionaryGetValue(
        CTRunGetAttributes(run), (__bridge CFStringRef)NSFontAttributeName);
    const FontRef run_font(textra_font_manager_get_font_from_native(
                               font_collection_.GetDefaultFontManager(), font,
                               key.style_.GetFontSize()),
                           textra_font_unref);

    std::vector<CGGlyph> ct_glyphs(glyph_count);
    std::vector<CGSize> ct_advances(glyph_count);
    std::vector<CFIndex> ct_indices(glyph_count);
    std::vector<CGPoint> ct_position(glyph_count);
    CFRange glyph_range = CFRangeMake(0, glyph_count);
    CTRunGetGlyphs(run, glyph_range, ct_glyphs.data());
    CTRunGetAdvances(run, glyph_range, ct_advances.data());
    CTRunGetStringIndices(run, glyph_range, ct_indices.data());
    CTRunGetPositions(run, glyph_range, ct_position.data());
    if (glyph_count > 1 && is_rtl) {
      std::reverse(ct_glyphs.begin(), ct_glyphs.end());
      std::reverse(ct_advances.begin(), ct_advances.end());
      std::reverse(ct_indices.begin(), ct_indices.end());
      std::reverse(ct_position.begin(), ct_position.end());
      auto iter = ct_advances.rbegin();
      while (iter != ct_advances.rend()) {
        if (iter->width < 0 && iter != ct_advances.rbegin()) {
          (iter - 1)->width += iter->width;
        }
        iter++;
      }
    }
    for (auto k = 0; k < glyph_count; k++) {
      const auto index = ct_indices[k];
      ct_indices[k] = u16_char_map[index >= 0 && index < utf16_length
                                       ? index
                                       : range.location];
      if (static_cast<size_t>(ct_indices[k]) < key.text_.length() &&
          IsZeroWidthJoiner(key.text_[static_cast<size_t>(ct_indices[k])])) {
        ct_advances[k].width = 0;
        ct_advances[k].height = 0;
      }
    }
    /* Copy From hb-coretext.cc */
    if (glyph_count > 1 && (run_status & kCTRunStatusNonMonotonic)) {
      auto cluster = ct_indices[glyph_count - 1];
      for (unsigned int i = static_cast<uint32_t>(glyph_count - 1); i > 0;
           i--) {
        cluster = std::min(cluster, ct_indices[i - 1]);
        ct_indices[i - 1] = cluster;
      }
    }
    ct_result.AppendResult(run_font, ct_glyphs.data(), ct_advances.data(),
                           ct_indices.data(), ct_position.data(),
                           static_cast<int32_t>(glyph_count), is_rtl);
  }
  result->AppendPlatformShapingResult(ct_result, key.style_.GetFontSize());
  CFRelease(line);
}

CFAttributedStringRef ShaperCoreText::GenerateAttributeString(
    const EncodedShapeText& text, CFDictionaryRef attribute,
    const ShapeStyle& style) const {
  const auto length = static_cast<CFIndex>(text.Utf16().size());
  CFStringRef cf_string = CFStringCreateWithCharacters(
      kCFAllocatorDefault,
      reinterpret_cast<const UniChar*>(text.Utf16().data()), length);
  TTASSERT(length == CFStringGetLength(cf_string));
#ifdef USE_UIKIT
  auto attr_text = CreateStringWithDefaultFonts(cf_string, text, attribute,
                                                style.GetFontDescriptor(),
                                                style.GetFontSize());
#else
  (void)style;
  auto attr_text =
      CFAttributedStringCreate(kCFAllocatorDefault, cf_string, attribute);
#endif

  CFRelease(cf_string);
  return attr_text;
}
CFDictionaryRef ShaperCoreText::GenerateAttributes(const ShapeKey& key) const {
  CFMutableDictionaryRef attributes = CFDictionaryCreateMutable(
      kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks);
  auto style = key.style_;
  auto text_size = style.GetFontSize();
  auto& fd = style.GetFontDescriptor();
  CTFontRef safe_font = GetOrCreateSafeFont(fd, text_size);
  if (safe_font != nullptr) {
    CFDictionaryAddValue(attributes, kCTFontAttributeName, safe_font);
    CFRelease(safe_font);
  }
  return attributes;
}
}  // namespace tttext
}  // namespace ttoffice
#undef USE_UIKIT
#undef USE_APPKIT
