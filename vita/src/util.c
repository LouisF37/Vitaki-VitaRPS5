#include <stdio.h>
#include <chiaki/base64.h>
#include <psp2/message_dialog.h>
#include "util.h"
#include <string.h>

void parse_b64(const char *val, uint8_t *dest, size_t len) {
  chiaki_base64_decode(val, get_base64_size(len), dest, &len);
}

void parse_mac(const char *mac_str, uint8_t *mac_dest) {
  // Given a string of length 12, e.g. DEADBEEF0000, convert to 6 ints
  for (int j = 0; j < 6; j++) {
    char digit[3];
    digit[0] = mac_str[2 * j];
    digit[1] = mac_str[2 * j + 1];
    digit[2] = 0;

    mac_dest[j] = strtol(digit, NULL, 16);
  }
}

// void parse_b64(const char* val, uint8_t* dest, size_t len) {
//   for (size_t i=0; i < len; i++) {
//     sscanf(val+(i*2), "%02hhx", &(dest[i]));
//   }
// }

size_t get_base64_size(size_t in) {
  // calculate base64 buffer size after encode
  return ((4 * in / 3) + 3) & ~3;
}

// Message dialog
/*
  VitaGL
  Copyright (C) 2020-2024, Rinnegatamante
  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.
  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.
  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/
