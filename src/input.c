#include "input.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "util.h"

static size_t put(char out[INPUT_MAX], const char *bytes, size_t len, bool esc_prefix) {
    size_t n = 0;
    if (esc_prefix) {
        out[n++] = 0x1B;
    }
    memcpy(out + n, bytes, len);
    return n + len;
}

/* Ctrl with a key gives the control character of the same name: Ctrl+C is
 * 0x03, Ctrl+[ is ESC. Returns -1 if the key has none. */
static int control_char(SDL_Keycode sym, bool shift) {
    if (sym >= 'a' && sym <= 'z') {
        return sym - 'a' + 1;
    }
    switch (sym) {
    case SDLK_SPACE:
    case '@':
    case '2':
        return 0x00;
    case '[':
    case '3':
        return 0x1B;
    case '\\':
    case '4':
        return 0x1C;
    case ']':
    case '5':
        return 0x1D;
    case '^':
    case '6':
        return 0x1E;
    case '_':
    case '7':
        return 0x1F;
    case '/':
        return shift ? 0x7F : 0x1F; /* ? is Shift+/ where they share a key */
    case '-':
        return shift ? 0x1F : -1;
    case '?':
    case '8':
        return 0x7F;
    default:
        return -1;
    }
}

/* The key that a key of the keypad stands for when it is not typing its
 * digit; SDLK_UNKNOWN when it is, or stands for nothing. Other keys are
 * themselves. */
static SDL_Keycode keypad_key(SDL_Keycode sym, Uint16 mod) {
    SDL_Keycode key;
    switch (sym) {
    case SDLK_KP_7:      key = SDLK_HOME;     break;
    case SDLK_KP_8:      key = SDLK_UP;       break;
    case SDLK_KP_9:      key = SDLK_PAGEUP;   break;
    case SDLK_KP_4:      key = SDLK_LEFT;     break;
    case SDLK_KP_5:      key = SDLK_UNKNOWN;  break;
    case SDLK_KP_6:      key = SDLK_RIGHT;    break;
    case SDLK_KP_1:      key = SDLK_END;      break;
    case SDLK_KP_2:      key = SDLK_DOWN;     break;
    case SDLK_KP_3:      key = SDLK_PAGEDOWN; break;
    case SDLK_KP_0:      key = SDLK_INSERT;   break;
    case SDLK_KP_PERIOD: key = SDLK_DELETE;   break;
    default:             return sym;
    }
    bool digits = (mod & KMOD_NUM) && !(mod & KMOD_SHIFT);
    return digits ? SDLK_UNKNOWN : key;
}

/* The number xterm puts into a key's sequence for the modifiers held with
 * it: 1 for none, plus 1 for Shift, 2 for Alt and 4 for Ctrl. */
static int modifier_number(bool shift, bool alt, bool ctrl) {
    return 1 + (shift ? 1 : 0) + (alt ? 2 : 0) + (ctrl ? 4 : 0);
}

/* F1 to F12, counted from 1. F1 to F4 are the VT100's PF keys and end in
 * P, Q, R, S; the rest are numbered as on the VT220, which skips 16 and
 * 22. With a modifier (m above 1), F1 to F4 change from ESC O to
 * ESC [ 1 ; m and the rest take ; m after their number. */
static size_t function_key(int number, int m, char out[INPUT_MAX]) {
    static const int codes[] = {15, 17, 18, 19, 20, 21, 23, 24};
    char seq[16];
    if (number <= 4) {
        char letter = (char)('P' + number - 1);
        if (m == 1) {
            snprintf(seq, sizeof seq, "\x1bO%c", letter);
        } else {
            snprintf(seq, sizeof seq, "\x1b[1;%d%c", m, letter);
        }
    } else if (m == 1) {
        snprintf(seq, sizeof seq, "\x1b[%d~", codes[number - 5]);
    } else {
        snprintf(seq, sizeof seq, "\x1b[%d;%d~", codes[number - 5], m);
    }
    return put(out, seq, strlen(seq), false);
}

/* The arrow keys, Home and End, which end in a letter, and Insert, Delete,
 * Page Up and Page Down, which are a number and a tilde. With a modifier
 * the letter keys are ESC [ 1 ; m and the letter whatever the program set
 * the cursor keys to, and the others take ; m after their number. Returns
 * 0 for any other key. */
static size_t editing_key(SDL_Keycode sym, int m, bool app_cursor, char out[INPUT_MAX]) {
    char letter = 0;
    int number = 0;
    switch (sym) {
    case SDLK_UP:       letter = 'A'; break;
    case SDLK_DOWN:     letter = 'B'; break;
    case SDLK_RIGHT:    letter = 'C'; break;
    case SDLK_LEFT:     letter = 'D'; break;
    case SDLK_HOME:     letter = 'H'; break;
    case SDLK_END:      letter = 'F'; break;
    case SDLK_INSERT:   number = 2; break;
    case SDLK_DELETE:   number = 3; break;
    case SDLK_PAGEUP:   number = 5; break;
    case SDLK_PAGEDOWN: number = 6; break;
    default:            return 0;
    }
    char seq[16];
    if (letter && m == 1) {
        snprintf(seq, sizeof seq, "\x1b%c%c", app_cursor ? 'O' : '[', letter);
    } else if (letter) {
        snprintf(seq, sizeof seq, "\x1b[1;%d%c", m, letter);
    } else if (m == 1) {
        snprintf(seq, sizeof seq, "\x1b[%d~", number);
    } else {
        snprintf(seq, sizeof seq, "\x1b[%d;%d~", number, m);
    }
    return put(out, seq, strlen(seq), false);
}

size_t input_key(SDL_Keycode sym, Uint16 mod, bool app_cursor, char out[INPUT_MAX]) {
    bool ctrl = (mod & KMOD_CTRL) != 0;
    bool alt = (mod & INPUT_META) != 0;
    bool shift = (mod & KMOD_SHIFT) != 0;

    /* On the keypad Shift says which of a key's two meanings is wanted,
     * so there it is not a modifier of the key that results. */
    SDL_Keycode pressed = sym;
    sym = keypad_key(sym, mod);
    int m = modifier_number(shift && sym == pressed, alt, ctrl);

    if (sym >= SDLK_F1 && sym <= SDLK_F12) {
        return function_key((int)(sym - SDLK_F1) + 1, m, out);
    }
    size_t n = editing_key(sym, m, app_cursor, out);
    if (n > 0) {
        return n;
    }

    /* Keys that send a single byte; Alt puts ESC in front of it. */
    switch (sym) {
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        return put(out, "\r", 1, alt);
    case SDLK_BACKSPACE:
        return put(out, ctrl ? "\b" : "\x7f", 1, alt);
    case SDLK_TAB:
        if (shift) {
            return put(out, "\x1b[Z", 3, false);
        }
        return put(out, "\t", 1, alt);
    case SDLK_ESCAPE:
        return put(out, "\x1b", 1, alt);
    default:
        break;
    }

    if (ctrl) {
        int c = control_char(sym, shift);
        if (c >= 0) {
            char byte = (char)c;
            return put(out, &byte, 1, alt);
        }
    }
    return 0;
}

size_t input_mouse(MouseEvent what, int button, Uint16 mod, int col, int row, bool sgr,
                   char out[INPUT_MOUSE_MAX]) {
    int b = button;
    if (what == MOUSE_RELEASE && !sgr) {
        b = MOUSE_NO_BUTTON;
    }
    b += (mod & KMOD_SHIFT ? 4 : 0) + (mod & INPUT_META ? 8 : 0) + (mod & KMOD_CTRL ? 16 : 0) +
         (what == MOUSE_MOTION ? 32 : 0);
    if (sgr) {
        return (size_t)snprintf(out, INPUT_MOUSE_MAX, "\x1b[<%d;%d;%d%c", b, col + 1, row + 1,
                                what == MOUSE_RELEASE ? 'm' : 'M');
    }
    if (col + 1 > 223 || row + 1 > 223) {
        return 0;
    }
    out[0] = 0x1B;
    out[1] = '[';
    out[2] = 'M';
    out[3] = (char)(32 + b);
    out[4] = (char)(32 + col + 1);
    out[5] = (char)(32 + row + 1);
    return 6;
}

char *input_paste(const char *utf8, bool bracketed, size_t *len) {
    static const char begin[] = "\x1b[200~", end[] = "\x1b[201~";
    const unsigned char *in = (const unsigned char *)utf8;
    char *out = xmalloc(strlen(utf8) + sizeof begin + sizeof end);
    size_t n = 0;
    if (bracketed) {
        memcpy(out, begin, sizeof begin - 1);
        n = sizeof begin - 1;
    }
    for (; *in; in++) {
        if (*in == '\n' || *in == '\r') {
            if (*in == '\r' && in[1] == '\n') {
                in++; /* CR LF is one end of line */
            }
            out[n++] = '\r';
        } else if (*in == 0xC2 && in[1] >= 0x80 && in[1] <= 0x9F) {
            in++; /* a control character of the second set, U+0080 to U+009F */
        } else if (*in == '\t' || (*in >= 0x20 && *in != 0x7F)) {
            out[n++] = (char)*in;
        }
    }
    if (bracketed) {
        memcpy(out + n, end, sizeof end - 1);
        n += sizeof end - 1;
    }
    *len = n;
    return out;
}
