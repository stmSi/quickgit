#pragma once
#include "raylib.h"
#include "core.h"
#ifdef __ANDROID__
#include "bridge.h"
#endif
#include <math.h>
#include <stdarg.h>
#include <time.h>
#define C(n) (Color){(n) >> 16, ((n) >> 8) & 255, (n) & 255, 255}
#include "themes.h"
#define R(x, y, w, h)                                                                                   \
    (Rectangle) {                                                                                       \
        x, y, w, h                                                                                      \
    }
static int W, H, mx, my, focus, pos, anchor, modal;
static bool down, pressed, cmd, shift, hand, ibeam, enabled = true, enter;
static Vector2 wheel;
static Font regular, boldFont, mono;
static char tip[300], toast[512];
static double until;
static int min(int a, int b) {
    return a < b ? a : b;
}
static int max(int a, int b) {
    return a > b ? a : b;
}
static int clamp(int a, int lo, int hi) {
    return max(lo, min(a, hi));
}
static char *f(const char *pattern, ...) {
    static char storage[32][4096];
    static unsigned int i;
    char *p = storage[i++ % 32];
    va_list args;
    va_start(args, pattern);
    vsnprintf(p, 4096, pattern, args);
    va_end(args);
    return p;
}
static void notify(const char *msg) {
    cp(toast, msg);
    until = GetTime() + 3.6;
}
static void copy(const char *v) {
#ifdef __ANDROID__
    mobile_copy(v);
#else
    SetClipboardText(v);
#endif
    notify("Copied to clipboard");
}
static bool hot(Rectangle r) {
    return enabled && CheckCollisionPointRec((Vector2){mx, my}, r);
}
static bool clicked(Rectangle r) {
    if (!hot(r))
        return false;
    hand = true;
    if (!pressed)
        return false;
    pressed = false;
    focus = 0;
    return true;
}
static void fill(Rectangle r, Color c) {
    DrawRectangleRec(r, c);
}
static void box(Rectangle r, float radius, Color c) {
    if (r.width > 0 && r.height > 0)
        DrawRectangleRounded(r, 2 * radius / fminf(r.width, r.height), 8, c);
}
static void panel(Rectangle r, Color col, Color border) {
    box(r, 8, border);
    box(R(r.x + 1, r.y + 1, r.width - 2, r.height - 2), 7, col);
}
static void ln(int a, int b, int c, int d, Color col) {
    DrawLineEx((Vector2){a, b}, (Vector2){c, d}, 1.6, col);
}
static void dot(int x, int y, float radius, Color c) {
    DrawCircleV((Vector2){x, y}, radius, c);
}
static void ring(int x, int y, int r, Color c) {
    DrawRing((Vector2){x, y}, r - 1.6, r, 0, 360, 32, c);
}
static int width(Font font, int size, const char *s1) {
    return (int)ceilf(MeasureTextEx(font, s1, size, 0).x);
}
static void text(Font font, int size, int x, int cy, Color c, const char *v) {
    DrawTextEx(font, v, (Vector2){x, cy - size / 2}, size, 0, c);
}
static void txt(int x, int y, Color col, const char *v) {
    text(regular, 17, x, y, col, v);
}
static void strong(int x, int y, Color col, const char *v) {
    text(boldFont, 17, x, y, col, v);
}
static void small(int x, int y, Color col, const char *v) {
    text(regular, 15, x, y, col, v);
}
static void fit(Font ft, int size, int x, int cy, int w, Color c, const char *v) {
    if (w <= 0)
        return;
    char buf[1024];
    int n = 0;
    float dx = 0;
    bool cut = false;
    while (*v && *v != '\n' && n < 1018) {
        int bytes = 1, code = GetCodepointNext(v, &bytes);
        float next = GetGlyphInfo(ft, code).advanceX * (float)size / ft.baseSize;
        if (dx + next > w) {
            cut = true;
            break;
        }
        if (code < 32) {
            buf[n++] = ' ';
        } else {
            memcpy(buf + n, v, bytes);
            n += bytes;
        }
        dx += next;
        v += bytes;
    }
    if (cut && n > 3) {
        for (int k = 0; k < 2 && n > 0; k++) {
            n--;
            while (n > 0 && ((buf[n] & 192) == 128))
                n--;
        }
        memcpy(buf + n, "..", 2);
        n += 2;
    }
    buf[n] = 0;
    text(ft, size, x, cy, c, buf);
}
enum Icon {
    I_NONE,
    I_PR,
    I_BOOK,
    I_SEARCH,
    I_FOLDER,
    I_FILE,
    I_CODE,
    I_BACK,
    I_BRANCH,
    I_ADD,
    I_LINK,
    I_COPY,
    I_REFRESH,
    I_CLOSE,
    I_CHAT,
    I_CHECK,
    I_DOWN,
    I_USER,
    I_ARROW,
    I_DIFF,
    I_EXIT,
    I_BOX
};
static void icon(int id, int x, int y, Color c) {
#define L(a, b, d, e) ln(x + (a), y + (b), x + (d), y + (e), c)
#define O(a, b, r) ring(x + (a), y + (b), r, c)
    switch (id) {
    case I_PR:
        O(-5, -6, 3);
        O(-5, 6, 3);
        L(-5, -4, -5, 4);
        O(6, 6, 3);
        L(6, 4, 6, -4);
        L(6, -4, 4, -6);
        L(4, -6, 0, -6);
        L(0, -6, 3, -9);
        L(0, -6, 3, -3);
        break;
    case I_BOOK:
        L(-6, -8, 6, -8);
        L(6, -8, 6, 7);
        L(-6, -8, -6, 6);
        L(-6, 4, 6, 4);
        L(-6, 7, 6, 7);
        L(-3, -5, 3, -5);
        break;
    case I_SEARCH:
        O(-2, -2, 7);
        L(3, 3, 8, 8);
        break;
    case I_FOLDER:
        L(-8, -6, -2, -6);
        L(-2, -6, 1, -3);
        L(1, -3, 8, -3);
        L(8, -3, 8, 6);
        L(8, 6, -8, 6);
        L(-8, 6, -8, -6);
        break;
    case I_FILE:
        L(-6, -8, 1, -8);
        L(1, -8, 6, -3);
        L(6, -3, 6, 8);
        L(6, 8, -6, 8);
        L(-6, 8, -6, -8);
        L(1, -8, 1, -3);
        L(1, -3, 6, -3);
        break;
    case I_CODE:
        L(-4, -5, -9, 0);
        L(-9, 0, -4, 5);
        L(4, -5, 9, 0);
        L(9, 0, 4, 5);
        L(-2, 8, 2, -8);
        break;
    case I_BACK:
        L(-7, 0, 7, 0);
        L(-7, 0, -1, -6);
        L(-7, 0, -1, 6);
        break;
    case I_BRANCH:
        O(-5, -6, 3);
        O(-5, 6, 3);
        O(5, -5, 3);
        L(-5, -4, -5, 4);
        L(5, -3, 5, 0);
        L(5, 0, -5, 4);
        break;
    case I_ADD:
        L(-7, 0, 7, 0);
        L(0, -7, 0, 7);
        break;
    case I_LINK:
        L(-4, 4, 4, -4);
        L(-7, 0, -9, 3);
        L(-9, 3, -9, 6);
        L(-9, 6, -6, 9);
        L(-6, 9, -3, 9);
        L(-3, 9, 0, 6);
        L(7, 0, 9, -3);
        L(9, -3, 9, -6);
        L(9, -6, 6, -9);
        L(6, -9, 3, -9);
        L(3, -9, 0, -6);
        break;
    case I_COPY:
        DrawRectangleLines(x - 3, y - 3, 11, 12, c);
        L(-7, 4, -7, -7);
        L(-7, -7, 4, -7);
        break;
    case I_REFRESH:
        DrawRing((Vector2){x, y}, 6, 8, -45, 250, 30, c);
        L(6, -9, 6, -4);
        L(6, -4, 1, -4);
        break;
    case I_CLOSE:
        L(-5, -5, 5, 5);
        L(-5, 5, 5, -5);
        break;
    case I_CHAT:
        L(-8, -6, 8, -6);
        L(8, -6, 8, 5);
        L(8, 5, -2, 5);
        L(-2, 5, -6, 8);
        L(-6, 8, -6, 5);
        L(-6, 5, -8, 5);
        L(-8, 5, -8, -6);
        break;
    case I_CHECK:
        L(-7, 0, -2, 5);
        L(-2, 5, 7, -6);
        break;
    case I_DOWN:
        L(-5, -2, 0, 3);
        L(0, 3, 5, -2);
        break;
    case I_USER:
        O(0, -4, 4);
        L(-7, 7, -7, 5);
        L(-7, 5, -4, 2);
        L(-4, 2, 4, 2);
        L(4, 2, 7, 5);
        L(7, 5, 7, 7);
        break;
    case I_ARROW:
        L(-7, 0, 7, 0);
        L(7, 0, 2, -5);
        L(7, 0, 2, 5);
        break;
    case I_DIFF:
        L(-7, -5, 1, -5);
        L(-3, -9, -3, -1);
        L(-1, 5, 7, 5);
        break;
    case I_EXIT:
        L(-6, -6, 0, -6);
        L(-6, -6, -6, 6);
        L(-6, 6, 0, 6);
        L(-2, 0, 8, 0);
        L(8, 0, 4, -4);
        L(8, 0, 4, 4);
        break;
    case I_BOX:
        DrawRectangleLines(x - 6, y - 6, 13, 13, c);
        break;
    }
#undef L
#undef O
}
static bool btn(Rectangle r, int glyph, const char *label, bool primary, const char *hint) {
    bool over = hot(r);
    Color fg = primary ? PAL.button : INK;
    panel(r,
          primary ? (over ? ColorBrightness(ACC, resolved == LIGHT_MODE ? -.1f : .1f) : ACC)
          : over  ? HOVER
                  : TOP,
          primary ? ACC
          : over  ? DIM
                  : BORDER);
    int w = width(boldFont, 16, label) + (glyph ? (*label ? 24 : 16) : 0);
    int x = r.x + (r.width - w) / 2, cy = r.y + r.height / 2;
    if (glyph)
        icon(glyph, x + 8, cy, fg);
    if (*label)
        text(boldFont, 16, x + (glyph ? 24 : 0), cy, fg, label);
    if (over && hint)
        cp(tip, hint);
    return clicked(r);
}
static void pill(int x, int cy, const char *v, Color fg, Color bg) {
    int w = width(boldFont, 14, v);
    box(R(x, cy - 12, w + 20, 24), 12, bg);
    text(boldFont, 14, x + 10, cy, fg, v);
}
typedef struct {
    char name[128];
    Texture2D image;
    bool pending;
} Profile;
static Profile profiles[64];
static Profile *profile(const char *name) {
    for (int i = 0; i < LEN(profiles); i++)
        if (*profiles[i].name && !strcasecmp(profiles[i].name, name))
            return profiles + i;
    return NULL;
}
static void avatar(int x, int y, const char *name, int r) {
    Profile *p = profile(name);
    if (p && p->image.id) {
        DrawTexturePro(p->image, R(0, 0, PHOTO_SIZE, PHOTO_SIZE), R(x - r, y - r, 2 * r, 2 * r),
                       (Vector2){0}, 0, WHITE);
        return;
    }
    unsigned hash = 1;
    for (const char *p = name; *p; p++)
        hash = hash * 33 + *p;
    Color palette[] = {C(0x64dfbd), C(0x88b9ff), C(0xc0a3ff), C(0xffbf80), C(0xf4a9ca)};
    dot(x, y, r, palette[hash % 5]);
    char a[2] = {(char)toupper((unsigned char)*name), 0};
    text(boldFont, r + 1, x - width(boldFont, r + 1, a) / 2, y, C(0x101419), a);
}
static bool repeat(int key) {
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}
static int previous(const char *str, int i) {
    if (i > 0)
        i--;
    while (i > 0 && (str[i] & 192) == 128)
        i--;
    return i;
}
static int following(const char *str, int i) {
    if (str[i])
        i++;
    while ((str[i] & 192) == 128)
        i++;
    return i;
}
static void replace(char *buf, int cap, const char *add, bool multiline) {
    int a = min(pos, anchor), b = max(pos, anchor), n = strlen(add);
    if (strlen(buf) - (b - a) + n >= (size_t)cap) {
        notify("Input is too long");
        return;
    }
    memmove(buf + a + n, buf + b, strlen(buf + b) + 1);
    memcpy(buf + a, add, n);
    for (int i = a; i < a + n; i++)
        if ((unsigned char)buf[i] < 32 && !(multiline && buf[i] == '\n'))
            buf[i] = ' ';
    pos = anchor = a + n;
}
static void set_focus(int id, const char *str) {
    focus = id;
    pos = anchor = strlen(str);
}
static int wrap(const char *v, int n, int w, Font font, int size) {
    float used = 0;
    int i = 0;
    while (i < n && v[i] != '\n') {
        int bytes = 1, cp0 = GetCodepointNext(v + i, &bytes);
        used += GetGlyphInfo(font, cp0).advanceX * (float)size / font.baseSize;
        if (i && used > w)
            break;
        i += bytes;
    }
    return i;
}
static int prefix(char *buf, int a, int b) {
    char c = buf[b];
    buf[b] = 0;
    int w = width(regular, 17, buf + a);
    buf[b] = c;
    return w;
}
static bool edit(int id, Rectangle r, char *buf, int cap, const char *placeholder, bool multi) {
    bool over = hot(r), changed = false, was = focus == id && enabled;
    if (over)
        ibeam = true;
    bool click = over && pressed;
    if (click) {
        pressed = false;
        set_focus(id, buf);
    }
    bool active = focus == id && enabled;
    int n = strlen(buf);
    if (active && was) {
        pos = clamp(pos, 0, n);
        anchor = clamp(anchor, 0, n);
        if (cmd && IsKeyPressed(KEY_A)) {
            anchor = 0;
            pos = n;
        }
        if (cmd && (IsKeyPressed(KEY_C) || IsKeyPressed(KEY_X)) && pos != anchor) {
            int b = max(pos, anchor);
            char c = buf[b];
            buf[b] = 0;
            SetClipboardText(buf + min(pos, anchor));
            buf[b] = c;
            if (IsKeyPressed(KEY_X)) {
                replace(buf, cap, "", multi);
                changed = true;
            }
        }
        if (cmd && IsKeyPressed(KEY_V)) {
            const char *v = GetClipboardText();
            if (v) {
                replace(buf, cap, v, multi);
                changed = true;
            }
        }
        if (repeat(KEY_LEFT) || repeat(KEY_RIGHT)) {
            bool right = repeat(KEY_RIGHT);
            pos = cmd     ? (right ? (int)strlen(buf) : 0)
                  : right ? following(buf, pos)
                          : previous(buf, pos);
            if (!shift)
                anchor = pos;
        }
        if (repeat(KEY_BACKSPACE) || repeat(KEY_DELETE)) {
            if (anchor == pos)
                anchor = repeat(KEY_BACKSPACE) ? previous(buf, pos) : following(buf, pos);
            replace(buf, cap, "", multi);
            changed = true;
        }
        if (multi && enter && !cmd) {
            replace(buf, cap, "\n", true);
            changed = true;
        }
        if (!cmd)
            for (int c = GetCharPressed(); c; c = GetCharPressed())
                if (c >= 32) {
                    int len;
                    const char *utf = CodepointToUTF8(c, &len);
                    char t[8] = {0};
                    memcpy(t, utf, len);
                    replace(buf, cap, t, multi);
                    changed = true;
                }
        n = strlen(buf);
    }
    panel(r, BG, active ? ACC : over ? DIM : BORDER);
    int x = r.x + 12, y = multi ? r.y + 20 : r.y + r.height / 2;
    int starts[16386], ends[16386], rows = 0, cur = 0;
    for (int i = 0; i <= n && rows < LEN(starts);) {
        int e = multi ? i + wrap(buf + i, n - i, r.width - 25, regular, 17) : n;
        starts[rows] = i;
        ends[rows] = e;
        if (pos >= i)
            cur = rows;
        rows++;
        if (e == n)
            break;
        i = e + (buf[e] == '\n');
    }
    int first = active ? max(0, cur - max(0, (int)(r.height - 36) / 22)) : 0;
    int offset = active && !multi ? max(0, prefix(buf, 0, pos) - (int)r.width + 30) : 0;
    if (click) {
        int row = clamp((my - y + 11) / 22 + first, 0, rows - 1), i = starts[row];
        float dx = x - offset;
        while (i < ends[row]) {
            int j = following(buf, i);
            float adv = prefix(buf, i, j);
            if (mx < dx + adv / 2)
                break;
            dx += adv;
            i = j;
        }
        pos = anchor = i;
        cur = row;
    }
    BeginScissorMode(r.x + 8, r.y + 3, r.width - 16, r.height - 6);
    if (!n)
        txt(x, y, DIM, placeholder);
    for (int k = first; k < rows && y < r.y + r.height; k++, y += 22) {
        int a = starts[k], b = ends[k], lo = clamp(min(pos, anchor), a, b),
            hi = clamp(max(pos, anchor), a, b);
        if (active && hi > lo)
            fill(R(x - offset + prefix(buf, a, lo), y - 10, prefix(buf, lo, hi), 21), PAL.selection);
        char c = buf[b];
        buf[b] = 0;
        txt(x - offset, y, INK, buf + a);
        buf[b] = c;
        if (active && k == cur)
            fill(R(x - offset + prefix(buf, a, pos), y - 9, 1, 19), ACC);
    }
    EndScissorMode();
    return changed;
}
static void scroll(int *scrollY, Rectangle r, int height) {
    if (hot(r))
        *scrollY -= (int)roundf(wheel.y * 38);
    *scrollY = clamp(*scrollY, 0, height - r.height);
    if (height > r.height) {
        float bar = fmaxf(22, r.height * r.height / height);
        float y = r.y + *scrollY * (r.height - bar) / (height - r.height);
        box(R(r.x + r.width - 5, y, 4, bar), 2, hot(r) ? DIM : BORDER);
    }
}
