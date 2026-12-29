// linkalho keeps each link's token in nas/<account id as 16 hex digits>_id.token.
// Only the key id in the token's header is read.
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <minizip/unzip.h>

#include "linkzip.h"

int fo_link_lookup(const char *zip_path, uint64_t nas_id, Signer *signer, char *kid, size_t kid_size) {
    char name[512], wanted[64];
    *signer = SIGNER_UNKNOWN;
    if (kid_size) kid[0] = 0;
    unzFile zip = unzOpen(zip_path);
    if (!zip) return LINK_NO_ZIP;
    snprintf(wanted, sizeof(wanted), "nas/%016llx_id.token", (unsigned long long)nas_id);
    int result = LINK_MISSING;
    for (int rc = unzGoToFirstFile(zip); rc == UNZ_OK; rc = unzGoToNextFile(zip)) {
        if (unzGetCurrentFileInfo(zip, NULL, name, sizeof(name) - 1, NULL, 0, NULL, 0) != UNZ_OK) break;
        name[sizeof(name) - 1] = 0;
        const char *p = strstr(name, "nas/");
        if (!p || strcasecmp(p, wanted) || unzOpenCurrentFile(zip) != UNZ_OK) continue;
        char head[512];
        int n = unzReadCurrentFile(zip, head, sizeof(head));
        unzCloseCurrentFile(zip);
        if (n > 0) {
            *signer = fo_signer(head, (size_t)n, kid, kid_size);
            result = LINK_FOUND;
        }
        memset(head, 0, sizeof(head));
        break;
    }
    unzClose(zip);
    return result;
}
