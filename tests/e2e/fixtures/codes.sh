#!/bin/sh
# Sends escape codes to the terminal, one scene at a time, for the codes-*
# scripts:
#
#     sh tests/e2e/fixtures/codes.sh GROUP
#
# Every scene starts on a cleared 20x7 screen with rows 1 to 6 filled with
# the letters a to f, a 5 in every fifth column and a 0 in every tenth, so
# that each cell can be told from its neighbours. Then come the bytes of the
# scene. Where the cursor ended up is marked: with an X written at the
# cursor, or, where that would hide what the code did to the cursor's own
# cell, with a ^ in the row below it. Last, the name of the scene goes on
# row 7, and the scene waits for Enter.
#
# The clearing, the cursor positioning (ESC [ row ; column H) and the ESC [ B
# that puts the ^ below the cursor are codes too; the cursor group has the
# scenes that show those.
#
#     sh tests/e2e/fixtures/codes.sh GROUP bytes
#
# writes the same bytes to a file or pipe instead of a terminal, without
# waiting: for each scene its name, a NUL, everything the scene sends, and a
# NUL. The unit tests feed these to the terminal in pieces
# (tests/test_scenes.c).
bytes=${2:-}
[ -n "$bytes" ] || stty -echo

begin() { # NAME
    [ -z "$bytes" ] || printf '%s\0' "$1"
}

grid() {
    printf '\033[2J\033[H'
    for letter in a b c d e; do
        row=$letter$letter$letter$letter
        printf '%s\r\n' "${row}5${row}0${row}5${row}0"
    done
    printf 'ffff5ffff0ffff5ffff0'
}

name_row=7
name() { # NAME [keep]: keep leaves what is on that row already
    printf '\033[%s;1H' "$name_row"
    [ "${2:-}" = keep ] || printf '\033[2K'
    printf '%s' "$1"
    if [ -n "$bytes" ]; then
        printf '\0'
    else
        read -r _
    fi
}

scene() { # NAME BYTES [keep]
    begin "$1"
    grid
    printf "$2"
    name "$1" "${3:-}"
}

# The colour scenes have no pattern: they start on an empty 40x8 screen in
# the default colours, and their name goes on row 8. Each one ends with
# ESC [ m, so that the name and the next scene start from the defaults.
plain() { # NAME BYTES
    begin "$1"
    printf '\033[m\033[2J\033[H'
    printf "$2"
    name "$1"
}

case $1 in
cursor)
    scene 'CUU ESC[2A' '\033[5;10H\033[2AX'
    scene 'CUD ESC[3B' '\033[2;10H\033[3BX'
    scene 'CUF ESC[12C' '\033[4;3H\033[12CX'
    scene 'CUB ESC[7D' '\033[4;18H\033[7DX'
    scene 'CUP ESC[5;17H ESC[H' '\033[5;17HX\033[HY'
    scene 'HVP ESC[2;13f' '\033[2;13fX'
    scene 'CHA ESC[16G' '\033[5;5H\033[16GX'
    scene 'HPA ESC[9`' '\033[5;5H\033[9`X'
    scene 'VPA ESC[6d' '\033[2;17H\033[6dX'
    scene 'CNL ESC[3E' '\033[2;17H\033[3EX'
    scene 'CPL ESC[2F' '\033[6;17H\033[2FX'
    scene 'HPR ESC[10a' '\033[3;4H\033[10aX'
    scene 'VPR ESC[4e' '\033[1;8H\033[4eX'
    # Too far in each direction, from row 3: ^ v < > mark where the cursor
    # stopped. The v lands on row 7, so that row is not cleared for the name.
    scene 'edges ESC[99A B C D' \
        '\033[3;10H\033[99A^\033[3;10H\033[99D<\033[3;10H\033[99C>\033[3;20H\033[99Bv' keep
    ;;
erase)
    scene 'EL ESC[K' '\033[3;10H\033[K\033[B^'
    scene 'EL ESC[1K' '\033[3;10H\033[1K\033[B^'
    scene 'EL ESC[2K' '\033[3;10H\033[2K\033[B^'
    scene 'ED ESC[J' '\033[3;10H\033[J\033[B^'
    scene 'ED ESC[1J' '\033[3;10H\033[1J\033[B^'
    scene 'ED ESC[2J' '\033[3;10H\033[2J\033[B^'
    scene 'ECH ESC[5X' '\033[3;10H\033[5X\033[B^'
    ;;
edit)
    scene 'ICH ESC[3@' '\033[3;10H\033[3@\033[B^'
    scene 'DCH ESC[3P' '\033[3;10H\033[3P\033[B^'
    scene 'IL ESC[2L' '\033[3;10H\033[2LX'
    scene 'DL ESC[2M' '\033[3;10H\033[2MX'
    ;;
scroll)
    scene 'SU ESC[2S' '\033[4;10H\033[2SX'
    scene 'SD ESC[2T' '\033[4;10H\033[2TX'
    # The region is rows 2 to 5 from here on. Setting it sends the cursor to
    # the top left corner, marked H. Every scene ends by making the region
    # the whole screen again.
    scene 'DECSTBM ESC[2;5r' '\033[2;5rH\033[5;1H\r\nnew 1\r\nnew 2\033[r'
    scene 'SU in rows 2-5' '\033[2;5r\033[4;10H\033[SX\033[r'
    scene 'SD in rows 2-5' '\033[2;5r\033[4;10H\033[TX\033[r'
    scene 'IND ESC D' '\033[2;5r\033[5;10H\033DX\033[r'
    scene 'RI ESC M' '\033[2;5r\033[2;10H\033MX\033[r'
    scene 'NEL ESC E' '\033[2;5r\033[5;10H\033EX\033[r'
    scene 'IL in rows 2-5' '\033[2;5r\033[3;10H\033[LX\033[r'
    scene 'DL in rows 2-5' '\033[2;5r\033[3;10H\033[MX\033[r'
    scene 'CUU CUD in rows 2-5' '\033[2;5r\033[4;10H\033[99AX\033[4;15H\033[99BY\033[r'
    # A full reset with the region set, the pen reversed and the cursor in
    # the middle, and then six lines.
    scene 'RIS ESC c' '\033[2;5r\033[7m\033[4;10H\033cnew 1\r\nnew 2\r\nnew 3\r\nnew 4\r\nnew 5\r\nnew 6X'
    ;;
alt)
    # The other screen. A scene may end there, so each one starts by going
    # back to the first (ESC [ ? 47 l, which does that and nothing else).
    back() { # NAME BYTES
        begin "$1"
        printf '\033[?47l'
        grid
        printf "$2"
        name "$1"
    }
    # There: blank, with the cursor where it was on the first screen, row
    # 3, column 7. The name of the scene is written there too.
    back 'DECSET 1049 there' '\033[3;7H\033[?1049hthe other\033[5;2HscreenX'
    # There and back. In reverse video on row 3, column 7, the other screen
    # is asked for; nine lines go through it in plain text and the cursor
    # ends in its last row. Back on the first screen nothing has changed, and
    # the cursor and reverse video are as they were: X.
    back 'DECSET DECRST 1049' '\033[3;7H\033[7m\033[?1049h\033[m\033[Ho1\r\no2\r\no3\r\no4\r\no5\r\no6\r\no7\r\no8\r\no9\033[?1049lX\033[m'
    # 47 does not blank the other screen: "kept" was written there on an
    # earlier visit. Nor does it move the cursor: X at row 4, column 4.
    back 'DECSET 47 keeps' '\033[?1049h\033[2;3Hkept\033[?1049l\033[4;4H\033[?47hX'
    # Nor on the way back: the ! written there moved the cursor one to the
    # right, and that is where X is on the first screen, underlined like
    # the !.
    back 'DECRST 47 cursor' '\033[2;5H\033[4m\033[?47h!\033[?47lX\033[m'
    # 1047 blanks the other screen on leaving it: "gone" is gone when 47
    # shows it again. X where the cursor was left, row 4, column 4.
    back 'DECRST 1047 blanks' '\033[?1047h\033[2;3Hgone\033[?1047l\033[4;4H\033[?47hX'
    # 1048 is the saved cursor by another name.
    back 'DECSET DECRST 1048' '\033[3;10H\033[?1048h\033[6;15Haway\033[?1048lX'
    # A program that fills the window: it hides the cursor, asks for the
    # other screen, application cursor keys and the application keypad,
    # draws, and undoes all four in reverse order when it is done.
    back 'in and out like vim' '\033[4;12H\033[?1049h\033[?1h\033=\033[?25l\033[H\033[2Jtext\r\n~\r\n~\033[7;1H:q\033[?25h\033[?1l\033>\033[?1049lX'
    [ -n "$bytes" ] || printf '\033[?47l'
    ;;
save)
    scene 'DECSC DECRC ESC 7 8' '\033[3;10H\0337\033[6;15Haway\0338X'
    scene 'SCOSC SCORC ESC[s u' '\033[5;15H\033[s\033[1;1Haway\033[uX'
    ;;
parser)
    # One sequence, ESC [ 3 ; 10 H, arriving in four pieces, and another,
    # ESC [ K on row 5, in two. The pauses make each piece a read of its own.
    begin 'split into 5 reads'
    grid
    for piece in '\033' '[' '3;1' '0HX\033[5;10H\033[' 'K'; do
        printf "$piece"
        [ -n "$bytes" ] || sleep 0.2
    done
    name 'split into 5 reads'
    # Sequences miniterm does not act on, between pairs of letters on row 3:
    # a blinking cursor, a keyboard mode, an icon's name and a text for the
    # clipboard (strings, ended the two ways a string can end), a
    # device control string, a character set, keypad mode, cursor shape,
    # bracketed paste, and three that mean nothing at all.
    scene 'unknown codes' '\033[3;1H\033[2Kab\033[?12hcd\033[>4;2mef\033]1;an icon\007gh\033]52;c;aGk=\033\\ij\033P+q544e\033\\kl\033(Bmn\033=op\033[2 qqr\033[?2004hst\033[?9999h\033[1;2;3z\033_nothing\033\\'
    ;;
title)
    # The window's title. Nothing of a title shows on the screen, and the
    # cursor stays where it was: X on row 3, column 5.
    scene 'OSC 0 sets the title' '\033[3;5H\033]0;first title\007X'
    # The other number, ended the other way, with characters outside
    # ASCII: an e with an accent and a euro sign. X on row 4, column 5.
    scene 'OSC 2 ended by ST' '\033[4;5H\033]2;caf\303\251 \342\202\254 second\033\\X'
    # A title is put away, another is set, and the first is taken back: the
    # title is "the shell" again. X on row 2, column 9.
    scene 'title put away, back' '\033]2;the shell\007\033[22;0t\033]2;an editor\007\033[2;9HX\033[23;0t'
    # Two are put away, with the other two ways to write that, and the one
    # put away last comes back, written the way vim writes it: "two". X on
    # row 5, column 9.
    scene 'two put away' '\033]2;one\007\033[22;2t\033]2;two\007\033[22t\033]2;three\007\033[23;0;0t\033[5;9HX'
    # What is not a title leaves "stays" standing: the icon's name, a
    # title without a semicolon, another string, the question what the
    # title is, and the icon's name put away. X on row 6, column 3.
    scene 'not titles' '\033]0;stays\007\033]1;an icon\007\033]2\007\033]3;a=b\007\033[21t\033[22;1t\033[6;3HX'
    # An empty title is no title: the window goes by its own name. X on
    # row 1, column 1.
    scene 'an empty title' '\033]2;\007\033[1;1HX'
    ;;
rep)
    # REP repeats the character just printed. Row 1: an e with an accent,
    # three more times. Row 3: a dash at column 5 and five more, X after
    # them at column 11. Row 5: without a number it is once.
    scene 'REP ESC[5b' '\033[1;5H\303\251\033[3bX\033[3;5H-\033[5bX\033[5;5H#\033[bX'
    # Ten = signs from row 3, column 17: four fit, the other six go on at
    # the start of row 4, as if they had been typed. X at row 4, column 7.
    scene 'REP at the edge' '\033[3;17H=\033[9bX'
    # Only what was printed last can be repeated. After moving the cursor
    # (row 2), after a carriage return (row 4) and after a change of
    # colours (row 6) there is nothing to repeat: X is where the cursor was
    # and no second copy of the letter appears.
    scene 'REP with nothing' '\033[2;5Ha\033[2;10H\033[3bX\033[4;5Hb\r\033[3bX\033[6;5Hc\033[m\033[3bX'
    ;;
colour)
    name_row=8
    # The eight colours and their bright versions, as text colour and as
    # background; 39 and 49 go back to the default of each.
    plain 'SGR 16 colours' '\033[30m30 \033[31m31 \033[32m32 \033[33m33 \033[34m34 \033[35m35 \033[36m36 \033[37m37\r\n\033[90m90 \033[91m91 \033[92m92 \033[93m93 \033[94m94 \033[95m95 \033[96m96 \033[97m97\r\n\033[39m\033[40m40 \033[41m41 \033[42m42 \033[43m43 \033[44m44 \033[45m45 \033[46m46 \033[47m47\r\n\033[100m100 \033[101m101 \033[102m102 \033[103m103 \033[104m104 \033[105m105 \033[106m106 \033[107m107\r\n\033[49mdefault \033[31;44m31;44 \033[39m39 \033[49m49\033[m'
    # The palette of 256. Row 1: the corners of the colour cube as text
    # colour. Row 2: backgrounds from black to red and from black to blue
    # through the cube. Row 3: every third grey. Row 4: the first sixteen
    # are the same colours as 30-37 and 90-97. Row 5: the same codes written
    # with colons. Row 6: a number past 255 and a code cut short change
    # nothing.
    plain 'SGR 256 colours' '\033[38;5;16m16 \033[38;5;21m21 \033[38;5;46m46 \033[38;5;51m51 \033[38;5;196m196 \033[38;5;201m201 \033[38;5;226m226 \033[38;5;231m231\033[m\r\n\033[48;5;16m  \033[48;5;52m  \033[48;5;88m  \033[48;5;124m  \033[48;5;160m  \033[48;5;196m  \033[m \033[48;5;17m  \033[48;5;18m  \033[48;5;19m  \033[48;5;20m  \033[48;5;21m  \033[m\r\n\033[48;5;232m  \033[48;5;235m  \033[48;5;238m  \033[48;5;241m  \033[48;5;244m  \033[48;5;247m  \033[48;5;250m  \033[48;5;253m  \033[48;5;255m  \033[m\r\n\033[38;5;1m5;1 \033[31m31 \033[38;5;9m5;9 \033[91m91\033[m\r\n\033[38:5:208m38:5:208\033[m \033[48:5:27m48:5:27\033[m\r\n\033[38;5;256m5;256 \033[38;5m5 only\033[m'
    # Colours given as red, green and blue. Row 1: text colours. Row 2: a
    # run of backgrounds from red to blue. Rows 3 and 4: the two ways of
    # writing it with colons. Row 5: both at once. Row 6: a number past 255
    # changes nothing.
    plain 'SGR direct colours' '\033[38;2;255;128;0morange \033[38;2;0;200;255msky \033[38;2;255;255;255mwhite\033[m\r\n\033[48;2;255;0;0m  \033[48;2;223;0;32m  \033[48;2;191;0;64m  \033[48;2;159;0;96m  \033[48;2;127;0;128m  \033[48;2;95;0;160m  \033[48;2;63;0;192m  \033[48;2;31;0;224m  \033[48;2;0;0;255m  \033[m\r\n\033[38:2::0:255:0m38:2::0:255:0\033[m\r\n\033[38:2:255:0:255m38:2:255:0:255\033[m\r\n\033[38;2;0;0;0;48;2;255;255;0m black on yellow \033[m\r\n\033[38;2;300;0;0m300;0;0\033[m'
    # Row 1: each attribute alone. Row 2: each switched on and off again by
    # its own code, in green. Row 3: all five at once. Row 4: reverse with
    # colours. Row 5: 22 ends bold and dim together; underline written with
    # a colon, and 4:0 to end it. Row 6: dim and bold in a colour. Row 7:
    # the attributes are saved and restored with the cursor (ESC 7, ESC 8).
    plain 'SGR attributes' '\033[1mbold\033[m \033[2mdim\033[m \033[3mitalic\033[m \033[4munderline\033[m \033[7mreverse\033[m\r\n\033[32m\033[1mbold\033[22m \033[2mdim\033[22m \033[3mitalic\033[23m \033[4munderline\033[24m \033[7mreverse\033[27m plain\033[m\r\n\033[1;2;3;4;7mall five\033[0m none\r\n\033[31;44m red on blue \033[7m reversed \033[m\r\n\033[1;2mbold dim\033[22m neither \033[4:3mcurly\033[4:0m off\r\n\033[2;31mdim red\033[m \033[31mred\033[m \033[1;31mbold red\033[m\r\n\033[1;3;35m\0337\033[m\0338saved\033[m plain'
    # Cells that are erased, and blank cells that come in, take the
    # background colour in force. Row 1: EL after two letters. Row 2: ECH of
    # five cells. Row 3: DCH of two characters brings two cells in at the
    # end of the row. Row 4: ICH opens three. Row 5: IL opens a row. Rows 6
    # to 8: ED to the end of the screen; the name then clears row 8 in the
    # default colour.
    plain 'erase with background' '\033[44mEL\033[K\r\n\033[42mECH\033[5X\033[m\r\n\033[mabcdef\033[3D\033[41m\033[2P\033[m\r\n\033[mabcdef\033[3D\033[45m\033[3@\033[m\r\nfive\r\033[43m\033[L\033[m\033[6;1H\033[46m\033[J\033[m'
    ;;
esac

if [ -z "$bytes" ]; then
    printf '\033[2J\033[H'
    stty echo
fi
