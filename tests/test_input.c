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

/* F1 to F12, plain and with modifiers, as the xterm-256color description
 * lists them (kf1 to kf63). */
static void test_function_keys(void) {
    static const struct {
        SDL_Keycode sym;
        const char *plain, *shift, *alt, *ctrl, *ctrl_shift, *all;
    } keys[] = {
        {SDLK_F1, "<1B>OP", "<1B>[1;2P", "<1B>[1;3P", "<1B>[1;5P", "<1B>[1;6P", "<1B>[1;8P"},
        {SDLK_F2, "<1B>OQ", "<1B>[1;2Q", "<1B>[1;3Q", "<1B>[1;5Q", "<1B>[1;6Q", "<1B>[1;8Q"},
        {SDLK_F3, "<1B>OR", "<1B>[1;2R", "<1B>[1;3R", "<1B>[1;5R", "<1B>[1;6R", "<1B>[1;8R"},
        {SDLK_F4, "<1B>OS", "<1B>[1;2S", "<1B>[1;3S", "<1B>[1;5S", "<1B>[1;6S", "<1B>[1;8S"},
        {SDLK_F5, "<1B>[15~", "<1B>[15;2~", "<1B>[15;3~", "<1B>[15;5~", "<1B>[15;6~",
         "<1B>[15;8~"},
        {SDLK_F6, "<1B>[17~", "<1B>[17;2~", "<1B>[17;3~", "<1B>[17;5~", "<1B>[17;6~",
         "<1B>[17;8~"},
        {SDLK_F7, "<1B>[18~", "<1B>[18;2~", "<1B>[18;3~", "<1B>[18;5~", "<1B>[18;6~",
         "<1B>[18;8~"},
        {SDLK_F8, "<1B>[19~", "<1B>[19;2~", "<1B>[19;3~", "<1B>[19;5~", "<1B>[19;6~",
         "<1B>[19;8~"},
        {SDLK_F9, "<1B>[20~", "<1B>[20;2~", "<1B>[20;3~", "<1B>[20;5~", "<1B>[20;6~",
         "<1B>[20;8~"},
        {SDLK_F10, "<1B>[21~", "<1B>[21;2~", "<1B>[21;3~", "<1B>[21;5~", "<1B>[21;6~",
         "<1B>[21;8~"},
        {SDLK_F11, "<1B>[23~", "<1B>[23;2~", "<1B>[23;3~", "<1B>[23;5~", "<1B>[23;6~",
         "<1B>[23;8~"},
        {SDLK_F12, "<1B>[24~", "<1B>[24;2~", "<1B>[24;3~", "<1B>[24;5~", "<1B>[24;6~",
         "<1B>[24;8~"},
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        CHECK_STR(key(keys[i].sym, KMOD_NONE), keys[i].plain);
        CHECK_STR(key(keys[i].sym, KMOD_LSHIFT), keys[i].shift);
        CHECK_STR(key(keys[i].sym, KMOD_RSHIFT), keys[i].shift);
        CHECK_STR(key(keys[i].sym, KMOD_LALT), keys[i].alt);
        CHECK_STR(key(keys[i].sym, KMOD_LCTRL), keys[i].ctrl);
        CHECK_STR(key(keys[i].sym, KMOD_RCTRL), keys[i].ctrl);
        CHECK_STR(key(keys[i].sym, KMOD_LCTRL | KMOD_LSHIFT), keys[i].ctrl_shift);
        CHECK_STR(key(keys[i].sym, KMOD_LCTRL | KMOD_LSHIFT | KMOD_LALT), keys[i].all);
        /* The same whatever the cursor keys are set to, and under Num Lock
         * and Caps Lock; the right Alt key is AltGr, not Meta. */
        CHECK_STR(key_in(keys[i].sym, KMOD_NONE, true), keys[i].plain);
        CHECK_STR(key(keys[i].sym, KMOD_NUM | KMOD_CAPS), keys[i].plain);
        CHECK_STR(key(keys[i].sym, KMOD_RALT), keys[i].plain);
    }
    /* Keys past F12 are not sent. */
    CHECK_STR(key(SDLK_F13, KMOD_NONE), "");
}

/* Shift, Alt and Ctrl with the arrow and editing keys, as the
 * xterm-256color description lists them (kUP5, kDC3, kHOM6 and so on). */
static void test_modified_keys(void) {
    static const struct {
        SDL_Keycode sym;
        const char *start, *end; /* around the modifier's number */
    } keys[] = {
        {SDLK_UP, "<1B>[1;", "A"},      {SDLK_DOWN, "<1B>[1;", "B"},
        {SDLK_RIGHT, "<1B>[1;", "C"},   {SDLK_LEFT, "<1B>[1;", "D"},
        {SDLK_HOME, "<1B>[1;", "H"},    {SDLK_END, "<1B>[1;", "F"},
        {SDLK_INSERT, "<1B>[2;", "~"},  {SDLK_DELETE, "<1B>[3;", "~"},
        {SDLK_PAGEUP, "<1B>[5;", "~"},  {SDLK_PAGEDOWN, "<1B>[6;", "~"},
    };
    static const struct {
        Uint16 mod;
        int number;
    } mods[] = {
        {KMOD_LSHIFT, 2},
        {KMOD_RSHIFT, 2},
        {KMOD_LALT, 3},
        {KMOD_LALT | KMOD_LSHIFT, 4},
        {KMOD_LCTRL, 5},
        {KMOD_RCTRL, 5},
        {KMOD_LCTRL | KMOD_RSHIFT, 6},
        {KMOD_LCTRL | KMOD_LALT, 7},
        {KMOD_LCTRL | KMOD_LALT | KMOD_LSHIFT, 8},
        {KMOD_LCTRL | KMOD_NUM | KMOD_CAPS, 5},
        {KMOD_LSHIFT | KMOD_RALT, 2}, /* AltGr is not Meta */
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        for (size_t j = 0; j < sizeof mods / sizeof mods[0]; j++) {
            char want[32];
            snprintf(want, sizeof want, "%s%d%s", keys[i].start, mods[j].number, keys[i].end);
            CHECK_STR(key(keys[i].sym, mods[j].mod), want);
            /* ESC [ also for a program that set application cursor keys. */
            CHECK_STR(key_in(keys[i].sym, mods[j].mod, true), want);
        }
    }
    CHECK_STR(key(SDLK_LEFT, KMOD_RALT), "<1B>[D");
    CHECK_STR(key_in(SDLK_LEFT, KMOD_RALT, true), "<1B>OD");

    /* The keypad's keys take Ctrl and Alt like the keys they stand for.
     * Shift does not count there: it is what makes a digit an arrow when
     * Num Lock is on. */
    CHECK_STR(key(SDLK_KP_4, KMOD_LCTRL), "<1B>[1;5D");
    CHECK_STR(key_in(SDLK_KP_8, KMOD_LALT, true), "<1B>[1;3A");
    CHECK_STR(key(SDLK_KP_PERIOD, KMOD_LCTRL), "<1B>[3;5~");
    CHECK_STR(key(SDLK_KP_9, KMOD_LCTRL | KMOD_LALT), "<1B>[5;7~");
    CHECK_STR(key(SDLK_KP_4, KMOD_NUM | KMOD_LSHIFT | KMOD_LCTRL), "<1B>[1;5D");
    CHECK_STR(key(SDLK_KP_4, KMOD_LSHIFT), "<1B>[D");
    CHECK_STR(key(SDLK_KP_4, KMOD_NUM | KMOD_LCTRL), "");
    CHECK_STR(key(SDLK_KP_5, KMOD_LCTRL), "");
}

/* What a mouse event sends, written like the keys. */
static const char *mouse(MouseEvent what, int button, Uint16 mod, int col, int row, bool sgr) {
    static char text[128];
    char bytes[INPUT_MOUSE_MAX];
    size_t n = input_mouse(what, button, mod, col, row, sgr, bytes);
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

/* The mouse for a program that asked for it, in xterm's two forms. */
static void test_mouse(void) {
    /* SGR (mode 1006): the numbers written out, cells counted from 1, M
     * for a button going down and m for it coming up. */
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_NONE, 0, 0, true), "<1B>[<0;1;1M");
    CHECK_STR(mouse(MOUSE_RELEASE, MOUSE_LEFT, KMOD_NONE, 0, 0, true), "<1B>[<0;1;1m");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_MIDDLE, KMOD_NONE, 9, 4, true), "<1B>[<1;10;5M");
    CHECK_STR(mouse(MOUSE_RELEASE, MOUSE_RIGHT, KMOD_NONE, 79, 23, true), "<1B>[<2;80;24m");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_WHEEL_UP, KMOD_NONE, 2, 3, true), "<1B>[<64;3;4M");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_WHEEL_DOWN, KMOD_NONE, 2, 3, true), "<1B>[<65;3;4M");
    /* Moving adds 32: with the left button down, and with none. */
    CHECK_STR(mouse(MOUSE_MOTION, MOUSE_LEFT, KMOD_NONE, 5, 6, true), "<1B>[<32;6;7M");
    CHECK_STR(mouse(MOUSE_MOTION, MOUSE_NO_BUTTON, KMOD_NONE, 5, 6, true), "<1B>[<35;6;7M");
    /* Shift adds 4, Alt 8, Ctrl 16; the right Alt key is AltGr. */
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_LSHIFT, 0, 0, true), "<1B>[<4;1;1M");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_LALT, 0, 0, true), "<1B>[<8;1;1M");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_RCTRL, 0, 0, true), "<1B>[<16;1;1M");
    CHECK_STR(mouse(MOUSE_RELEASE, MOUSE_RIGHT, KMOD_LCTRL | KMOD_LALT, 0, 0, true),
              "<1B>[<26;1;1m");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_WHEEL_UP, KMOD_LCTRL, 0, 0, true), "<1B>[<80;1;1M");
    CHECK_STR(mouse(MOUSE_MOTION, MOUSE_LEFT, KMOD_LCTRL | KMOD_NUM, 0, 0, true),
              "<1B>[<48;1;1M");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_RALT, 0, 0, true), "<1B>[<0;1;1M");
    /* No limit on the column or the row. */
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_NONE, 299, 249, true), "<1B>[<0;300;250M");

    /* The old form: ESC [ M and three bytes, each 32 more than its
     * number. A button coming up is button 3, whichever it was. */
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_NONE, 0, 0, false), "<1B>[M<20>!!");
    CHECK_STR(mouse(MOUSE_RELEASE, MOUSE_LEFT, KMOD_NONE, 0, 0, false), "<1B>[M#!!");
    CHECK_STR(mouse(MOUSE_RELEASE, MOUSE_RIGHT, KMOD_NONE, 0, 0, false), "<1B>[M#!!");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_RIGHT, KMOD_NONE, 4, 2, false), "<1B>[M\"%#");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_WHEEL_UP, KMOD_NONE, 4, 2, false), "<1B>[M`%#");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_WHEEL_DOWN, KMOD_NONE, 4, 2, false), "<1B>[Ma%#");
    CHECK_STR(mouse(MOUSE_MOTION, MOUSE_LEFT, KMOD_NONE, 4, 2, false), "<1B>[M@%#");
    CHECK_STR(mouse(MOUSE_MOTION, MOUSE_NO_BUTTON, KMOD_NONE, 4, 2, false), "<1B>[MC%#");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_LCTRL, 4, 2, false), "<1B>[M0%#");
    CHECK_STR(mouse(MOUSE_RELEASE, MOUSE_LEFT, KMOD_LCTRL, 4, 2, false), "<1B>[M3%#");
    /* A byte holds a column or row up to 223 this way; past that nothing
     * is sent. */
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_NONE, 94, 0, false), "<1B>[M<20><7F>!");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_NONE, 222, 222, false), "<1B>[M<20><FF><FF>");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_NONE, 223, 0, false), "");
    CHECK_STR(mouse(MOUSE_PRESS, MOUSE_LEFT, KMOD_NONE, 0, 223, false), "");
}

void test_input(void) {
    test_mouse();
    test_paste();
    test_app_cursor_keys();
    test_keypad();
    test_function_keys();
    test_modified_keys();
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
