#pragma once

// Configured once before starting the game and renderer. Leave older
// preferences at the new default. Normal launches can compare both replay
// policies with the same compiled library and shader cache.
inline bool tls_refine_motion = true;
inline constexpr unsigned TLS_MOTION_CLASSIC = 1u << 19;
// Smooth 60 with the original matching policy. The 0.30 intermediate
// policy remains available to the desktop regression harness only.
inline bool tls_classic_motion = false;
