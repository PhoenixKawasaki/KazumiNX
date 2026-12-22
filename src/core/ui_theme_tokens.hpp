#pragma once

namespace kazumi {
namespace theme_tokens {

// Pure RGB tokens for the optional OLED true-black dark palette. Kept free of
// NanoVG so the values are host-testable.
constexpr int kOledBackground = 0x000000;
constexpr int kOledSurface = 0x121212;
constexpr int kOledSurfaceRaised = 0x181818;
constexpr int kOledSurfaceMuted = 0x0C0C0C;
constexpr int kOledOutline = 0x3C3C3C;

}  // namespace theme_tokens
}  // namespace kazumi
