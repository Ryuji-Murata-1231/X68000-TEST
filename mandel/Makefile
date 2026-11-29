CC = m68k-xelf-gcc
CPPFLAGS ?=
CFLAGS = -m68000 -O2 -g -Wall -Wextra
LDFLAGS ?=
LDLIBS = -lm
TARGET = mandel.x
RUNNER ?= run68
RUN_ARGS ?=
DEPLOY_DIR ?= /e/X68_DEV/shared

.PHONY: all run deploy check clean
all: $(TARGET)

$(TARGET): mandel.c fractal.c fractal.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ mandel.c fractal.c $(LDLIBS)

mandel-test.x: test_fractal.c fractal.c fractal.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ test_fractal.c fractal.c $(LDLIBS)

# The run68x distribution installs its executable as run68.exe.
# It supports CUI checks, but cannot validate X68000 graphics.
run: $(TARGET)
	$(RUNNER) $(TARGET) $(RUN_ARGS)

deploy: $(TARGET)
	mkdir -p "$(DEPLOY_DIR)"
	cp $(TARGET) "$(DEPLOY_DIR)/mandel.x"

check: mandel-test.x $(TARGET)
	timeout 20s $(RUNNER) mandel-test.x
	timeout 20s $(RUNNER) $(TARGET) --check 0 0 1 500 2

clean:
	rm -f mandel.x mandel.x.elf mandel-test.x mandel-test.x.elf
