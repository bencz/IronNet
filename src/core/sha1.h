/*
 * IronNet CLR Interpreter
 * sha1.h - SHA-1 (FIPS 180-4), for the public key tokens of strong names (II.6.2.1.3); not part of the embedding API
 */

#ifndef IRON_CORE_SHA1_H
#define IRON_CORE_SHA1_H

#include "iron/types.h"

#define IRON_SHA1_DIGEST_SIZE 20u

/* Writes the SHA-1 digest of the size bytes at data to digest. */
void iron_sha1(const iron_u8 *data, iron_size size, iron_u8 digest[IRON_SHA1_DIGEST_SIZE]);

#endif /* IRON_CORE_SHA1_H */
