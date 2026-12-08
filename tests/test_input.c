#include "input.h"
#include "test.h"

/* The bytes for a key, with unprintable ones written as <XX>. */
static const char *key(SDL_Keycode sym, Uint16 mod) {
    static char text[64];
    char bytes[INPUT_MAX];
    size_t n = input_key(sym, mod, bytes);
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

void test_input(void) {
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
