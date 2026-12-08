// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef PUBLIC_TEXTRA_TEXTRA_FONT_MANAGER_H_
#define PUBLIC_TEXTRA_TEXTRA_FONT_MANAGER_H_

#include <textra/textra_typeface.h>

/* Each callback corresponds to one FontManager method. Inputs are borrowed
 * for the synchronous call. Successful font callbacks transfer one owned
 * provider typeface to the engine; NULL means no match. Callbacks return their
 * status directly. */
typedef struct textra_backend_font_manager_api {
  uint32_t struct_size;
  uint32_t version;
  void(TEXTRA_CALL* destroy)(void* userdata, void* manager);
  textra_status_t(TEXTRA_CALL* count_families)(void* userdata, void* manager,
                                               int32_t* out_count);
  textra_status_t(TEXTRA_CALL* match_family_style)(
      void* userdata, void* manager, const char* family,
      const textra_font_style_t* style, void** out_typeface);
  textra_status_t(TEXTRA_CALL* match_generic_family)(
      void* userdata, void* manager, const char* family,
      const textra_font_style_t* style, void** out_typeface);
  textra_status_t(TEXTRA_CALL* match_family_style_literal)(
      void* userdata, void* manager, const char* family,
      const textra_font_style_t* style, void** out_typeface);
  textra_status_t(TEXTRA_CALL* match_family_style_character)(
      void* userdata, void* manager, const char* family,
      const textra_font_style_t* style, const char* const* languages,
      uint32_t language_count, uint32_t character, void** out_typeface);
  textra_status_t(TEXTRA_CALL* make_from_file)(void* userdata, void* manager,
                                               const char* path,
                                               int32_t collection_index,
                                               void** out_typeface);
  textra_status_t(TEXTRA_CALL* legacy_make_typeface)(
      void* userdata, void* manager, const char* family,
      const textra_font_style_t* style, void** out_typeface);
  textra_status_t(TEXTRA_CALL* legacy_make_typeface_literal)(
      void* userdata, void* manager, const char* family,
      const textra_font_style_t* style, void** out_typeface);
  textra_status_t(TEXTRA_CALL* create_typeface_from_native_font)(
      void* userdata, void* manager, const void* native_font,
      void** out_typeface);
  textra_status_t(TEXTRA_CALL* get_native_font)(void* userdata, void* manager,
                                                void* typeface,
                                                const void** out_native_font);
} textra_backend_font_manager_api_t;

/* C provider record, uniquely owned by its FontmgrCollection. Typefaces
 * and fonts own their native resources independently of this record.
 * Operations on the same Textra record must be serialized by its caller.
 * Textra does not synchronize the record or dispatch callbacks in parallel.
 * If separate records share a native_manager, the provider is responsible
 * for its concurrency and synchronization. */

TEXTRA_EXTERN_C_BEGIN
/* Allocates one owned C record and copies both callback tables. Success adopts
 * native_manager; failure leaves the native resource with the caller. */
TEXTRA_API textra_font_manager_t* TEXTRA_CALL
textra_font_manager_create_callback_resource(
    const textra_backend_font_manager_api_t* callbacks,
    const textra_backend_typeface_api_t* typeface_callbacks, void* userdata,
    void* native_manager, textra_rendering_backend_t backend);
TEXTRA_API void TEXTRA_CALL
textra_font_manager_destroy(textra_font_manager_t* manager);

/* Resolves a provider-native font token to a font.
 * Reuses the manager's bounded cache before importing a new typeface. The
 * provider's get_native_font callback supplies the retained face's token for
 * subsequent lookups. The typeface callbacks define token equality and hash;
 * tokens returned by get_native_font must agree with the typeface's
 * get_native_font token. Without these optional callbacks, lookup uses pointer
 * identity. Returns one owned reference to an immutable measurement font, with
 * neutral drawing scale. Synthesis is resolved in Paint separately when
 * drawing.
 */
TEXTRA_API textra_font_t* TEXTRA_CALL textra_font_manager_get_font_from_native(
    textra_font_manager_t* manager, const void* native_font, float font_size);

/* Borrows a provider-native token (CTFontRef, SkTypeface*, skity_typeface,
 * or the custom provider equivalent) and returns one owned typeface reference.
 * Never pass a textra_typeface_t handle as this token. The provider imports
 * the token synchronously and retains the underlying resource as needed. */
TEXTRA_API textra_typeface_t* TEXTRA_CALL
textra_font_manager_get_typeface_from_native(textra_font_manager_t* manager,
                                             const void* native_font);

/* Adopts one provider typeface into a C typeface reference. Native provider
 * failures release any returned object. Faces own their native resources;
 * their callback context must remain valid independently of this manager. */
TEXTRA_API textra_typeface_t* TEXTRA_CALL
textra_font_manager_adopt_typeface(const textra_font_manager_t* manager,
                                   void* native_font, textra_status_t status);
/* Borrows the face and exports its provider-native token. The token remains
 * valid while the face is alive. Never returns a Textra handle as a token. */
TEXTRA_API const void* TEXTRA_CALL textra_font_manager_get_native_font(
    textra_font_manager_t* manager, textra_typeface_t* face);
TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_TEXTRA_FONT_MANAGER_H_
