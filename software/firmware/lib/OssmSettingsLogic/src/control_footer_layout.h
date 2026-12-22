#pragma once

// Where the three footer buttons of the OSSM control screens sit. No hardware
// dependencies, so it is tested natively.
namespace control_footer {

constexpr int kScreenWidth = 320;

// The outer buttons hang off the screen on purpose, which squares them off
// with its edge.
constexpr int kSideOverhang = 5;

// Menu and Patterns. Wide enough for "Pause First", which Menu shows after a
// blocked press, in the button font (rad-app#3550).
constexpr int kSideWidth = 104;
constexpr int kLeftX = -kSideOverhang;
constexpr int kRightX = kScreenWidth + kSideOverhang - kSideWidth;

// Pause, Resume and Stop.
constexpr int kMiddleWidth = 108;
constexpr int kMiddleX = (kScreenWidth - kMiddleWidth) / 2;

}  // namespace control_footer
