// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_TEXTRA_VALUE_H_
#define PUBLIC_TEXTRA_TEXTRA_VALUE_H_

#include <textra/textra_common.h>

typedef uint32_t textra_value_type_t;
#define TEXTRA_VALUE_NULL ((textra_value_type_t)0)
#define TEXTRA_VALUE_BOOL ((textra_value_type_t)1)
#define TEXTRA_VALUE_INT64 ((textra_value_type_t)2)
#define TEXTRA_VALUE_DOUBLE ((textra_value_type_t)3)
#define TEXTRA_VALUE_STRING ((textra_value_type_t)4)
#define TEXTRA_VALUE_ARRAY ((textra_value_type_t)5)
#define TEXTRA_VALUE_MAP ((textra_value_type_t)6)
#define TEXTRA_VALUE_INTPTR ((textra_value_type_t)7)

typedef struct textra_value textra_value_t;
typedef struct textra_value_entry textra_value_entry_t;

/* Frozen 16-byte input record, passed by value. Zero initialization gives
 * TEXTRA_VALUE_NULL. Read only the data member selected by type. Size is zero
 * for scalars, a UTF-8 byte count for strings, or an element count for arrays
 * and maps. A zero count permits a NULL data pointer.
 *
 * Constructors borrow all storage, including nested arrays, keys and strings.
 * Keep it valid and unchanged for the call. Copying a value copies the view.
 * Consumers validate property types and copy any data they retain. */
struct textra_value {
  textra_value_type_t type;
  uint32_t size;
  union {
    textra_bool_t boolean;
    int64_t integer;
    double number;
    const char* string;
    const textra_value_t* array;
    const textra_value_entry_t* map;
    intptr_t intptr;
  } data;
};

/* Frozen map entry. Keys are unique within a map by exact byte comparison.
 * Keys and strings may contain embedded NULs and need no terminator. */
struct textra_value_entry {
  const char* key;
  uint32_t key_size;
  textra_value_t value;
};

/* Literal keys only. For dynamic keys use {key, byte_count, value}. */
#define TEXTRA_VALUE_ENTRY(key_literal, v) \
  { "" key_literal, sizeof("" key_literal) - 1, (v) }

static inline textra_value_t textra_value_null(void) {
  textra_value_t result = {TEXTRA_VALUE_NULL, 0, {0}};
  return result;
}

static inline textra_value_t textra_value_bool(textra_bool_t value) {
  textra_value_t result = {TEXTRA_VALUE_BOOL, 0, {value}};
  return result;
}

static inline textra_value_t textra_value_int64(int64_t value) {
  textra_value_t result = {TEXTRA_VALUE_INT64, 0, {0}};
  result.data.integer = value;
  return result;
}

static inline textra_value_t textra_value_double(double value) {
  textra_value_t result = {TEXTRA_VALUE_DOUBLE, 0, {0}};
  result.data.number = value;
  return result;
}

static inline textra_value_t textra_value_string(const char* utf8,
                                                 uint32_t byte_count) {
  textra_value_t result = {TEXTRA_VALUE_STRING, byte_count, {0}};
  result.data.string = utf8;  // NOLINT(build/include_what_you_use)
  return result;
}

static inline textra_value_t textra_value_array(const textra_value_t* values,
                                                uint32_t count) {
  textra_value_t result = {TEXTRA_VALUE_ARRAY, count, {0}};
  result.data.array = values;
  return result;
}

static inline textra_value_t textra_value_map(
    const textra_value_entry_t* entries, uint32_t count) {
  textra_value_t result = {TEXTRA_VALUE_MAP, count, {0}};
  result.data.map = entries;
  return result;
}

/* Pass an opaque pointer through as an integer. The caller owns the pointee
 * and keeps it alive for as long as the receiver uses it. */
static inline textra_value_t textra_value_intptr(intptr_t value) {
  textra_value_t result = {TEXTRA_VALUE_INTPTR, 0, {0}};
  result.data.intptr = value;
  return result;
}

#endif  // PUBLIC_TEXTRA_TEXTRA_VALUE_H_
