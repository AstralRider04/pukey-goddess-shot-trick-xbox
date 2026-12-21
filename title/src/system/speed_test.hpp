// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// make SKIP_TITLE=yes SPEED_TEST=yes DEBUG=yes: the program measures itself, nobody at the controller. It stands at fixed places of the bar and
// plays a match at each level, writes the times of each step to sound_log.txt (the lines with SPEED), shows them, and goes to the
// dashboard. Nothing is saved.
#pragma once
#ifdef SPEED_TEST

#include <string>
#include <xodk.hpp>

namespace speedtest {

struct View {
    const char *m_pszName;
    float m_aEye[3];
    float m_flYaw, m_flPitch;
    bool m_bTurning;  // a slow look to both sides: the bar is drawn whole, not kept from the frame before
};

struct Step {
    int m_iLevel;
    const View *m_pView;  // null: a match
};

bool Over();
const Step &Current();
// Once for each step, in its first frame.
bool Begins();
// Whether the step needs the bar made ready afresh: another level, or a match before it or in it.
bool ChangesScene();
// The frame's seconds go by; the next step follows when this one has had its time.
void Pass(float flSeconds);
void EndStep();
// The view's yaw at this moment.
float Yaw();
// True once, when a match has been measured: look::Measure times the look's passes by themselves.
bool WantsPasses();
void Report(const xodk::graphics::gl::FrameReport &report, int iTriangles, const char *pszDoing);
// Every step's result in a line each, and when to leave.
const std::string &Results();
bool Leaves();

} // namespace speedtest

#endif
