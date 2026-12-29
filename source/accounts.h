// Console profiles and their account links, through the system's account service.
#pragma once
#include <stdbool.h>
#include <switch.h>

#include "signer.h"

#define MAX_PROFILES 8

typedef struct {
    AccountUid uid;
    char name[0x21];
    bool linked;
    Signer signer;
    char kid[48];
    int source;   // where this link can be brought back from: 0 nowhere, 1 our copy, 2 linkalho
} Profile;

// Fills `out` and returns how many profiles there are, or -1 with the error in *rc.
// Service names come from our own account copy (`copy` is its su folder) or from a linkalho
// zip; either may be NULL.
int fo_profiles(Profile *out, const char *copy, const char *zip, Result *rc);
// Removes one profile's account link. The profile itself, and its saves, stay.
Result fo_unlink(AccountUid uid, bool *still_linked);
