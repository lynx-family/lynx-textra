// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef PUBLIC_TEXTRA_TEXTRA_TYPEFACE_H_
#define PUBLIC_TEXTRA_TEXTRA_TYPEFACE_H_

#include <stddef.h>
#include <textra/textra_font.h>

/* Typeface callbacks used by the engine. Callback table ownership
 * and versioning follow textra_backend.h. Font data/native pointers returned
 * by getters are borrowed for the typeface lifetime. Non-table views are frozen
 * 1.0 records; initialize struct_size and all unused fields before calls. */

/* One callback per Typeface method; font_data and font_data_size
 * are independent. GetUniqueId is engine-owned and is not a provider callback.
 */
typedef struct textra_backend_typeface_api {
  uint32_t struct_size;
  uint32_t version;
  void(TEXTRA_CALL* destroy)(void* userdata, void* typeface);
  /* Optional for providers without a separate sized native object: omission
   * borrows the typeface object and requires font_callbacks.destroy == NULL.
   * Success transfers one native font to the new font record. */
  textra_status_t(TEXTRA_CALL* create_font)(void* userdata, void* typeface,
                                            float font_size, void** out_font);
  textra_backend_font_api_t font_callbacks;
  textra_status_t(TEXTRA_CALL* font_data)(void* userdata, void* typeface,
                                          const void** out_data);
  textra_status_t(TEXTRA_CALL* font_data_size)(void* userdata, void* typeface,
                                               uint64_t* out_size);
  textra_status_t(TEXTRA_CALL* font_index)(void* userdata, void* typeface,
                                           int32_t* out_index);
  textra_status_t(TEXTRA_CALL* unichar_to_glyph)(void* userdata, void* typeface,
                                                 uint32_t codepoint,
                                                 uint32_t variation_selector,
                                                 uint16_t* out_glyph);
  textra_status_t(TEXTRA_CALL* unichars_to_glyphs)(void* userdata,
                                                   void* typeface,
                                                   const uint32_t* codepoints,
                                                   uint32_t count,
                                                   uint16_t* out_glyphs);
  textra_status_t(TEXTRA_CALL* units_per_em)(void* userdata, void* typeface,
                                             uint32_t* out_units);
  textra_status_t(TEXTRA_CALL* font_style)(void* userdata, void* typeface,
                                           textra_font_style_t* out_style);
  textra_status_t(TEXTRA_CALL* get_native_font)(void* userdata, void* typeface,
                                                const void** out_native_font);
  /* Optional table-access pair. Missing callbacks, a failed supports query or a
   * zero result select the existing whole-font path. Shorter tables may omit
   * this pair. font_data/font_data_size may be NULL for a table-only provider.
   * Both callbacks are synchronous; they must not throw. */
  textra_status_t(TEXTRA_CALL* supports_table_access)(void* userdata,
                                                      void* typeface,
                                                      textra_bool_t* supported);
  /* tag is a big-endian OpenType tag (matching hb_tag_t). If data is NULL,
   * return the full table size in bytes_read, ignoring offset/length.
   * Otherwise copy at most length bytes at offset and return the copied count.
   * Missing tables/out-of-range offsets return OK with zero bytes_read.
   * The caller owns data; do not retain it. On failure the result is ignored.
   * Providers must never write beyond length, including on failure. */
  textra_status_t(TEXTRA_CALL* get_table_data)(void* userdata, void* typeface,
                                               uint32_t tag, uint64_t offset,
                                               uint64_t length, void* data,
                                               uint64_t* bytes_read);
  /* Optional identity for platform tokens accepted by
   * textra_font_manager_get_font_from_native. These callbacks receive tokens,
   * not provider typeface objects. Native backends export the token through
   * get_native_font (or use the provider object when that callback is absent).
   * Tokens are always provider-native objects, never Textra handle pointers.
   * Hashes must be stable and independent of a manager instance. Equal tokens
   * must have the same hash; collisions still require equality comparison.
   * NULL hash disables filtering; NULL equal uses pointer identity. */
  textra_bool_t(TEXTRA_CALL* equal)(void* userdata, const void* first,
                                    const void* second);
  uint64_t(TEXTRA_CALL* hash)(void* userdata, const void* token);
} textra_backend_typeface_api_t;

/* A C callback resource retained by styles and shaping results. The callback
 * table is copied into this record. Only ref/unref may change its lifetime;
 * provider callbacks, native objects and userdata remain stable while
 * referenced.
 */

TEXTRA_EXTERN_C_BEGIN
TEXTRA_API void TEXTRA_CALL textra_typeface_ref(textra_typeface_t* face);
TEXTRA_API void TEXTRA_CALL textra_typeface_unref(textra_typeface_t* face);
TEXTRA_API const void* TEXTRA_CALL
textra_typeface_get_font_data(const textra_typeface_t* face);
TEXTRA_API size_t TEXTRA_CALL
textra_typeface_get_font_data_size(const textra_typeface_t* face);
TEXTRA_API textra_bool_t TEXTRA_CALL
textra_typeface_supports_table_access(const textra_typeface_t* face);
TEXTRA_API size_t TEXTRA_CALL
textra_typeface_get_table_data(const textra_typeface_t* face, uint32_t tag,
                               size_t offset, size_t length, void* data);
TEXTRA_API const void* TEXTRA_CALL
textra_typeface_get_native_font(const textra_typeface_t* face);
TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_TEXTRA_TYPEFACE_H_
