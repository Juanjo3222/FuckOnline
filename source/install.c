#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <minizip/unzip.h>

#include "install.h"

#define PANDO_API "https://git.pandoproject.net/api/v1/repos/anakin/roots-launcher/releases/latest"
#define PANDO_FILES "https://git.pandoproject.net/anakin/roots-launcher/releases/download/"
#define OPENPAK_API "https://api.github.com/repos/openpak/switch-patcher/releases/latest"
#define OPENPAK_FILES "https://github.com/openpak/switch-patcher/releases/download/"

// The string value of `key` found between `from` and `to`.
static bool field(const char *from, const char *to, const char *key, char *out, size_t size) {
    char pat[48];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(from, pat);
    if (!p || p >= to) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == ':') p++;
    bool quoted = *p == '"';
    if (quoted) p++;
    size_t n = strcspn(p, quoted ? "\"" : ",}] ");
    if (n >= size) return false;
    memcpy(out, p, n);
    out[n] = 0;
    return true;
}

bool fo_find_asset(const char *json, const char *suffix, Asset *a) {
    memset(a, 0, sizeof(*a));
    if (!field(json, json + strlen(json), "tag_name", a->tag, sizeof(a->tag))) return false;
    const char *p = strstr(json, "\"assets\"");
    // Each asset ends with its download URL; its other fields come before that.
    for (const char *from = p, *hit; from && (hit = strstr(from, "\"browser_download_url\"")); from = hit + 1) {
        if (!field(hit, hit + 420, "browser_download_url", a->url, sizeof(a->url))) continue;
        size_t l = strlen(a->url), s = strlen(suffix);
        if (l < s || strcmp(a->url + l - s, suffix)) continue;
        char num[24] = "", digest[80] = "";
        // The last "size" before the URL belongs to this asset.
        const char *size = NULL;
        for (const char *q = from; (q = strstr(q, "\"size\"")) && q < hit; q++) size = q;
        if (size && field(size, hit, "size", num, sizeof(num))) a->size = atol(num);
        if (size && field(size, hit, "digest", digest, sizeof(digest)) && !strncmp(digest, "sha256:", 7))
            snprintf(a->sha256, sizeof(a->sha256), "%.64s", digest + 7);
        return true;
    }
    return false;
}

static void make_parents(const char *path) {
    char p[768];
    snprintf(p, sizeof(p), "%s", path);
    for (char *s = strchr(p + 1, '/'); s; s = strchr(s + 1, '/')) {
        *s = 0;
        mkdir(p, 0777);
        *s = '/';
    }
}

int fo_unzip(const char *zip_path, const char *root) {
    unzFile zip = unzOpen(zip_path);
    if (!zip) return -1;
    static char buf[64 * 1024];
    int files = 0;
    bool ok = true;
    for (int rc = unzGoToFirstFile(zip); ok && rc == UNZ_OK; rc = unzGoToNextFile(zip)) {
        char name[512], to[768], part[776];
        if (unzGetCurrentFileInfo(zip, NULL, name, sizeof(name) - 1, NULL, 0, NULL, 0) != UNZ_OK) { ok = false; break; }
        name[sizeof(name) - 1] = 0;
        size_t l = strlen(name);
        if (!l || name[l - 1] == '/') continue;
        if (name[0] == '/' || strstr(name, "..") || strchr(name, ':') || strchr(name, '\\')) { ok = false; break; }
        snprintf(to, sizeof(to), "%s/%s", root, name);
        snprintf(part, sizeof(part), "%s.part", to);
        make_parents(to);
        if (unzOpenCurrentFile(zip) != UNZ_OK) { ok = false; break; }
        FILE *f = fopen(part, "wb");
        int n = 0;
        while (f && (n = unzReadCurrentFile(zip, buf, sizeof(buf))) > 0)
            if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) { n = -1; break; }
        if (unzCloseCurrentFile(zip) != UNZ_OK || !f || n < 0) ok = false;
        if (f && fclose(f)) ok = false;
        if (ok) {
            remove(to);
            ok = !rename(part, to);
            files += ok;
        } else {
            remove(part);
        }
    }
    unzClose(zip);
    return ok ? files : -1;
}

static size_t to_file(void *data, size_t size, size_t n, void *f) { return fwrite(data, size, n, f); }

// HTTPS only, certificate checked, redirects followed.
static bool fetch(const char *url, const char *path, char *err, size_t esize) {
    FILE *f = fopen(path, "wb");
    CURL *c = curl_easy_init();
    if (!f || !c) {
        if (f) fclose(f);
        if (c) curl_easy_cleanup(c);
        snprintf(err, esize, "cannot write %s", path);
        return false;
    }
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "FuckOnline");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, (long)CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 64L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, to_file);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
    CURLcode rc = curl_easy_perform(c);
    curl_easy_cleanup(c);
    bool ok = !fclose(f) && rc == CURLE_OK;
    if (!ok) {
        remove(path);
        snprintf(err, esize, "%s", rc ? curl_easy_strerror(rc) : "write failed");
    }
    return ok;
}

static bool latest(const char *api, const char *root, const char *suffix, Asset *a, char *err, size_t esize) {
    char path[512];
    snprintf(path, sizeof(path), "%s/switch/fuckonline/release.json", root);
    make_parents(path);
    if (!fetch(api, path, err, esize)) return false;
    static char json[128 * 1024];
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(json, 1, sizeof(json) - 1, f) : 0;
    json[n] = 0;
    if (f) fclose(f);
    remove(path);
    if (fo_find_asset(json, suffix, a)) return true;
    snprintf(err, esize, "no %s in the latest release", suffix);
    return false;
}

// Downloads next to the target and only replaces it once size and checksum agree.
static bool download(const Asset *a, const char *url, const char *to, char *err, size_t esize) {
    char part[600];
    snprintf(part, sizeof(part), "%s.part", to);
    make_parents(to);
    if (!fetch(url, part, err, esize)) return false;
    struct stat st;
    if (stat(part, &st) || (a->size && st.st_size != a->size)) {
        snprintf(err, esize, "incomplete download");
    } else {
        char sum[65] = "";
        if (a->sha256[0] && (!fo_file_sha256(part, sum) || strcasecmp(sum, a->sha256))) {
            snprintf(err, esize, "checksum does not match");
        } else {
            remove(to);
            if (!rename(part, to)) return true;
            snprintf(err, esize, "cannot save %s", to);
        }
    }
    remove(part);
    return false;
}

bool fo_install_pando(const char *root, char *version, size_t vsize, char *err, size_t esize) {
    Asset a;
    if (!latest(PANDO_API, root, ".nro", &a, err, esize)) return false;
    // Their API answers with a plain-http mirror: keep the path, use their HTTPS host.
    const char *tail = strstr(a.url, "/releases/download/");
    char url[420], to[512];
    if (!tail) { snprintf(err, esize, "unexpected download address"); return false; }
    snprintf(url, sizeof(url), "%s%s", PANDO_FILES, tail + strlen("/releases/download/"));
    snprintf(to, sizeof(to), "%s/switch/roots-launcher.nro", root);
    snprintf(version, vsize, "%s", a.tag);
    return download(&a, url, to, err, esize);
}

bool fo_install_openpak(const char *root, char *version, size_t vsize, char *err, size_t esize) {
    Asset boot, app;
    if (!latest(OPENPAK_API, root, ".zip", &boot, err, esize) ||
        !latest(OPENPAK_API, root, ".nsp", &app, err, esize))
        return false;
    if (strncmp(boot.url, OPENPAK_FILES, strlen(OPENPAK_FILES)) || strncmp(app.url, OPENPAK_FILES, strlen(OPENPAK_FILES)) ||
        !boot.sha256[0] || !app.sha256[0]) {
        snprintf(err, esize, "unexpected release");
        return false;
    }
    char zip[512], nsp[512];
    snprintf(zip, sizeof(zip), "%s/switch/fuckonline/openpak-boot.zip", root);
    snprintf(nsp, sizeof(nsp), "%s/switch/OpenPak-Switch-Patcher.nsp", root);
    snprintf(version, vsize, "%s", app.tag);
    if (!download(&app, app.url, nsp, err, esize) || !download(&boot, boot.url, zip, err, esize)) return false;
    int files = fo_unzip(zip, root);
    remove(zip);
    if (files > 0) return true;
    snprintf(err, esize, "could not unpack the boot files");
    return false;
}
