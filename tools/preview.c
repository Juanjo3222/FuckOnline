// Renders every screen to PPM files on a PC. Usage: preview FONT.ttf OUTDIR
#include <stdio.h>
#include <string.h>
#include "ui.h"

static uint32_t px[UI_W * UI_H];
static void save(const char *dir, const char *name, FT_Face face, const UiState *st) {
    char p[512];
    ui_draw(px, face, st);
    snprintf(p, sizeof(p), "%s/%s.ppm", dir, name);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P6\n%d %d\n255\n", UI_W, UI_H);
    for (int i = 0; i < UI_W * UI_H; i++) fwrite(&px[i], 1, 3, f);
    fclose(f);
}

int main(int argc, char **argv) {
    FT_Library ft;
    FT_Face face;
    if (argc != 3 || FT_Init_FreeType(&ft) || FT_New_Face(ft, argv[1], 0, &face)) return 1;
    static Plan plan;
    const char *paths[] = {"atmosphere/hosts/emummc.txt", "atmosphere/hosts/default.txt",
        "atmosphere/exefs_patches/disable_ca_verification/0A6CD7F6CF67BEB4DC9FFFC999EB37A80A788793000000000000000000000000.ips",
        "atmosphere/exefs_patches/Nextendo Country US"};
    plan.count = 4;
    for (int i = 0; i < 4; i++) {
        plan.list[i].kind = i < 2 ? ACT_HOSTS : ACT_MOVE;
        snprintf(plan.list[i].path, PATH_LEN, "%s", paths[i]);
    }
    UiState st = {.screen = MENU, .es = true, .found = SVC_NEXTENDO | SVC_OPENPAK, .plan = &plan};
    save(argv[2], "menu", face, &st);
    st.screen = CONFIRM;
    save(argv[2], "confirm", face, &st);
    st.screen = DONE;
    st.stamp = "CORTADO";
    snprintf(st.message, sizeof(st.message), "Copia 001: 4 cambios, 0 errores\n\nReinicia la consola ahora.\nEsto no borra lo que Nintendo ya haya visto.");
    save(argv[2], "done", face, &st);
    st.screen = MENU; st.es = false; st.cursor = IT_ALL; st.found = SVC_PRELUDE | SVC_UNKNOWN;
    save(argv[2], "menu_en", face, &st);
    st.es = true; st.found = 0; st.screen = PROFILES; st.profile = 1; st.profile_count = 5;
    const ProfileRow rows[5] = {{"Juan", true, SIGNER_OPENPAK, "00000000-x"}, {"Brew", true, SIGNER_NEXTENDO, "090ecaf6-x"},
        {"Invitado", false, SIGNER_UNKNOWN, ""}, {"Test", true, SIGNER_UNKNOWN, "bc4fe2c2-x"}, {"Otro", true, SIGNER_NINTENDO, "abcdef12"}};
    memcpy(st.profiles, rows, sizeof(rows));
    save(argv[2], "profiles", face, &st);
    st.screen = UNLINK;
    snprintf(st.backup, sizeof(st.backup), "backup_profiles_20261229_160608[manual].zip");
    save(argv[2], "unlink", face, &st);
    st.screen = PROFILES; snprintf(st.copy, sizeof(st.copy), "002  2026-12-29 17:40"); save(argv[2], "profiles", face, &st);
    st.screen = ACC_RESTORE; save(argv[2], "restore", face, &st);
    st.screen = ACC_COPY; save(argv[2], "copy", face, &st);
    st.screen = INSTALL; st.cursor = IT_OPENPAK; save(argv[2], "install", face, &st);
    st.screen = MENU; st.cursor = IT_PROFILES;
    save(argv[2], "menu", face, &st);
    return 0;
}
