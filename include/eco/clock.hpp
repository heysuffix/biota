#pragma once

#include <cmath>
#include <cstddef>
#include <stdexcept>
#include "eco/world.hpp"

namespace eco {

// A bounded catch-up clock. Unprocessed time remains in the accumulator.
class Clock {
public:
    explicit Clock(double seconds_per_day, std::size_t max_steps = 8)
        : seconds_per_day_(seconds_per_day), max_steps_(max_steps) {
        if (!std::isfinite(seconds_per_day) || seconds_per_day <= 0 || max_steps == 0)
            throw std::invalid_argument("invalid simulation clock");
    }

    template<class Observer>
    std::size_t advance(World& world, double seconds, Observer&& after_step) {
        if (!std::isfinite(seconds) || seconds < 0 || !std::isfinite(pending_ + seconds))
            throw std::invalid_argument("invalid elapsed time");
        pending_ += seconds;
        std::size_t steps = 0;
        while (pending_ >= seconds_per_day_ && steps < max_steps_) {
            world.step();
            pending_ -= seconds_per_day_;
            ++steps;
            after_step(static_cast<const World&>(world));
        }
        return steps;
    }
    std::size_t advance(World& world, double seconds) {
        return advance(world, seconds, [](const World&) {});
    }
    double pending_seconds() const noexcept { return pending_; }

private:
    double seconds_per_day_;
    std::size_t max_steps_;
    double pending_ = 0;
};

} // namespace eco
