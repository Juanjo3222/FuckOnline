// Which service signed an account token. Plain C, tested on a PC.
#pragma once
#include <stddef.h>

typedef enum { SIGNER_UNKNOWN, SIGNER_NINTENDO, SIGNER_NEXTENDO, SIGNER_PANDO, SIGNER_OPENPAK } Signer;

// Copies the key id from a token's header into `kid` and says whose it is.
Signer fo_signer(const char *token, size_t len, char *kid, size_t kid_size);
