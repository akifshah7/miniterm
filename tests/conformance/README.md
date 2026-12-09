# The conformance suite

Each case is the bytes a terminal is given and the screen it has to end
up with. Nothing else: no window, no shell, no keys, no clock.

    make conformance                       # every case
    build/conformance tests/conformance/cursor-cup.txt     # one file
    build/conformance -v                   # also name the cases that pass

`make test`, and so `make check`, runs it too. A case that fails is shown
with both screens side by side.

## A case

    case: CUU 2 is two rows up
    in: one\r\ntwo\r\nthree
    in: \e[2A
    in: X
    screen:
    |one  X  |
    |two     |
    |three   |
    |        |

- `case:` and a name begin a case. The name says what is to happen.
- `in:` lines are the bytes, one after the other with nothing between
  them; several lines are only there to keep the code under test apart
  from what sets it up and what shows where the cursor went. One blank
  after the colon is not part of the bytes. `\e` is ESC, `\r` `\n` `\t`
  `\b` `\a` the control characters, `\s` a space (for one at the end of a
  line), `\\` a backslash and `\xHH` any byte. Everything else is itself,
  as UTF-8.
- `screen:` and the rows between bars are the screen at the end. The
  terminal the bytes go to is as large as the picture: as many rows, and
  as many columns as there are cells between the bars. A cell that was
  never written and one that holds a space look the same.
- Lines that begin with `#` are comments, except between the rows of a
  screen. The first lines of each file say what its code is to do.

Every case is given to a new terminal twice, all at once and one byte at
a time, and has to end with its screen both times.

Where the cursor ends is not part of a case. A case shows it by writing a
character there, the `X` above.

## What is here

The cursor movement codes, one file each: CUU, CUD, CUF, CUB, CNL, CPL,
CHA, HPA, HPR, VPA, VPR, CUP and HVP. For each: its number, no number
and 0; the edge of the screen it stops at; what it does after a character
was written in the last column, where the cursor waits for the next
character before it goes to a new row; and, for those that move by rows,
the scroll region.

The erase codes, one file each: EL (in line) and ED (in display). For
each: no number, 0, 1 and 2, and for ED 3; that the cursor's own cell
goes and the cursor stays; the first and last cell of what can be erased;
a number that means nothing; what it does after a character was written
in the last column; and, for ED, the scroll region, which does not hold
it.

The character sets, one file: `ESC ( 0` and `ESC ( B`, the 32 characters
of the VT100's graphics set and those that are not among them, the
second set with `ESC )`, SO and SI, and what keeps the sets or changes
them: the end of a line, moving and erasing, DECSC and DECRC, a full
reset, the alternate screen, and a set that is neither of the two. A
screen there shows each picture as the character Unicode has for it.

Not here yet: everything else. For the cursor codes, origin mode (DECOM)
and left and right margins, which miniterm does not have. For the erase
codes, the colour the erased cells get, which a screen of text does not
show, the lines ED 3 erases, which are not on the screen, and ECH and
the selective erase codes (DECSEL, DECSED).

## Where the screens come from

They are what the codes do in xterm, written down by hand from the
standard (ECMA-48), xterm's list of control sequences and, for the stops
at the scroll region and the last column, what xterm's own code does as
remembered. There is no xterm on the development machine to try them on.

tmux is there, and `tests/conformance/tmux.sh` gives every case to it and
compares. A character of the graphics set is a letter with a mark on its
cell to tmux, which `tmux.sh` turns into the picture before it compares.
tmux 3.4 shows the same screen for 167 of the 195 cases. The 28 others,
and why the cases stay as they are:

- 16 are HPR and VPR, which tmux does not have: the `X` is written where
  the cursor was. (The seventeenth case of those two, VPR in the last
  row, moves nothing in either.)
- 2 are CUB after a character in the last column. tmux counts the cursor
  as being one column past the last, so one column back is the last
  column; xterm, and the VT100 before it, count it as being in the last
  column, and go to the one before. xterm counts as tmux does only when
  reverse wraparound is switched on.
- 1 is VPA after a character in the last column: tmux goes to the row
  and still starts a new row for the next character. With CUU and CUD it
  does not, as in the cases.
- 8 are EL and ED after a character in the last column, four each, and
  come from the same count. To tmux the cursor is past the last column:
  erasing from the cursor on erases nothing of that row, and the next
  character goes to a new row whatever was erased. In xterm the cursor
  is in the last column: its character is erased with the rest (which is
  how a status line that fills the row exactly and ends with `ESC [ K`
  loses its last character there), and an erase that takes in that
  column means the next character is written in it, not on a new row.
  The first half of that is well known; the second is xterm's code as
  remembered, and the least sure thing in these files.
- 1 is the British character set named after the graphics set
  (`ESC ( 0`, then `ESC ( A`). tmux knows the graphics set and ASCII and
  nothing else, and goes on drawing lines. xterm has the British set,
  whose letters are letters; miniterm does not have it and shows ASCII
  for it, which is the same but for the pound sign that set has in the
  place of `#`.

When a case fails, or tmux differs on a new one, the question is which
of the three is wrong: the case, miniterm or tmux.
