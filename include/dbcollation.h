/* Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. */
#ifndef DB_COLLATION_H
#define DB_COLLATION_H
#include <stddef.h>

/* Legacy utf8mb4_unicode_ci primary weights. This primitive does not change
 * a column/index's collation. Persisted keys need explicit versioning before
 * SQL/index callers may adopt it. No locale, heap allocation or global state.
 *
 * Inputs are length-delimited UTF-8 (embedded NUL is supported). Invalid
 * UTF-8 returns -1; no replacement/partial key may be used as a valid key.
 * pad_space compares an exhausted input as virtual U+0020 weights. In keys
 * it removes trailing space weights (including Unicode equivalents).
 * Key bytes are big endian 16-bit weights. Without PAD SPACE, compare bytes
 * lexicographically and length as tie-breaker. With PAD SPACE, canonical keys
 * give equality, but ORDER requires virtual 0x0209 weights past the end:
 * a shorter key is not necessarily smaller (TAB sorts below space).
 * Fixed-width index keys must pad with 0x0209, never zero bytes.
 * key returns 0 on success, 1 for insufficient output capacity, -1 for
 * invalid input/arguments/overflow. needed receives the full key length on
 * 0/1; dst=NULL, capacity=0 is a sizing request. Partial output on 1 is only
 * a prefix and must not enforce uniqueness or claim full ordering.
 * cmp returns 0 on success and -1 on invalid input, writes -1/0/1 to result.
 */
int Tcollation_uca400_key(const void *text, size_t length, int pad_space,
                         void *dst, size_t capacity, size_t *needed);
int Tcollation_uca400_cmp(const void *left, size_t left_length,
                         const void *right, size_t right_length,
                         int pad_space, int *result);
/* Binary PAD SPACE, also used by legacy MySQL expression comparison. */
int Tcollation_bin_cmp(const void *left, size_t left_length,
                       const void *right, size_t right_length);
#endif
