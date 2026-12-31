// Run the original SLSEXJ movement functions through the ARM64 dispatcher.
// Use a synthetic character in empty space. Disable collisions and animation
// selection through the game's own flags. No disc assets or saves needed.
#include "rt.h"
#include "mem.h"
#include "game_timing.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

extern uint32_t g_update;

namespace {
constexpr uint32_t actor = 0x90300000, goal = 0x90305000, config = 0x90306000;
constexpr uint32_t systemTask = 0x90309000, renderer = 0x90310000, target = 0x90315000;
constexpr unsigned frames = 90;
struct Sample { float x, z, yaw, inertia, carry; };
using Route = std::array<Sample, frames>;

void put(uint32_t addr, float v) { st32(addr, as_u32(v)); }
float readField(uint32_t offset) { return as_f32(ld32(actor + offset)); }

Route simulate(uint32_t path, int steps, float rate, float input, float yaw) {
    tls_android_timing(steps == 2);
    g_update = 0;
    std::memset(host(actor), 0, 0x20000);
    st32(0x8087EFA8, config);
    put(config + 0x3a4, rate);
    st32(0x8087F0A8, systemTask);
    st32(systemTask + 0x30, 30);
    st32(0x8087EFB4, renderer);
    put(renderer + 0x10c, 2500.f); // choose the two alternate paths' far-camera case
    st32(0x8087FA20, 0);
    st32(actor, 0x80794968); // PlayerTask vtable
    st32(actor + 0xfc0, target);
    put(target + 0x530, 4000.f);
    st32(actor + 0x12a4, 1 << 6);
    st32(actor + 0x12a8, 1 << 9);
    put(actor + 0x400, 1.f);
    put(actor + 0x56c, 1.f / 6);
    Route result{};
    for (unsigned i = 0; i < frames; ++i) {
        put(goal + 4, i < 30 ? 0.f : yaw);
        for (int sub = 0; sub < steps; ++sub) {
            PPCContext c{};
            c.r[1] = 0x81700000;
            c.r[2] = 0x808885a0;
            c.r[13] = 0x808856c0;
            c.r[3] = actor;
            c.r[4] = goal;
            c.f[1] = i < 60 ? input : 0.f;
            c.f[2] = 1.f;
            ppc_call_indirect(c, path);
            ++g_update;
            assert(c.r[1] == 0x81700000);
        }
        result[i] = {readField(0x528), readField(0x530), readField(0x538),
                     readField(0x570), readField(0x57c)};
    }
    return result;
}
}

void check_movement() {
    assert(ld32(0x80794968 + 0x24) == 0x801437D0);
    assert(as_f32(ld32(0x808885a0 - 0x6b7c)) == .26f);
    unsigned runs = 0;
    for (uint32_t path : {0x8013CB68u, 0x801426A4u, 0x80140588u}) {
        float maxError = 0, maxRelease = 0;
        for (float rate : {.25f, .5f, .75f, 1.f}) {
            for (float input : {.55f, .65f, 1.f}) {
                const auto orig = simulate(path, 1, rate, input, 0);
                const auto fast = simulate(path, 2, rate, input, 0);
                ++runs;
                assert(orig[59].z > .1f && orig[59].inertia > 0);
                for (unsigned i = 0; i < frames; ++i) {
                    const float error = std::hypot(orig[i].x - fast[i].x, orig[i].z - fast[i].z);
                    assert(std::isfinite(error));
                    maxError = std::max(maxError, error);
                    if (i <= 62) {
                        assert(std::abs(orig[i].inertia - fast[i].inertia) < .00001f);
                        assert(std::abs(orig[i].carry - fast[i].carry) < .0001f);
                    }
                }
                const auto drift = [](const Route& r) { return r[62].z - r[59].z; };
                maxRelease = std::max(maxRelease, std::abs(drift(orig) - drift(fast)));
            }
        }
        std::printf("%08x: max straight position error %.6f, 100 ms release error %.6f\n",
                    path, maxError, maxRelease);
        // Rounding and the original inertia cutoff can differ near rest.
        assert(maxError < .01f && maxRelease < .0005f);
    }
    for (float yaw : {1.5707963f, 3.1415f}) {
        const auto orig = simulate(0x8013CB68, 1, 1, 1, yaw);
        const auto fast = simulate(0x8013CB68, 2, 1, 1, yaw);
        const auto diff = [&](unsigned i) { return std::hypot(orig[i].x - fast[i].x, orig[i].z - fast[i].z); };
        std::printf("Turn %.3f rad: trajectory difference after one second %.4f units\n", yaw, diff(59));
        assert(diff(59) < 1.f && std::abs(orig[59].yaw - fast[59].yaw) < .01f);
    }
    std::printf("Checked %u straight 30/60 route pairs and two turns\n", runs);
    tls_android_timing(false);
}
