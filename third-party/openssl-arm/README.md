# OpenSSL's ARMv7 NEON code for AES and GHASH

Taken from OpenSSL 3.0.15 (commit c523121f902f) and used by "Light reception" (`lib/src/gkcrypt_neon.c`).
The OpenSSL of the VitaSDK is built without assembly, so its AES and its GHASH run in plain C.

| File | Made with | What was changed |
|---|---|---|
| `ghash-armv4.S` | `perl crypto/modes/asm/ghash-armv4.pl linux32 out.S` | the 4-bit table version is cut out, the licence lines added |
| `bsaes-armv7.S` | `perl crypto/aes/asm/bsaes-armv7.pl linux32 out.S` | only the encryption of 8 blocks and the key conversion are kept |
| `arm_arch.h` | copy of `crypto/arm_arch.h` | nothing |

The instructions that are kept are unchanged. The files are not compiled on their own:
`lib/src/gkcrypt_neon_asm.S` includes them, gives their public names a prefix of ours (libcrypto has the
same ones) and adds the two entry points we need. `./tools/arm_tests.sh` checks the result against OpenSSL.

Licence: Apache License 2.0 (`LICENSE.txt`), compatible with VitaPlay's AGPL-3.0.
