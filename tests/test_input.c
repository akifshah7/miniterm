#include <stdlib.h>

#include "input.h"
#include "test.h"

/* The bytes for a key, with unprintable ones written as <XX>. */
static const char *key_in(SDL_Keycode sym, Uint16 mod, bool app_cursor) {
    static char text[64];
    char bytes[INPUT_MAX];
    size_t n = input_key(sym, mod, app_cursor, bytes);
    size_t len = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)bytes[i];
        if (c > 0x20 && c < 0x7F) {
            text[len++] = (char)c;
        } else {
            len += (size_t)snprintf(text + len, sizeof text - len, "<%02X>", c);
        }
    }
    text[len] = '\0';
    return text;
}

static const char *key(SDL_Keycode sym, Uint16 mod) {
    return key_in(sym, mod, false);
}

/* What pasting a text sends, written the same way. */
static const char *pasted(const char *text, bool bracketed) {
    static char shown[256];
    size_t n, len = 0;
    char *bytes = input_paste(text, bracketed, &n);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)bytes[i];
        if (c >= 0x20 && c < 0x7F) {
            shown[len++] = (char)c;
        } else {
            len += (size_t)snprintf(shown + len, sizeof shown - len, "<%02X>", c);
        }
    }
    shown[len] = '\0';
    free(bytes);
    return shown;
}

static void test_paste(void) {
    CHECK_STR(pasted("ls -l", false), "ls -l");
    CHECK_STR(pasted("", false), "");
    /* The end of a line goes as Enter does, however it is written. */
    CHECK_STR(pasted("one\ntwo\r\nthree\rfour\n\n", false), "one<0D>two<0D>three<0D>four<0D><0D>");
    CHECK_STR(pasted("a\tb", false), "a<09>b");
    /* Characters outside ASCII go through as they are. */
    CHECK_STR(pasted("\xc3\xa9\xc2\xa0\xe4\xb8\x96", false), "<C3><A9><C2><A0><E4><B8><96>");

    /* Marked as pasted when the program asked. */
    CHECK_STR(pasted("ls -l", true), "<1B>[200~ls -l<1B>[201~");
    CHECK_STR(pasted("one\ntwo", true), "<1B>[200~one<0D>two<1B>[201~");
    CHECK_STR(pasted("", true), "<1B>[200~<1B>[201~");

    /* Control characters are left out: text cannot press Ctrl+C, send an
     * escape sequence, or end the paste early with the end mark. */
    CHECK_STR(pasted("a\x03" "b\x1b[Ac\x7f" "d\x08\x01", false), "ab[Acd");
    CHECK_STR(pasted("x\x1b[201~rm -rf", true), "<1B>[200~x[201~rm -rf<1B>[201~");
    CHECK_STR(pasted("x\xc2\x9b" "31m\xc2\x80y", false), "x31my");
}

/* The arrow keys, Home and End when a program has asked for application
 * cursor keys; the other editing keys do not change. */
static void test_app_cursor_keys(void) {
    CHECK_STR(key_in(SDLK_UP, KMOD_NONE, true), "<1B>OA");
    CHECK_STR(key_in(SDLK_DOWN, KMOD_NONE, true), "<1B>OB");
    CHECK_STR(key_in(SDLK_RIGHT, KMOD_NONE, true), "<1B>OC");
    CHECK_STR(key_in(SDLK_LEFT, KMOD_NONE, true), "<1B>OD");
    CHECK_STR(key_in(SDLK_HOME, KMOD_NONE, true), "<1B>OH");
    CHECK_STR(key_in(SDLK_END, KMOD_NONE, true), "<1B>OF");
    CHECK_STR(key_in(SDLK_DELETE, KMOD_NONE, true), "<1B>[3~");
    CHECK_STR(key_in(SDLK_INSERT, KMOD_NONE, true), "<1B>[2~");
    CHECK_STR(key_in(SDLK_PAGEUP, KMOD_NONE, true), "<1B>[5~");
    CHECK_STR(key_in(SDLK_PAGEDOWN, KMOD_NONE, true), "<1B>[6~");
    CHECK_STR(key_in(SDLK_RETURN, KMOD_NONE, true), "<0D>");
    CHECK_STR(key_in(SDLK_TAB, KMOD_LSHIFT, true), "<1B>[Z");
    CHECK_STR(key_in(SDLK_c, KMOD_LCTRL, true), "<03>");
}

/* The keypad: with Num Lock off its digits are the keys printed under
 * them, with it on they are typed text, unless Shift is held. */
static void test_keypad(void) {
    static const struct {
        SDL_Keycode sym;
        const char *sends, *app_sends;
    } keys[] = {
        {SDLK_KP_7, "<1B>[H", "<1B>OH"},      {SDLK_KP_8, "<1B>[A", "<1B>OA"},
        {SDLK_KP_9, "<1B>[5~", "<1B>[5~"},    {SDLK_KP_4, "<1B>[D", "<1B>OD"},
        {SDLK_KP_5, "", ""},                  {SDLK_KP_6, "<1B>[C", "<1B>OC"},
        {SDLK_KP_1, "<1B>[F", "<1B>OF"},      {SDLK_KP_2, "<1B>[B", "<1B>OB"},
        {SDLK_KP_3, "<1B>[6~", "<1B>[6~"},    {SDLK_KP_0, "<1B>[2~", "<1B>[2~"},
        {SDLK_KP_PERIOD, "<1B>[3~", "<1B>[3~"},
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        CHECK_STR(key_in(keys[i].sym, KMOD_NONE, false), keys[i].sends);
        CHECK_STR(key_in(keys[i].sym, KMOD_NONE, true), keys[i].app_sends);
        CHECK_STR(key_in(keys[i].sym, KMOD_NUM | KMOD_LSHIFT, false), keys[i].sends);
        CHECK_STR(key_in(keys[i].sym, KMOD_NUM | KMOD_RSHIFT, true), keys[i].app_sends);
        /* Typed text: left to the text event. */
        CHECK_STR(key_in(keys[i].sym, KMOD_NUM, false), "");
        CHECK_STR(key_in(keys[i].sym, KMOD_NUM, true), "");
        CHECK_STR(key_in(keys[i].sym, KMOD_LSHIFT, false), keys[i].sends);
        CHECK_STR(key_in(keys[i].sym, KMOD_NUM | KMOD_CAPS, true), "");
    }
    /* The signs are typed text and Enter is Enter, whatever Num Lock and
     * the program say. */
    static const Uint16 mods[] = {KMOD_NONE, KMOD_NUM, KMOD_LSHIFT};
    for (size_t i = 0; i < sizeof mods / sizeof mods[0]; i++) {
        for (int app = 0; app < 2; app++) {
            CHECK_STR(key_in(SDLK_KP_ENTER, mods[i], app), "<0D>");
            CHECK_STR(key_in(SDLK_KP_DIVIDE, mods[i], app), "");
            CHECK_STR(key_in(SDLK_KP_MULTIPLY, mods[i], app), "");
            CHECK_STR(key_in(SDLK_KP_MINUS, mods[i], app), "");
            CHECK_STR(key_in(SDLK_KP_PLUS, mods[i], app), "");
        }
    }
    /* Num Lock changes nothing for the keys beside the keypad. */
    CHECK_STR(key_in(SDLK_HOME, KMOD_NUM, false), "<1B>[H");
    CHECK_STR(key_in(SDLK_UP, KMOD_NUM, true), "<1B>OA");
}

void test_input(void) {
    test_paste();
    test_app_cursor_keys();
    test_keypad();
    CHECK_STR(key(SDLK_RETURN, KMOD_NONE), "<0D>");
    CHECK_STR(key(SDLK_KP_ENTER, KMOD_NONE), "<0D>");
    CHECK_STR(key(SDLK_BACKSPACE, KMOD_NONE), "<7F>");
    CHECK_STR(key(SDLK_BACKSPACE, KMOD_LCTRL), "<08>");
    CHECK_STR(key(SDLK_TAB, KMOD_NONE), "<09>");
    CHECK_STR(key(SDLK_TAB, KMOD_RSHIFT), "<1B>[Z");
    CHECK_STR(key(SDLK_ESCAPE, KMOD_NONE), "<1B>");

    CHECK_STR(key(SDLK_c, KMOD_LCTRL), "<03>");
    CHECK_STR(key(SDLK_d, KMOD_RCTRL), "<04>");
    CHECK_STR(key(SDLK_a, KMOD_LCTRL), "<01>");
    CHECK_STR(key(SDLK_z, KMOD_LCTRL), "<1A>");
    CHECK_STR(key(SDLK_c, KMOD_LCTRL | KMOD_NUM | KMOD_CAPS), "<03>");
    CHECK_STR(key(SDLK_SPACE, KMOD_LCTRL), "<00>");
    CHECK_STR(key(SDLK_LEFTBRACKET, KMOD_LCTRL), "<1B>");
    CHECK_STR(key(SDLK_BACKSLASH, KMOD_LCTRL), "<1C>");
    CHECK_STR(key(SDLK_RIGHTBRACKET, KMOD_LCTRL), "<1D>");
    CHECK_STR(key(SDLK_SLASH, KMOD_LCTRL), "<1F>");
    CHECK_STR(key(SDLK_MINUS, KMOD_LCTRL | KMOD_LSHIFT), "<1F>");

    /* The control characters with no letter of their own, and the digits
     * that stand in for them as on a VT220. */
    CHECK_STR(key(SDLK_CARET, KMOD_LCTRL), "<1E>");
    CHECK_STR(key(SDLK_UNDERSCORE, KMOD_LCTRL), "<1F>");
    CHECK_STR(key(SDLK_AT, KMOD_LCTRL), "<00>");
    CHECK_STR(key(SDLK_QUESTION, KMOD_LCTRL), "<7F>");
    CHECK_STR(key(SDLK_2, KMOD_LCTRL), "<00>");
    CHECK_STR(key(SDLK_3, KMOD_LCTRL), "<1B>");
    CHECK_STR(key(SDLK_4, KMOD_LCTRL), "<1C>");
    CHECK_STR(key(SDLK_5, KMOD_LCTRL), "<1D>");
    CHECK_STR(key(SDLK_6, KMOD_LCTRL), "<1E>");
    CHECK_STR(key(SDLK_7, KMOD_LCTRL), "<1F>");
    CHECK_STR(key(SDLK_8, KMOD_LCTRL), "<7F>");
    CHECK_STR(key(SDLK_1, KMOD_LCTRL), "");
    CHECK_STR(key(SDLK_9, KMOD_LCTRL), "");
    /* Where a symbol is typed with Shift, the key arrives under its
     * unshifted name: Ctrl+^ as Ctrl+Shift+6, Ctrl+? as Ctrl+Shift+/. */
    CHECK_STR(key(SDLK_6, KMOD_LCTRL | KMOD_LSHIFT), "<1E>");
    CHECK_STR(key(SDLK_2, KMOD_LCTRL | KMOD_LSHIFT), "<00>");
    CHECK_STR(key(SDLK_SLASH, KMOD_LCTRL | KMOD_LSHIFT), "<7F>");

    CHECK_STR(key(SDLK_UP, KMOD_NONE), "<1B>[A");
    CHECK_STR(key(SDLK_DOWN, KMOD_NONE), "<1B>[B");
    CHECK_STR(key(SDLK_RIGHT, KMOD_NONE), "<1B>[C");
    CHECK_STR(key(SDLK_LEFT, KMOD_NONE), "<1B>[D");
    CHECK_STR(key(SDLK_HOME, KMOD_NONE), "<1B>[H");
    CHECK_STR(key(SDLK_END, KMOD_NONE), "<1B>[F");
    CHECK_STR(key(SDLK_DELETE, KMOD_NONE), "<1B>[3~");
    CHECK_STR(key(SDLK_INSERT, KMOD_NONE), "<1B>[2~");
    CHECK_STR(key(SDLK_PAGEUP, KMOD_NONE), "<1B>[5~");
    CHECK_STR(key(SDLK_PAGEDOWN, KMOD_NONE), "<1B>[6~");

    /* Alt puts ESC in front. */
    CHECK_STR(key(SDLK_BACKSPACE, KMOD_LALT), "<1B><7F>");
    CHECK_STR(key(SDLK_RETURN, KMOD_LALT), "<1B><0D>");
    CHECK_STR(key(SDLK_TAB, KMOD_LALT), "<1B><09>");
    CHECK_STR(key(SDLK_ESCAPE, KMOD_LALT), "<1B><1B>");
    CHECK_STR(key(SDLK_RETURN, KMOD_RALT), "<0D>"); /* AltGr is not Meta */
    CHECK_STR(key(SDLK_c, KMOD_LCTRL | KMOD_LALT), "<1B><03>");

    /* Plain typing is left to the text event. */
    CHECK_STR(key(SDLK_a, KMOD_NONE), "");
    CHECK_STR(key(SDLK_a, KMOD_LSHIFT), "");
    CHECK_STR(key(SDLK_b, KMOD_LALT), "");
    CHECK_STR(key(SDLK_MINUS, KMOD_LCTRL), "");
    CHECK_STR(key(SDLK_LSHIFT, KMOD_LSHIFT), "");
    CHECK_STR(key(SDLK_LCTRL, KMOD_LCTRL), "");
}
