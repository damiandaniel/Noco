CC = gcc
PKGS = gdk-pixbuf-2.0 x11
CFLAGS = -Wall -Wextra -std=c11 -I../shell/include $(shell pkg-config --cflags $(PKGS))
LDLIBS = $(shell pkg-config --libs $(PKGS))

SRC = src/showcase.c ../shell/src/singleton.c
OBJ = $(SRC:.c=.o)
BIN = noco-showcase

$(BIN): $(OBJ)
	$(CC) $(OBJ) -o $(BIN) $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJ) $(BIN)

.PHONY: clean
