#pragma once
#include <cstdint>

// Include after WiiKit's ld8/ld32/st32 accessors. Only the Native 60 trial
// wraps the US GameCamera update (8037F744). Layout and update order checked
// against TheSoraHD/TheLastStoryDecomp d5f74f9, include/game/GameCamera.h
// and src/game/GameCamera_unk.cpp. The two regions agree at this address.
namespace tls_native60_camera {

template<class Original>
inline void update(uint32_t camera, uint32_t tick, Original original) {
    // The camera mode still runs on every update, including movement, input
    // and rendering. Only gate its two trailing frame counters on odd ticks.
    constexpr uint32_t bytes = 0x93c;
    if (!(tick & 1) || (camera & 3) ||
        !((camera >= 0x80000000u && camera <= 0x81800000u - bytes) ||
          (camera >= 0x90000000u && camera <= 0x94000000u - bytes))) {
        original();
        return;
    }
    const auto shake = camera + 0x900;
    const auto target = camera + 0x910;
    const auto frame = ld32(shake), length = ld32(shake + 4);
    const auto blend = ld32(target + 4), limit = ld32(target + 8);
    const auto active = ld8(target), previous = ld8(target + 1);
    // Only modes 0, 16 and 17 use the entry routine (80389A00) that can
    // snap the target when returning from mode 4. Preserve that endpoint.
    const auto mode = ld32(camera + 0x7fc);
    const bool maySnap = ld32(camera + 0x800) == 4 && (mode == 0 || mode == 16 || mode == 17);

    // With both flags set, the next target and FOV are eased from their
    // previous results (80392510). Don't integrate the same weight twice.
    const bool recursive = active && previous && blend < limit;
    uint32_t history[4]{};
    constexpr uint32_t offsets[] = {0x18, 0x1c, 0x20, 0x28};
    if (recursive)
        for (unsigned i = 0; i < 4; ++i) history[i] = ld32(target + offsets[i]);

    original();

    // Don't rewind a restarted or cancelled shake. Its duration and parity
    // follow the old clock, while the game still samples its random offset
    // when drawing each view. Never rewind the shared random number generator.
    if (frame < length && length <= 0x7fffffffu &&
        ld32(shake + 4) == length && ld32(shake) == frame + 1)
        st32(shake, frame);

    if (blend > limit || limit > 0x7fffffffu || ld32(target + 8) != limit ||
        ld8(target) != active || ld8(target + 1) != previous) return;
    const auto now = ld32(target + 4);
    if (maySnap && active && now == limit) return;
    const auto next = active ? (blend == limit ? limit : blend + 1)
                             : (blend > 2 ? blend - 2 : 0u);
    if (now != next || now == blend) return;
    st32(target + 4, blend);
    if (recursive)
        for (unsigned i = 0; i < 4; ++i) st32(target + offsets[i], history[i]);
}

} // namespace tls_native60_camera
