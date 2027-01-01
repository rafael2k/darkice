// Test file name helpers. Distributed under the DarkIce license.
#include "Util.h"
#include <string>

static bool dated(const char *name, const char *expected) {
    // A format without conversions keeps the result independent of the clock.
    char *s = Util::fileAddDate(name, "-DATE");
    const bool ok = std::string(s) == expected;
    delete[] s;
    return ok;
}

int main() {
    if (!dated("show.ogg", "show-DATE.ogg")) return 1;
    if (!dated("show", "show-DATE")) return 1;
    if (!dated("show.tar.gz", "show.tar-DATE.gz")) return 1;
    if (!dated("/srv/radio/show.ogg", "/srv/radio/show-DATE.ogg")) return 1;
    // A dot in a directory name is not the file extension.
    if (!dated("/srv/radio.d/show.ogg", "/srv/radio.d/show-DATE.ogg")) return 1;
    if (!dated("/srv/radio.d/show", "/srv/radio.d/show-DATE")) return 1;
    if (!dated("./show", "./show-DATE")) return 1;
    return dated("../archive/show", "../archive/show-DATE") ? 0 : 1;
}
