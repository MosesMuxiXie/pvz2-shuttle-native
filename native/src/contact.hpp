// Earliest-contact selection for one projectile tick.
//
// A projectile travels a segment per tick and every candidate occupies a point on
// that segment. The one reached first is hit; the result must not depend on which
// class the candidate has. Ties are broken deterministically (lower id first, and a
// zombie before the Zomboss at the same distance) so a fixed seed stays reproducible.
#pragma once

#include <algorithm>
#include <optional>
#include <span>
#include <vector>

namespace shuttle::detail {

struct Contact {
    int id{};
    bool boss{};
    // Position along the direction of travel: larger means farther ahead.
    double distance{};
};

// First entry of the directed segment [from, to] into the closed interval
// [low, high], as a parameter in [0, 1]. A segment that starts inside the interval
// enters at 0: a body the projectile is already overlapping is touched first, not
// skipped because its near edge sits behind the muzzle. A body entirely behind the
// direction of travel returns nullopt. Callers orient the axis so that from < to.
inline std::optional<double> segmentEntry(double from, double to, double low, double high) {
    if (high < low) {
        std::swap(low, high);
    }
    const double span = to - from;
    if (span <= 1e-12) {
        if (from >= low && from <= high) {
            return 0.0;
        }
        return std::nullopt;
    }
    const double enter = (low - from) / span;
    const double exitParam = (high - from) / span;
    const double earliest = std::min(enter, exitParam);
    const double latest = std::max(enter, exitParam);
    const double clamped = std::max(0.0, earliest);
    if (clamped > 1.0 || latest < 0.0) {
        return std::nullopt;
    }
    return clamped;
}

[[nodiscard]] inline std::optional<Contact> firstContact(std::span<const Contact> candidates) {
    std::optional<Contact> best;
    for (const auto& candidate : candidates) {
        if (!best) {
            best = candidate;
            continue;
        }
        if (candidate.distance < best->distance) {
            best = candidate;
            continue;
        }
        if (candidate.distance == best->distance) {
            if (best->boss && !candidate.boss) {
                best = candidate;
            } else if (best->boss == candidate.boss && candidate.id < best->id) {
                best = candidate;
            }
        }
    }
    return best;
}

}  // namespace shuttle::detail
