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

constexpr double danmakuOpacityForIndex(int index) {
    const int step = index % 3;
    return step == 0 ? 1.0 : (step == 1 ? 0.7 : 0.4);
}

constexpr double danmakuSpeedForIndex(int index) {
    const int step = index % 3;
    return step == 0 ? 1.0 : (step == 1 ? 1.3 : 0.7);
}

constexpr double danmakuFontScaleForIndex(int index) {
    const int step = index % 3;
    return step == 0 ? 1.0 : (step == 1 ? 1.25 : 0.8);
}

constexpr int danmakuOpacityIndexFromValue(double value) {
    return value >= 0.85 ? 0 : (value >= 0.55 ? 1 : 2);
}

constexpr int danmakuSpeedIndexFromValue(double value) {
    return value >= 1.15 ? 1 : (value < 0.85 ? 2 : 0);
}

constexpr int danmakuFontIndexFromValue(double value) {
    return value >= 1.12 ? 1 : (value < 0.9 ? 2 : 0);
}

constexpr double danmakuAreaForIndex(int index) {
    const int step = index % 3;
    return step == 0 ? 0.75 : (step == 1 ? 0.5 : 1.0);
}

constexpr int danmakuAreaIndexFromValue(double value) {
    return value >= 0.9 ? 2 : (value < 0.6 ? 1 : 0);
}

constexpr double brightnessForIndex(int index) {
    const int step = index % 3;
    return step == 0 ? 1.0 : (step == 1 ? 0.8 : 0.6);
}

constexpr int brightnessIndexFromValue(double value) {
    return value >= 0.9 ? 0 : (value >= 0.7 ? 1 : 2);
}

constexpr double skipIntroSecondsForIndex(int index) {
    const int step = index % 3;
    return step == 0 ? 0.0 : (step == 1 ? 90.0 : 60.0);
}

constexpr double skipOutroSecondsForIndex(int index) {
    const int step = index % 3;
    return step == 0 ? 0.0 : (step == 1 ? 30.0 : 60.0);
}

constexpr bool shouldSkipIntro(double position, double duration, double skipSeconds,
                               bool alreadyApplied) {
    return !alreadyApplied && skipSeconds > 0.0 && duration > skipSeconds + 1.0 &&
           position >= 0.2 && position < skipSeconds;
}

constexpr bool shouldSkipOutro(double position, double duration, double skipSeconds,
                               bool alreadyApplied) {
    return !alreadyApplied && skipSeconds > 0.0 && duration > skipSeconds + 1.0 &&
           position > 0.0 && duration - position <= skipSeconds;
}

}  // namespace kazumi
