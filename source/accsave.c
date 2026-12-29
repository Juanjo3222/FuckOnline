// The same steps linkalho takes: stop BCAT, account and olsc, then mount 8000000000000010.
#include "acccopy.h"
#include "accsave.h"

#define SAVE "account:/su"

static bool open_save(Result *rc) {
    *rc = pmshellInitialize();
    if (R_FAILED(*rc)) return false;
    pmshellTerminateProgram(0x010000000000000CULL);             // BCAT
    *rc = pmshellTerminateProgram(0x010000000000001EULL);       // account
    pmshellTerminateProgram(0x010000000000003EULL);             // olsc
    pmshellExit();
    if (R_FAILED(*rc)) return false;
    FsFileSystem fs;
    *rc = fsOpen_SystemSaveData(&fs, FsSaveDataSpaceId_System, 0x8000000000000010ULL, (AccountUid){0});
    if (R_FAILED(*rc)) return false;
    if (fsdevMountDevice("account", fs) < 0) {
        fsFsClose(&fs);
        return false;
    }
    return true;
}

int fo_accsave_backup(const char *root, const char *stamp, Result *rc) {
    if (!open_save(rc)) return -1;
    int n = fo_acc_backup(SAVE, root, stamp);
    fsdevUnmountDevice("account");   // nothing was written to the save
    fsdevCommitDevice("sdmc");
    return n;
}

bool fo_accsave_restore(const char *root, int n, const char *stamp, int *written, Result *rc) {
    *written = 0;
    if (!open_save(rc)) return false;
    bool ok = fo_acc_backup(SAVE, root, stamp) > 0 && fo_acc_restore(root, n, SAVE, written);
    // Unmounting without a commit throws every change away.
    if (ok) {
        *rc = fsdevCommitDevice("account");
        ok = R_SUCCEEDED(*rc);
    }
    fsdevUnmountDevice("account");
    fsdevCommitDevice("sdmc");
    return ok;
}
