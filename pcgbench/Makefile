CC = m68k-xelf-gcc
CFLAGS = -m68000 -O2 -g -Wall -Wextra -fno-strict-aliasing
TARGET = pcgbench.x
.PHONY: all check run deploy clean
all: $(TARGET)
$(TARGET): pcgbench.c measure.c measure.h copy.S
	$(CC) $(CFLAGS) -o $@ pcgbench.c measure.c copy.S
test-measure.x: test_measure.c measure.c measure.h
	$(CC) $(CFLAGS) -o $@ test_measure.c measure.c
check: $(TARGET) test-measure.x
	timeout 20s run68 test-measure.x
	timeout 20s run68 $(TARGET) --check
	timeout 20s run68 $(TARGET) --check --bytes 1024 --samples 32 --tick-us 16
run: $(TARGET)
	run68 $(TARGET) --check
deploy: $(TARGET)
	cp $(TARGET) /e/X68_DEV/shared/PCGBENCH.X
clean:
	rm -f pcgbench.x pcgbench.x.elf test-measure.x test-measure.x.elf
