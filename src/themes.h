#pragma once
#include "platform.h"
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#else
#define CFSTR(x) (x)
#endif
typedef struct {
    Color bg, side, top, hover, border, ink, muted, dim, accent, selected, blue, red, violet;
    Color add, del, hunk, selection, comment, string, number, button;
} Palette;
enum { DARK_MODE, LIGHT_MODE, MIDNIGHT_MODE, SYSTEM_MODE };
static const char *themeNames[] = {"Dark", "Light", "Midnight", "System"};
static const Palette palettes[] = {
    {C(0x101419), C(0x151a21), C(0x1a2028), C(0x222a35), C(0x2b323b), C(0xe9edf2), C(0x9da8b6),
     C(0x8997a9), C(0x64dfbd), C(0x18372f), C(0x88b9ff), C(0xff8790), C(0xc0a3ff), C(0x103027),
     C(0x351e28), C(0x192938), C(0x234365), C(0x92a798), C(0xe7c38b), C(0xf4b189), C(0x07231d)},
    {C(0xffffff), C(0xf5f7fa), C(0xfdfefe), C(0xe9eef4), C(0xd5dce4), C(0x151e2b), C(0x445668),
     C(0x56677a), C(0x00745e), C(0xd9f4ea), C(0x165db4), C(0xb02139), C(0x713cb6), C(0xe1f7e8),
     C(0xffe7e9), C(0xe5f1ff), C(0xc4ddfb), C(0x536e5d), C(0x85570b), C(0x954023), C(0xffffff)},
    {C(0x090d1c), C(0x10162a), C(0x171e38), C(0x202b4b), C(0x2f395b), C(0xf2f2ff), C(0xb0bbda),
     C(0x8896be), C(0xaab4ff), C(0x2c325c), C(0x81ceff), C(0xff93ac), C(0xd7a4ff), C(0x103234),
     C(0x381f36), C(0x1b2d50), C(0x394773), C(0x93b5aa), C(0xf5d297), C(0xffac91), C(0x101431)}};
static int theme, resolved;
#ifdef __APPLE__
static CFStringRef prefsID(void) {
    return CFSTR("local.quickgit.client");
}
static void pref_read(CFStringRef key, char *out, int cap) {
    CFPropertyListRef v = CFPreferencesCopyAppValue(key, prefsID());
    out[0] = 0;
    if (v) {
        if (CFGetTypeID(v) == CFStringGetTypeID())
            CFStringGetCString(v, out, cap, kCFStringEncodingUTF8);
        CFRelease(v);
    }
}
static void pref_write(CFStringRef key, const char *val) {
#ifndef UNIT_TEST
    CFStringRef v = CFStringCreateWithCString(NULL, val, kCFStringEncodingUTF8);
    CFPreferencesSetAppValue(key, v, prefsID());
    CFRelease(v);
    CFPreferencesAppSynchronize(prefsID());
#else
    (void)key;
    (void)val;
#endif
}
static int system_mode(void) {
    CFPropertyListRef v =
        CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication,
                               kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    bool night = v && CFEqual(v, CFSTR("Dark"));
    if (v)
        CFRelease(v);
    return night ? DARK_MODE : LIGHT_MODE;
}
#else
#define pref_read platform_read
static void pref_write(const char *name, const char *value) {
#ifndef UNIT_TEST
    platform_write(name, value);
#else
    (void)name;
    (void)value;
#endif
}
static int system_mode(void) {
    return platform_dark() ? DARK_MODE : LIGHT_MODE;
}
#endif
static void set_theme(int t, bool remember) {
    theme = t;
    resolved = t == SYSTEM_MODE ? system_mode() : t;
    if (remember)
        pref_write(CFSTR("Theme"), themeNames[t]);
}
static void restore_theme(void) {
    char value[32];
    pref_read(CFSTR("Theme"), value, sizeof value);
    for (int i = 0; i < LEN(themeNames); i++)
        if (eq(value, themeNames[i]))
            set_theme(i, false);
}
#define PAL palettes[resolved]
#define BG PAL.bg
#define SIDE PAL.side
#define TOP PAL.top
#define HOVER PAL.hover
#define BORDER PAL.border
#define INK PAL.ink
#define MUTED PAL.muted
#define DIM PAL.dim
#define ACC PAL.accent
#define SEL PAL.selected
#undef BLUE
#undef RED
#undef VIOLET
#define BLUE PAL.blue
#define RED PAL.red
#define VIOLET PAL.violet
#define GREEN_TEXT (resolved == MIDNIGHT_MODE ? C(0x70e4bf) : ACC)
