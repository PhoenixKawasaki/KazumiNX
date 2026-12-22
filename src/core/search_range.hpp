#pragma once

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <string>

namespace kazumi::search_range {

// The first animated film shown publicly is conventionally Émile Cohl's
// Fantasmagorie (1908). Keep the broadcast-year slider able to reach it.
constexpr int kYearMin = 1908;
constexpr int kYearMax = 2026;
constexpr int kRankMax = 10000;
constexpr int kYearPositions = kYearMax - kYearMin + 1;
constexpr int kScorePositions = 100;  // 0.1 .. 10.0, zero is disabled

// Slider values are normalized [0,1]. Position zero always means disabled;
// positive positions map monotonically into the advertised inclusive domain.
inline int yearFromProgress(float progress) {
    progress = std::clamp(progress, 0.0f, 1.0f);
    const int position = static_cast<int>(std::lround(progress * kYearPositions));
    if (position <= 0) return 0;
    return kYearMin + std::min(position, kYearPositions) - 1;
}

inline float yearToProgress(int year) {
    if (year < kYearMin || year > kYearMax) return 0.0f;
    return static_cast<float>(year - kYearMin + 1) / static_cast<float>(kYearPositions);
}

// Dual-thumb mapping. Lower thumb at far-left and upper thumb at far-right
// mean "this side is unbounded"; active bounds move inward and enclose the
// accent-filled selected range. Upper progress remains monotonic in value.
inline float lowerYearProgress(int year) { return year > 0 ? yearToProgress(year) : 0.0f; }

inline int upperYearFromProgress(float progress) {
    if (progress >= 0.999999f) return 0;
    return std::max(kYearMin, yearFromProgress(progress));
}

inline float upperYearProgress(int year) {
    if (year <= 0) return 1.0f;
    return std::min(0.99999f, yearToProgress(year));
}

inline double scoreFromProgress(float progress) {
    progress = std::clamp(progress, 0.0f, 1.0f);
    const int position = static_cast<int>(std::lround(progress * kScorePositions));
    if (position <= 0) return 0.0;
    return std::min(position, kScorePositions) / 10.0;
}

inline float scoreToProgress(double score) {
    if (score <= 0.0) return 0.0f;
    return static_cast<float>(std::clamp(score, 0.0, 10.0) / 10.0);
}

inline float lowerScoreProgress(double score) { return score > 0.0 ? scoreToProgress(score) : 0.0f; }

inline double upperScoreFromProgress(float progress) {
    if (progress >= 0.999999f) return 0.0;
    return std::max(0.1, scoreFromProgress(progress));
}

inline float upperScoreProgress(double score) {
    if (score <= 0.0) return 1.0f;
    return std::min(0.99999f, scoreToProgress(score));
}

inline int rankFromProgress(float progress) {
    progress = std::clamp(progress, 0.0f, 1.0f);
    const int position = static_cast<int>(std::lround(progress * kRankMax));
    return std::clamp(position, 0, kRankMax);
}

inline float rankToProgress(int rank) {
    if (rank <= 0) return 0.0f;
    return static_cast<float>(std::clamp(rank, 0, kRankMax)) / static_cast<float>(kRankMax);
}

inline float lowerRankProgress(int rank) { return rank > 0 ? rankToProgress(rank) : 0.0f; }

inline int upperRankFromProgress(float progress) {
    if (progress >= 0.999999f) return 0;
    return std::max(1, rankFromProgress(progress));
}

inline float upperRankProgress(int rank) {
    if (rank <= 0) return 1.0f;
    return std::min(0.99999f, rankToProgress(rank));
}

// Parse a manual score. Empty text is rejected; zero clears the bound.
// Trailing/leading whitespace is accepted, trailing junk and NaN are not.
inline bool parseScore(std::string text, double& result) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.erase(text.begin());
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.pop_back();
    if (text.empty()) return false;
    errno = 0;
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    if (errno != 0 || end != text.c_str() + text.size() || !std::isfinite(value)) return false;
    if (value < 0.0 || value > 10.0) return false;
    result = std::round(value * 10.0) / 10.0;
    return true;
}

// Keep an active [low,high] pair ordered. Zero means that side is unbounded.
// changedLow=true raises high with low; otherwise high edit pulls low down.
inline void reconcilePair(double& low, double& high, bool changedLow) {
    if (low <= 0.0) low = 0.0;
    if (high <= 0.0) high = 0.0;
    if (low > 0.0 && high > 0.0 && low > high) {
        if (changedLow) high = low;
        else low = high;
    }
}

inline void reconcilePair(int& low, int& high, bool changedLow) {
    if (low < 0) low = 0;
    if (high < 0) high = 0;
    if (low > 0 && high > 0 && low > high) {
        if (changedLow) high = low;
        else low = high;
    }
}

}  // namespace kazumi::search_range
