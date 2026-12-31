// From the repository root, after staging WiiKit with android/build.py:
// rt=build/android/stage/wiikit/runtime
// c++ -std=c++20 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$rt" -Iandroid/native -DTLS_STATIC_GAME android/tests/game_timing.cpp "$rt/mem.cpp" -o /tmp/tls-timing
// /tmp/tls-timing
#include "mem.h"
#include "rt.h"
#include <cassert>

// Use the actual game-layer routines in isolation, without installing the rest
// of the game's hooks. The simulated hardware must never be accessed.
RtGameLayer::RtGameLayer(const char*, void (*)()) {}
uint8_t* g_mem = nullptr;
uint32_t ppc_io_read(uint32_t, int) { std::abort(); }
void ppc_io_write(uint32_t, uint32_t, int) { std::abort(); }
#include "../../tools/tls.cpp"

// Two 60 Hz advances should give the same filtered state as one 30 Hz
// advance when the input and gain stay constant, away from snap thresholds.
// The real engine also changes its heading, collisions and gains mid-step.
static void test_movement(bool native) {
    const unsigned steps = native ? 2 : 1;
    auto close = [](double a, double b) { assert(std::abs(a - b) < 1e-6); };
    for (unsigned site : {0x8013CE38u, 0x80140700u, 0x801429F0u}) {
        for (float initial : {0.f, 0.1f, 0.55f, 1.4f}) {
            for (float input : {0.f, 0.25f, 1.f, 1.5f}) {
                auto advance = [&](float v, bool patched) {
                    const float a = 0.85f * v;
                    const float b = float(double(0.26f) * input - 0.125f * a);
                    return patched ? float(tls_motion60(site, a, b)) : a + b;
                };
                float v = initial;
                for (unsigned j = 0; j < steps; ++j) v = advance(v, true);
                const float expected = advance(initial, false);
                if (!native) assert(v == expected);
                close(v, expected);
            }
        }
    }
    for (unsigned site : {0x8013CE00u, 0x801429B8u}) {
        double response = -0.25;
        for (unsigned j = 0; j < steps; ++j)
            response = tls_motion60(site, response, 0.175 - 0.4 * response);
        close(response, 0.025);
    }
    for (double gain : {0.0, 0.05, 0.5, 0.95, 1.0}) {
        double angle = -2.;
        for (unsigned j = 0; j < steps; ++j)
            angle -= tls_motion60(0x8013CCE8, angle, gain);
        close(angle, -2. * (1. - gain));
    }
    for (unsigned site : {0x8013CE58u, 0x8013CE74u, 0x80140720u, 0x8014073Cu, 0x80142A10u, 0x80142A2Cu}) {
        const bool normal = site == 0x8013CE58u || site == 0x8013CE74u;
        for (double dt : {0.1, 0.3, 1., 1.5}) {
            for (double start : {-0.7, 0., 0.45}) {
                double side = start, travel = 0;
                constexpr double thrust = .65;
                const double scale = normal ? std::min(1., dt) : dt;
                const double retention = std::max(0., 1. - .7f * dt) * (normal ? dt : 1.);
                for (unsigned j = 0; j < steps; ++j) {
                    const auto half = dt / steps;
                    const auto damping = std::min(1., tls_motion60(site, .7f, half));
                    const auto damped = side * (1. - damping) * (normal ? half : 1.);
                    float result[2]{};
                    const auto drive = thrust * (normal ? std::min(1., half) : half);
                    const auto distance = tls_travel60(normal, drive, damped, half, 0., result);
                    travel += distance;
                    side = native ? result[1] : distance;
                }
                close(side, thrust * scale + retention * start);
                close(travel, side);
            }
        }
    }
    assert(tls_speed(0x80143920) == 1.);
    // A collision changing even one component must preserve the engine result.
    constexpr uint32_t actor = 0x80040000;
    float x[] = {1.f, 2.f}, z[] = {3.f, 4.f};
    st32(actor + 0x574, as_u32(1.f));
    st32(actor + 0x578, as_u32(-1.f));
    st32(actor + 0x57c, as_u32(0.f));
    tls_carry60(actor, x, z);
    assert(ld32(actor + 0x574) == as_u32(1.f) && ld32(actor + 0x57c) == as_u32(0.f));
    st32(actor + 0x57c, as_u32(3.f));
    tls_carry60(actor, x, z);
    assert(ld32(actor + 0x574) == as_u32(native ? 2.f : 1.f));
    assert(ld32(actor + 0x578) == as_u32(-1.f));
    assert(ld32(actor + 0x57c) == as_u32(native ? 4.f : 3.f));
}

int main() {
    assert(mem_init());
    std::set<unsigned> timers;
    std::ifstream config("config/counters60.txt");
    for (unsigned id, address; config >> std::dec >> id >> std::hex >> address; )
        timers.insert(id);
    assert(timers.size() == 14);
    constexpr uint32_t gfx = 0x80020000;
    st32(kSda - 0x67E0, gfx);
    static unsigned events = 0;
    o_event = [](PPCContext&) { ++events; };
    PPCContext c{};
    unsigned channel = 0;
    for (bool native : {false, true, false}) {
        tls_android_timing(native);
        test_movement(native);
        const unsigned ticks = native ? 2 : 1;
        assert(want_fps == 30 * ticks);
        assert(tls_speed(0x802F0988u) == 1.0 / ticks);
        assert(tls_unspeed() == ticks);
        st32(gfx + 0xCC, 1);
        every_retrace();
        assert(ld32(gfx + 0xCC) == (native ? 0 : 1));
        events = 0;
        for (g_update = 0; g_update < want_fps; ++g_update) {
            every_other<&o_event>(c);
            for (unsigned id = 0; id < kSites; ++id) {
                const bool skip = native && (g_update & 1) && timers.contains(id);
                assert(tls_count(id, 1, 0) == (skip ? 0u : 1u));
                assert(tls_count(id, -1u, 0) == (skip ? 0u : -1u));
            }
        }
        assert(events == 30);

        // Hold/tap thresholds should represent the same durations in both modes.
        auto press = [&](uint32_t buttons) {
            ClassicState pad{};
            pad.buttons = buttons;
            trigger_buttons(channel, pad);
            return pad.buttons;
        };
        constexpr uint32_t zl = 0x80, l = 0x2000;
        g_aim_frame = g_menu_frame = g_update;
        assert(press(zl) == 0);
        g_update += 2 * ticks;
        assert(aiming() && in_menu());
        ++g_update;
        assert(!aiming() && !in_menu());
        assert(press(0) == l);
        g_update += 3 * ticks;
        assert(press(0) == 0);
        g_menu_frame = g_update;
        assert(press(zl) == 0);
        g_update += 7 * ticks - 1;
        assert(press(zl) == 0);
        ++g_update;
        assert(press(zl) == zl);
        ++channel;
    }
    std::puts("PASS   Native 60 movement, speed, retrace, 14 counters, event cadence, trigger timing and reset");
}
