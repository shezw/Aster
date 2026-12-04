/* Aster | Private interface to the configured digest provider | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CORE_DIGEST_H
#define ASTER_CORE_DIGEST_H
#include <stdbool.h>
#include <stddef.h>
bool aster_digest(unsigned digest_bytes, const unsigned char *data, size_t size, unsigned char out[64]);
#endif
