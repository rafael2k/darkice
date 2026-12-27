# DarkSnow - A GUI for DarkIce
# Copyright (C) 2004-2027 Rafael Diniz
# SPDX-License-Identifier: GPL-2.0-or-later

bin_PROGRAMS = darksnow
AM_CPPFLAGS = $(GTK_CFLAGS) -DDARKSNOW_VERSION='"$(DARKSNOW_VERSION)"' \
              -DLOCALEDIR='"$(localedir)"' -DUSE_TOOLTIP
AM_CFLAGS = -Wall
LDADD = $(GTK_LIBS)
darksnow_SOURCES = darksnow.c backend.c backend.h interface.c interface.h config_files.c config_files.h \
                   tooltips.c tooltips.h global.h constants.h
nodist_darksnow_SOURCES = darksnow-resources.c

check_PROGRAMS = test-gui
test_gui_SOURCES = test-gui.c $(darksnow_SOURCES)
nodist_test_gui_SOURCES = $(nodist_darksnow_SOURCES)
test_gui_CPPFLAGS = $(AM_CPPFLAGS) -DDARKSNOW_TEST
TESTS = test-gui
if BUILD_DARKICE
AM_CPPFLAGS += -DBUILD_DARKICE
if TEST_OPUS
TESTS += test-combined.sh
endif
endif
LOG_COMPILER = xvfb-run -a env GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_A11Y=none \
               G_DEBUG=fatal-criticals GSETTINGS_BACKEND=memory

darksnow-resources.c: $(srcdir)/darksnow.gresource.xml $(srcdir)/icon/darksnow.png
	$(GLIB_COMPILE_RESOURCES) --sourcedir=$(srcdir) --generate-source --target=$@ $<

darksnow.mo: $(srcdir)/po/pt_BR.po
	$(MSGFMT) --check $< -o $@

ptdir = $(localedir)/pt_BR/LC_MESSAGES
nodist_pt_DATA = darksnow.mo
dist_man_MANS = man/darksnow.1
desktopdir = $(datadir)/applications
dist_desktop_DATA = darksnow.desktop
icondir = $(datadir)/icons/hicolor/32x32/apps
dist_icon_DATA = icon/darksnow.png
docsdir = $(datadir)/darksnow
dist_docs_DATA = documentation/CHANGES

EXTRA_DIST = test-combined.sh README darksnow.gresource.xml po/pt_BR.po documentation/CREDITS \
             documentation/LICENSE documentation/README.en documentation/README.pt_BR \
             documentation/slack-desc documentation/darksnow.png
CLEANFILES = darksnow-resources.c darksnow.mo

.PHONY: make_pkg install_pkg upgrade_pkg
make_pkg: all
	rm -rf slack
	$(MAKE) install DESTDIR="$(abs_builddir)/slack"
	$(MKDIR_P) slack/install slack$(prefix)/doc/darksnow
	$(INSTALL_DATA) $(srcdir)/documentation/slack-desc slack/install/slack-desc
	$(INSTALL_DATA) $(srcdir)/documentation/README.* $(srcdir)/documentation/LICENSE slack$(prefix)/doc/darksnow
	cd slack && makepkg -c y -l n ../darksnow-$(DARKSNOW_VERSION)-`uname -m`-1rd.tgz
install_pkg: make_pkg
	/sbin/installpkg darksnow-$(DARKSNOW_VERSION)-`uname -m`-1rd.tgz
upgrade_pkg: make_pkg
	/sbin/upgradepkg darksnow-$(DARKSNOW_VERSION)-`uname -m`-1rd.tgz
