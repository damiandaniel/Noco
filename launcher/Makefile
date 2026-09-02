CC = gcc
PKGS = gtk+-3.0 cairo-xlib x11 glib-2.0 gio-2.0
CFLAGS = -Wall -Wextra -std=c11 -Iinclude -I../shell/include $(shell pkg-config --cflags $(PKGS))
LDLIBS = -lm $(shell pkg-config --libs $(PKGS)) -lXext

SRC = src/launcher.c ../shell/src/wallpaper.c ../shell/src/config.c ../shell/src/render.c ../shell/src/shape.c ../shell/src/theme_css.c
OBJ = $(SRC:.c=.o)
BIN = noco-launcher

$(BIN): $(OBJ)
	$(CC) $(OBJ) -o $(BIN) $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJ) $(BIN)

.PHONY: clean
