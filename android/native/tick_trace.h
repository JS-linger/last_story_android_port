#pragma once
#include <bit>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

// Start and finish outside wiikit_main. All sampling is on the guest thread.
// One line per game swap, independent of the display or interpolation. Keep
// complete lines on disk as the Android game process can exit without cleanup.
namespace tls_tick {
using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
inline constexpr char header[] =
    "hz,tick,elapsed_us,work_us,field,cinematic,event,actor,x,y,z,yaw,inertia,buttons,lx,ly\n";
inline constexpr unsigned capacity = 36'000;
inline constexpr size_t row_bytes = 224;
static_assert(capacity * row_bytes + sizeof(header) <= 8 * 1024 * 1024);

struct Pose {
    uint32_t id{};
    float x{}, y{}, z{}, yaw{}, inertia{};
};
struct Session {
    int file = -1;
    unsigned hz{}, rows{}, actor_serial{};
    uint32_t last_actor{}, buttons{};
    Time start{}, resumed{};
    Pose pose{};
    float lx{}, ly{};
};
inline Session state;
inline bool active() { return state.file >= 0 && state.rows < capacity; }

inline void finish() {
    if (state.file >= 0) close(state.file);
    state = {};
}

// A short write must not leave a malformed row ahead of a later sample.
inline bool append(const char* bytes, size_t count) {
    ssize_t n;
    do n = write(state.file, bytes, count); while (n < 0 && errno == EINTR);
    if (n == static_cast<ssize_t>(count)) return true;
    if (n > 0) {
        const auto pos = lseek(state.file, 0, SEEK_CUR);
        if (pos >= n) (void)ftruncate(state.file, pos - n);
    }
    finish();
    return false;
}

inline bool start(const std::string& dir, bool native_trial) {
    if (state.file >= 0) return false;
    const int root = open(dir.c_str(), O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (root < 0) return false;
    const int file = openat(root, "ticks.csv", O_WRONLY | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
    close(root);
    if (file < 0) return false;
    struct stat st{};
    struct flock lock{};
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    if (fstat(file, &st) || !S_ISREG(st.st_mode) || st.st_nlink != 1 ||
        fcntl(file, F_SETLK, &lock) || ftruncate(file, 0)) {
        close(file);
        return false;
    }
    state.file = file;
    state.hz = native_trial ? 60 : 30;
    if (!append(header, sizeof(header) - 1)) return false;
    state.start = Clock::now();
    return true;
}

// Mirror the benchmark's SLSEXJ PlayerManager check. Record the party head
// before its update, never substitute a nearby party member. A local serial
// distinguishes changes of leader without exporting guest addresses.
template<class Load>
inline void player(uint32_t actor, Load read) {
    if (!active()) return;
    auto mapped = [](uint32_t addr, uint32_t bytes) {
        return !(addr & 3) && ((addr >= 0x80000000u && addr <= 0x81800000u - bytes) ||
                               (addr >= 0x90000000u && addr <= 0x94000000u - bytes));
    };
    if (!mapped(actor, 0x574)) return;
    const uint32_t manager = read(0x8087f8a0u);
    if (!mapped(manager, 0x4c) || read(manager) != 0x80794920u || read(manager + 0x48) != actor) return;
    auto value = [&](unsigned offset) { return std::bit_cast<float>(read(actor + offset)); };
    Pose p{0, value(0x528), value(0x52c), value(0x530), value(0x538), value(0x570)};
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) ||
        !std::isfinite(p.yaw) || !std::isfinite(p.inertia)) return;
    if (actor != state.last_actor) {
        state.last_actor = actor;
        ++state.actor_serial;
    }
    p.id = state.actor_serial;
    state.pose = p;
}

// Last filtered Classic state available at swap, not a new hardware poll.
inline void input(uint32_t buttons, float lx, float ly) {
    if (!active()) return;
    state.buttons = buttons;
    state.lx = std::isfinite(lx) ? lx : 0.f;
    state.ly = std::isfinite(ly) ? ly : 0.f;
}

// work_us spans the previous swap's return to this swap's entry. This is
// elapsed wall time including any waits inside the update, not CPU time.
// The first sample has no preceding return and carries a zero.
inline void resume() { if (active()) state.resumed = Clock::now(); }
inline void tick(uint32_t number, bool field, bool cinematic, bool event) {
    if (!active()) return;
    const auto now = Clock::now();
    auto us = [&](Time from) -> long long {
        return std::chrono::duration_cast<std::chrono::microseconds>(now - from).count();
    };
    const auto work = state.resumed == Time{} ? 0LL : us(state.resumed);
    const auto p = state.pose;
    state.pose = {};
    state.resumed = {};
    char line[row_bytes];
    const int size = std::snprintf(line, sizeof(line),
        "%u,%u,%lld,%lld,%d,%d,%d,%u,%.9g,%.9g,%.9g,%.9g,%.9g,%u,%.7g,%.7g\n",
        state.hz, number, us(state.start), work, field, cinematic, event,
        p.id, p.x, p.y, p.z, p.yaw, p.inertia, state.buttons, state.lx, state.ly);
    if (size <= 0 || size >= static_cast<int>(sizeof(line))) { finish(); return; }
    if (append(line, size_t(size))) ++state.rows;
}
} // namespace tls_tick
