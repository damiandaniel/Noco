PKGS = glib-2.0 gdk-pixbuf-2.0 cairo cairo-xlib x11
EXTRA_LIBS = -lXext
BIN = noco-wm
SRC = $(wildcard src/*.c) $(addprefix ../shell/src/,config.c render.c wallpaper.c shape.c wintitle.c singleton.c xprop.c spawn.c)

include ../mk/common.mk
