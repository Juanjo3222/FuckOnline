// Fetches each service's own official installer. Nothing of theirs ships inside this app.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { char tag[32], url[300], sha256[65]; long size; } Asset;

// Finds the file ending in `suffix` in a GitHub or Gitea "latest release" reply.
bool fo_find_asset(const char *json, const char *suffix, Asset *out);
// Unpacks a zip onto the SD card. Refuses paths that would leave it.
int fo_unzip(const char *zip, const char *root);

// SHA-256 of a whole file, as hex. The app and the PC test each provide it.
bool fo_file_sha256(const char *path, char out[65]);

// Both return false and leave an explanation in `err`.
bool fo_install_pando(const char *root, char *version, size_t vsize, char *err, size_t esize);
bool fo_install_openpak(const char *root, char *version, size_t vsize, char *err, size_t esize);
