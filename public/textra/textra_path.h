// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef PUBLIC_TEXTRA_TEXTRA_PATH_H_
#define PUBLIC_TEXTRA_TEXTRA_PATH_H_

#include <textra/textra_types.h>

/* Fixed-width path kind values, matching the existing C ABI. */
typedef uint32_t textra_path_kind_t;
#define TEXTRA_PATH_KIND_LINES ((textra_path_kind_t)0)
#define TEXTRA_PATH_KIND_ARC ((textra_path_kind_t)1)
#define TEXTRA_PATH_KIND_BEZIER ((textra_path_kind_t)2)
#define TEXTRA_PATH_KIND_MOVE_TO ((textra_path_kind_t)3)
#define TEXTRA_PATH_KIND_MULTI_PATH ((textra_path_kind_t)4)

/* Frozen ABI 1.0 record, including the element stride of children.
 * struct_size identifies this fixed layout; do not append members.
 * Arc paths use start/mid/end points plus radius. All nodes and point arrays
 * are call-borrowed. */
typedef struct textra_path {
  uint32_t struct_size;
  textra_path_kind_t kind;
  const textra_point_t* points;
  uint32_t point_count;
  float radius;
  const struct textra_path* children;
  uint32_t child_count;
} textra_path_t;
#endif  // PUBLIC_TEXTRA_TEXTRA_PATH_H_
