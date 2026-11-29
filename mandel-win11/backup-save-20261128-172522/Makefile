CC = gcc
WINDRES = windres
CPPFLAGS =
CFLAGS = -std=c11 -O2 -g -Wall -Wextra
LDFLAGS = -municode -mwindows -static -static-libgcc
LDLIBS = -lcomctl32 -lgdi32 -luser32 -lm
TARGET = mandel-win11.exe

.PHONY: all run check clean
all: $(TARGET)

mandel-res.o: mandel.rc resource.h mandel.manifest
	$(WINDRES) --codepage=65001 -i mandel.rc -o $@

$(TARGET): mandel_win.c fractal.c fractal.h view.c view.h resource.h mandel-res.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ mandel_win.c fractal.c view.c mandel-res.o $(LDLIBS)

test-fractal.exe: test_fractal.c fractal.c fractal.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -static -static-libgcc -o $@ test_fractal.c fractal.c -lm

test-view.exe: test_view.c view.c view.h fractal.c fractal.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -static -static-libgcc -o $@ test_view.c view.c fractal.c -lm

check: test-fractal.exe test-view.exe
	./test-fractal.exe
	./test-view.exe

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) test-fractal.exe test-view.exe mandel-res.o
