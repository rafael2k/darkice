AC_INIT([darksnow], [0.7.2])
AC_CONFIG_SRCDIR([darksnow.c])
AC_CONFIG_HEADERS([config.h])

AC_PROG_CC

AC_CHECK_HEADERS([libintl.h], [], [AC_MSG_ERROR([gettext is required])])
PKG_CHECK_MODULES([GTK], [gtk+-3.0 >= 3.20 glib-2.0 >= 2.52])

AC_CONFIG_FILES([Makefile])
AC_OUTPUT
