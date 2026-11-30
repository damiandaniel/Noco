# Shared build rules for the Noco components.
#
# A component Makefile sets PKGS, SRC and BIN (and EXTRA_LIBS if it needs
# more than pkg-config provides), then includes this file.

WARNINGS  := -Wall -Wextra -Wformat=2 -std=c11

# Hardening: fortified libc calls, stack protector, position-independent
# executables and a read-only, immediately bound GOT.
HARDENING := -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2 -fstack-protector-strong -fPIE

PKG_CFLAGS := $(shell pkg-config --cflags $(PKGS))
PKG_LIBS   := $(shell pkg-config --libs $(PKGS))

CFLAGS  += $(WARNINGS) $(HARDENING) -MMD -Iinclude -I../shell/include $(PKG_CFLAGS)
LDFLAGS += -pie -Wl,-z,relro,-z,now
LDLIBS  += $(PKG_LIBS) $(EXTRA_LIBS) -lm

OBJ = $(SRC:.c=.o)

$(BIN): $(OBJ)
	$(CC) $(LDFLAGS) $(OBJ) -o $@ $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJ) $(OBJ:.o=.d) $(BIN)

-include $(OBJ:.o=.d)

.PHONY: clean
