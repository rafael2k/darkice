AC_INIT([darksnow], [0.8.0])
AC_CONFIG_SRCDIR([darksnow.c])
AC_CONFIG_HEADERS([config.h])

AC_PROG_CC

AC_CHECK_HEADERS([libintl.h], [], [AC_MSG_ERROR([gettext is required])])
PKG_CHECK_MODULES([GTK], [gtk+-3.0 >= 3.20 glib-2.0 >= 2.52])

AC_PATH_PROG([GLIB_COMPILE_RESOURCES], [glib-compile-resources])
AS_IF([test -z "$GLIB_COMPILE_RESOURCES"],
      [AC_MSG_ERROR([glib-compile-resources is required to build DarkSnow])])

AC_CONFIG_FILES([Makefile])
AC_OUTPUT
