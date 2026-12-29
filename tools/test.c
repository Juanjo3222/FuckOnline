// Host test: builds a fake SD card and runs the real removal logic on it.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "core.h"
#include "signer.h"
#include "acccopy.h"

#define R "/tmp/fo-test-sd"
static void put(const char *rel, const char *text) {
    char p[1024], cmd[1200];
    snprintf(p, sizeof(p), R "/%s", rel);
    snprintf(cmd, sizeof(cmd), "mkdir -p \"$(dirname '%s')\"", p);
    assert(!system(cmd));
    FILE *f = fopen(p, "wb"); assert(f); fputs(text, f); fclose(f);
}
static bool is(const char *rel, const char *text) {
    char p[1024], b[4096] = {0};
    snprintf(p, sizeof(p), R "/%s", rel);
    FILE *f = fopen(p, "rb"); if (!f) return false;
    size_t n = fread(b, 1, sizeof(b) - 1, f); b[n] = 0; fclose(f);
    return !text || !strcmp(b, text);
}

#define CA "atmosphere/exefs_patches/disable_ca_verification/095E912CCC7E37448437DAE6BDD5702D6CC9AAE9.ips"
#define NX "atmosphere/exefs_patches/s3certbypass/28C4287AEE36F7499DA60F3E68B54C70DA382D75.ips"
#define OP "atmosphere/exefs_patches/openpak_mcd_key/13F573E3017996E41E3018A128EA694400000000000000000000000000000000.ips"
#define MINE "atmosphere/exefs_patches/my_mod/x.ips"
#define HOSTS "atmosphere/hosts/emummc.txt"
#define PKG "atmosphere/package3-openpak"
#define HK "bootloader/hekate_ipl.ini"
#define HK_ORIG "[CFW]\npkg3=atmosphere/package3\n\n# OpenPak start\n[OpenPak]\npkg3=atmosphere/package3-openpak\n# OpenPak end\n"

static Plan plan;

int main(void) {
    FoResult r;
    assert(!system("rm -rf " R " && mkdir -p " R));
    put(MINE, "mine");
    assert(fo_detect(R) == 0);
    fo_plan(R, SVC_ALL, &plan);
    assert(plan.count == 0);

    put(CA, "ca"); put(NX, "nx"); put(OP, "op"); put(PKG, "pkg"); put(HK, HK_ORIG);
    put(HOSTS, "127.0.0.1 x\n51.178.29.194 *.nintendo.net\n");
    put("atmosphere/exefs_patches/Nextendo Country ES/a.ips", "f");
    assert(fo_detect(R) == (SVC_NEXTENDO | SVC_OPENPAK));

    // Removing one keeps the shared file and the other service.
    fo_plan(R, SVC_NEXTENDO, &plan);
    assert(fo_apply(R, &plan, &r) == 1 && !r.failed);
    assert(!is(NX, NULL) && is(CA, "ca") && is(OP, "op") && is(PKG, "pkg") && is(MINE, "mine"));
    assert(is(HOSTS, NULL) && !is(HOSTS, "127.0.0.1 x\n51.178.29.194 *.nintendo.net\n"));
    assert(fo_detect(R) == SVC_OPENPAK);

    assert(fo_restore_last(R, &r) == 1 && !r.failed);
    assert(is(NX, "nx") && is(HOSTS, "127.0.0.1 x\n51.178.29.194 *.nintendo.net\n"));

    // Back to normal: hekate loses only OpenPak's block.
    fo_plan(R, SVC_ALL, &plan);
    assert(fo_apply(R, &plan, &r) == 2 && !r.failed);
    assert(!is(CA, NULL) && !is(OP, NULL) && !is(PKG, NULL) && is(MINE, "mine"));
    assert(is(HK, "[CFW]\npkg3=atmosphere/package3\n\n"));
    assert(fo_detect(R) == 0);
    assert(fo_restore_last(R, &r) == 2 && !r.failed);
    assert(is(CA, "ca") && is(PKG, "pkg") && is(HK, HK_ORIG));

    // Entries OpenPak repointed go back to Atmosphere, only when its package matches.
    assert(!system("rm -rf " R " && mkdir -p " R));
    const char *pointed = "[CFW]\r\npkg3=atmosphere/package3-openpak\r\nkip1patch=openpak_ksp\r\nemummcforce=1\r\n"
                          "[B]\nfss0=/atmosphere/package3-openpak\nkip1patch=nosigchk,openpak_ksp\n# pkg3=atmosphere/package3-openpak\n";
    const char *clean = "[CFW]\r\npkg3=atmosphere/package3\r\nemummcforce=1\r\n"
                        "[B]\nfss0=atmosphere/package3\nkip1patch=nosigchk\n# pkg3=atmosphere/package3-openpak\n";
    put(HK, pointed); put("bootloader/ini/more.ini", "[x]\npkg3=atmosphere/package3-openpak\n");
    put(PKG, "PK31-1.12"); put("atmosphere/package3", "PK31-1.11");
    fo_plan(R, SVC_OPENPAK, &plan);
    assert(plan.package_kept && plan.count == 0 && fo_detect(R) == SVC_OPENPAK);
    put("atmosphere/package3", "PK31-1.12");
    fo_plan(R, SVC_OPENPAK, &plan);
    assert(!plan.package_kept);
    fo_apply(R, &plan, &r);
    assert(!r.failed && is(HK, clean) && !is(PKG, NULL));
    assert(is("bootloader/ini/more.ini", "[x]\npkg3=atmosphere/package3\n"));
    assert(fo_detect(R) == 0);
    fo_restore_last(R, &r);
    assert(!r.failed && is(HK, pointed) && is(PKG, "PK31-1.12"));

    // Some other server in hosts is noticed; a plain block list is not.
    assert(!system("rm -rf " R " && mkdir -p " R));
    put(HOSTS, "127.0.0.1 *.nintendo.net\n");
    assert(fo_detect(R) == 0);
    put(HOSTS, "1.2.3.4 *.nintendo.net\n");
    assert(fo_detect(R) == SVC_UNKNOWN);

    // Restore never overwrites a hosts file edited afterwards.
    fo_plan(R, SVC_ALL, &plan);
    fo_apply(R, &plan, &r);
    put(HOSTS, "edited\n");
    fo_restore_last(R, &r);
    assert(r.failed == 1 && is(HOSTS, "edited\n"));

    // Pando shares Nextendo's files; its hosts file tells them apart.
    assert(!system("rm -rf " R " && mkdir -p " R));
    put(NX, "nx");
    assert(fo_detect(R) == SVC_PRELUDE);
    put(HOSTS, "# PANDO PROJECT - Atmosphere DNS-MITM\n38.7.24.63 *.nintendo.net\n# was nextendo\n");
    assert(fo_detect(R) == SVC_PANDO);
    fo_plan(R, SVC_NEXTENDO, &plan);
    assert(plan.count == 0);   // nothing of Pando's goes when asked for Nextendo
    fo_plan(R, SVC_PANDO, &plan);
    fo_apply(R, &plan, &r);
    assert(!r.failed && !is(NX, NULL) && fo_detect(R) == 0);
    fo_restore_last(R, &r);
    assert(!r.failed && is(NX, "nx"));

    // A hosts file shared by two services loses only the one asked for.
    assert(!system("rm -rf " R " && mkdir -p " R));
    const char *mixed = "# NEXTENDO NETWORK\n#openpak-off# 51.178.29.194 *.nintendo.com\n# >>> openpak >>>\n1.2.3.4 *.nintendo.com\n# <<< openpak <<<\n";
    put(HOSTS, mixed);
    fo_plan(R, SVC_OPENPAK, &plan);
    fo_apply(R, &plan, &r);
    assert(is(HOSTS, "# NEXTENDO NETWORK\n51.178.29.194 *.nintendo.com\n"));
    fo_restore_last(R, &r);
    assert(!r.failed && is(HOSTS, mixed));
    fo_plan(R, SVC_NEXTENDO, &plan);
    fo_apply(R, &plan, &r);
    assert(fo_detect(R) == SVC_OPENPAK);
    fo_restore_last(R, &r);
    assert(!r.failed && is(HOSTS, mixed));

    assert(!system("rm -rf " R));
    char kid[48];
    const char *op = "eyJraWQiOiJvcGVucGFrLWJhYXMta2V5LTEiLCJhbGciOiJSUzI1NiJ9.e30.x";
    assert(fo_signer(op, strlen(op), kid, sizeof(kid)) == SIGNER_OPENPAK && !strcmp(kid, "openpak-baas-key-1"));
    assert(fo_signer("garbage", 7, kid, sizeof(kid)) == SIGNER_UNKNOWN && !kid[0]);
    // Account copy and restore on a fake save.
    assert(!system("rm -rf " R " && mkdir -p " R));
#define UID "000102030405060708090a0b0c0d0e0f"
    put("save/registry.dat", "xx\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x0e\x0f yy");
    put("save/registry.dat", "");
    { FILE *f = fopen(R "/save/registry.dat", "wb"); for (int i = 0; i < 40; i++) fputc(i < 16 ? i : 0x77, f); fclose(f); }
    put("save/baas/" UID ".dat", "linked");
    put("save/nas/00aa_id.token", "token");
    put("save/avators/a.jpg", "face");
    assert(fo_acc_backup(R "/nowhere", R "/copies", "x") == -1 && fo_acc_latest(R "/copies", NULL, 0) == 0);
    assert(fo_acc_backup(R "/save", R "/copies", "today") == 2);   // the failed folder is skipped
    char label[64];
    assert(fo_acc_latest(R "/copies", label, sizeof(label)) == 2 && !strcmp(label, "002  today"));
    assert(is("copies/002/su/baas/" UID ".dat", "linked") && is("copies/002/su/avators/a.jpg", "face"));
    put("save/baas/" UID ".dat", "unlinked");
    put("save/avators/a.jpg", "new face");
    put("save/baas/ffffffffffffffffffffffffffffffff.dat", "newer profile");
    put("copies/002/su/baas/eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee.dat", "deleted profile");
    assert(!system("rm " R "/save/nas/00aa_id.token"));
    int written;
    assert(!fo_acc_restore(R "/copies", 1, R "/save", &written));   // incomplete copy
    assert(fo_acc_restore(R "/copies", 2, R "/save", &written) && written == 2);
    assert(is("save/baas/" UID ".dat", "linked") && is("save/nas/00aa_id.token", "token"));
    assert(is("save/avators/a.jpg", "new face") && is("save/baas/ffffffffffffffffffffffffffffffff.dat", "newer profile"));
    assert(!is("save/baas/eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee.dat", NULL));
    assert(!system("rm -rf " R));

    puts("all tests passed");
    return 0;
}
