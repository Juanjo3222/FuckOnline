// The breaker-box interface. Draws into a plain RGBA buffer, so it also runs on a PC.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include "core.h"
#include "signer.h"

#define UI_W 1280
#define UI_H 720
#define UI_ROWS 9   // lines of the work order visible at once

typedef enum { MENU, CONFIRM, DONE, REBOOT, PROFILES, UNLINK, ACC_COPY, ACC_RESTORE, INSTALL, BUSY } Screen;

typedef struct { char name[0x21]; bool linked; Signer signer; char kid[48]; int source; } ProfileRow;
enum { IT_NEXTENDO, IT_PANDO, IT_OPENPAK, IT_ALL, IT_PROFILES, IT_BACKUP, IT_UNDO, IT_INFO, IT_REBOOT, IT_COUNT };
enum { HIT_NONE = -1, HIT_A = 100, HIT_B, HIT_X, HIT_LANG, HIT_COPY, HIT_RESTORE, HIT_ROW = 200 };

typedef struct {
    Screen screen;
    bool es;
    int cursor, scroll, found;
    const Plan *plan;
    const char *stamp;       // word on the result ticket, or NULL
    char message[640];
    ProfileRow profiles[8];
    int profile_count, profile;
    char backup[96];         // what a link can be restored from, or empty
    char copy[64];           // the account copy that restore would use, or empty
    int copy_number;
} UiState;

void ui_draw(uint32_t *pixels, FT_Face face, const UiState *st);
// What is under a finger: an IT_* on the menu, a HIT_* elsewhere.
int ui_hit(const UiState *st, int x, int y);
