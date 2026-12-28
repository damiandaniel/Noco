# Top-level Makefile for Noco.
#
#   make                  build every component
#   make install          install into $(PREFIX), honouring DESTDIR
#   make uninstall        remove what "make install" installed
#   make clean            remove build products
#   make lint             shellcheck the scripts, then build with -Werror
#   make test             build noco-wm with AddressSanitizer and run tests/wm.sh
#
# Variables: PREFIX (default /usr/local), DESTDIR, XSESSIONSDIR, MANDIR.

PREFIX       ?= /usr/local
BINDIR       ?= $(PREFIX)/bin
APPLICATIONSDIR ?= $(PREFIX)/share/applications
XSESSIONSDIR ?= /usr/share/xsessions
MANDIR       ?= $(PREFIX)/share/man

COMPONENTS = wm panel launcher notifyd screenshot
PROGRAMS   = noco-wm noco-panel noco-launcher noco-notifyd noco-screenshot
MAN1       = $(addsuffix .1,$(PROGRAMS) noco-session)

# The components compile the shared sources in shell/ into the same object
# files, so they must be built one after another, never in parallel.
.NOTPARALLEL:

all:
	@for dir in $(COMPONENTS); do $(MAKE) -C $$dir || exit 1; done

clean:
	@for dir in $(COMPONENTS) showcase; do $(MAKE) -C $$dir clean; done

install: all
	install -Dm755 wm/noco-wm $(DESTDIR)$(BINDIR)/noco-wm
	install -Dm755 panel/noco-panel $(DESTDIR)$(BINDIR)/noco-panel
	install -Dm755 launcher/noco-launcher $(DESTDIR)$(BINDIR)/noco-launcher
	install -Dm755 notifyd/noco-notifyd $(DESTDIR)$(BINDIR)/noco-notifyd
	install -Dm755 screenshot/noco-screenshot $(DESTDIR)$(BINDIR)/noco-screenshot
	install -Dm755 session/noco-session $(DESTDIR)$(BINDIR)/noco-session
	install -Dm644 screenshot/noco-screenshot.desktop $(DESTDIR)$(APPLICATIONSDIR)/noco-screenshot.desktop
	install -Dm644 session/noco.desktop $(DESTDIR)$(XSESSIONSDIR)/noco.desktop
	for page in $(MAN1); do install -Dm644 man/$$page $(DESTDIR)$(MANDIR)/man1/$$page || exit 1; done
	install -Dm644 man/noco.conf.5 $(DESTDIR)$(MANDIR)/man5/noco.conf.5

uninstall:
	rm -f $(addprefix $(DESTDIR)$(BINDIR)/,$(PROGRAMS) noco-session)
	rm -f $(DESTDIR)$(APPLICATIONSDIR)/noco-screenshot.desktop
	rm -f $(DESTDIR)$(XSESSIONSDIR)/noco.desktop
	rm -f $(addprefix $(DESTDIR)$(MANDIR)/man1/,$(MAN1))
	rm -f $(DESTDIR)$(MANDIR)/man5/noco.conf.5
	rm -rf $(DESTDIR)$(PREFIX)/share/fonts/noco
	if [ -f $(DESTDIR)$(PREFIX)/share/icons/AdwaitaLegacy/.installed-by-noco ]; then \
		rm -rf $(DESTDIR)$(PREFIX)/share/icons/AdwaitaLegacy; fi

# Needs shellcheck.
lint:
	shellcheck install.sh scripts/install-assets.sh session/noco-session tests/wm.sh
	@$(MAKE) clean
	CFLAGS=-Werror $(MAKE) all
	@$(MAKE) clean

# The other tests need Xvfb, xdotool, xwininfo and xprop. The sanitizer build is removed
# afterwards, pass or fail, so it never gets mixed into a normal build.
test:
	@mkdir -p tests/build
	$(CC) -Wall -Wextra -std=c11 -Ipanel/include -o tests/build/app-match \
		tests/app-match.c panel/src/appmatch.c $$(pkg-config --cflags --libs gio-unix-2.0)
	tests/build/app-match; status=$$?; rm -rf tests/build; exit $$status
	@$(MAKE) -C wm clean
	CFLAGS="-g -fsanitize=address" LDFLAGS="-fsanitize=address" $(MAKE) -C wm
	tests/wm.sh wm/noco-wm; status=$$?; $(MAKE) -C wm clean; exit $$status

.PHONY: all clean install uninstall lint test
