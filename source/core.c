#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core.h"

#define BACKUPS "switch/fuckonline/backup"
#define HEKATE "bootloader/hekate_ipl.ini"
#define OPENPAK_INI "bootloader/ini/openpak.ini"
#define PACKAGE "atmosphere/package3-openpak"
#define FLAG_PREFIX "Nextendo Country "

static const char BLOCK_HOSTS[] =
    "# FuckOnline: Nintendo blocked\n"
    "127.0.0.1 nintendo.*\n"
    "127.0.0.1 *.nintendo.*\n"
    "127.0.0.1 nintendo-europe.com\n"
    "127.0.0.1 *.nintendo-europe.com\n"
    "127.0.0.1 nintendowifi.net\n"
    "127.0.0.1 *.nintendowifi.net\n"
    "127.0.0.1 nintendoswitch.*\n"
    "127.0.0.1 *.nintendoswitch.*\n";

// Empty folders are cleaned up, but never these.
static const char *const KEEP_DIRS[] = {
    "atmosphere", "atmosphere/contents", "atmosphere/exefs_patches", "atmosphere/nro_patches",
    "atmosphere/hosts", "atmosphere/config", "switch", "bootloader", "bootloader/ini",
};

static void full(char *out, const char *root, const char *rel) {
    snprintf(out, PATH_LEN * 2, "%s/%s", root, rel);
}

static bool exists(const char *root, const char *rel) {
    char p[PATH_LEN * 2]; struct stat st;
    full(p, root, rel);
    return stat(p, &st) == 0;
}

static char *slurp(const char *root, const char *rel) {
    char p[PATH_LEN * 2];
    full(p, root, rel);
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    char *buf = malloc(64 * 1024 + 1);
    size_t n = buf ? fread(buf, 1, 64 * 1024, f) : 0;
    bool whole = buf && !ferror(f) && fgetc(f) == EOF;
    fclose(f);
    if (!whole) { free(buf); return NULL; }
    buf[n] = 0;
    return buf;
}

static void mkparents(char *path) {
    for (char *s = strchr(path + 1, '/'); s; s = strchr(s + 1, '/')) {
        *s = 0;
        mkdir(path, 0777);
        *s = '/';
    }
}

static bool write_file(const char *root, const char *rel, const char *text) {
    char p[PATH_LEN * 2];
    full(p, root, rel);
    mkparents(p);
    FILE *f = fopen(p, "wb");
    if (!f) return false;
    bool ok = fputs(text, f) >= 0;
    if (fclose(f)) ok = false;
    return ok;
}

static bool copy_file(const char *root, const char *from, const char *to) {
    char a[PATH_LEN * 2], b[PATH_LEN * 2], buf[4096];
    full(a, root, from);
    full(b, root, to);
    mkparents(b);
    FILE *in = fopen(a, "rb");
    if (!in) return false;
    FILE *out = fopen(b, "wb");
    if (!out) { fclose(in); return false; }
    bool ok = true;
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
        if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
    if (ferror(in)) ok = false;
    fclose(in);
    if (fclose(out)) ok = false;
    if (!ok) remove(b);
    return ok;
}

// ---- hosts ----

static bool contains_ci(const char *hay, const char *needle) {
    size_t n = strlen(needle);
    for (; *hay; hay++)
        if (strncasecmp(hay, needle, n) == 0) return true;
    return false;
}

// A line that points a Nintendo name at something other than this console or nowhere.
static bool redirects_nintendo(const char *text) {
    while (*text) {
        const char *end = strchr(text, '\n');
        size_t len = end ? (size_t)(end - text) : strlen(text);
        char line[512], ip[64], name[256];
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, text, len);
        line[len] = 0;
        if (line[0] != '#' && sscanf(line, "%63s %255s", ip, name) == 2 && contains_ci(name, "nintendo") &&
            strncmp(ip, "127.", 4) != 0 && strcmp(ip, "0.0.0.0") != 0)
            return true;
        if (!end) break;
        text = end + 1;
    }
    return false;
}

static int hosts_services(const char *text) {
    int s = 0;
    // Pando first: its launcher is a fork of Nextendo's and its text may still name it.
    if (strstr(text, "PANDO PROJECT") || strstr(text, "38.7.24.63") || strstr(text, "18.224.159.34"))
        s |= SVC_PANDO;
    else if (contains_ci(text, "nextendo") || strstr(text, "51.178.29.194") || strstr(text, "164.132.111.120"))
        s |= SVC_NEXTENDO;
    else if (strstr(text, "3.135.232.168"))   // both use this one
        s |= SVC_PRELUDE;
    if (strstr(text, "# >>> openpak >>>")) s |= SVC_OPENPAK;
    if (!s && redirects_nintendo(text)) s |= SVC_UNKNOWN;
    return s;
}

// What a hosts file should contain once `services` are gone. A service that shares the
// file and was not asked for keeps its rules; with nothing left, Nintendo is blocked.
static char *new_hosts(const char *text, int services) {
    int others = hosts_services(text) & ~services;
    const char *a = strstr(text, "# >>> openpak >>>");
    const char *b = a ? strstr(a, "# <<< openpak <<<") : NULL;
    size_t cap = strlen(text) + sizeof(BLOCK_HOSTS) + 2;
    char *out = malloc(cap);
    if (!out) return NULL;
    if (others == SVC_OPENPAK && b) {
        const char *end = strchr(b, '\n');
        size_t len = end ? (size_t)(end + 1 - a) : strlen(a);
        snprintf(out, cap, "%s%.*s", BLOCK_HOSTS, (int)len, a);
    } else if (others && (services & SVC_OPENPAK) && b) {
        // Drop OpenPak's block and switch back on the lines it had commented out.
        static const char off[] = "#openpak-off# ";
        size_t n = 0;
        const char *after = strchr(b, '\n');
        for (const char *p = text; *p;) {
            if (p == a) { p = after ? after + 1 : p + strlen(p); continue; }
            if ((p == text || p[-1] == '\n') && !strncmp(p, off, sizeof(off) - 1)) { p += sizeof(off) - 1; continue; }
            out[n++] = *p++;
        }
        out[n] = 0;
    } else {
        strcpy(out, BLOCK_HOSTS);
    }
    return out;
}

static bool hosts_name(const char *n) {
    size_t l = strlen(n);
    if (l < 4 || strcasecmp(n + l - 4, ".txt")) return false;
    return !strcasecmp(n, "default.txt") || !strncasecmp(n, "sysmmc", 6) || !strncasecmp(n, "emummc", 6);
}

// ---- detect and plan ----

static bool has_flag_dir(const char *root, char names[][PATH_LEN], int *count, int max) {
    char p[PATH_LEN * 2];
    full(p, root, "atmosphere/exefs_patches");
    DIR *d = opendir(p);
    if (!d) return false;
    bool found = false;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (strncmp(e->d_name, FLAG_PREFIX, strlen(FLAG_PREFIX))) continue;
        found = true;
        if (names && *count < max)
            snprintf(names[(*count)++], PATH_LEN, "atmosphere/exefs_patches/%.200s", e->d_name);
    }
    closedir(d);
    return found;
}

// The next line of an ini: its length with and without the line ending.
static size_t ini_line(const char *p, size_t *body) {
    size_t all = strcspn(p, "\n");
    *body = all && p[all - 1] == '\r' ? all - 1 : all;
    return p[all] ? all + 1 : all;
}

static bool references_package(const char *text) {
    for (size_t len, body; text && *text; text += len) {
        len = ini_line(text, &body);
        if (*text == '#' || *text == ';') continue;
        char line[256];
        snprintf(line, sizeof(line), "%.*s", (int)(body < 255 ? body : 255), text);
        if (contains_ci(line, "package3-openpak")) return true;
    }
    return false;
}

static int boot_inis(const char *root, char names[][PATH_LEN], int max);

// `family` is set when files that Nextendo and Pando share are there.
static int detect_named(const char *root, bool *family) {
    int found = 0;
    *family = false;
    for (size_t i = 0; i < sizeof(MANIFEST) / sizeof(MANIFEST[0]); i++) {
        const Item *it = &MANIFEST[i];
        // Other tools also ship a certificate store or browser files: not proof.
        if (strstr(it->path, "contents/0100000000000800")) continue;
        if (it->services == SVC_OPENPAK) {
            if (exists(root, it->path)) found |= SVC_OPENPAK;
        } else if ((it->services & SVC_PRELUDE) && !(it->services & SVC_OPENPAK)) {
            if (exists(root, it->path)) *family = true;
        }
    }
    if (has_flag_dir(root, NULL, NULL, 0)) *family = true;
    char p[PATH_LEN * 2];
    full(p, root, "atmosphere/hosts");
    DIR *d = opendir(p);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (!hosts_name(e->d_name)) continue;
            char rel[PATH_LEN];
            snprintf(rel, sizeof(rel), "atmosphere/hosts/%.200s", e->d_name);
            char *t = slurp(root, rel);
            if (t) found |= hosts_services(t);
            free(t);
        }
        closedir(d);
    }
    static char inis[16][PATH_LEN];
    int n = boot_inis(root, inis, 16);
    for (int i = 0; i < n; i++) {
        char *h = slurp(root, inis[i]);
        if (references_package(h)) found |= SVC_OPENPAK;
        free(h);
    }
    return found;
}

int fo_detect(const char *root) {
    bool family;
    int found = detect_named(root, &family);
    if (family && !(found & SVC_PRELUDE)) found |= SVC_PRELUDE;
    return found;
}

static int boot_inis(const char *root, char names[][PATH_LEN], int max);

static void push(Plan *plan, ActionKind kind, const char *path) {
    if (plan->count >= MAX_ACTIONS) return;
    plan->list[plan->count].kind = kind;
    snprintf(plan->list[plan->count].path, PATH_LEN, "%s", path);
    plan->count++;
}

// Returns hekate_ipl.ini without OpenPak's own block, or NULL if there is no complete block.
static char *without_openpak_block(const char *text) {
    const char *a = strstr(text, "# OpenPak start");
    const char *b = a ? strstr(a, "# OpenPak end") : NULL;
    if (!b) return NULL;
    const char *after = strchr(b, '\n');
    after = after ? after + 1 : b + strlen(b);
    size_t head = (size_t)(a - text);
    char *out = malloc(head + strlen(after) + 1);
    if (!out) return NULL;
    memcpy(out, text, head);
    strcpy(out + head, after);
    return out;
}

// An ini as it was before OpenPak: its own block goes, entries it pointed at its package go
// back to Atmosphere's, and its kernel patch is no longer asked for. NULL if nothing changes.
static char *unhooked(const char *text) {
    char *cut = without_openpak_block(text);
    const char *p = cut ? cut : text;
    char *out = malloc(strlen(p) + 1);   // every rewrite is shorter than the original line
    if (!out) { free(cut); return NULL; }
    size_t n = 0;
    for (size_t len, body; *p; p += len) {
        len = ini_line(p, &body);
        const char *eq = memchr(p, '=', body);
        size_t key = eq ? (size_t)(eq - p) : 0;
        const char *val = eq ? eq + 1 : p;
        size_t vlen = eq ? body - key - 1 : 0;
        const char *ending = p + body;
        size_t elen = len - body;
        if (key == 4 && (!strncasecmp(p, "pkg3", 4) || !strncasecmp(p, "fss0", 4))) {
            const char *v = val;
            size_t l = vlen;
            if (l && *v == '/') v++, l--;
            if (l == strlen(PACKAGE) && !strncasecmp(v, PACKAGE, l)) {
                n += sprintf(out + n, "%.4s=atmosphere/package3%.*s", p, (int)elen, ending);
                continue;
            }
        }
        if (key == 9 && !strncasecmp(p, "kip1patch", 9)) {
            char list[256], kept[256] = "";
            snprintf(list, sizeof(list), "%.*s", (int)(vlen < 255 ? vlen : 255), val);
            bool dropped = false;
            for (char *t = strtok(list, ","); t; t = strtok(NULL, ",")) {
                if (!strcasecmp(t, "openpak_ksp")) { dropped = true; continue; }
                if (*kept) strcat(kept, ",");
                strcat(kept, t);
            }
            if (dropped) {
                if (*kept) n += sprintf(out + n, "kip1patch=%s%.*s", kept, (int)elen, ending);
                continue;
            }
        }
        memcpy(out + n, p, len);
        n += len;
    }
    out[n] = 0;
    free(cut);
    if (!strcmp(out, text)) { free(out); return NULL; }
    return out;
}

// Entries may only be moved back if Atmosphere's package is there and is the same release.
static bool official_package_ok(const char *root) {
    char a[PATH_LEN * 2], b[PATH_LEN * 2];
    unsigned char x[64], y[64];
    full(a, root, "atmosphere/package3");
    full(b, root, PACKAGE);
    FILE *f = fopen(a, "rb");
    if (!f) return false;
    size_t n = fread(x, 1, sizeof(x), f);
    fclose(f);
    f = fopen(b, "rb");
    if (!f) return n > 0;
    size_t m = fread(y, 1, sizeof(y), f);
    fclose(f);
    return n == m && n > 0 && !memcmp(x, y, n);
}

// hekate_ipl.ini plus every extra ini, except OpenPak's own file.
static int boot_inis(const char *root, char names[][PATH_LEN], int max) {
    int n = 0;
    if (exists(root, HEKATE)) snprintf(names[n++], PATH_LEN, "%s", HEKATE);
    char p[PATH_LEN * 2];
    full(p, root, "bootloader/ini");
    DIR *d = opendir(p);
    if (!d) return n;
    struct dirent *e;
    while ((e = readdir(d)) && n < max) {
        size_t l = strlen(e->d_name);
        if (e->d_name[0] == '.' || l < 4 || strcasecmp(e->d_name + l - 4, ".ini") ||
            !strcasecmp(e->d_name, "openpak.ini")) continue;
        snprintf(names[n++], PATH_LEN, "bootloader/ini/%.200s", e->d_name);
    }
    closedir(d);
    return n;
}

void fo_plan(const char *root, int services, Plan *plan) {
    plan->count = 0;
    plan->services = services;
    plan->package_kept = false;
    // A file both services ship stays if the one you are keeping is installed.
    bool family;
    int keeping = detect_named(root, &family) & ~services;

    bool drop_package = false;
    if (services & SVC_OPENPAK) {
        static char inis[16][PATH_LEN];
        int n = boot_inis(root, inis, 16);
        bool official = official_package_ok(root);
        drop_package = true;
        for (int i = 0; i < n; i++) {
            char *t = slurp(root, inis[i]);
            char *fresh = t ? unhooked(t) : NULL;
            char *cut = t ? without_openpak_block(t) : NULL;
            bool loads_it = references_package(cut ? cut : t);
            // Unreadable, or it needs the package and there is nothing safe to point it at.
            if (!t || (loads_it && !official)) drop_package = false;
            else if (fresh) push(plan, ACT_HEKATE, inis[i]);
            free(cut);
            free(fresh);
            free(t);
        }
        plan->package_kept = !drop_package;
    }

    for (size_t i = 0; i < sizeof(MANIFEST) / sizeof(MANIFEST[0]); i++) {
        const Item *it = &MANIFEST[i];
        if (!(it->services & services) || (it->services & keeping)) continue;
        if (!strcmp(it->path, PACKAGE) && !drop_package) continue;
        if (!strcmp(it->path, OPENPAK_INI) && plan->package_kept) continue;
        if (exists(root, it->path)) push(plan, ACT_MOVE, it->path);
    }

    if ((services & SVC_PRELUDE) && !(keeping & SVC_PRELUDE)) {
        static char flags[16][PATH_LEN];
        int n = 0;
        has_flag_dir(root, flags, &n, 16);
        for (int i = 0; i < n; i++) push(plan, ACT_MOVE, flags[i]);
    }

    char p[PATH_LEN * 2];
    full(p, root, "atmosphere/hosts");
    DIR *d = opendir(p);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (!hosts_name(e->d_name)) continue;
            char rel[PATH_LEN];
            snprintf(rel, sizeof(rel), "atmosphere/hosts/%.200s", e->d_name);
            char *t = slurp(root, rel);
            if (t && (hosts_services(t) & services)) push(plan, ACT_HOSTS, rel);
            free(t);
        }
        closedir(d);
    }
}

// ---- apply, backup, restore ----

static int new_backup(const char *root, char *dir) {
    for (int n = 1; n < 1000; n++) {
        snprintf(dir, PATH_LEN, BACKUPS "/%03d", n);
        if (exists(root, dir)) continue;
        char p[PATH_LEN * 2];
        full(p, root, dir);
        mkparents(p);
        return mkdir(p, 0777) == 0 ? n : -1;
    }
    return -1;
}

// Written before each change, so an interrupted run can still be undone.
static bool journal(const char *root, const char *dir, char op, const char *rel) {
    char p[PATH_LEN * 2];
    snprintf(p, sizeof(p), "%s/%s/journal.txt", root, dir);
    FILE *f = fopen(p, "ab");
    if (!f) return false;
    bool ok = fprintf(f, "%c %s\n", op, rel) > 0;
    if (fclose(f)) ok = false;
    return ok;
}

static void prune(const char *root, const char *rel) {
    char dir[PATH_LEN];
    snprintf(dir, sizeof(dir), "%s", rel);
    for (char *s; (s = strrchr(dir, '/'));) {
        *s = 0;
        for (size_t i = 0; i < sizeof(KEEP_DIRS) / sizeof(KEEP_DIRS[0]); i++)
            if (!strcmp(dir, KEEP_DIRS[i])) return;
        char p[PATH_LEN * 2];
        full(p, root, dir);
        if (rmdir(p)) return;
    }
}

static bool move(const char *root, const char *from, const char *to) {
    char a[PATH_LEN * 2], b[PATH_LEN * 2];
    full(a, root, from);
    full(b, root, to);
    mkparents(b);
    return rename(a, b) == 0;
}

int fo_apply(const char *root, const Plan *plan, FoResult *res) {
    res->done = res->failed = 0;
    char dir[PATH_LEN];
    int num = new_backup(root, dir);
    if (num < 0) return -1;
    bool hekate_failed = false;
    for (int i = 0; i < plan->count; i++) {
        const Action *a = &plan->list[i];
        char dst[PATH_LEN * 2];
        snprintf(dst, sizeof(dst), "%s/files/%s", dir, a->path);
        bool ok = false;
        if (a->kind == ACT_MOVE) {
            // If hekate still points at the package, the package has to stay.
            if (hekate_failed && !strcmp(a->path, PACKAGE)) { res->failed++; continue; }
            ok = journal(root, dir, 'M', a->path) && move(root, a->path, dst);
            if (ok) prune(root, a->path);
        } else if (a->kind == ACT_HOSTS) {
            char *t = slurp(root, a->path);
            char *fresh = t ? new_hosts(t, plan->services) : NULL;
            ok = fresh && copy_file(root, a->path, dst) && journal(root, dir, 'W', a->path) &&
                 write_file(root, a->path, fresh);
            if (ok) {
                char after[PATH_LEN * 2];
                snprintf(after, sizeof(after), "%s/after/%s", dir, a->path);
                ok = copy_file(root, a->path, after);
            }
            free(fresh);
            free(t);
        } else if (a->kind == ACT_HEKATE) {
            char *t = slurp(root, a->path);
            char *cut = t ? unhooked(t) : NULL;
            ok = cut && copy_file(root, a->path, dst) && journal(root, dir, 'W', a->path) &&
                 write_file(root, a->path, cut);
            free(cut);
            free(t);
            if (ok) {
                char after[PATH_LEN * 2];
                snprintf(after, sizeof(after), "%s/after/%s", dir, a->path);
                ok = copy_file(root, a->path, after);
            }
            if (!ok) hekate_failed = true;
        }
        if (ok) res->done++;
        else res->failed++;
    }
    return num;
}

int fo_backup(const char *root, FoResult *res) {
    static const char *const files[] = {
        HEKATE, OPENPAK_INI, "exosphere.ini", "atmosphere/config/system_settings.ini",
        "atmosphere/hosts/default.txt", "atmosphere/hosts/sysmmc.txt", "atmosphere/hosts/emummc.txt",
    };
    res->done = res->failed = 0;
    char dir[PATH_LEN];
    int num = new_backup(root, dir);
    if (num < 0) return -1;
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        if (!exists(root, files[i])) continue;
        char dst[PATH_LEN * 2];
        snprintf(dst, sizeof(dst), "%s/files/%s", dir, files[i]);
        if (copy_file(root, files[i], dst)) res->done++;
        else res->failed++;
    }
    return num;
}

static bool same_text(const char *root, const char *a, const char *b) {
    char *x = slurp(root, a), *y = slurp(root, b);
    bool same = x && y && !strcmp(x, y);
    free(x);
    free(y);
    return same;
}

int fo_restore_last(const char *root, FoResult *res) {
    res->done = res->failed = 0;
    for (int n = 999; n > 0; n--) {
        char dir[PATH_LEN], jr[PATH_LEN * 2];
        snprintf(dir, sizeof(dir), BACKUPS "/%03d", n);
        snprintf(jr, sizeof(jr), "%s/journal.txt", dir);
        char *j = slurp(root, jr);
        if (!j) continue;
        for (char *line = strtok(j, "\n"); line; line = strtok(NULL, "\n")) {
            if (strlen(line) < 3) continue;
            const char *rel = line + 2;
            char src[PATH_LEN * 2];
            snprintf(src, sizeof(src), "%s/files/%s", dir, rel);
            if (!exists(root, src)) continue;
            bool ok = false;
            if (line[0] == 'M') {
                // Something newer is in its place: leave both where they are.
                ok = !exists(root, rel) && move(root, src, rel);
            } else {
                // Only overwrite a file that is still exactly what we left there.
                char after[PATH_LEN * 2];
                snprintf(after, sizeof(after), "%s/after/%s", dir, rel);
                char *now = slurp(root, rel);
                bool ours = !now || !strcmp(now, BLOCK_HOSTS) || same_text(root, rel, after);
                free(now);
                ok = ours && copy_file(root, src, rel);
            }
            if (ok) res->done++;
            else res->failed++;
        }
        free(j);
        if (!res->failed) {
            char used[PATH_LEN * 2], p[PATH_LEN * 2];
            snprintf(used, sizeof(used), "%s/journal.restored.txt", dir);
            full(p, root, jr);
            char q[PATH_LEN * 2];
            full(q, root, used);
            rename(p, q);
        }
        return n;
    }
    return -1;
}
