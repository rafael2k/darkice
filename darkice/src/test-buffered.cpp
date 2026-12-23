// Test buffering under backpressure. Distributed under the DarkIce license.
#include "BufferedSink.h"
#include <algorithm>
#include <string>

class ShortWriter : public Sink {
public:
    unsigned int limit;
    std::string bytes;

    ShortWriter() : limit(0) {}
    bool open() { return true; }
    bool isOpen() const throw() { return true; }
    bool canWrite(unsigned int, unsigned int) { return true; }
    unsigned int write(const void *data, unsigned int n) {
        n = std::min(n, limit);
        bytes.append(static_cast<const char *>(data), n);
        return n;
    }
    void flush() {}
    void cut() throw() {}
    void close() {}
};

int main() {
    ShortWriter *sink = new ShortWriter;
    BufferedSink buffer(sink, 12);
    // A writable sink may temporarily accept zero bytes. Then force
    // short writes on both sides of the wrap point and flush with len=0.
    buffer.write("abcdefgh", 8);
    sink->limit = 2;
    buffer.write("ij", 2);
    if (sink->bytes != "abcd") return 1;
    sink->limit = 0;
    buffer.write("klm", 3);
    sink->limit = 1;
    buffer.flush();
    if (sink->bytes != "abcdefghijklm") return 1;
    buffer.write("nop", 3);
    if (sink->bytes != "abcdefghijklmnop") return 1;

    // Filling the ring exactly must fail, not look like an empty queue.
    sink->limit = 0;
    try {
        buffer.write("abcdefghijkl", 12);
        return 1;
    } catch (const Exception &) {
        if (buffer.isOpen() || !buffer.open()) return 1;
    }
    sink->limit = 1;
    buffer.write("q", 1);
    return sink->bytes == "abcdefghijklmnopq" ? 0 : 1;
}
