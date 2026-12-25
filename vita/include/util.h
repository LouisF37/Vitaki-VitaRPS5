#pragma once

#include <inttypes.h>
#include <sys/types.h>

void parse_b64(const char *val, uint8_t *dest, size_t len);

void parse_mac(const char *mac_str, uint8_t *mac_dest);

size_t get_base64_size(size_t in);
