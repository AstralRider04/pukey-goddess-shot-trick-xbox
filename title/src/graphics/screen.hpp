// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The picture's size in pixels. The layouts stay in units of 640 x 480 (ui.hpp).
#pragma once

namespace screen {
#ifdef HD
constexpr int WIDE = 1280, TALL = 720;
#else
constexpr int WIDE = 640, TALL = 480;
#endif
} // namespace screen
