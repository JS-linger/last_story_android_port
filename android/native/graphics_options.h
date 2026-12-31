#pragma once
#include <cstdlib>
#include <string>
#include <vector>

// Same layout as GraphicsOptions.java. Decode each field independently.
// A new or damaged preference must never feed the desktop Auto or HFR paths.
struct TlsGraphicsOptions {
    const char* scale = "1";
    const char* bloom = "100";
    bool smooth = false, shadows = false, no_grading = false, soft_dof = false, half_rays = false;

    // Launch-only bits. Neither test can use the live NAND or interpolation.
    bool native_trial = false, original_trial = false;
    bool trial() const { return native_trial || original_trial; }

    static TlsGraphicsOptions decode(unsigned bits) {
        constexpr const char* scales[] = {"1", "1.5", "2", "2.5", "3"};
        constexpr const char* strengths[] = {"100", "50", "0"};
        const unsigned s = bits & 7u, b = (bits >> 4) & 3u;
        return {scales[s < 5 ? s : 0], strengths[b < 3 ? b : 0], bool(bits & 8) && !(bits & (1024 | 2048)),
                bool(bits & 64), bool(bits & 128), bool(bits & 256), bool(bits & 512),
                bool(bits & 1024), bool(bits & 2048)};
    }

    const char* mode() const {
        return native_trial ? "native 60 trial (save copy)" : original_trial ? "original 30 trial (save copy)" :
               smooth ? "60 interpolated" : "30 original";
    }

    void configure(std::vector<std::string>& args) const {
        args.insert(args.end(), {"--scale", scale});
        if (smooth) args.emplace_back("--interpolate");
        // Enable camera, object and texture tracking only for the replay pass.
        // The separate native trial never asks the renderer to interpolate.
        setenv("TLS_MTXTAG", smooth ? "2" : "0", 1);
        setenv("TLS_BLOOM", bloom, 1);
        setenv("TLS_SHADOWS_HQ", shadows ? "1" : "0", 1);
        setenv("TLS_NO_GRADING", no_grading ? "1" : "0", 1);
        setenv("TLS_DOF_SOFT", soft_dof ? "1" : "0", 1);
        setenv("TLS_GODRAYS_HALF", half_rays ? "1" : "0", 1);
    }
};
