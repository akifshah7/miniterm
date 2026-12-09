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
    # device control string, a character set miniterm does not have,
    # keypad mode, cursor shape, bracketed paste, and three that mean
    # nothing at all.
    scene 'unknown codes' '\033[3;1H\033[2Kab\033[?12hcd\033[>4;2mef\033]1;an icon\007gh\033]52;c;aGk=\033\\ij\033P+q544e\033\\kl\033(Amn\033=op\033[2 qqr\033[?2004hst\033[?9999h\033[1;2;3z\033_nothing\033\\'
    ;;
charsets)
    # The VT100's two character sets. ESC ( 0 makes the first the graphics
    # set, in which the small letters and a few signs are the pieces of a
    # frame and other pictures, and ESC ( B makes it ASCII again; ESC ) 0
    # and ESC ) B do that for the second, and the control characters SO
    # and SI say which of the two is in use. Every scene ends with both
    # sets ASCII and the first in use, as it found them.
    #
    # All 32 characters of the graphics set from column 3, sixteen on row
    # 2 and sixteen on row 4: a blank, a diamond, a chequerboard, HT, FF,
    # CR, LF, a degree sign, plus-minus, NL, VT, four corners and a
    # crossing; then the line at five heights, four tees, the upright
    # line, less-or-equal, greater-or-equal, pi, not-equal, a pound sign
    # and a dot. X after the last, in ASCII again.
    scene 'the graphics set' '\033[2;3H\033(0_`abcdefghijklmn\033[4;3Hopqrstuvwxyz{|}~\033(BX'
    # A frame of two boxes on rows 2 to 4 with a word in each, written in
    # ASCII between the uprights, and on rows 5 and 6 its lower half,
    # drawn around what the pattern has there. X after the last corner.
    scene 'a frame' '\033[2;3H\033(0lqqqwqqqk\033[3;3Hx\033(Bone\033(0x\033(Btwo\033(0x\033[4;3Htqqqnqqqu\033[5;3Hx\033[5;7Hx\033[5;11Hx\033[6;3Hmqqqvqqqj\033(BX'
    # The second set is made the graphics set, and nothing changes until
    # SO: rows 2 to 4 have a box drawn after SO at column 3 and the same
    # letters after SI beside it. Then the second set is ASCII again, and
    # the qq after SO on row 4 are letters. X after them.
    scene 'SO and SI' '\033)0\033[2;3H\016lqqk\017lqqk\033[3;3H\016x\017xx\016x\017\033[4;3H\016mqqj\017mqqj\033)B\016qq\017X'
    # The sets are saved and restored with the cursor. Row 2: saved in the
    # graphics set at column 3, four q written in ASCII, restored, and two
    # more are lines over the first two. Row 4: the same with the other
    # pair of codes, the second set and SO. X on row 4, column 5, where
    # the cursor is after the two lines.
    scene 'saved with cursor' '\033[2;3H\033(0\0337\033(Bqqqq\0338qq\033[4;3H\033(B\033)0\016\033[s\017qqqq\033[uqq\033)B\017X'
    # REP repeats the line that was written, not the letter that was
    # sent: six of them on row 2 from column 3. A set that is not there
    # is taken for ASCII: on row 4 a line, then a q after the British set
    # was named, a line again, and a q after the Dutch one. What names a
    # third set changes nothing: one more line after ESC * B. X after it,
    # in ASCII again.
    scene 'repeated, not there' '\033[2;3H\033(0q\033[5b\033[4;3Hq\033(Aq\033(0q\033(4q\033(0\033*Bq\033(BX'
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
utf8)
    # Characters outside ASCII, and bytes that are not UTF-8. Every byte
    # is written as a number here, so that this file stays plain ASCII.
    #
    # Characters of two, three and four bytes take one cell each. Row 2: an
    # e with an accent, the euro sign and U+10348 from column 3, X after
    # them at column 6. Row 4: twenty characters, five of them outside
    # ASCII, fill the row and no more; ^ under the last.
    scene 'UTF-8 characters' '\033[2;3H\303\251\342\202\254\360\220\215\210X\033[4;1H\303\207a co\303\273te 5 \302\243, l\303\240-bas\033[B^'
    # A character that is cut short is one replacement character, U+FFFD,
    # and what follows it is all there. Row 1: cut short after one byte of
    # two, two of three and three of four, with a letter after each. Row 2:
    # twice with a whole character next. Row 3: with an escape sequence
    # next, which puts X at column 10. Row 4: with a line end next; Y is at
    # the start of row 5.
    scene 'UTF-8 cut short' '\033[1;3H\303A\342\202B\360\237\230C\033[2;3H\342\202\303\251\360\237\303\251X\033[3;3H\342\202\033[3;10HX\033[4;3H\360\237\230\r\nY'
    # Bytes that are no UTF-8 at all, with a letter after each run. Row 1:
    # FF, FE and two continuation bytes that continue nothing, one U+FFFD
    # each. Row 2: NUL written in two bytes (C0 80) and a surrogate (ED A0
    # 80). Row 3: NUL in three bytes (E0 80 80) and a number past the last
    # character (F4 90 80 80). In these four no byte can follow the one
    # before it, so there is one U+FFFD per byte. Row 4: one continuation
    # byte too many after a whole character.
    scene 'UTF-8 bad bytes' '\033[1;3H\377A\376B\200C\277D\033[2;3H\300\200A\355\240\200B\033[3;3H\340\200\200A\364\220\200\200B\033[4;3H\303\251\251X'
    # Two characters arriving in four pieces, cut inside each: U+10348 and
    # an e with an accent at row 3, column 5, and X after them. The pauses
    # make each piece a read of its own.
    begin 'UTF-8 in 4 reads'
    grid
    for piece in '\033[3;5H\360' '\220\215' '\210\303' '\251X'; do
        printf "$piece"
        [ -n "$bytes" ] || sleep 0.2
    done
    name 'UTF-8 in 4 reads'
    # All of Latin-1, U+00A0 to U+00FF, sixteen to a row from column 3, in
    # the order of their numbers. The first of row 1 is the no-break
    # space, which is blank. In UTF-8 they are C2 A0 to C2 BF and C3 80 to
    # C3 BF.
    sixteen() { # ROW FIRST-BYTE and the first two digits of the second, twice
        printf '\033[%s;3H' "$1"
        for digits in "$3" "$4"; do
            for last in 0 1 2 3 4 5 6 7; do
                printf "\\$2\\$digits$last"
            done
        done
    }
    begin 'Latin-1'
    grid
    sixteen 1 302 24 25
    sixteen 2 302 26 27
    sixteen 3 303 20 21
    sixteen 4 303 22 23
    sixteen 5 303 24 25
    sixteen 6 303 26 27
    name 'Latin-1'
    ;;
wide)
    # Characters that are two cells wide, and characters that take no
    # cell. The bytes are numbers, as in the utf8 group. The ones used:
    #   \346\227\245  \346\234\254  \350\252\236  \344\270\255
    #       four Chinese characters, called 1, 2, 3 and 4 below
    #   \360\237\230\200  an emoji, U+1F600
    #   \357\274\241      a fullwidth A, U+FF21
    #
    # Row 2: 1, 2 and 3 from column 3 take columns 3 to 8, and X is at
    # column 9. Row 4: a, the emoji, b, the fullwidth A and X from column
    # 3: X is at column 9 again.
    scene 'wide characters' '\033[2;3H\346\227\245\346\234\254\350\252\236X\033[4;3Ha\360\237\230\200b\357\274\241X'
    # Row 2: 1 written at column 19 fills the last two cells; the cursor
    # waits in the last column, and X goes to the start of row 3. Row 4:
    # 2 written at column 20 does not fit in the one cell that is left: it
    # goes to the start of row 5 whole, X is at row 5, column 3, and the
    # last cell of row 4 is empty.
    scene 'wide at the edge' '\033[2;19H\346\227\245X\033[4;20H\346\234\254X'
    # 1, 2 and 3 from column 3 on rows 2, 4 and 6, and then something
    # written over half of 2, which leaves a blank where its other half
    # was. Row 2: x on its first half, column 5. Row 4: y on its second
    # half, column 6. Row 6: 4 written at column 4, over the second half
    # of 1 and the first of 2: both are gone, column 3 is blank, and X at
    # column 6 is where the second half of 2 was.
    scene 'wide written over' '\033[2;3H\346\227\245\346\234\254\350\252\236\033[2;5Hx\033[4;3H\346\227\245\346\234\254\350\252\236\033[4;6Hy\033[6;3H\346\227\245\346\234\254\350\252\236\033[6;4H\344\270\255X'
    # The same three, and an erase that takes half of 2: all of 2 goes.
    # Row 2: EL from its second half, column 6: blank from column 5 on.
    # Row 4: ECH of one cell on its first half: columns 5 and 6 blank, 3
    # still there. Row 6: EL 1 up to its first half: blank up to column 6,
    # 3 still there.
    scene 'wide erased' '\033[2;3H\346\227\245\346\234\254\350\252\236\033[2;6H\033[K\033[4;3H\346\227\245\346\234\254\350\252\236\033[4;5H\033[X\033[6;3H\346\227\245\346\234\254\350\252\236\033[6;5H\033[1K'
    # Cells inserted and deleted. Row 2: ICH of two cells at column 6, the
    # second half of 2: 2 is gone (columns 5 to 8 are blank) and 3 is two
    # cells further right, at columns 9 and 10. Row 4: DCH of one cell at
    # column 3, the first half of 1: a blank is left for its other half
    # and 2 and 3 follow at columns 4 to 7. Row 6: 3 written at columns
    # 18 and 19 and two cells inserted at the start of the row, which
    # push its second half off the edge: column 20 is blank. X is at
    # column 1.
    scene 'wide moved' '\033[2;3H\346\227\245\346\234\254\350\252\236\033[2;6H\033[2@\033[4;3H\346\227\245\346\234\254\350\252\236\033[4;3H\033[P\033[6;18H\350\252\236\033[6;1H\033[2@X'
    # Characters that take no cell: what follows is where it would be
    # without them, and they stay with the character before them (the
    # marks group has more of that). Row 2: e and a combining accent (U+0301), X at column
    # 4. Row 4: a heart (U+2764, one cell) and the variation selector
    # that makes it an emoji (U+FE0F), X at column 4. Row 6: three emoji
    # with a joiner (U+200D) between two, which is how a family is
    # written: six cells, X at column 9.
    scene 'no cell' '\033[2;3He\314\201X\033[4;3H\342\235\244\357\270\217X\033[6;3H\360\237\221\250\342\200\215\360\237\221\251\342\200\215\360\237\221\247X'
    # REP repeats a wide character. Row 2: 1 and two more from column 3,
    # X at column 9. Row 4: 2 at column 17 and two more: the second fills
    # the row, the third is at the start of row 5, X at row 5, column 3.
    scene 'REP of wide' '\033[2;3H\346\227\245\033[2bX\033[4;17H\346\234\254\033[2bX'
    ;;
marks)
    # Combining marks: characters that take no cell and stay with the
    # character before them, in its cell. In UTF-8 the marks from U+0300
    # to U+033F are \314 and one more byte:
    grave='\314\200' acute='\314\201' circumflex='\314\202' tilde='\314\203'
    macron='\314\204' overline='\314\205' breve='\314\206' dot='\314\207'
    diaeresis='\314\210' hook='\314\211' ring='\314\212' acutes='\314\213'
    caron='\314\214' horn='\314\233' dot_below='\314\243' comma='\314\246'
    cedilla='\314\247' ogonek='\314\250' low_line='\314\262' stroke='\314\266'
    short_stroke='\314\265' solidus='\314\270' short_solidus='\314\267'
    wide='\346\227\245' # U+65E5, two cells
    # Row 2: e and an acute accent from column 3, X at column 4. Row 4: a
    # wide character with the accent, X at column 5. Row 6: a with three
    # marks, of which a cell keeps the first two, X at column 4.
    scene 'marks kept' "\\033[2;3He${acute}X\\033[4;3H${wide}${acute}X\\033[6;3Ha${acute}${dot_below}${diaeresis}X"
    # A mark after a character in the last column goes on it and the wrap
    # is still owed. Row 2: e at column 20 with the accent, X at the start
    # of row 3. Row 4: the wide character in columns 19 and 20 with the
    # accent, X at the start of row 5. Row 6: a mark at column 1, with
    # nothing before it on its line: it is not kept, and X is at column 1.
    scene 'mark at the edge' "\\033[2;20He${acute}X\\033[4;19H${wide}${acute}X\\033[6;1H${acute}X"
    # A mark goes on the character before the cursor, wherever the cursor
    # came from. Row 2: xyz from column 3, the cursor put on z, a
    # diaeresis: it is on y. Row 4: columns 3 and 4 erased, the cursor
    # moved one cell right, an accent: it is on the blank in column 3. Row
    # 6: the wide character at column 3, the cursor moved back onto its
    # second half, an accent: it is on the wide character. X at column 5.
    scene 'mark after a move' "\\033[2;3Hxyz\\033[2;5H${diaeresis}\\033[4;3H\\033[2X\\033[C${acute}\\033[6;3H${wide}\\033[D${acute}\\033[CX"
    # The marks go where the cell goes and are gone with its character.
    # Row 2: e with an accent and o with a diaeresis from column 3, and u
    # written on the first: a plain u. Row 4: e, o and u with their marks,
    # and ECH on the second: a plain blank. Row 6: e with an accent at
    # column 3 and two cells inserted there: it is at column 5 with its
    # accent, and X at column 3.
    scene 'marked cells change' "\\033[2;3He${acute}o${diaeresis}\\033[2;3Hu\\033[4;3He${acute}o${diaeresis}u${diaeresis}\\033[4;4H\\033[X\\033[6;3He${acute}\\033[6;3H\\033[2@X"
    # The picture is what counts in the last two. Row 1: letters with a
    # mark that Latin-1 has as one character, sent as letter and mark. Row
    # 2: the same seven as that one character; the two rows are drawn
    # alike. Row 3: capitals and tall letters, which get a row shorter,
    # and i and j, which lose their dot. Row 4: marks under the letter and
    # more over it. Row 5: two marks on one letter. Row 6: lines under,
    # over and through, which go on from cell to cell, and strokes.
    plain 'accents' "e${acute} a${grave} o${circumflex} n${tilde} u${diaeresis} a${ring} c${cedilla}\\r\\n\\303\\251 \\303\\240 \\303\\264 \\303\\261 \\303\\274 \\303\\245 \\303\\247\\r\\nE${acute} S${caron} Z${caron} C${caron} O${acutes} U${ring} h${circumflex} t${caron} i${tilde} j${circumflex}\\r\\ne${ogonek} s${comma} t${comma} d${dot_below} o${macron} u${breve} e${dot} g${breve} z${dot} c${caron}\\r\\ne${circumflex}${acute} o${horn}${hook} u${horn}${dot_below} e${dot_below}${circumflex} A${ring}${acute} O${horn}${acute}\\r\\na${low_line}b${low_line}c${low_line} x${overline}y${overline}z${overline} s${stroke}t${stroke}r${stroke} =${solidus} o${short_stroke} l${short_solidus}"
    # Rows 1 and 2: an accented e and a capital with a caron, plain, bold,
    # italic, underlined, in reverse, dim, red, and on blue. The accent
    # is part of the letter in each.
    styles() { # LETTER-WITH-MARK
        printf "$1 \\033[1m$1\\033[m \\033[3m$1\\033[m \\033[4m$1\\033[m \\033[7m$1\\033[m \\033[2m$1\\033[m \\033[31m$1\\033[m \\033[44m$1\\033[m"
    }
    plain 'marks and styles' "$(styles "e${acute}")\\r\\n$(styles "S${caron}")"
    ;;
boxes)
    # Box drawing and block elements, on an empty 40x21 screen with the
    # name on row 21. The pictures are what counts here: the text of the
    # screen shows which character is in which cell, the picture how it
    # is drawn.
    name_row=21
    # All 160 of them, U+2500 to U+259F, in the order of their numbers,
    # sixteen to a row, with a blank between two and an empty row between
    # two rows so that each stands alone: rows 1 to 15 are box drawing,
    # rows 17 and 19 block elements. In UTF-8 they are E2 94 80 to E2 96
    # 9F.
    apart() { # SECOND-BYTE and the first two digits of the third, twice
        for digits in "$2" "$3"; do
            for last in 0 1 2 3 4 5 6 7; do
                printf "\\342\\$1\\$digits$last "
            done
        done
        printf '\r\n\r\n'
    }
    begin 'U+2500 to U+259F'
    printf '\033[m\033[2J\033[H'
    for second in 224 225; do
        apart $second 20 21
        apart $second 22 23
        apart $second 24 25
        apart $second 26 27
    done
    apart 226 20 21
    apart 226 22 23
    name 'U+2500 to U+259F'
    # Drawings as programs make them, from fixtures/boxes.txt. Rows 1 to
    # 5: a frame with a cross in it in light, heavy, double and rounded
    # lines, and one of dashed lines. Rows 6 to 10: the same frame in the
    # four mixtures of single with double and light with heavy lines;
    # beside it diagonals, then the blocks from an eighth to full height,
    # the shades, and the blocks from an eighth to full width. In the
    # picture every line goes on from cell to cell without a gap.
    begin 'lines that join'
    printf '\033[m\033[2J\033[H'
    sed 's/$/\r/' tests/e2e/fixtures/boxes.txt
    name 'lines that join'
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
    # What a scroll brings in. Rows 1 to 3 are a scroll region, and a line
    # in red that is longer than the row is written on its last row: where
    # it wraps the region scrolls, and the row that comes in is plain, so
    # row 3 is red as far as the text goes and no further. Rows 4 to 7 are
    # another, and a line feed on its last row with green in force brings
    # in a row that is green all the way: row 7.
    plain 'scroll with background' '\033[1;3r\033[3;1H\033[41ma red line longer than the row is wide, wrapping\033[m\033[4;7r\033[7;1H\033[42mline feed\r\n\033[m\033[r\033[m'
    ;;
esac

if [ -z "$bytes" ]; then
    printf '\033[2J\033[H'
    stty echo
fi
