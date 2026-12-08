// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef SRC_CAPI_TEXTRA_GRADIENT_INTERNAL_H_
#define SRC_CAPI_TEXTRA_GRADIENT_INTERNAL_H_

#include <textra/textra_gradient.h>

TEXTRA_EXTERN_C_BEGIN
textra_status_t CloneResolvedGradient(const textra_resolved_gradient_t* source,
                                      textra_resolved_gradient_t** out);
TEXTRA_EXTERN_C_END
#endif  // SRC_CAPI_TEXTRA_GRADIENT_INTERNAL_H_
