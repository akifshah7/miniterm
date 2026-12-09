#include "input.h"

#include <stdbool.h>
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

size_t input_key(SDL_Keycode sym, Uint16 mod, bool app_cursor, char out[INPUT_MAX]) {
    bool ctrl = (mod & KMOD_CTRL) != 0;
    bool alt = (mod & INPUT_META) != 0;
    bool shift = (mod & KMOD_SHIFT) != 0;

    sym = keypad_key(sym, mod);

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

    const char *seq = NULL;
    switch (sym) {
    case SDLK_UP:       seq = app_cursor ? "\x1bOA" : "\x1b[A"; break;
    case SDLK_DOWN:     seq = app_cursor ? "\x1bOB" : "\x1b[B"; break;
    case SDLK_RIGHT:    seq = app_cursor ? "\x1bOC" : "\x1b[C"; break;
    case SDLK_LEFT:     seq = app_cursor ? "\x1bOD" : "\x1b[D"; break;
    case SDLK_HOME:     seq = app_cursor ? "\x1bOH" : "\x1b[H"; break;
    case SDLK_END:      seq = app_cursor ? "\x1bOF" : "\x1b[F"; break;
    case SDLK_INSERT:   seq = "\x1b[2~"; break;
    case SDLK_DELETE:   seq = "\x1b[3~"; break;
    case SDLK_PAGEUP:   seq = "\x1b[5~"; break;
    case SDLK_PAGEDOWN: seq = "\x1b[6~"; break;
    default:            break;
    }
    if (seq) {
        return put(out, seq, strlen(seq), false);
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
