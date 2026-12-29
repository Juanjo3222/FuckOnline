#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "acccopy.h"

#define P 512

static const char *const PARTS[] = {"registry.dat", "avators", "baas", "nas"};

static bool is_dir(const char *p) {
    struct stat st;
    return !stat(p, &st) && S_ISDIR(st.st_mode);
}

static bool there(const char *p) {
    struct stat st;
    return !stat(p, &st);
}

// Whole file in memory: everything here is a few hundred KB at most.
static unsigned char *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    unsigned char *buf = malloc(1 << 20);
    *n = buf ? fread(buf, 1, 1 << 20, f) : 0;
    bool ok = buf && !ferror(f) && fgetc(f) == EOF;
    fclose(f);
    if (!ok) { free(buf); return NULL; }
    return buf;
}

static bool copy_checked(const char *from, const char *to) {
    size_t n = 0, m = 0;
    unsigned char *a = slurp(from, &n), *b = NULL;
    if (!a) return false;
    FILE *f = fopen(to, "wb");
    bool ok = f && fwrite(a, 1, n, f) == n;
    if (f && fclose(f)) ok = false;
    if (ok) {
        b = slurp(to, &m);
        ok = b && m == n && !memcmp(a, b, n);
    }
    free(a);
    free(b);
    return ok;
}

static bool copy_tree(const char *from, const char *to) {
    if (!is_dir(from)) return copy_checked(from, to);
    if (mkdir(to, 0777) && !is_dir(to)) return false;
    DIR *d = opendir(from);
    if (!d) return false;
    bool ok = true;
    struct dirent *e;
    while (ok && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char a[P], b[P];
        ok = snprintf(a, P, "%s/%s", from, e->d_name) < P && snprintf(b, P, "%s/%s", to, e->d_name) < P &&
             copy_tree(a, b);
    }
    closedir(d);
    return ok;
}

static void make_parents(const char *path) {
    char p[P];
    snprintf(p, P, "%s", path);
    for (char *s = strchr(p + 1, '/'); s; s = strchr(s + 1, '/')) {
        *s = 0;
        mkdir(p, 0777);
        *s = '/';
    }
    mkdir(p, 0777);
}

int fo_acc_backup(const char *save, const char *root, const char *stamp) {
    char dir[P], a[P], b[P];
    make_parents(root);
    int n;
    for (n = 1; n < 1000; n++) {
        snprintf(dir, P, "%s/%03d", root, n);
        if (!there(dir)) break;
    }
    if (n == 1000 || mkdir(dir, 0777)) return -1;
    snprintf(b, P, "%s/su", dir);
    if (mkdir(b, 0777)) return -1;
    for (size_t i = 0; i < sizeof(PARTS) / sizeof(PARTS[0]); i++) {
        snprintf(a, P, "%s/%s", save, PARTS[i]);
        snprintf(b, P, "%s/su/%s", dir, PARTS[i]);
        if (!there(a)) {
            // Without the profile list and the links there is nothing worth keeping.
            if (i == 0 || !strcmp(PARTS[i], "baas")) return -1;
            continue;
        }
        if (!copy_tree(a, b)) return -1;
    }
    snprintf(b, P, "%s/complete", dir);
    FILE *f = fopen(b, "wb");
    if (!f) return -1;
    bool ok = fputs(stamp, f) >= 0;
    if (fclose(f)) ok = false;
    return ok ? n : -1;
}

bool fo_acc_label(const char *root, int n, char *label, size_t size) {
    char p[P], stamp[32] = "";
    snprintf(p, P, "%s/%03d/complete", root, n);
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    size_t got = fread(stamp, 1, sizeof(stamp) - 1, f);
    stamp[got] = 0;
    fclose(f);
    if (label) snprintf(label, size, "%03d  %s", n, stamp);
    return true;
}

int fo_acc_latest(const char *root, char *label, size_t size) {
    for (int n = 999; n > 0; n--)
        if (fo_acc_label(root, n, label, size)) return n;
    return 0;
}

// Link files are named after the profile's id, which registry.dat holds as raw bytes.
static bool profile_exists(const unsigned char *reg, size_t n, const char *name) {
    unsigned char uid[16];
    int digits = 0;
    for (const char *p = name; *p && *p != '.'; p++) {
        if (*p == '-') continue;
        if (!isxdigit((unsigned char)*p) || digits >= 32) return false;
        int v = isdigit((unsigned char)*p) ? *p - '0' : (tolower((unsigned char)*p) - 'a') + 10;
        uid[digits / 2] = (unsigned char)(digits % 2 ? uid[digits / 2] | v : v << 4);
        digits++;
    }
    if (digits != 32 || n < 16) return false;
    for (size_t i = 0; i + 16 <= n; i++)
        if (!memcmp(reg + i, uid, 16)) return true;
    return false;
}

bool fo_acc_restore(const char *root, int number, const char *save, int *written) {
    char a[P], b[P], dir[P];
    size_t reg_size = 0;
    *written = 0;
    snprintf(a, P, "%s/%03d/complete", root, number);
    if (!there(a)) return false;
    snprintf(dir, P, "%s/%03d/su/baas", root, number);
    if (!is_dir(dir)) return false;
    snprintf(a, P, "%s/registry.dat", save);
    unsigned char *reg = slurp(a, &reg_size);
    if (!reg) return false;
    bool ok = true;
    static const char *const parts[] = {"nas", "baas"};
    for (int k = 0; ok && k < 2; k++) {
        snprintf(dir, P, "%s/%03d/su/%s", root, number, parts[k]);
        DIR *d = opendir(dir);
        if (!d) continue;
        snprintf(b, P, "%s/%s", save, parts[k]);
        if (!is_dir(b) && mkdir(b, 0777)) ok = false;
        struct dirent *e;
        while (ok && (e = readdir(d))) {
            if (e->d_name[0] == '.') continue;
            if (k == 1 && !profile_exists(reg, reg_size, e->d_name)) continue;
            if (snprintf(a, P, "%s/%s", dir, e->d_name) >= P || snprintf(b, P, "%s/%s/%s", save, parts[k], e->d_name) >= P ||
                is_dir(a) || !copy_checked(a, b))
                ok = false;
            else
                (*written)++;
        }
        closedir(d);
    }
    free(reg);
    return ok && *written > 0;
}
