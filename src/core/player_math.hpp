#pragma once

namespace kazumi {

constexpr double clampVolumePercent(double volume) {
    return volume < 0.0 ? 0.0 : (volume > 100.0 ? 100.0 : volume);
}

constexpr bool toggledMute(bool muted) {
    return !muted;
}

constexpr double playbackFraction(double position, double duration) {
    if (!(duration > 0.0) || !(position > 0.0)) return 0.0;
    const double fraction = position / duration;
    return fraction > 1.0 ? 1.0 : fraction;
}

// Centre a thumb over the fill endpoint. The small negative/overflow offsets
// at both ends are intentional: OSD panels have enough horizontal padding and
// the thumb is then centred exactly on 00:00 / the end of the track.
constexpr double progressThumbLeft(double position, double duration, double trackWidth,
                                   double thumbWidth) {
    return playbackFraction(position, duration) * trackWidth - thumbWidth * 0.5;
}

// wiliwili-style graded seek amount. Units are timeline seconds of the
// accumulated drag offset; the first tier is the shoulder's fixed 5s step.
constexpr double gradedSeekRange(double offsetSeconds) {
    const double offset = offsetSeconds < 0.0 ? -offsetSeconds : offsetSeconds;
    if (offset <= 30.0) return 5.0;
    if (offset <= 60.0) return 15.0;
    if (offset <= 300.0) return 30.0;
    if (offset <= 1200.0) return 60.0;
    return offset / 20.0;
}

constexpr double clampSeekPreview(double position, double duration) {
    if (position < 0.0) return 0.0;
    if (duration > 0.0 && position > duration) return duration;
    return position;
}

// Advance a scrubbed preview without touching mpv. `dt` is real seconds so
// the drag speed is independent of the display frame rate.
constexpr double advanceSeekDrag(double preview, double anchor, int direction,
                                 double dt, double duration) {
    if (direction == 0 || !(dt > 0.0)) return preview;
    if (dt > 0.25) dt = 0.25;
    const double offset = preview - anchor;
    const double step = gradedSeekRange(offset) * 8.0 * dt;
    return clampSeekPreview(preview + (direction < 0 ? -step : step), duration);
}

// Danmaku granularity mirrors wiliwili's player settings.
inline constexpr int kDanmakuOpacityOptionCount = 10;
inline constexpr double kDanmakuOpacityOptions[kDanmakuOpacityOptionCount] = {
    1.0, 0.9, 0.8, 0.7, 0.6, 0.5, 0.4, 0.3, 0.2, 0.1,
};
inline constexpr int kDanmakuFontOptionCount = 6;
inline constexpr double kDanmakuFontOptions[kDanmakuFontOptionCount] = {
    1.0, 1.25, 1.5, 1.75, 0.5, 0.75,
};
inline constexpr int kDanmakuAreaOptionCount = 4;
inline constexpr double kDanmakuAreaOptions[kDanmakuAreaOptionCount] = {
    0.75, 0.5, 0.25, 1.0,
};

constexpr int wrapDanmakuOptionIndex(int index, int count) {
    return ((index % count) + count) % count;
}

constexpr int nearestDanmakuOptionIndex(double value, const double* options, int count) {
    int best = 0;
    double bestDistance = options[0] > value ? options[0] - value : value - options[0];
    for (int i = 1; i < count; ++i) {
        const double distance = options[i] > value ? options[i] - value : value - options[i];
        if (distance < bestDistance) {
            best = i;
            bestDistance = distance;
        }
    }
    return best;
}

constexpr double danmakuOpacityForIndex(int index) {
    return kDanmakuOpacityOptions[wrapDanmakuOptionIndex(index, kDanmakuOpacityOptionCount)];
}

constexpr double danmakuSpeedForIndex(int index) {
    const int step = index % 3;
    return step == 0 ? 1.0 : (step == 1 ? 1.3 : 0.7);
}

constexpr double danmakuFontScaleForIndex(int index) {
    return kDanmakuFontOptions[wrapDanmakuOptionIndex(index, kDanmakuFontOptionCount)];
}

constexpr int danmakuOpacityIndexFromValue(double value) {
    return nearestDanmakuOptionIndex(value, kDanmakuOpacityOptions,
                                     kDanmakuOpacityOptionCount);
}

constexpr int danmakuSpeedIndexFromValue(double value) {
    return value >= 1.15 ? 1 : (value < 0.85 ? 2 : 0);
}

constexpr int danmakuFontIndexFromValue(double value) {
    return nearestDanmakuOptionIndex(value, kDanmakuFontOptions, kDanmakuFontOptionCount);
}

constexpr double danmakuAreaForIndex(int index) {
    return kDanmakuAreaOptions[wrapDanmakuOptionIndex(index, kDanmakuAreaOptionCount)];
}

constexpr int danmakuAreaIndexFromValue(double value) {
    return nearestDanmakuOptionIndex(value, kDanmakuAreaOptions, kDanmakuAreaOptionCount);
}

constexpr double brightnessForIndex(int index) {
    const int step = index % 3;
    return step == 0 ? 1.0 : (step == 1 ? 0.8 : 0.6);
}

constexpr int brightnessIndexFromValue(double value) {
    return value >= 0.9 ? 0 : (value >= 0.7 ? 1 : 2);
}

constexpr double skipOutroSecondsForIndex(int index) {
    const int step = index % 3;
    return step == 0 ? 0.0 : (step == 1 ? 30.0 : 60.0);
}

constexpr bool shouldSkipOutro(double position, double duration, double skipSeconds,
                               bool alreadyApplied) {
    return !alreadyApplied && skipSeconds > 0.0 && duration > skipSeconds + 1.0 &&
           position > 0.0 && duration - position <= skipSeconds;
}

}  // namespace kazumi
