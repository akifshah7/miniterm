CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -O2

build/miniterm: src/main.c
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ src/main.c

clean:
	rm -rf build

.PHONY: clean
