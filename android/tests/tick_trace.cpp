// From repo root: c++ -std=c++20 -O2 -UNDEBUG -Iandroid/native android/tests/tick_trace.cpp -o /tmp/tick-test && /tmp/tick-test
#include "tick_trace.h"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <sys/wait.h>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;
namespace tick = tls_tick;

int main() {
    char path[] = "/tmp/tls-tick-XXXXXX";
    assert(mkdtemp(path));
    const auto file = fs::path(path) / "ticks.csv";
    constexpr uint32_t manager = 0x80021000, primary = 0x90001100, other = 0x80100000;
    std::unordered_map<uint32_t, uint32_t> mem{
        {0x8087f8a0, manager}, {manager, 0x80794920}, {manager + 0x48, primary},
        {primary + 0x528, std::bit_cast<uint32_t>(-1.25f)},
        {primary + 0x52c, std::bit_cast<uint32_t>(2.f)},
        {primary + 0x530, std::bit_cast<uint32_t>(3.f)},
        {primary + 0x538, std::bit_cast<uint32_t>(.75f)},
        {primary + 0x570, std::bit_cast<uint32_t>(.5f)},
    };
    auto read = [&](uint32_t addr) { return mem.at(addr); };
    auto record = [](std::ifstream& src) {
        std::string line;
        assert(std::getline(src, line));
        std::istringstream stream(line);
        std::vector<std::string> fields;
        while (std::getline(stream, line, ',')) fields.push_back(line);
        assert(fields.size() == 16);
        return fields;
    };

    tick::player(other, read);
    assert(!tick::active());
    assert(tick::start(path, false));
    assert(!tick::start(path, true));
    tick::player(0x817ffb00, read);  // would cross end of MEM1
    tick::player(0x93fffffc, read);
    tick::player(primary + 1, read);
    tick::player(primary, read);
    tick::player(other, read);  // nonleader cannot overwrite the sample
    tick::input(128, .5f, -1.f);
    tick::tick(1, true, false, false);
    tick::resume();
    tick::state.resumed -= std::chrono::microseconds(250);
    tick::tick(2, false, true, true);
    mem[primary + 0x528] = std::bit_cast<uint32_t>(std::numeric_limits<float>::infinity());
    tick::player(primary, read);
    tick::tick(3, true, false, false);

    // A shared export lock in another process must fail while recording.
    const auto child = fork();
    assert(child >= 0);
    if (child == 0) {
        const int reader = open(file.c_str(), O_RDONLY);
        assert(reader >= 0);
        struct flock lock{};
        lock.l_type = F_RDLCK;
        lock.l_whence = SEEK_SET;
        _exit(fcntl(reader, F_SETLK, &lock) < 0 && (errno == EACCES || errno == EAGAIN) ? 0 : 1);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    tick::finish();
    {
        std::ifstream src(file);
        std::string first;
        assert(std::getline(src, first) && first + "\n" == tick::header);
        auto a = record(src), b = record(src), c = record(src);
        assert(a[0] == "30" && a[1] == "1" && a[3] == "0" && a[4] == "1" && a[7] == "1");
        assert(a[8] == "-1.25" && a[9] == "2" && a[10] == "3" && a[11] == "0.75" && a[12] == "0.5");
        assert(a[13] == "128" && a[14] == "0.5" && a[15] == "-1");
        assert(std::stoll(b[3]) >= 250 && b[4] == "0" && b[5] == "1" && b[6] == "1");
        assert(b[7] == "0" && b[8] == "0" && c[7] == "0" && !std::getline(src, first));
    }

    assert(tick::start(path, true));
    for (unsigned i = 1; i <= tick::capacity + 1; ++i) tick::tick(i, true, false, false);
    assert(!tick::active());
    tick::finish();
    assert(fs::file_size(file) < 8 * 1024 * 1024);
    {
        std::ifstream src(file);
        std::string line;
        assert(std::getline(src, line));
        auto a = record(src);
        assert(a[0] == "60" && a[13] == "0");
        unsigned n = 1;
        while (std::getline(src, line)) ++n;
        assert(n == tick::capacity);
    }
    fs::create_hard_link(file, fs::path(path) / "other");
    assert(!tick::start(path, false));
    fs::remove(file);
    fs::create_symlink("other", file);
    assert(!tick::start(path, false));
    fs::remove(file);
    fs::remove(fs::path(path) / "other");
    fs::remove(path);
    std::puts("PASS   Tick trace mode, work time, leader filtering, inputs, capture cap, lock and links");
}
