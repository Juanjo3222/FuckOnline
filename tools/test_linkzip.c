// Usage: test_linkzip backup.zip account-id-hex...   prints the signer of each link
#include <stdio.h>
#include <stdlib.h>
#include "linkzip.h"
int main(int argc, char **argv) {
    for (int a = 2; a < argc; a++) {
        Signer s;
        char kid[48];
        int r = fo_link_lookup(argv[1], strtoull(argv[a], NULL, 16), &s, kid, sizeof(kid));
        printf("link %d: found=%d signer=%d kid=%.8s\n", a - 1, r, s, kid);
    }
}
