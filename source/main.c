// FuckOnline: see which online services are on the SD card, take them off, undo.
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <curl/curl.h>

#include <dirent.h>
#include <time.h>

#include "acccopy.h"
#include "accounts.h"
#include "accsave.h"
#include "core.h"
#include "install.h"
#include "ui.h"

#define ROOT "sdmc:"
#define COPIES ROOT "/switch/fuckonline/accounts"
#define REPORT ROOT "/switch/fuckonline/report.txt"   // shown after the restart
#define T(en, spa) (st.es ? (spa) : (en))

static UiState st;
static Plan plan;
static Profile accounts[MAX_PROFILES];

static const char *svc_names(int s) {
    static char out[96];
    out[0] = 0;
    if ((s & SVC_PRELUDE) == SVC_PRELUDE) strcat(out, "Nextendo/Pando ");
    else if (s & SVC_NEXTENDO) strcat(out, "Nextendo ");
    else if (s & SVC_PANDO) strcat(out, "Pando ");
    if (s & SVC_OPENPAK) strcat(out, "OpenPak ");
    if (s & SVC_UNKNOWN) strcat(out, T("unknown-redirect ", "redirección-desconocida "));
    if (!s) strcat(out, T("none", "ninguno"));
    return out;
}

static void result(const char *stamp) {
    st.stamp = stamp;
    st.screen = DONE;
    st.found = fo_detect(ROOT);
}

static void info(void) {
    u64 fw = 0, ams = 0, emu = 0;
    SetSysFirmwareVersion v = {0};
    if (R_SUCCEEDED(setsysInitialize())) {
        setsysGetFirmwareVersion(&v);
        setsysExit();
    }
    if (R_SUCCEEDED(splInitialize())) {
        splGetConfig((SplConfigItem)65000, &ams);
        splGetConfig((SplConfigItem)65007, &emu);
        splExit();
    }
    fw = ams >> 40;
    snprintf(st.message, sizeof(st.message), "Firmware: %s\nAtmosphere: %lu.%lu.%lu\n%s: %s\n%s: %s",
             v.display_version[0] ? v.display_version : "?",
             (fw >> 16) & 0xff, (fw >> 8) & 0xff, fw & 0xff,
             T("Booted from", "Arrancado desde"), emu ? "emuMMC" : "sysMMC",
             T("Online services", "Servicios online"), svc_names(fo_detect(ROOT)));
}

// Atmosphere takes this reboot to its payload, as other homebrew does.
static void reboot(void) {
    fsdevCommitDevice("sdmc");
    Result rc = bpcInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = bpcRebootSystem();
        bpcExit();
    }
    if (R_FAILED(rc)) {
        snprintf(st.message, sizeof(st.message), "%s (0x%x)", T("Could not restart. Do it from the power menu.",
                 "No se pudo reiniciar. Hazlo desde el menu de encendido."), rc);
        result(NULL);
    }
}

// Newest linkalho backup: the only way back from an unlink.
static void find_backup(void) {
    st.backup[0] = 0;
    DIR *d = opendir(ROOT "/switch/linkalho/backups");
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        // The names start with the date, so the greatest is the newest.
        if (l > 4 && !strcmp(e->d_name + l - 4, ".zip") && strncmp(e->d_name, st.backup, sizeof(st.backup) - 1) > 0)
            snprintf(st.backup, sizeof(st.backup), "%.95s", e->d_name);
    }
    closedir(d);
}

static void find_copies(void) {
    st.copy[0] = 0;
    st.copy_number = fo_acc_latest(COPIES, st.copy, sizeof(st.copy));
}

// Left and right on the restore screen walk through the complete copies.
static void other_copy(int step) {
    for (int n = st.copy_number + step; n > 0 && n < 1000; n += step) {
        if (!fo_acc_label(COPIES, n, st.copy, sizeof(st.copy))) continue;
        st.copy_number = n;
        return;
    }
}

static void show_profiles(void) {
    Result rc = 0;
    char zip[160] = "", copy[160] = "";
    int latest = fo_acc_latest(COPIES, NULL, 0);
    if (latest) snprintf(copy, sizeof(copy), COPIES "/%03d/su", latest);
    find_backup();
    if (st.backup[0]) snprintf(zip, sizeof(zip), ROOT "/switch/linkalho/backups/%s", st.backup);
    int n = fo_profiles(accounts, latest ? copy : NULL, st.backup[0] ? zip : NULL, &rc);
    find_copies();
    if (st.copy[0]) snprintf(st.backup, sizeof(st.backup), "FuckOnline %s", st.copy);
    if (n <= 0) {
        snprintf(st.message, sizeof(st.message), "%s (0x%x)", T("Could not read the profiles.", "No se pudieron leer los perfiles."), rc);
        result(NULL);
        return;
    }
    st.profile_count = n;
    st.profile = 0;
    for (int i = 0; i < n; i++) {
        ProfileRow *r = &st.profiles[i];
        memcpy(r->name, accounts[i].name, sizeof(r->name));
        memcpy(r->kid, accounts[i].kid, sizeof(r->kid));
        r->linked = accounts[i].linked;
        r->signer = accounts[i].signer;
        r->source = accounts[i].source;
    }
    st.screen = PROFILES;
}

static void write_report(const char *text) {
    FILE *f = fopen(REPORT, "w");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
    fsdevCommitDevice("sdmc");
}

static void read_report(void) {
    FILE *f = fopen(REPORT, "r");
    if (!f) return;
    size_t n = fread(st.message, 1, sizeof(st.message) - 1, f);
    st.message[n] = 0;
    fclose(f);
    remove(REPORT);
    fsdevCommitDevice("sdmc");
    st.screen = DONE;
    st.stamp = NULL;
}

// The account service is stopped from here on, so this always ends in a restart.
static void accounts_run(bool restore) {
    char stamp[32] = "", text[400];
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm) strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M", tm);
    Result rc = 0;
    write_report(T("The last account operation did not finish.", "La última operación de cuentas no terminó."));
    if (restore) {
        int written = 0, restore_from = st.copy_number;
        bool ok = fo_accsave_restore(COPIES, restore_from, stamp, &written, &rc);
        if (ok) snprintf(text, sizeof(text), "%s\n%d %s", T("Account links restored.", "Vínculos restaurados."), written, T("files", "archivos"));
        else snprintf(text, sizeof(text), "%s (0x%x)\n%s", T("Could not restore.", "No se pudo restaurar."), rc,
                      T("Nothing was changed.", "No se cambió nada."));
    } else {
        int n = fo_accsave_backup(COPIES, stamp, &rc);
        if (n > 0) snprintf(text, sizeof(text), "%s %03d\n%s", T("Accounts copied:", "Cuentas copiadas:"), n,
                            T("Open Profiles to see the services.", "Abre Perfiles para ver los servicios."));
        else snprintf(text, sizeof(text), "%s (0x%x)\n%s", T("Could not copy the accounts.", "No se pudieron copiar las cuentas."), rc,
                      T("Nothing was changed.", "No se cambió nada."));
    }
    write_report(text);
    snprintf(st.message, sizeof(st.message), "%s", text);
    reboot();
}

static void ask_unlink(void) {
    const ProfileRow *p = &st.profiles[st.profile];
    if (!p->linked) return;
    // Only if this very link is in a copy: otherwise there is no way back.
    if (p->source == 1) snprintf(st.backup, sizeof(st.backup), "FuckOnline %s", st.copy);
    else if (p->source == 2) find_backup();
    else {
        snprintf(st.message, sizeof(st.message), "%s\n%s", T("This link is not in any copy yet.", "Este vínculo no está en ninguna copia."),
                 T("Copy the accounts first (X in Profiles).", "Copia antes las cuentas (X en Perfiles)."));
        result(NULL);
        return;
    }
    st.screen = UNLINK;
}

static void unlink_now(void) {
    bool still = true;
    Result rc = fo_unlink(accounts[st.profile].uid, &still);
    if (R_SUCCEEDED(rc) && !still) {
        reboot();
        return;
    }
    snprintf(st.message, sizeof(st.message), "%s (0x%x)\n%s", T("The console did not unlink it.", "La consola no lo desvinculó."), rc,
             T("Restart and check the profile.", "Reinicia y revisa el perfil."));
    result(NULL);
}

static Framebuffer fb;
static FT_Face face;
static uint32_t canvas[UI_W * UI_H];

static void present(void) {
    u32 stride;
    u8 *out = framebufferBegin(&fb, &stride);
    for (int y = 0; y < UI_H; y++) memcpy(out + y * stride, canvas + y * UI_W, UI_W * 4);
    framebufferEnd(&fb);
}

bool fo_file_sha256(const char *path, char out[65]) {
    static u8 buf[64 * 1024];
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    Sha256Context c;
    sha256ContextCreate(&c);
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) sha256ContextUpdate(&c, buf, n);
    bool ok = !ferror(f);
    fclose(f);
    u8 hash[SHA256_HASH_SIZE];
    sha256ContextGetHash(&c, hash);
    for (int i = 0; i < SHA256_HASH_SIZE; i++) snprintf(out + i * 2, 3, "%02x", hash[i]);
    return ok;
}

static void install(void) {
    bool pando = st.cursor == IT_PANDO;
    st.screen = BUSY;
    ui_draw(canvas, face, &st);
    present();
    char version[32] = "", err[200] = "";
    bool ok = false;
    if (R_SUCCEEDED(socketInitializeDefault())) {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        ok = pando ? fo_install_pando(ROOT, version, sizeof(version), err, sizeof(err))
                   : fo_install_openpak(ROOT, version, sizeof(version), err, sizeof(err));
        curl_global_cleanup();
        socketExit();
    } else {
        snprintf(err, sizeof(err), "%s", T("no network", "sin red"));
    }
    fsdevCommitDevice("sdmc");
    if (!ok)
        snprintf(st.message, sizeof(st.message), "%s\n%s", T("Could not download.", "No se pudo descargar."), err);
    else if (pando)
        snprintf(st.message, sizeof(st.message), "Roots Launcher %s\n%s\n%s", version,
                 T("Downloaded to /switch/.", "Descargada en /switch/."),
                 T("Open it from the homebrew menu to finish.", "Ábrela desde el menú homebrew para terminar."));
    else
        snprintf(st.message, sizeof(st.message), "OpenPak %s\n%s\n%s\n%s", version,
                 T("1. Restart and boot hekate's OpenPak entry.", "1. Reinicia y arranca la entrada OpenPak de hekate."),
                 T("2. Install /switch/OpenPak-Switch-Patcher.nsp", "2. Instala /switch/OpenPak-Switch-Patcher.nsp"),
                 T("3. Open it and pick OpenPak.", "3. Ábrelo y elige OpenPak."));
    result(ok ? T("DONE", "HECHO") : NULL);
}

// A switch that is off installs, one at a time.
static bool offer_install(void) {
    static const int bits[] = {SVC_NEXTENDO, SVC_PANDO, SVC_OPENPAK};
    if (st.cursor > IT_OPENPAK || (st.found & bits[st.cursor])) return false;
    int others = st.found & ~bits[st.cursor] & SVC_ALL;
    if (st.cursor == IT_NEXTENDO)
        snprintf(st.message, sizeof(st.message), "%s", T("Nextendo closed: there is nothing to install.", "Nextendo cerró: no hay nada que instalar."));
    else if (others)
        snprintf(st.message, sizeof(st.message), "%s %s\n%s", T("First remove:", "Quita antes:"), svc_names(others),
                 T("Two services at once break each other.", "Dos servicios a la vez se estorban."));
    else {
        st.screen = INSTALL;
        return true;
    }
    result(NULL);
    return true;
}

static void choose(void) {
    FoResult r;
    if (offer_install()) return;
    if (st.cursor == IT_REBOOT) { st.screen = REBOOT; return; }
    if (st.cursor == IT_PROFILES) { show_profiles(); return; }
    if (st.cursor == IT_BACKUP) {
        int n = fo_backup(ROOT, &r);
        fsdevCommitDevice("sdmc");
        if (n < 0) snprintf(st.message, sizeof(st.message), "%s", T("Could not create the backup.", "No se pudo crear la copia."));
        else snprintf(st.message, sizeof(st.message), "%s %03d: %d %s, %d %s", T("Backup", "Copia"), n, r.done,
                      T("files", "archivos"), r.failed, T("errors", "errores"));
        result(n < 0 || r.failed ? NULL : T("SAVED", "GUARDADO"));
    } else if (st.cursor == IT_UNDO) {
        int n = fo_restore_last(ROOT, &r);
        fsdevCommitDevice("sdmc");
        if (n < 0) snprintf(st.message, sizeof(st.message), "%s", T("Nothing to undo.", "No hay nada que deshacer."));
        else snprintf(st.message, sizeof(st.message), "%s %03d\n%d %s, %d %s\n\n%s", T("Restored from", "Restaurado de"), n,
                      r.done, T("files", "archivos"), r.failed, T("errors", "errores"),
                      T("Restart the console now.", "Reinicia la consola ahora."));
        result(n < 0 || r.failed ? NULL : T("RESTORED", "DEVUELTO"));
    } else if (st.cursor == IT_INFO) {
        info();
        result(NULL);
    } else {
        static const int services[] = {SVC_NEXTENDO, SVC_PANDO, SVC_OPENPAK, SVC_ALL};
        fo_plan(ROOT, services[st.cursor], &plan);
        if (plan.count) { st.screen = CONFIRM; st.scroll = 0; return; }
        snprintf(st.message, sizeof(st.message), "%s", T("Nothing to remove here.", "Aquí no hay nada que quitar."));
        result(NULL);
    }
}

static void apply(void) {
    FoResult r;
    int n = fo_apply(ROOT, &plan, &r);
    fsdevCommitDevice("sdmc");
    if (n < 0) snprintf(st.message, sizeof(st.message), "%s", T("Could not create the backup. Nothing changed.",
                                                             "No se pudo crear la copia. No se cambió nada."));
    else snprintf(st.message, sizeof(st.message), "%s %03d: %d %s, %d %s\n\n%s\n%s", T("Backup", "Copia"), n, r.done,
                  T("changes", "cambios"), r.failed, T("errors", "errores"),
                  T("Restart the console now.", "Reinicia la consola ahora."),
                  T("This does not erase anything Nintendo already saw.", "Esto no borra lo que Nintendo ya haya visto."));
    result(n < 0 || r.failed ? NULL : T("CUT", "CORTADO"));
}

// Up and down jump between the switches and the row of buttons.
static void move_cursor(u64 k) {
    int c = st.cursor, row = c >= IT_PROFILES;
    int first = row ? IT_PROFILES : 0, n = row ? 5 : 4;
    if (k & HidNpadButton_AnyRight) c = first + (c - first + 1) % n;
    if (k & HidNpadButton_AnyLeft) c = first + (c - first + n - 1) % n;
    if (k & (HidNpadButton_AnyUp | HidNpadButton_AnyDown))
        c = !row ? c + IT_PROFILES : c - IT_PROFILES > IT_ALL ? IT_ALL : c - IT_PROFILES;
    st.cursor = c;
}

static void act(u64 k) {
    if (st.screen == MENU) {
        move_cursor(k);
        if (k & HidNpadButton_A) choose();
    } else if (st.screen == CONFIRM) {
        if ((k & HidNpadButton_AnyDown) && st.scroll + UI_ROWS < plan.count) st.scroll++;
        if ((k & HidNpadButton_AnyUp) && st.scroll > 0) st.scroll--;
        if (k & HidNpadButton_A) apply();
        else if (k & HidNpadButton_B) st.screen = MENU;
    } else if (st.screen == PROFILES) {
        if (k & HidNpadButton_AnyDown) st.profile = (st.profile + 1) % st.profile_count;
        if (k & HidNpadButton_AnyUp) st.profile = (st.profile + st.profile_count - 1) % st.profile_count;
        if (k & HidNpadButton_A) ask_unlink();
        else if (k & HidNpadButton_X) st.screen = ACC_COPY;
        else if ((k & HidNpadButton_Minus) && st.copy[0]) st.screen = ACC_RESTORE;
        else if (k & HidNpadButton_B) st.screen = MENU;
    } else if (st.screen == ACC_COPY) {
        if (k & HidNpadButton_A) accounts_run(false);
        else if (k & HidNpadButton_B) st.screen = PROFILES;
    } else if (st.screen == ACC_RESTORE) {
        if (k & HidNpadButton_AnyLeft) other_copy(-1);
        if (k & HidNpadButton_AnyRight) other_copy(1);
        if (k & HidNpadButton_X) accounts_run(true);
        else if (k & HidNpadButton_B) st.screen = PROFILES;
    } else if (st.screen == UNLINK) {
        // Not A: the button that opened this screen must not confirm it.
        if (k & HidNpadButton_X) unlink_now();
        else if (k & HidNpadButton_B) st.screen = PROFILES;
    } else if (st.screen == INSTALL) {
        if (k & HidNpadButton_X) install();
        else if (k & HidNpadButton_B) st.screen = MENU;
    } else if (st.screen == REBOOT) {
        if (k & HidNpadButton_A) reboot();
        else if (k & HidNpadButton_B) st.screen = MENU;
    } else if (k & HidNpadButton_X) {
        st.screen = REBOOT;
    } else if (k & HidNpadButton_B) {
        st.screen = MENU;
    }
}

int main(void) {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    hidInitializeTouchScreen();

    u64 code = 0;
    SetLanguage lang = SetLanguage_ENUS;
    if (R_SUCCEEDED(setInitialize())) {
        if (R_SUCCEEDED(setGetSystemLanguage(&code))) setMakeLanguage(code, &lang);
        setExit();
    }
    st.es = lang == SetLanguage_ES || lang == SetLanguage_ES419;
    st.plan = &plan;
    st.found = fo_detect(ROOT);
    read_report();

    // The console's own font, so nothing has to be shipped with the app.
    PlFontData font;
    FT_Library ft;
    if (R_FAILED(plInitialize(PlServiceType_User))) return 1;
    if (R_FAILED(plGetSharedFontByType(&font, PlSharedFontType_Standard)) || FT_Init_FreeType(&ft) ||
        FT_New_Memory_Face(ft, font.address, font.size, 0, &face)) {
        plExit();
        return 1;
    }

    framebufferCreate(&fb, nwindowGetDefault(), UI_W, UI_H, PIXEL_FORMAT_RGBA_8888, 2);
    framebufferMakeLinear(&fb);
    bool touching = false, dirty = true;

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 k = padGetButtonsDown(&pad);

        HidTouchScreenState touch = {0};
        bool now = hidGetTouchScreenStates(&touch, 1) && touch.count > 0;
        if (now && !touching) {
            int hit = ui_hit(&st, touch.touches[0].x, touch.touches[0].y);
            if (hit == HIT_LANG) k |= HidNpadButton_Y;
            else if (hit == HIT_A) k |= HidNpadButton_A;
            else if (hit == HIT_B) k |= HidNpadButton_B;
            else if (hit == HIT_X) k |= HidNpadButton_X;
            else if (hit == HIT_COPY) k |= HidNpadButton_X;
            else if (hit == HIT_RESTORE) k |= HidNpadButton_Minus;
            else if (hit >= HIT_ROW) st.profile = hit - HIT_ROW, dirty = true;
            else if (hit != HIT_NONE) { st.cursor = hit; k |= HidNpadButton_A; }
        }
        touching = now;

        if (k & HidNpadButton_Plus) break;
        if (k) {
            if (k & HidNpadButton_Y) st.es = !st.es;
            act(k);
            dirty = true;
        }
        if (dirty) {
            ui_draw(canvas, face, &st);
            dirty = false;
        }
        present();
    }

    framebufferClose(&fb);
    FT_Done_Face(face);
    FT_Done_FreeType(ft);
    plExit();
    return 0;
}
