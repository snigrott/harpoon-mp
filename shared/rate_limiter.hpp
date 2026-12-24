#pragma once
#include <algorithm>
#include <chrono>

// Token bucket for untrusted network input. One instance per connection.
class RateLimiter {
public:
    using Clock = std::chrono::steady_clock;
    RateLimiter(double per_second, double burst, Clock::time_point now = Clock::now())
        : per_second_(per_second), burst_(burst), tokens_(burst), last_(now) {}
    bool allow(Clock::time_point now = Clock::now()) {
        const double elapsed = std::max(0.0, std::chrono::duration<double>(now - last_).count());
        last_ = std::max(last_, now);
        tokens_ = std::min(burst_, tokens_ + elapsed * per_second_);
        if (tokens_ < 1.0) return false;
        tokens_ -= 1.0;
        return true;
    }
private:
    double per_second_, burst_, tokens_;
    Clock::time_point last_;
};
