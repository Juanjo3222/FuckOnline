// Reads which service signed an account link from a linkalho backup.
#pragma once
#include <stdint.h>

#include "signer.h"

enum { LINK_NO_ZIP = -1, LINK_MISSING = 0, LINK_FOUND = 1 };

// Looks up the token of one linked account id. Nothing is written to disk.
int fo_link_lookup(const char *zip_path, uint64_t nas_id, Signer *signer, char *kid, size_t kid_size);
