#pragma once
#include "vi_sync.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <algorithm>
#include <chrono>
#include <string_view>

// Owned by the window presenter. The caller waits interruptibly until due()
// and passes begin()'s result to eglPresentationTimeANDROID before swapping.
class TlsDisplayClock {
    friend struct TlsReplayClock; // Offline injection of captured compositor samples.
    using Clock = std::chrono::steady_clock;
    using Ns = std::chrono::nanoseconds;
    using Ms = std::chrono::milliseconds;
public:
    using Time = Clock::time_point;

private:
    static constexpr Ns period{16'683'333}; // NTSC VI field, including midpoints
    static constexpr Ms margin{5};          // submit before the compositor latch
    static constexpr Ms max_lead{24};
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    PFNEGLGETCOMPOSITORTIMINGANDROIDPROC query = nullptr;
    Time anchor{}, resample{}, phase{}, ready{}, previous{};
    Ns interval{}, latency{};
    bool running = false, adaptive = false;
    bool protect = true, smooth_recovery = false, spaced = false, recovered = false;
    bool transitions = false, adjusted_cut = false, next_refresh = false;
    bool midpoint_pacing = false, shifted_middle = false;
    bool protect_targets = false, extended = false;
    unsigned late_midpoints = 0;
    Time swap_due{}, last_middle{};
    tls_vi::PanelPeriod panel;

    static bool supported(std::string_view list) {
        while (!list.empty()) {
            const auto end = list.find(' ');
            if (list.substr(0, end) == "EGL_ANDROID_get_frame_timestamps") return true;
            if (end == list.npos) break;
            list.remove_prefix(end + 1);
        }
        return false;
    }

    void sample(Time now) {
        // One batched prediction, no polling for completed frame timestamps.
        static constexpr EGLint names[] = {EGL_COMPOSITE_DEADLINE_ANDROID,
            EGL_COMPOSITE_INTERVAL_ANDROID, EGL_COMPOSITE_TO_PRESENT_LATENCY_ANDROID};
        EGLnsecsANDROID values[3]{};
        resample = now + Ms(500);
        interval = latency = Ns::zero();
        if (!query(display, surface, 3, names, values)) {
            eglGetError();
            query = nullptr; // Hard error, retry on surface recreation.
            return;
        }
        // Reject pending, invalid, stale or foreign-clock samples. Android EGL
        // and libc++ steady_clock both use CLOCK_MONOTONIC nanoseconds.
        const Ns step(values[1]), delay(values[2]);
        if (values[0] <= 0 || step < Ms(4) || step > Ms(20) ||
            delay < Ns::zero() || delay > Ms(50)) return;
        const Time deadline{Ns(values[0])};
        if (deadline < now - step || deadline > now + 2 * step) return;
        anchor = deadline;
        interval = step;
        latency = delay;
    }

    // Keep phase in unrounded NTSC time. Round only the individual picture
    // to a latch, distributing e.g. one and two refreshes on a 90 Hz display.
    Time slot(Time ideal) const {
        if (!synced()) return ideal;
        const auto rounded = ideal - anchor + interval / 2;
        // Floor even for slots before the newest sample, so exact ties
        // consistently go to the later latch on either side of the anchor.
        const auto ticks = rounded / interval - (rounded % interval < Ns::zero());
        return anchor + interval * ticks;
    }

public:
    void init(EGLDisplay d, EGLSurface s, Time now = Clock::now(), bool match = false,
              bool protect_pairs = true, bool smooth = false, bool transitions_on = false, bool adjust_middle = false,
              bool protect_short = false) {
        *this = {};
        adaptive = match;
        protect = protect_pairs;
        smooth_recovery = smooth;
        transitions = transitions_on && smooth && protect && adaptive;
        midpoint_pacing = transitions && adjust_middle;
        protect_targets = transitions && protect_short;
        if (d == EGL_NO_DISPLAY || s == EGL_NO_SURFACE) return;
        auto extensions = eglQueryString(d, EGL_EXTENSIONS);
        if (!extensions) {
            eglGetError();
            return;
        }
        if (!supported(extensions)) return;
        auto get = reinterpret_cast<PFNEGLGETCOMPOSITORTIMINGANDROIDPROC>(
            eglGetProcAddress("eglGetCompositorTimingANDROID"));
        if (!get) return;
        // Android's native window needs timestamp collection even to expose
        // its compositor estimates. The scan-out sampler shares this flag.
        if (!eglSurfaceAttrib(d, s, EGL_TIMESTAMPS_ANDROID, EGL_TRUE)) {
            eglGetError();
            return;
        }
        display = d;
        surface = s;
        query = get;
        sample(now);
        if (adaptive) panel.set_refresh(interval);
    }

    bool synced() const { return interval.count() != 0; }
    double refresh_hz() const { return synced() ? 1e9 / interval.count() : 0; }
    Time due() const { return ready; }
    bool pair_pacing() const { return protect && adaptive; }
    bool guarded() const { return spaced; }
    bool rephased() const { return recovered; }
    Time sampled_deadline() const { return synced() ? anchor : Time{}; }
    Ns sampled_latency() const { return latency; }
    Ns sampled_interval() const { return interval; }
    // The GL blit can run early. Keep the actual swap on its deadline.
    Time prepare() const { return adaptive && running ? ready - Ms(3) : ready; }
    Ns matched() const { return panel.matched(); }
    void observe(Ns interval_ns) { panel.observe(interval_ns); }

    Time submission() const { return swap_due; }
    bool advanced_refresh() const { return next_refresh; }
    bool cut_adjusted() const { return adjusted_cut; }
    bool midpoint_shifted() const { return shifted_middle; }
    bool extended_target() const { return extended; }
    Time begin(Time now, unsigned queued, bool cut = false, Time enqueued = {}, bool middle = false) {
        if (query && now >= resample) {
            sample(now);
            if (adaptive) panel.set_refresh(interval);
        }
        // The compositor can switch to an 8 ms prediction while the
        // panel still needs 16.65 ms per picture. Keep matched 60/120
        // cadence through that switch. Leave fractional panels alone.
        const bool paired = pair_pacing() && (!synced() ||
            (matched().count() && (transitions || latency >= Ms(12))));

        // A camera cut has no midpoint. With little queued work the real
        // image can take that empty slot, leaving the new shot waiting
        // up to three refreshes for its first movement. Keep the old
        // shot for the missing slot instead. Blit now and defer only
        // the swap. Never extend a backlog or an already late cut.
        swap_due = ready;
        adjusted_cut = cut && transitions && running && matched().count() &&
            queued == 1 && enqueued != Time{} && enqueued <= now &&
            ready < enqueued + matched() * 3 / 4 && now <= ready + Ms(3);
        if (adjusted_cut) {
            phase += matched();
            swap_due += matched();
            now = swap_due;
        }
        recovered = false;
        if (!running || now >= slot(phase) - margin + period) {
            // When a long swap ends with two or more pictures waiting,
            // avoid adding a whole extra refresh to both. Allow the display
            // target associated with the preceding deadline only if it is
            // still >= 14 ms ahead (latency - lookback - 1 ms).
            // EGL still chooses the actual latch. Never wait for a past slot.
            const auto fresh = synced() ? slot(now + Ms(2) + interval / 2) : now + margin;
            phase = fresh;
            if (running && paired && queued >= 2 && latency >= Ms(20)) {
                // Use more of the available lead on deeply buffered displays.
                // At 11 ms the next regular slot is still close enough to
                // resume without repeatedly resetting a whole refresh behind.
                const Ns lookback = smooth_recovery ? std::min(Ns(Ms(11)), latency - Ms(15)) : margin;
                phase = slot(now - lookback + interval / 2);
                recovered = phase < fresh;
            }
        }
        // On a matched 120 Hz display there is another latch halfway
        // through each output period. If the planned submit time has
        // slipped a full physical refresh, aim for that latch instead
        // of repeating a late midpoint followed by an early real frame.
        // Do not add a wait to the current swap or extend a full queue.
        next_refresh = transitions && !adjusted_cut && matched().count() &&
            interval < Ms(12) && queued < 3 && now >= slot(phase) - margin + interval;
        if (next_refresh) phase += interval;
        // On deeply buffered 60 Hz surfaces a series of just-late
        // midpoints can straddle the compositor deadline with their real
        // frames. Require three fresh pairs in that phase. Leave
        // the current swap alone and move the next pair away from the boundary.
        shifted_middle = false;
        if (!midpoint_pacing || !running || !matched().count() || interval < Ms(12) ||
            latency < Ms(35) || cut || recovered || queued >= 3) {
            late_midpoints = 0;
        } else if (middle) {
            // The real image can already be queued behind its midpoint.
            const auto slip = now - slot(phase);
            const bool fresh = enqueued != Time{} && enqueued <= now && now - enqueued <= Ms(1);
            if (now - last_middle >= 3 * matched()) late_midpoints = 0;
            last_middle = now;
            late_midpoints = fresh && slip >= Ns::zero() && slip <= Ms(3) ? late_midpoints + 1 : 0;
            if (late_midpoints == 3) {
                phase += interval;
                shifted_middle = true;
                late_midpoints = 0;
            }
        }
        const auto latch = slot(phase);
        // Request just inside the slot so prediction jitter at the boundary
        // won't cost another refresh. Never ask EGL to hold a late picture.
        auto requested = latch + (synced() ? latency - Ms(1) : Ns::zero());
        // Some matched 60 Hz windows switch between about 25 ms and
        // 8.33 ms of compositor latency. In the short mode a late midpoint
        // and its real successor can both be eligible for the same refresh.
        // Ask for the next slot, keeping the unmodified sample for recovery.
        // This changes only the presentation request, never the swap wait,
        // VI period, or queue size. Keep the existing 24 ms maximum lead.
        extended = protect_targets && paired && tls_vi::near_ntsc(interval) &&
                   latency > Ns::zero() && latency < Ms(12);
        if (extended) requested += interval;
        // A refresh switch or lost prediction can suddenly reduce latency.
        // Keep the requests ordered while the older buffers leave the queue.
        if (running) requested = std::max(requested, previous + Ms(8));
        // Two pictures per game frame is normal. Recover a deeper queue
        // gradually, never advancing by less than one physical refresh.
        if (matched().count()) {
            // One actual refresh (two on 120 Hz). Start from the last
            // selected latch to avoid accumulating a synthetic skip when
            // 59.94 and the panel oscillator differ by a few microseconds.
            phase = latch + matched();
        } else {
            phase += std::max(interval, period - (queued >= 3 ? Ms(1) : Ms(0)));
        }
        // A late midpoint used to leave just 10 ms until the real
        // picture. Repeating that pattern can collapse a 60 Hz stream
        // into 30 visible pictures/s. Repay lateness over several slots
        // on matched 60/120 Hz panels. Keep 11.11 ms slots on 90 Hz.
        const auto scheduled = slot(phase) - margin;
        const Ns spacing = smooth_recovery ? std::chrono::microseconds(15'500) : Ms(15);
        spaced = paired && scheduled < now + spacing;
        ready = std::max(now + (paired ? spacing : Ms(10)), scheduled);
        // Split this one-time adjustment across the two following
        // submissions instead of holding the real frame for ~28 ms.
        if (shifted_middle) ready = std::min(ready, now + Ms(20));
        running = true;
        previous = std::clamp(requested, now, now + max_lead);
        return previous;
    }
};
