#include <stdio.h>
#include <string.h>

#include "signer.h"
#include "keys.h"

static int b64(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '-' || c == '+' ? 62 : c == '_' || c == '/' ? 63 : -1;
}

Signer fo_signer(const char *token, size_t len, char *kid, size_t kid_size) {
    char header[512];
    size_t n = 0;
    unsigned acc = 0;
    int bits = 0;
    if (kid_size) kid[0] = 0;
    for (size_t i = 0; i < len && token[i] != '.' && b64(token[i]) >= 0 && n + 1 < sizeof(header); i++) {
        acc = ((acc << 6) | (unsigned)b64(token[i])) & 0xffffff;
        if ((bits += 6) >= 8) header[n++] = (char)(acc >> (bits -= 8));
    }
    header[n] = 0;
    const char *p = strstr(header, "\"kid\"");
    if (!p || !(p = strchr(p + 5, '"'))) return SIGNER_UNKNOWN;
    const char *end = strchr(++p, '"');
    if (!end) return SIGNER_UNKNOWN;
    snprintf(kid, kid_size, "%.*s", (int)(end - p), p);
    for (size_t i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++)
        if (!strcmp(kid, KEYS[i].kid)) return (Signer)KEYS[i].signer;
    return SIGNER_UNKNOWN;
}
