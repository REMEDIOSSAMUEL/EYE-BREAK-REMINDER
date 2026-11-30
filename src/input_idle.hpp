#pragma once

#include <cstdint>
#include <optional>

namespace eye {

// Interpret the session's 32-bit input counter against GetTickCount64. This
// state belongs to the running process and is discarded when it exits.
class InputIdleClock {
    std::uint64_t lastObservationMs = 0;
    std::optional<std::uint64_t> lastInputMs;
    std::uint64_t lastReliableObservationMs = 0;

    std::optional<std::uint64_t> unavailable(std::uint64_t uptimeMs) const {
        // Reserve a brief retry window for transient failures. A cached age cannot raise an idle inference by itself.
        if (lastInputMs && uptimeMs - lastReliableObservationMs < 1500)
            return lastReliableObservationMs - *lastInputMs;
        return std::nullopt;
    }

public:
    std::optional<std::uint64_t> observe(std::uint64_t uptimeMs,
                                         std::optional<std::uint32_t> lastInputTickMs) {
        if (uptimeMs < lastObservationMs) {
            reset();
            lastObservationMs = uptimeMs;
            return std::nullopt;
        }
        lastObservationMs = uptimeMs;
        if (!lastInputTickMs) return unavailable(uptimeMs);

        // Retain the full-width input instant when the counter hasn't changed.
        // Even an idle period spanning an entire wrap remains idle.
        if (lastInputMs && std::uint32_t(*lastInputMs) == *lastInputTickMs) {
            lastReliableObservationMs = uptimeMs;
            return uptimeMs - *lastInputMs;
        }

        const auto ageMs = std::uint32_t(uptimeMs) - *lastInputTickMs;
        // Reject an ambiguous half-wrap or a timestamp before boot. In
        // particular, a timestamp slightly ahead of uptime isn't weeks of idle.
        if (ageMs >= (std::uint32_t{1} << 31) || ageMs > uptimeMs) return unavailable(uptimeMs);

        const auto inputMs = uptimeMs - ageMs;
        // Windows can report input timestamps out of order. A stale report
        // cannot erase more recent activity that was already observed.
        if (!lastInputMs || inputMs > *lastInputMs) lastInputMs = inputMs;
        lastReliableObservationMs = uptimeMs;
        return uptimeMs - *lastInputMs;
    }

    void reset() {
        lastObservationMs = 0;
        lastReliableObservationMs = 0;
        lastInputMs.reset();
    }
};

} // namespace eye
