// Exercise large byte counts without allocating or writing gigabytes.
#include "MultiThreadedConnector.h"

class CountingSource : public Source {
public:
    bool open() override { return true; }
    bool isOpen() const throw() override { return true; }
    bool canRead(unsigned int, unsigned int) override { return true; }
    unsigned int read(void *, unsigned int n) override { return n; }
    void close() override {}
};

class CountingSink : public Sink {
public:
    std::uint64_t received = 0;
    bool open() override { return true; }
    bool isOpen() const throw() override { return true; }
    bool canWrite(unsigned int, unsigned int) override { return true; }
    unsigned int write(const void *, unsigned int n) override {
        received += n;
        return n;
    }
    void flush() override {}
    void cut() throw() override {}
    void close() override {}
};

static bool check(Connector &connector, CountingSink &sink) {
    // Nine hours of 44.1 kHz stereo s16, including a partial final block.
    const std::uint64_t target = 9ULL * 3600 * 44100 * 4;
    if (!connector.open()) return false;
    const auto count = connector.transfer(target, 1024 * 1024, 0, 0);
    connector.close();
    return count == target && sink.received == target;
}

int main() {
    auto single = new CountingSink;
    Connector basic(new CountingSource, single);
    if (!check(basic, *single)) return 1;
    auto threaded = new CountingSink;
    MultiThreadedConnector parallel(new CountingSource, threaded, false);
    return check(parallel, *threaded) ? 0 : 1;
}
