// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The framed clips of WB_MainGame_RunSkill over the scene: the trick cards', Pukey Kiss's film and the prayer before a soul
// is drunk (tools/make_movies.py). The scene shows through them where the PC's BaseM_ChromaKeySimple takes
// their green out. About 2.6 MB while open.

#pragma once

#include "system/movie.hpp"

namespace skill {

struct Clip {
    pukey::video::Movie m_Movie;
    bool m_bFailed = false;
};

// One step of opening data\movies\<name>.mpg (its wide version on a wide screen); call it once a frame until Ready or failed.
void Prepare(Clip &clip, const char *pszName, bool bWhole = false);
[[nodiscard]] bool Ready(const Clip &clip);
void Start(Clip &clip);
// The picture due now into the texture; true once the clip is over.
bool Advance(Clip &clip);
// The widget at t seconds into a clip of that length, over the whole screen, inside Begin2D / End2D: the scene dimmed (the
// Start animation: to 0.3 between a tenth and a third of the clip; the PC also blurs it), the clip, and black clearing in
// its first half second (Fade).
void Draw(const Clip &clip, float t, float flSeconds);
void Close(Clip &clip);

} // namespace skill
