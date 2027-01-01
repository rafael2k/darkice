// DarkIce - SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DARKICE_OGG_DUMP_H
#define DARKICE_OGG_DUMP_H

#include <cstring>
#include <vector>
#include <ogg/ogg.h>
#include "FileSink.h"

// An Icecast source can fail between the header and body of an Ogg page.
// Keep one complete page until its successor arrives. On disconnect discard
// the partial page and mark the last complete page EOS before the next login.
class OggDump final : public FileSink {
    ogg_sync_state sync{};
    std::vector<unsigned char> last;
    long headerSize = 0;

    void commit(bool finish) {
        if (last.empty()) return;
        if (finish && !(last[5] & 4)) {
            last[5] |= 4;
            ogg_page page{last.data(), headerSize, last.data() + headerSize,
                          static_cast<long>(last.size()) - headerSize};
            ogg_page_checksum_set(&page);
        }
        unsigned int written = FileSink::write(last.data(), last.size());
        if (written != last.size())
            throw Exception(__FILE__, __LINE__, "incomplete Ogg dump page");
        last.clear();
    }

    using FileSink::operator=;
    OggDump(const OggDump &) = delete;
    OggDump &operator=(const OggDump &) = delete;

public:
    OggDump(const char *section, const char *path, bool dated, const char *format)
        : FileSink(section, path, dated, format) {
        ogg_sync_init(&sync);
    }

    ~OggDump() override { ogg_sync_clear(&sync); }

    unsigned int write(const void *buf, unsigned int len) override {
        if (!isOpen() || !len) return 0;
        char *data = ogg_sync_buffer(&sync, len);
        if (!data) throw Exception(__FILE__, __LINE__, "cannot buffer Ogg dump page");
        std::memcpy(data, buf, len);
        ogg_sync_wrote(&sync, len);
        ogg_page page;
        while (ogg_sync_pageout(&sync, &page) > 0) {
            commit(false);
            headerSize = page.header_len;
            last.assign(page.header, page.header + page.header_len);
            last.insert(last.end(), page.body, page.body + page.body_len);
            if (ogg_page_eos(&page)) commit(true);
        }
        return len;
    }

    void close() override {
        ogg_sync_reset(&sync);
        try {
            commit(true);
        } catch (...) {
            last.clear();
            FileSink::close();
            throw;
        }
        FileSink::close();
    }
};
#endif
