#ifndef QOIPP_BENCH_STATS_HPP
#define QOIPP_BENCH_STATS_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace qoipp_bench {

struct splitmix64 {
    std::uint64_t state;

    explicit splitmix64(std::uint64_t seed) noexcept : state(seed) {}

    std::uint64_t next() noexcept {
        std::uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
};

inline std::uint64_t fnv1a64(const std::string& text) noexcept {
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for (unsigned char c : text) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 0x100000001b3ULL;
    }
    return h;
}

inline double median_sorted(const std::vector<double>& v) noexcept {
    if (v.empty()) {
        return 0.0;
    }
    const std::size_t n = v.size();
    if ((n & 1U) != 0U) {
        return v[n / 2];
    }
    return 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

inline double quantile_sorted(const std::vector<double>& v, double p) noexcept {
    if (v.empty()) {
        return 0.0;
    }
    if (v.size() == 1) {
        return v[0];
    }
    const double pos = p * static_cast<double>(v.size() - 1);
    const std::size_t lo = static_cast<std::size_t>(std::floor(pos));
    const std::size_t hi = static_cast<std::size_t>(std::ceil(pos));
    const double frac = pos - static_cast<double>(lo);
    return v[lo] * (1.0 - frac) + v[hi] * frac;
}

struct spread_stats {
    double median;
    double mad;
    double mad_rel;
    double iqr;
};

inline spread_stats summarize(std::vector<double> v) noexcept {
    spread_stats out;
    if (v.empty()) {
        out.median = out.mad = out.mad_rel = out.iqr = 0.0;
        return out;
    }
    std::sort(v.begin(), v.end());
    out.median = median_sorted(v);
    std::vector<double> dev(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) {
        dev[i] = std::fabs(v[i] - out.median);
    }
    std::sort(dev.begin(), dev.end());
    out.mad = median_sorted(dev);
    out.mad_rel = (out.median != 0.0) ? out.mad / std::fabs(out.median) : 0.0;
    out.iqr = quantile_sorted(v, 0.75) - quantile_sorted(v, 0.25);
    return out;
}

struct ratio_stats {
    double median;
    double mad_rel;
    double iqr;
    double ci_low;
    double ci_high;
};

// Percentile bootstrap of the median of the per-pair throughput ratios.
inline ratio_stats summarize_ratio(const std::vector<double>& ratios,
                                   int bootstrap_resamples,
                                   std::uint64_t seed) {
    ratio_stats out;
    const spread_stats s = summarize(ratios);
    out.median = s.median;
    out.mad_rel = s.mad_rel;
    out.iqr = s.iqr;
    const std::size_t n = ratios.size();
    if (n == 0 || bootstrap_resamples <= 0) {
        out.ci_low = out.median;
        out.ci_high = out.median;
        return out;
    }
    splitmix64 rng(seed);
    std::vector<double> sample(n);
    std::vector<double> medians(static_cast<std::size_t>(bootstrap_resamples));
    for (int b = 0; b < bootstrap_resamples; ++b) {
        for (std::size_t i = 0; i < n; ++i) {
            sample[i] = ratios[static_cast<std::size_t>(rng.next() % n)];
        }
        std::sort(sample.begin(), sample.end());
        medians[static_cast<std::size_t>(b)] = median_sorted(sample);
    }
    std::sort(medians.begin(), medians.end());
    out.ci_low = quantile_sorted(medians, 0.025);
    out.ci_high = quantile_sorted(medians, 0.975);
    return out;
}

} // namespace qoipp_bench

#endif
