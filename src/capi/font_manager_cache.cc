// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include "src/capi/font_manager_cache.h"

#include <new>
#include <utility>

#include "src/capi/font_manager_cache_internal.h"
#include "src/capi/textra_font_manager_internal.h"

namespace ttoffice {
namespace tttext {

void FontManagerCache::Clear() {
  decltype(entries_) retired{};
  retired.swap(entries_);
  recent_typefaces_.fill(0);
  next_recent_typeface_ = 0;
  next_font_ = 0;
}

std::shared_ptr<textra_font_t> FontManagerCache::FindFont(
    const textra_font_t* key) const {
  for (const auto& entry : entries_) {
    const auto& font = entry.font;
    if (font && font->typeface == key->typeface &&
        font->font_size == key->font_size && font->subpixel == key->subpixel)
      return font;
  }
  return nullptr;
}

std::shared_ptr<textra_font_t> FontManagerCache::FindNativeFont(
    textra_font_manager_t* manager, const void* native_font, float font_size,
    uint64_t native_hash) const {
  if (!native_font) return nullptr;
  for (const auto& entry : entries_) {
    if (!entry.is_native) continue;
    const auto* face = entry.font->typeface;
    if (manager->typeface_callbacks.hash && face->callbacks.hash &&
        face->hash != native_hash)
      continue;
    auto font = entry.font;
    if (font->font_size != font_size || font->subpixel) continue;
    const void* token =
        textra_font_manager_get_native_font(manager, font->typeface);
    if (token == native_font ||
        (token && face->callbacks.equal &&
         face->callbacks.equal(face->userdata, token, native_font)))
      return font;
  }
  return nullptr;
}

bool FontManagerCache::ShouldCacheFont(const textra_typeface_t* face) {
  for (auto id : recent_typefaces_) {
    if (id == face->unique_id) return true;
  }
  recent_typefaces_[next_recent_typeface_] = face->unique_id;
  next_recent_typeface_ =
      (next_recent_typeface_ + 1) % recent_typefaces_.size();
  return false;
}

void FontManagerCache::CacheFont(textra_font_t* font, bool is_native) {
  if (!font) return;
  size_t index = next_font_;
  if (is_native) {
    for (size_t i = 0; i < entries_.size(); ++i) {
      if (entries_[i].font.get() == font) {
        index = i;
        break;
      }
    }
  }
  textra_font_ref(font);
  std::shared_ptr<textra_font_t> retained(font, textra_font_unref);
  auto evicted = std::move(entries_[index]);
  entries_[index] = {std::move(retained), is_native};
  if (index == next_font_) next_font_ = (next_font_ + 1) % entries_.size();
}

}  // namespace tttext
}  // namespace ttoffice

using ttoffice::tttext::FontManagerCache;

struct textra_font_manager_cache* FontManagerCacheCreate(void) {
  auto* cache = new (std::nothrow) FontManagerCache();
  return reinterpret_cast<textra_font_manager_cache*>(cache);
}

void FontManagerCacheDestroy(struct textra_font_manager_cache* cache) {
  delete reinterpret_cast<FontManagerCache*>(cache);
}

textra_font_t* FontManagerCacheFindFont(
    const struct textra_font_manager_cache* cache, const textra_font_t* key) {
  if (!cache) return nullptr;
  auto font = reinterpret_cast<const FontManagerCache*>(cache)->FindFont(key);
  textra_font_ref(font.get());
  return font.get();
}

textra_bool_t FontManagerCacheShouldCacheFont(
    struct textra_font_manager_cache* cache, const textra_typeface_t* face) {
  return cache &&
         reinterpret_cast<FontManagerCache*>(cache)->ShouldCacheFont(face);
}

void FontManagerCacheAddFont(struct textra_font_manager_cache* cache,
                             textra_font_t* font, textra_bool_t is_native) {
  if (cache)
    reinterpret_cast<FontManagerCache*>(cache)->CacheFont(font, is_native);
}

textra_font_t* FontManagerCacheFindNativeFont(
    const struct textra_font_manager_cache* cache,
    textra_font_manager_t* manager, const void* native_font, float font_size,
    uint64_t native_hash) {
  if (!cache) return nullptr;
  auto font = reinterpret_cast<const FontManagerCache*>(cache)->FindNativeFont(
      manager, native_font, font_size, native_hash);
  textra_font_ref(font.get());
  return font.get();
}
