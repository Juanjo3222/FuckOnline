// Commands of nn::account::baas::IAdministrator, as listed on switchbrew.org/wiki/Account_services.
#include <stdio.h>
#include <sys/stat.h>
#include <string.h>

#include "accounts.h"
#include "linkzip.h"

static Result administrator(AccountUid uid, Service *out) {
    return serviceDispatchIn(accountGetServiceSession(), 250, uid, .out_num_objects = 1, .out_objects = out);
}

static Result linked(Service *adm, bool *out) {
    u8 v = 0;
    Result rc = serviceDispatchOut(adm, 250, v);   // IsLinkedWithNintendoAccount
    *out = R_SUCCEEDED(rc) && v;
    return rc;
}

#define LOG "sdmc:/switch/fuckonline/profiles.log"   // result codes only, no names or ids

// The console will not hand out its cached token, so the service is read from the backup,
// by the account id the console reports (command 120, as linkalho uses it).
static void identify(Service *adm, Profile *p, const char *copy, const char *zip, FILE *log) {
    u64 nas = 0;
    Result rc = serviceDispatchOut(adm, 120, nas);   // GetNintendoAccountId
    int found = LINK_MISSING;
    if (R_SUCCEEDED(rc) && copy) {
        char path[256], head[512];
        snprintf(path, sizeof(path), "%s/nas/%016lx_id.token", copy, nas);
        FILE *f = fopen(path, "rb");
        if (f) {
            size_t n = fread(head, 1, sizeof(head), f);
            fclose(f);
            p->signer = fo_signer(head, n, p->kid, sizeof(p->kid));
            memset(head, 0, sizeof(head));
            found = LINK_FOUND;
            p->source = 1;
        }
    }
    if (R_SUCCEEDED(rc) && zip && found != LINK_FOUND)
    {
        found = fo_link_lookup(zip, nas, &p->signer, p->kid, sizeof(p->kid));
        if (found == LINK_FOUND) p->source = 2;
    }
    if (log) fprintf(log, "  account id rc=0x%x lookup=%d signer=%d\n", rc, found, p->signer);
}

int fo_profiles(Profile *out, const char *copy, const char *zip, Result *rc) {
    AccountUid uids[MAX_PROFILES];
    s32 count = 0;
    *rc = accountInitialize(AccountServiceType_Administrator);
    if (R_FAILED(*rc)) return -1;
    *rc = accountListAllUsers(uids, MAX_PROFILES, &count);
    if (R_FAILED(*rc)) {
        accountExit();
        return -1;
    }
    mkdir("sdmc:/switch/fuckonline", 0777);
    FILE *log = fopen(LOG, "w");
    for (int i = 0; i < count; i++) {
        Profile *p = &out[i];
        memset(p, 0, sizeof(*p));
        p->uid = uids[i];
        strcpy(p->name, "?");
        AccountProfile profile;
        AccountProfileBase base;
        if (R_SUCCEEDED(accountGetProfile(&profile, uids[i]))) {
            if (R_SUCCEEDED(accountProfileGet(&profile, NULL, &base))) {
                memcpy(p->name, base.nickname, 0x20);
                p->name[0x20] = 0;
            }
            accountProfileClose(&profile);
        }
        Service adm;
        Result open = administrator(uids[i], &adm);
        if (R_SUCCEEDED(open)) {
            Result check = linked(&adm, &p->linked);
            if (log) fprintf(log, "profile %d linked=%d rc=0x%x\n", i, p->linked, check);
            if (p->linked) identify(&adm, p, copy, zip, log);
            serviceClose(&adm);
        } else if (log) {
            fprintf(log, "profile %d open rc=0x%x\n", i, open);
        }
    }
    if (log) fclose(log);
    fsdevCommitDevice("sdmc");
    accountExit();
    return count;
}

Result fo_unlink(AccountUid uid, bool *still_linked) {
    *still_linked = true;
    Result rc = accountInitialize(AccountServiceType_Administrator);
    if (R_FAILED(rc)) return rc;
    Service adm;
    rc = administrator(uid, &adm);
    if (R_SUCCEEDED(rc)) {
        rc = serviceDispatch(&adm, 203);   // DeleteRegistrationInfoLocally
        if (R_SUCCEEDED(rc) && R_FAILED(linked(&adm, still_linked))) *still_linked = false;
        serviceClose(&adm);
    }
    accountExit();
    return rc;
}
