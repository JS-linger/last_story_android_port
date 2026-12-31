// c++ -std=c++20 -O2 android/tests/native60_camera.cpp -o /tmp/tls-camera && /tmp/tls-camera
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>

// Synthetic big-endian camera with the US offsets. Any out-of-range
// access, including a speculative read through a bad base, fails the test.
static std::array<uint8_t, 0x940> memory;
static uint32_t base;
static uint8_t ld8(uint32_t a) { return memory.at(a - base); }
static uint32_t ld32(uint32_t a) {
    uint32_t v = 0;
    for (unsigned i = 0; i < 4; ++i) v = (v << 8) | ld8(a + i);
    return v;
}
static void st32(uint32_t a, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) memory.at(a - base + i) = uint8_t(v >> (24 - 8*i));
}

#include "../native/native60_camera.h"

static void route(unsigned start) {
    using tls_native60_camera::update;
    memory.fill(0);
    unsigned calls = 0;
    memory[0x910] = memory[0x911] = 1;
    st32(base + 0x904, 30);
    st32(base + 0x918, 15);
    st32(base + 0x934, 0x42700000); // target FOV, never a history slot
    auto original = [&] {
        ++calls;
        st32(base + 0x300, calls); // view must still be updated
        auto frame = ld32(base + 0x900);
        if (frame < 30) st32(base + 0x900, frame + 1);
        auto blend = ld32(base + 0x914);
        if (memory[0x910]) {
            if (blend < 15) {
                st32(base + 0x914, blend + 1);
                for (unsigned i : {0x928, 0x92c, 0x930, 0x938})
                    st32(base + i, ld32(base + i) + i);
            }
        } else st32(base + 0x914, blend >= 2 ? blend - 2 : 0);
    };
    for (unsigned i = 0; i < 64; ++i) {
        if (i == 32) memory[0x910] = 0;
        update(base, start + i, original);
        const unsigned steps = (i + 2 - start) / 2;
        const unsigned in = steps < 15 ? steps : 15;
        const unsigned out = steps <= 16 ? 0 : (steps - 16) * 2;
        assert(ld32(base + 0x300) == i + 1);
        assert(ld32(base + 0x900) == (steps < 30 ? steps : 30));
        assert(ld32(base + 0x914) == (out < in ? in - out : 0));
        for (unsigned slot : {0x928, 0x92c, 0x930, 0x938})
            assert(ld32(base + slot) == in * slot);
        assert(ld32(base + 0x934) == 0x42700000);
    }
}

int main() {
    using tls_native60_camera::update;
    for (uint32_t camera : {0x80020000u, 0x90010000u}) {
        base = camera;
        route(0);
        route(1);
    }
    // A mode switch deliberately snaps to the limit. This looks exactly
    // like a normal increment if the counter happened to be one short.
    memory[0x910] = memory[0x911] = 1;
    for (unsigned mode : {0u, 16u, 17u}) {
        st32(base + 0x7fc, mode);
        st32(base + 0x800, 4);
        st32(base + 0x914, 14);
        update(base, 1, [mode] {
            st32(base + 0x800, mode);
            st32(base + 0x914, 15);
            st32(base + 0x928, 42);
        });
        assert(ld32(base + 0x914) == 15 && ld32(base + 0x928) == 42);
    }

    // Fixed-camera entry still runs the same recursive blend as a normal
    // update. Hold the history on the extra tick, even one short of the end.
    for (unsigned mode : {18u, 19u}) for (unsigned blend : {6u, 14u}) {
        st32(base + 0x7fc, mode);
        st32(base + 0x800, 4);
        st32(base + 0x914, blend);
        st32(base + 0x928, 10);
        st32(base + 0x938, 20);
        auto step = [mode] {
            st32(base + 0x800, mode);
            st32(base + 0x914, ld32(base + 0x914) + 1);
            st32(base + 0x928, ld32(base + 0x928) + 5);
            st32(base + 0x938, ld32(base + 0x938) + 7);
        };
        update(base, 1, step);
        assert(ld32(base + 0x800) == mode && ld32(base + 0x914) == blend);
        assert(ld32(base + 0x928) == 10 && ld32(base + 0x938) == 20);
        update(base, 2, step);
        assert(ld32(base + 0x914) == blend + 1);
        assert(ld32(base + 0x928) == 15 && ld32(base + 0x938) == 27);
    }

    // Preserve a restart with a new length and an unexpected blend reset.
    st32(base + 0x900, 0);
    update(base, 3, [] {
        st32(base + 0x904, 90);
        st32(base + 0x900, 1);
        st32(base + 0x914, 0);
    });
    assert(ld32(base + 0x900) == 1 && ld32(base + 0x904) == 90);
    assert(ld32(base + 0x914) == 0);
    unsigned calls = 0;
    for (uint32_t p : {0u, 0x80000001u, 0x817ffffcu, 0x93fffffcu, 0xfffffffcu})
        update(p, 1, [&] { ++calls; });
    assert(calls == 5);
    std::puts("PASS   Native 60 camera cadence, blend history, mode changes and guest bounds");
}
