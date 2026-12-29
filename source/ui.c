#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui.h"
#include FT_OUTLINE_H

// 0xAABBGGRR, which is R,G,B,A in memory.
#define RGB(r, g, b) (0xff000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))
#define BG_TOP RGB(19, 17, 28)
#define BG_BOT RGB(31, 26, 48)
#define CARD   RGB(40, 35, 60)
#define CARD2  RGB(52, 46, 76)
#define TEXT   RGB(246, 243, 255)
#define MUTED  RGB(155, 148, 184)
#define ACCENT RGB(255, 184, 76)
#define RED    RGB(232, 62, 82)
#define RED2   RGB(150, 30, 74)
#define GREEN  RGB(61, 220, 151)
#define CORAL  RGB(255, 112, 112)
#define VIOLET RGB(142, 124, 255)
#define DARK   RGB(24, 20, 36)

#define T(en, es_) (st->es ? (es_) : (en))

typedef struct { int x, y, w, h; } Box;
typedef struct { uint32_t *px; FT_Face face; } Canvas;

static Box item_box(int i) {
    if (i <= IT_OPENPAK) return (Box){48 + i * 276, 152, 252, 396};
    if (i == IT_ALL) return (Box){892, 152, 340, 396};
    return (Box){48 + (i - IT_PROFILES) * 238, 580, 222, 76};
}
// Unlink, copy, restore, back.
static Box act_box(int i) { return (Box){120 + i * 265, 578, 245, 68}; }
static Box row_box(int i) { return (Box){144, 210 + i * 40, 992, 36}; }
static const Box BTN_A = {230, 578, 390, 68}, BTN_B = {660, 578, 390, 68}, BTN_LANG = {900, 26, 332, 60};

// ---- primitives ----

static uint32_t mix(uint32_t under, uint32_t over, int a) {
    uint32_t out = 0xff000000u;
    for (int sh = 0; sh < 24; sh += 8)
        out |= ((((over >> sh) & 255) * a + ((under >> sh) & 255) * (255 - a)) / 255) << sh;
    return out;
}

static void dot(Canvas *c, int x, int y, uint32_t col, float a) {
    if (x < 0 || y < 0 || x >= UI_W || y >= UI_H || a <= 0) return;
    c->px[y * UI_W + x] = mix(c->px[y * UI_W + x], col, a >= 1 ? 255 : (int)(a * 255));
}

// Distance from a pixel centre to the edge of a rounded box; negative inside.
static float edge(Box b, float r, int x, int y) {
    float qx = fabsf(x + 0.5f - (b.x + b.w / 2.0f)) - (b.w / 2.0f - r);
    float qy = fabsf(y + 0.5f - (b.y + b.h / 2.0f)) - (b.h / 2.0f - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

// Rounded box with a vertical gradient.
static void rrect(Canvas *c, Box b, int r, uint32_t top, uint32_t bottom, float alpha) {
    for (int y = b.y; y < b.y + b.h; y++) {
        uint32_t col = mix(top, bottom, (y - b.y) * 255 / (b.h > 1 ? b.h - 1 : 1));
        for (int x = b.x; x < b.x + b.w; x++) {
            float cover = 0.5f - edge(b, (float)r, x, y);
            dot(c, x, y, col, (cover > 1 ? 1 : cover) * alpha);
        }
    }
}

// A soft shadow (or glow) that fades out over `spread` pixels around the box.
static void shadow(Canvas *c, Box b, int r, int spread, uint32_t col, float strength) {
    for (int y = b.y - spread; y < b.y + b.h + spread; y++)
        for (int x = b.x - spread; x < b.x + b.w + spread; x++) {
            float d = edge(b, (float)r, x, y);
            if (d <= 0 || d >= spread) continue;
            float f = 1 - d / spread;
            dot(c, x, y, col, f * f * strength);
        }
}

static void outline(Canvas *c, Box b, int r, float t, uint32_t col) {
    for (int y = b.y - 1; y <= b.y + b.h; y++)
        for (int x = b.x - 1; x <= b.x + b.w; x++) {
            float d = edge(b, (float)r, x, y), in = 0.5f - d, out = d + t + 0.5f;
            float cover = in < out ? in : out;
            dot(c, x, y, col, cover > 1 ? 1 : cover);
        }
}

static void disc(Canvas *c, int cx, int cy, int r, uint32_t col) {
    rrect(c, (Box){cx - r, cy - r, 2 * r, 2 * r}, r, col, col, 1);
}

// A circle line, open for `gap` radians around the angle `at` (0 is up, clockwise).
static void ring(Canvas *c, int cx, int cy, float r, float t, uint32_t col, float at, float gap) {
    int n = (int)(r + t) + 2;
    for (int y = -n; y <= n; y++)
        for (int x = -n; x <= n; x++) {
            float d = fabsf(sqrtf((float)(x * x + y * y)) - r) - t / 2;
            float a = atan2f((float)x, (float)-y) - at;
            while (a > 3.14159f) a -= 6.28318f;
            while (a < -3.14159f) a += 6.28318f;
            if (fabsf(a) < gap / 2) continue;
            dot(c, cx + x, cy + y, col, 0.5f - d > 1 ? 1 : 0.5f - d);
        }
}

static void triangle(Canvas *c, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t col) {
    int lx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    int hx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int ly = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    int hy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    for (int y = ly; y <= hy; y++)
        for (int x = lx; x <= hx; x++) {
            long a = (long)(x1 - x0) * (y - y0) - (long)(y1 - y0) * (x - x0);
            long b = (long)(x2 - x1) * (y - y1) - (long)(y2 - y1) * (x - x1);
            long d = (long)(x0 - x2) * (y - y2) - (long)(y0 - y2) * (x - x2);
            if ((a >= 0 && b >= 0 && d >= 0) || (a <= 0 && b <= 0 && d <= 0)) dot(c, x, y, col, 1);
        }
}

// Small line icons for the bottom row.
static void icon(Canvas *c, int which, int cx, int cy, uint32_t col, uint32_t bg) {
    switch (which) {
        case IT_PROFILES:
            disc(c, cx, cy - 7, 7, col);
            rrect(c, (Box){cx - 12, cy + 3, 24, 12}, 6, col, col, 1);
            break;
        case IT_BACKUP:
            outline(c, (Box){cx - 11, cy - 11, 17, 17}, 4, 3, col);
            rrect(c, (Box){cx - 5, cy - 5, 18, 18}, 4, bg, bg, 1);
            outline(c, (Box){cx - 5, cy - 5, 17, 17}, 4, 3, col);
            break;
        case IT_UNDO:
            ring(c, cx + 1, cy + 1, 10, 3.5f, col, -0.9f, 1.5f);
            triangle(c, cx - 13, cy - 9, cx - 2, cy - 8, cx - 9, cy + 2, col);
            break;
        case IT_INFO:
            ring(c, cx, cy, 12, 3, col, 0, 0);
            disc(c, cx, cy - 5, 2, col);
            rrect(c, (Box){cx - 2, cy - 1, 4, 9}, 2, col, col, 1);
            break;
        default:
            ring(c, cx, cy + 1, 10, 3.5f, col, 0.6f, 1.3f);
            triangle(c, cx + 1, cy - 14, cx + 13, cy - 9, cx + 3, cy - 2, col);
            break;
    }
}

// ---- text ----

static uint32_t utf8(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t cp = *p++;
    int extra = cp >= 0xf0 ? 3 : cp >= 0xe0 ? 2 : cp >= 0xc0 ? 1 : 0;
    if (extra) cp &= 0x3f >> extra;
    while (extra-- && (*p & 0xc0) == 0x80) cp = (cp << 6) | (*p++ & 0x3f);
    *s = (const char *)p;
    return cp;
}

static bool glyph(Canvas *c, uint32_t cp, int size, int bold) {
    if (FT_Load_Char(c->face, cp, FT_LOAD_NO_BITMAP)) return false;
    if (bold && c->face->glyph->format == FT_GLYPH_FORMAT_OUTLINE)
        FT_Outline_Embolden(&c->face->glyph->outline, size * bold * 2);
    return !FT_Render_Glyph(c->face->glyph, FT_RENDER_MODE_NORMAL);
}

static int text_width(Canvas *c, const char *s, int size, int bold) {
    FT_Set_Pixel_Sizes(c->face, 0, size);
    int w = 0;
    while (*s) {
        if (glyph(c, utf8(&s), size, bold)) w += (int)(c->face->glyph->advance.x >> 6) + bold * size / 40;
    }
    return w;
}

// y is the baseline.
static void text(Canvas *c, int x, int y, const char *s, int size, int bold, uint32_t col) {
    FT_Set_Pixel_Sizes(c->face, 0, size);
    while (*s) {
        if (!glyph(c, utf8(&s), size, bold)) continue;
        FT_GlyphSlot g = c->face->glyph;
        for (unsigned row = 0; row < g->bitmap.rows; row++) {
            int py = y - g->bitmap_top + (int)row;
            if (py < 0 || py >= UI_H) continue;
            for (unsigned i = 0; i < g->bitmap.width; i++) {
                int px = x + g->bitmap_left + (int)i;
                unsigned a = g->bitmap.buffer[row * g->bitmap.pitch + i];
                if (!a || px < 0 || px >= UI_W) continue;
                uint32_t bg = c->px[py * UI_W + px], out = 0xff000000u;
                for (int sh = 0; sh < 24; sh += 8)
                    out |= ((((col >> sh) & 255) * a + ((bg >> sh) & 255) * (255 - a)) / 255) << sh;
                c->px[py * UI_W + px] = out;
            }
        }
        x += (int)(g->advance.x >> 6) + bold * size / 40;
    }
}

// Centred, shrinking until it fits.
static void centred(Canvas *c, int cx, int y, const char *s, int size, int bold, uint32_t col, int max) {
    while (size > 12 && text_width(c, s, size, bold) > max) size--;
    text(c, cx - text_width(c, s, size, bold) / 2, y, s, size, bold, col);
}

// Long paths keep their end, which is the part that tells them apart.
static void tail(Canvas *c, int x, int y, const char *s, int size, int max, uint32_t col) {
    char buf[PATH_LEN + 8];
    snprintf(buf, sizeof(buf), "%s", s);
    for (const char *p = s; text_width(c, buf, size, 0) > max && *p;) {
        utf8(&p);
        snprintf(buf, sizeof(buf), "…%s", p);
    }
    text(c, x, y, buf, size, 0, col);
}

// ---- screens ----

// A controller button name in a small round badge, followed by its meaning. Returns the width.
static int hint(Canvas *c, int x, int y, const char *key, const char *label, uint32_t col, bool draw) {
    int w = 28 + 8 + text_width(c, label, 20, 0);
    if (draw) {
        disc(c, x + 14, y - 7, 14, CARD2);
        centred(c, x + 14, y, key, 19, 1, TEXT, 24);
        text(c, x + 36, y, label, 20, 0, col);
    }
    return w;
}

static void header(Canvas *c, const UiState *st) {
    for (int y = 0; y < UI_H; y++) {
        uint32_t col = mix(BG_TOP, BG_BOT, y * 255 / UI_H);
        for (int x = 0; x < UI_W; x++) c->px[y * UI_W + x] = col;
    }
    // Logo: a switched-off power mark, then the name.
    Box logo = {48, 34, 62, 62};
    shadow(c, logo, 18, 22, RED, 0.45f);
    rrect(c, logo, 18, RED, RED2, 1);
    ring(c, 79, 66, 16, 5, TEXT, 0, 1.2f);
    rrect(c, (Box){76, 43, 6, 24}, 3, TEXT, TEXT, 1);
    text(c, 130, 82, "Fuck", 52, 2, TEXT);
    int w = text_width(c, "Fuck", 52, 2);
    text(c, 130 + w, 82, "Online", 52, 2, ACCENT);
    int x = 130 + w + text_width(c, "Online", 52, 2) + 18;
    rrect(c, (Box){x, 56, 62, 28}, 14, CARD2, CARD2, 1);
    centred(c, x + 31, 77, "0.9", 18, 1, MUTED, 56);

    rrect(c, BTN_LANG, 30, CARD, CARD, 1);
    hint(c, BTN_LANG.x + 38, BTN_LANG.y + 37, "Y", T("Español", "English"), TEXT, true);
    hint(c, BTN_LANG.x + 204, BTN_LANG.y + 37, "+", T("Exit", "Salir"), MUTED, true);
}

static void card(Canvas *c, Box b, uint32_t top, uint32_t bottom, bool selected, uint32_t glow) {
    shadow(c, (Box){b.x, b.y + 10, b.w, b.h}, 26, 26, 0xff000000u, 0.45f);
    if (selected) shadow(c, b, 26, 24, glow, 0.8f);
    rrect(c, b, 26, top, bottom, 1);
    if (selected) outline(c, (Box){b.x - 5, b.y - 5, b.w + 10, b.h + 10}, 31, 4, TEXT);
}

static void service(Canvas *c, const UiState *st, int i) {
    static const char *const names[] = {"Nextendo", "Pando", "OpenPak"};
    static const int bits[] = {SVC_NEXTENDO, SVC_PANDO, SVC_OPENPAK};
    const uint32_t accents[] = {CORAL, GREEN, VIOLET};
    Box b = item_box(i);
    bool on = st->found & bits[i];
    bool either = i != IT_OPENPAK && (st->found & SVC_PRELUDE) == SVC_PRELUDE;
    uint32_t accent = accents[i];
    int mid = b.x + b.w / 2;
    card(c, b, on ? mix(CARD, accent, 34) : CARD, CARD, st->cursor == i, accent);
    rrect(c, (Box){mid - 28, b.y + 16, 56, 6}, 3, on ? accent : CARD2, on ? accent : CARD2, 1);
    centred(c, mid, b.y + 70, names[i], 36, 2, TEXT, b.w - 30);

    Box track = {mid - 48, b.y + 98, 96, 184};
    if (on) shadow(c, track, 48, 24, accent, 0.45f);
    rrect(c, track, 48, on ? accent : DARK, on ? mix(accent, DARK, 90) : DARK, 1);
    int knob = on ? track.y + 48 : track.y + track.h - 48;
    shadow(c, (Box){mid - 38, knob - 34, 76, 76}, 38, 12, 0xff000000u, 0.45f);
    disc(c, mid, knob, 38, on ? TEXT : CARD2);
    if (on) rrect(c, (Box){mid - 3, knob - 14, 6, 28}, 3, accent, accent, 1);
    else ring(c, mid, knob, 12, 5, MUTED, 0, 0);

    const char *status = on ? T("Installed", "Puesto") : T("Not found", "No está");
    int w = text_width(c, status, 22, 1) + 48;
    Box chip = {mid - w / 2, b.y + 306, w, 36};
    rrect(c, chip, 18, on ? accent : CARD2, on ? accent : CARD2, on ? 0.22f : 0.6f);
    disc(c, chip.x + 18, chip.y + 18, 5, on ? accent : MUTED);
    text(c, chip.x + 32, chip.y + 26, status, 22, 1, on ? TEXT : MUTED);
    const char *note = either && on ? T("could be either one", "puede ser cualquiera") :
                       on ? T("Press A to remove", "Pulsa A para quitar") :
                       i == IT_NEXTENDO ? T("Service closed", "Servicio cerrado") : T("Press A to install", "Pulsa A para instalar");
    centred(c, mid, b.y + 370, note, 17, 0, MUTED, b.w - 30);
}

static void main_switch(Canvas *c, const UiState *st) {
    Box b = item_box(IT_ALL);
    int mid = b.x + b.w / 2;
    card(c, b, RED, RED2, st->cursor == IT_ALL, RED);
    centred(c, mid, b.y + 62, T("Back to normal", "Volver a la normalidad"), 32, 2, TEXT, b.w - 34);
    disc(c, mid, b.y + 190, 92, mix(RED2, DARK, 110));
    shadow(c, (Box){mid - 74, b.y + 116, 148, 148}, 74, 16, 0xff000000u, 0.4f);
    disc(c, mid, b.y + 190, 74, TEXT);
    ring(c, mid, b.y + 194, 36, 10, RED, 0, 1.15f);
    rrect(c, (Box){mid - 6, b.y + 142, 12, 52}, 6, RED, RED, 1);
    centred(c, mid, b.y + 328, T("Takes every service off", "Quita todos los servicios"), 22, 1, TEXT, b.w - 30);
    centred(c, mid, b.y + 362, T("Nothing is deleted", "No se borra nada"), 18, 0, mix(RED, TEXT, 180), b.w - 30);
}

static void menu(Canvas *c, const UiState *st) {
    for (int i = IT_NEXTENDO; i <= IT_OPENPAK; i++) service(c, st, i);
    main_switch(c, st);
    const char *labels[] = {T("Profiles", "Perfiles"), T("Back up", "Copia"), T("Undo", "Deshacer"), T("Info", "Info"), T("Restart", "Reiniciar")};
    for (int i = IT_PROFILES; i < IT_COUNT; i++) {
        Box b = item_box(i);
        bool sel = i == st->cursor;
        if (sel) shadow(c, b, 38, 20, ACCENT, 0.55f);
        rrect(c, b, 38, sel ? TEXT : CARD, sel ? TEXT : CARD, 1);
        uint32_t fg = sel ? DARK : TEXT;
        int w = text_width(c, labels[i - IT_PROFILES], 24, 1) + 42;
        int x = b.x + (b.w - w) / 2;
        icon(c, i, x + 13, b.y + 38, sel ? DARK : ACCENT, sel ? TEXT : CARD);
        text(c, x + 42, b.y + 47, labels[i - IT_PROFILES], 24, 1, fg);
    }
    if (st->found & SVC_UNKNOWN) {
        centred(c, UI_W / 2, 698, T("A hosts file sends Nintendo to an unknown server. Back to normal removes it.",
                                    "Un hosts manda Nintendo a un servidor desconocido. Volver a la normalidad lo quita."),
                20, 1, CORAL, UI_W - 80);
    } else {
        const char *move = T("Move", "Moverse"), *pick = T("Choose  ·  or just touch", "Elegir  ·  o toca la pantalla");
        int a = hint(c, 0, 0, "+", move, MUTED, false), b = hint(c, 0, 0, "A", pick, MUTED, false);
        int x = (UI_W - a - b - 40) / 2;
        hint(c, x, 698, "↔", move, MUTED, true);
        hint(c, x + a + 40, 698, "A", pick, MUTED, true);
    }
}

// Kind: 0 quiet, 1 main action, 2 dangerous. The label is "KEY  what it does".
static void button(Canvas *c, Box b, const char *label, int kind) {
    uint32_t bg = kind == 2 ? RED : kind == 1 ? ACCENT : CARD2, fg = kind == 1 ? DARK : TEXT;
    shadow(c, (Box){b.x, b.y + 6, b.w, b.h}, 34, 16, 0xff000000u, 0.35f);
    if (kind) shadow(c, b, 34, 14, bg, 0.3f);
    rrect(c, b, 34, bg, bg, 1);
    const char *rest = strstr(label, "  ");
    char key[8];
    snprintf(key, sizeof(key), "%.*s", rest ? (int)(rest - label) : 0, label);
    rest = rest ? rest + 2 : label;
    int size = 26;
    while (size > 16 && text_width(c, rest, size, 1) + 46 > b.w - 24) size--;
    int x = b.x + (b.w - text_width(c, rest, size, 1) - 46) / 2;
    disc(c, x + 17, b.y + b.h / 2, 17, fg);
    centred(c, x + 17, b.y + b.h / 2 + 8, key, 22, 1, bg, 30);
    text(c, x + 46, b.y + b.h / 2 + 9, rest, size, 1, fg);
}

static void ticket(Canvas *c, const char *title) {
    Box b = {120, 144, 1040, 396};
    shadow(c, (Box){b.x, b.y + 12, b.w, b.h}, 28, 30, 0xff000000u, 0.5f);
    rrect(c, b, 28, CARD, CARD, 1);
    rrect(c, (Box){b.x + 26, b.y + 20, 6, 30}, 3, ACCENT, ACCENT, 1);
    text(c, b.x + 46, b.y + 46, title, 28, 2, TEXT);
    rrect(c, (Box){b.x + 26, b.y + 60, b.w - 52, 2}, 1, CARD2, CARD2, 1);
}

static void install_ask(Canvas *c, const UiState *st) {
    bool pando = st->cursor == IT_PANDO;
    ticket(c, pando ? T("Install Pando", "Instalar Pando") : T("Install OpenPak", "Instalar OpenPak"));
    centred(c, UI_W / 2, 272, pando ? T("Downloads Roots Launcher, Pando's own app.", "Descarga Roots Launcher, la app oficial de Pando.")
                                    : T("Downloads OpenPak's official patcher and boot files.", "Descarga el parcheador y el arranque oficiales de OpenPak."),
            30, 1, TEXT, 960);
    centred(c, UI_W / 2, 342, pando ? T("Open it afterwards from the homebrew menu to finish.", "Luego ábrela desde el menú homebrew para terminar.")
                                    : T("Then boot hekate's OpenPak entry and install the NSP.", "Después arranca la entrada OpenPak de hekate e instala el NSP."),
            24, 0, TEXT, 960);
    centred(c, UI_W / 2, 390, T("It comes straight from their release page, not from this app.", "Sale de su página de descargas, no de esta app."), 22, 0, MUTED, 960);
    centred(c, UI_W / 2, 440, T("Online services can get a console banned from Nintendo.", "Usar un online alternativo puede acabar en baneo de Nintendo."), 22, 0, CORAL, 960);
    centred(c, UI_W / 2, 500, T("Needs an internet connection.", "Necesita conexión a internet."), 22, 0, MUTED, 960);
    button(c, BTN_A, T("X  Download", "X  Descargar"), 1);
    button(c, BTN_B, T("B  Cancel", "B  Cancelar"), 0);
}

static void busy(Canvas *c, const UiState *st) {
    ticket(c, T("Downloading", "Descargando"));
    centred(c, UI_W / 2, 340, T("This can take a minute.", "Puede tardar un minuto."), 34, 2, TEXT, 960);
    centred(c, UI_W / 2, 400, T("Do not turn the console off.", "No apagues la consola."), 24, 0, MUTED, 960);
}

static void confirm(Canvas *c, const UiState *st) {
    ticket(c, T("This will change", "Esto va a cambiar"));
    char n[48];
    snprintf(n, sizeof(n), "%d %s", st->plan->count, T("changes", "cambios"));
    text(c, 1134 - text_width(c, n, 24, 1), 188, n, 24, 1, ACCENT);
    for (int i = st->scroll; i < st->plan->count && i < st->scroll + UI_ROWS; i++) {
        const Action *a = &st->plan->list[i];
        int y = 214 + (i - st->scroll) * 36;
        uint32_t col = a->kind == ACT_MOVE ? VIOLET : a->kind == ACT_HOSTS ? GREEN : ACCENT;
        Box tag = {146, y + 2, 126, 28};
        rrect(c, tag, 14, col, col, 0.25f);
        centred(c, tag.x + tag.w / 2, y + 22,
                a->kind == ACT_MOVE ? T("MOVE", "MOVER") : a->kind == ACT_HOSTS ? "HOSTS" : T("BOOT", "ARRANQUE"), 17, 2, col, 116);
        tail(c, 294, y + 24, a->path, 20, 840, TEXT);
    }
    centred(c, UI_W / 2, 566,
            st->plan->package_kept ? T("package3-openpak stays: your package3 is missing or another version.",
                                       "package3-openpak se queda: tu package3 falta o es de otra versión.")
                                   : T("Nothing is deleted. It all goes to switch/fuckonline/backup.",
                                       "No se borra nada. Todo va a switch/fuckonline/backup."),
            18, 0, MUTED, UI_W - 100);
    button(c, BTN_A, T("A  Remove", "A  Quitar"), 1);
    button(c, BTN_B, T("B  Cancel", "B  Cancelar"), 0);
    if (st->plan->count > UI_ROWS) text(c, 1090, 620, "▲▼", 24, 0, MUTED);
}

static const char *signer_name(const UiState *st, const ProfileRow *p) {
    if (!p->linked) return T("not linked", "sin vínculo");
    switch (p->signer) {
        case SIGNER_NINTENDO: return "Nintendo";
        case SIGNER_NEXTENDO: return T("probably Nextendo", "probablemente Nextendo");
        case SIGNER_PANDO:    return "Pando";
        case SIGNER_OPENPAK:  return "OpenPak";
        default:              return T("linked, service unknown", "vinculado, servicio desconocido");
    }
}

static void profiles(Canvas *c, const UiState *st) {
    ticket(c, T("PROFILES", "PERFILES"));
    for (int i = 0; i < st->profile_count; i++) {
        const ProfileRow *p = &st->profiles[i];
        Box b = row_box(i);
        bool sel = i == st->profile;
        uint32_t col = !p->linked ? MUTED : p->signer == SIGNER_OPENPAK ? VIOLET : p->signer == SIGNER_NEXTENDO ? CORAL :
                       p->signer == SIGNER_PANDO ? GREEN : p->signer == SIGNER_NINTENDO ? RED : ACCENT;
        rrect(c, b, 18, sel ? CARD2 : CARD, sel ? CARD2 : CARD, 1);
        if (sel) outline(c, b, 18, 3, TEXT);
        disc(c, b.x + 26, b.y + 18, 13, col);
        char initial[5] = "";
        const char *after = p->name;
        if (*after) utf8(&after);
        snprintf(initial, sizeof(initial), "%.*s", (int)(after - p->name), p->name);
        centred(c, b.x + 26, b.y + 25, initial, 18, 2, DARK, 22);
        tail(c, b.x + 52, b.y + 27, p->name, 23, 290, TEXT);
        const char *label = signer_name(st, p);
        int w = text_width(c, label, 20, 1) + 30;
        rrect(c, (Box){b.x + 360, b.y + 4, w, 28}, 14, col, col, p->linked ? 0.22f : 0.12f);
        text(c, b.x + 375, b.y + 26, label, 20, 1, col);
        if (p->kid[0]) {
            char k[16];
            snprintf(k, sizeof(k), "%.8s", p->kid);
            text(c, b.x + 866, b.y + 25, k, 17, 0, MUTED);
        }
    }
    char note[200];
    if (st->backup[0])
        snprintf(note, sizeof(note), "%s %s", T("Service names and way back:", "Servicios y vuelta atrás:"), st->backup);
    else
        snprintf(note, sizeof(note), "%s", T("Copy the accounts (X) to see which service each link is.",
                                             "Copia las cuentas (X) para ver de qué servicio es cada vínculo."));
    centred(c, UI_W / 2, 568, note, 18, 0, MUTED, UI_W - 100);
    button(c, act_box(0), T("A  Unlink", "A  Desvincular"), 1);
    button(c, act_box(1), T("X  Copy", "X  Copiar"), 0);
    button(c, act_box(2), T("−  Restore", "−  Restaurar"), 0);
    if (!st->copy[0]) rrect(c, act_box(2), 34, BG_BOT, BG_BOT, 0.6f);
    button(c, act_box(3), T("B  Back", "B  Volver"), 0);
}

static void unlink_ask(Canvas *c, const UiState *st) {
    const ProfileRow *p = &st->profiles[st->profile];
    char line[200];
    ticket(c, T("UNLINK ACCOUNT", "DESVINCULAR CUENTA"));
    snprintf(line, sizeof(line), "%s  ·  %s", p->name, signer_name(st, p));
    centred(c, UI_W / 2, 272, line, 36, 2, TEXT, 960);
    centred(c, UI_W / 2, 336, p->signer == SIGNER_NINTENDO
                ? T("Careful: this looks like a real Nintendo Account.", "Ojo: parece una cuenta Nintendo de verdad.")
                : T("This removes the account link. It cannot be undone from here.", "Se quita el vínculo. Desde aquí no se puede deshacer."),
            26, 1, CORAL, 960);
    centred(c, UI_W / 2, 400, T("To go back you need this copy:", "Para volver atrás necesitas esta copia:"), 22, 0, TEXT, 960);
    centred(c, UI_W / 2, 436, st->backup, 22, 0, MUTED, 960);
    centred(c, UI_W / 2, 492, T("The console restarts right after.", "La consola se reinicia al terminar."), 22, 0, TEXT, 960);
    button(c, BTN_A, T("X  Unlink", "X  Desvincular"), 2);
    button(c, BTN_B, T("B  Cancel", "B  Cancelar"), 0);
}

static void accounts_ask(Canvas *c, const UiState *st) {
    bool restore = st->screen == ACC_RESTORE;
    ticket(c, restore ? T("RESTORE LTEXTS", "RESTAURAR VÍNCULOS") : T("COPY ACCOUNTS", "COPIAR CUENTAS"));
    if (restore) {
        char line[120];
        snprintf(line, sizeof(line), "%s %s", T("Copy", "Copia"), st->copy);
        centred(c, UI_W / 2, 268, line, 36, 2, TEXT, 960);
        centred(c, UI_W / 2, 330, T("The account links go back to how they were then.", "Los vínculos vuelven a como estaban entonces."), 26, 1, CORAL, 960);
        centred(c, UI_W / 2, 380, T("Profiles, pictures and saves are not touched.", "No se tocan perfiles, fotos ni partidas."), 24, 0, TEXT, 960);
        centred(c, UI_W / 2, 420, T("The current state is copied first.", "Antes se copia el estado actual."), 24, 0, TEXT, 960);
        centred(c, UI_W / 2, 462, T("Left / right: choose another copy", "Izquierda / derecha: elegir otra copia"), 20, 0, MUTED, 960);
    } else {
        centred(c, UI_W / 2, 280, T("Saves a copy of the account links to the SD card.", "Guarda en la SD una copia de los vínculos de cuenta."), 30, 1, TEXT, 960);
        centred(c, UI_W / 2, 350, T("Nothing on the console is changed.", "No se cambia nada en la consola."), 24, 0, TEXT, 960);
        centred(c, UI_W / 2, 390, T("The copy holds your account tokens: do not share it.", "La copia lleva tus tokens de cuenta: no la compartas."), 24, 0, CORAL, 960);
    }
    centred(c, UI_W / 2, 505, T("Close your game. The console restarts by itself.", "Cierra el juego. La consola se reinicia sola."), 24, 0, MUTED, 960);
    if (restore) button(c, BTN_A, T("X  Restore", "X  Restaurar"), 2);
    else button(c, BTN_A, T("A  Copy", "A  Copiar"), 1);
    button(c, BTN_B, T("B  Cancel", "B  Cancelar"), 0);
}

static void done(Canvas *c, const UiState *st) {
    ticket(c, T("REPORT", "PARTE"));
    char copy[sizeof(st->message)];
    snprintf(copy, sizeof(copy), "%s", st->message);
    int y = 252;
    for (char *line = copy, *next; line && y < 536; line = next, y += 40) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        centred(c, UI_W / 2, y, line, 28, 0, TEXT, 960);
    }
    if (st->stamp) {
        int w = text_width(c, st->stamp, 30, 2) + 84;
        Box s = {1134 - w, 464, w, 56};
        rrect(c, s, 28, GREEN, GREEN, 0.2f);
        outline(c, s, 28, 2, GREEN);
        disc(c, s.x + 30, s.y + 28, 14, GREEN);
        centred(c, s.x + 30, s.y + 36, "✓", 22, 2, DARK, 26);
        text(c, s.x + 56, s.y + 39, st->stamp, 30, 2, GREEN);
    }
    button(c, BTN_A, T("X  Restart console", "X  Reiniciar consola"), 1);
    button(c, BTN_B, T("B  Back", "B  Volver"), 0);
}

static void reboot_ask(Canvas *c, const UiState *st) {
    ticket(c, T("RESTART", "REINICIAR"));
    centred(c, UI_W / 2, 360, T("Restart the console now?", "¿Reiniciar la consola ahora?"), 40, 2, TEXT, 960);
    centred(c, UI_W / 2, 412, T("Close your game first if one is open.", "Si tienes un juego abierto, ciérralo antes."), 24, 0, MUTED, 960);
    button(c, BTN_A, T("A  Restart", "A  Reiniciar"), 2);
    button(c, BTN_B, T("B  Cancel", "B  Cancelar"), 0);
}

void ui_draw(uint32_t *pixels, FT_Face face, const UiState *st) {
    Canvas c = {pixels, face};
    header(&c, st);
    if (st->screen == MENU) menu(&c, st);
    else if (st->screen == CONFIRM) confirm(&c, st);
    else if (st->screen == DONE) done(&c, st);
    else if (st->screen == PROFILES) profiles(&c, st);
    else if (st->screen == UNLINK) unlink_ask(&c, st);
    else if (st->screen == ACC_COPY || st->screen == ACC_RESTORE) accounts_ask(&c, st);
    else if (st->screen == INSTALL) install_ask(&c, st);
    else if (st->screen == BUSY) busy(&c, st);
    else reboot_ask(&c, st);
}

static bool inside(Box b, int x, int y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

int ui_hit(const UiState *st, int x, int y) {
    if (inside(BTN_LANG, x, y)) return HIT_LANG;
    if (st->screen == MENU) {
        for (int i = 0; i < IT_COUNT; i++)
            if (inside(item_box(i), x, y)) return i;
        return HIT_NONE;
    }
    if (st->screen == PROFILES)
        for (int i = 0; i < st->profile_count; i++)
            if (inside(row_box(i), x, y)) return HIT_ROW + i;
    if (st->screen == PROFILES) {
        static const int hits[] = {HIT_A, HIT_COPY, HIT_RESTORE, HIT_B};
        for (int i = 0; i < 4; i++)
            if (inside(act_box(i), x, y)) return hits[i];
        return HIT_NONE;
    }
    if (inside(BTN_A, x, y)) return st->screen == DONE || st->screen == UNLINK || st->screen == ACC_RESTORE || st->screen == INSTALL ? HIT_X : HIT_A;
    return inside(BTN_B, x, y) ? HIT_B : HIT_NONE;
}
