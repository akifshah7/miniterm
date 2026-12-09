CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -O2
CPPFLAGS = -D_XOPEN_SOURCE=700 -MMD -MP $(shell pkg-config --cflags sdl2)
LDLIBS = $(shell pkg-config --libs sdl2) -lX11 -lz

# Where things are built. "make check-asan" builds a second copy in build/asan.
B = build

SRC = $(wildcard src/*.c)
OBJ = $(SRC:src/%.c=$(B)/obj/%.o)

# Everything except the window and event loop can be tested without a display.
CORE_OBJ = $(filter-out $(B)/obj/main.o $(B)/obj/app.o $(B)/obj/script.o $(B)/obj/xerror.o,$(OBJ))
TEST_SRC = $(wildcard tests/*.c)
TEST_OBJ = $(TEST_SRC:tests/%.c=$(B)/obj/tests/%.o) $(CORE_OBJ)
CONFORMANCE_OBJ = $(B)/obj/tests/conformance/conformance.o $(CORE_OBJ)

$(B)/miniterm: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ) $(LDLIBS)

$(B)/unit-tests: $(TEST_OBJ)
	$(CC) $(CFLAGS) -o $@ $(TEST_OBJ) -lz

# The conformance suite: bytes in, the screen that has to come of them. The
# cases are the tests/conformance/*.txt files (see the README.md there).
$(B)/conformance: $(CONFORMANCE_OBJ)
	$(CC) $(CFLAGS) -o $@ $(CONFORMANCE_OBJ) -lz

# Test helper: sends a window the WM_DELETE_WINDOW message.
$(B)/send-wm-delete: tools/send-wm-delete.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -o $@ $< -lX11

# Test helper: lists the windows a command opens and closes.
$(B)/count-windows: tools/count-windows.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -D_XOPEN_SOURCE=700 -o $@ $< -lX11

# Test helper: an X error that is read while SDL shuts down.
$(B)/late-x-error: tools/late-x-error.c src/xerror.c src/xerror.h
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ tools/late-x-error.c src/xerror.c $(LDLIBS)

# Writes the table of character widths again, from the C library on this
# machine (see tools/width-table.c). Not part of the build: the table is
# kept in the repository.
width-table: tools/width-table.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -D_XOPEN_SOURCE=700 -o $(B)/width-table $<
	$(B)/width-table >$(B)/width_table.h
	mv $(B)/width_table.h src/width_table.h

# Test helper: reads an X selection, or owns one, as another program would.
$(B)/x-selection: tools/x-selection.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -D_XOPEN_SOURCE=700 -o $@ $< -lX11

# Test helper: what a window is called on the display.
$(B)/window-title: tools/window-title.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -o $@ $< -lX11

$(B)/obj/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(B)/obj/tests/%.o: tests/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -Isrc $(CFLAGS) -c -o $@ $<

# Unit tests, the conformance suite, then mistakes on the command line: no
# display needed.
test: $(B)/unit-tests $(B)/conformance $(B)/miniterm
	@mkdir -p scratch
	$(B)/unit-tests
	$(B)/conformance
	BUILD=$(B) tests/cli.sh

# The conformance suite alone.
conformance: $(B)/conformance
	$(B)/conformance

# End-to-end tests: the real program in a window on a virtual display.
e2e: $(B)/miniterm $(B)/send-wm-delete $(B)/x-selection $(B)/count-windows $(B)/late-x-error \
     $(B)/window-title
	BUILD=$(B) tests/e2e/run.sh

check: test e2e

# Everything in "make check" again, built with the address and undefined
# behaviour sanitizers. Any report from them ends the program with a nonzero
# exit status, which fails the test it happened in. Leak checking is off: the
# window system libraries leak at exit.
SANITIZE = -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
check-asan:
	ASAN_OPTIONS=detect_leaks=0:abort_on_error=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(MAKE) B=build/asan CFLAGS="$(CFLAGS) $(SANITIZE)" check

# A scripted session of ls and echo on a virtual display. The screen is saved
# to scratch/demo.txt and scratch/demo.png. The shell gets an empty home
# folder, so it reads none of your settings and writes no history.
demo: $(B)/miniterm
	PS1='$$ ' tools/headless $(B)/miniterm --script examples/demo.script
	@cat scratch/demo.txt
	@echo "(picture: scratch/demo.png)"

clean:
	rm -rf build

.PHONY: test conformance e2e check check-asan demo clean width-table

-include $(OBJ:.o=.d) $(TEST_OBJ:.o=.d) $(CONFORMANCE_OBJ:.o=.d)
