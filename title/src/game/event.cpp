// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/event.hpp"
#include "graphics/screen.hpp"

#include <GL/glext.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <list>
#include <vector>

#include "system/audio.hpp"
#include "system/crashguard.hpp"
#include "menus/intro.hpp"
#include "system/memwatch.hpp"
#include "menus/settings.hpp"
#include "system/stick.hpp"

namespace {

constexpr float LINE_FADE = 0.2f;               // WB_MainGame_DialogueText's FadeIn
// The frame's entrance (WB_Common_Frame's FadeIn: 30000 ticks at 60000, opacity and scale 1.06 to 1) and exit (the
// 0.35 s CS_Comic_Exit waits for, measured on the PC's recording; scale back out to 1.06).
constexpr float FRAME_IN = 0.5f, FRAME_SECONDS = 0.35f, FRAME_SCALE = 0.06f;
constexpr float MOVIE_FPS = 12.0f;              // the comic movie's flipbook: every second picture of 24 a second
// The frame's inside (ScaleBox_0: 150 units in from each edge); on 4:3 the panels keep the PC's size and are cut to it.
constexpr float INSIDE_LEFT = 150, INSIDE_TOP = 150, INSIDE_RIGHT = 1440 - 150, INSIDE_BOTTOM = 1080 - 150;
constexpr float FRAME_TEXT = 500;               // a row's widest, in pixels: the frame's opening is about 527
constexpr float LINE_BOTTOM = 250;              // the line's widget ends 250 units down (alignment 0.5, 1)

GLuint Upload(SDL_IOStream *pFile, int iWidth, int iHeight, int iFormat)
{
    uint32_t u32Levels = 0;
    if (SDL_ReadIO(pFile, &u32Levels, 4) != 4)
        return 0;
    while (glGetError() != GL_NO_ERROR) {
    }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    GLenum internal = iFormat == 1   ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT
                      : iFormat == 2 ? GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
                                    : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
    std::vector<uint8_t> blocks;
    for (uint32_t u32Level = 0; u32Level < u32Levels; u32Level++) {
        uint32_t u32Bytes = 0;
        if (SDL_ReadIO(pFile, &u32Bytes, 4) != 4)
            break;
        blocks.resize(u32Bytes);
        if (SDL_ReadIO(pFile, blocks.data(), u32Bytes) != u32Bytes)
            break;
        int w = std::max(iWidth >> u32Level, 4), h = std::max(iHeight >> u32Level, 4);
        if (g_fnEventLoadStep != nullptr)
            g_fnEventLoadStep(u32Level == 0 ? "level 0 read" : "level read");
        glCompressedTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(u32Level), internal, w, h, 0, static_cast<GLsizei>(u32Bytes), blocks.data());
    }
    if (GLenum problem = glGetError(); problem != GL_NO_ERROR) {
        // No room for it: without its picture it would be drawn as a white block; nothing is drawn instead.
        std::printf("event: a %d x %d picture did not fit (GL error 0x%X)\n", iWidth, iHeight, static_cast<unsigned>(problem));
        glDeleteTextures(1, &texture);
        return 0;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, u32Levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(u32Levels > 0 ? u32Levels - 1 : 0));
    return texture;
}

// The comic scenes as the scripts run them, a step at a time.
enum class Op {
    ENTER,       // @StartComic: the frame comes in
    EXIT,        // CS_Comic_Exit: the line cleared, the frame goes, black
    PANEL,       // @ChangeComicImage: a panel
    MOVIE,       // @PlayMovie + @ChangeComicImage MT_Comic_Movie: the flipbook, then its last picture stays
    BLACK,       // @ComicBlackOut t: the inside of the frame goes black over t (waits)
    UNBLACK,     // @HideComicBlackOut t: and comes back (does not wait)
    CLEAR,       // @Dialogue "": the line goes
    WAIT,        // @Wait t
    NEXT,        // @WaitNext: A
    LINE,        // @Dialogue: her line (voice of the same name), A to go on; t 1: Auto (goes on by itself)
    SOUND,       // @PlaySE
    MUSIC,       // @PlayBGM, t: its fade in
    VOLUME,      // @SetBGMVolume u over t
    CHOICE,      // @WaitChoice [a, b]
    LINE_BY,     // SWITCH ResultIndex: a for the first choice, b for the second
    OFFSET,      // @MoveComicImage Offset: the panel moved by t (UMG units) now
    MOVE,        // @MoveComicImage Offset Duration: moved to t over u (eased, does not wait)
    ENDING,      // @ShowEnding a: the ending's picture over the screen (fade 0.3 s), its name, her voice
    ENDING_OUT,  // @HideEnding: it fades out over t (waits)
};

struct Step {
    Op m_Op;
    const char *m_pszA = nullptr;
    float m_flT = 0, m_flU = 0;
    const char *m_pszB = nullptr;
};

// CS_EVENT_000_00, from @StartComic to CS_Comic_Exit.
const Step DOOR[] = {
    {Op::ENTER},
    {Op::SOUND, "ArtNext"},
    {Op::MUSIC, "bgm070", 2.0f},  // the search's song once the door is locked (BGM list C004), fading in under the comic
    {Op::PANEL, "020"},
    {Op::LINE, "EVE_000_000"},
    {Op::LINE, "EVE_000_010"},
    {Op::BLACK, nullptr, 0.3f}, {Op::CLEAR}, {Op::WAIT, nullptr, 0.3f},  // CS_Comic_ImageOut
    {Op::PANEL, "040"},
    {Op::SOUND, "CloseBarDoor"},
    {Op::UNBLACK, nullptr, 0.3f},  // CS_Comic_ImageIn
    {Op::WAIT, nullptr, 1.8f},
    {Op::BLACK, nullptr, 0.3f}, {Op::CLEAR}, {Op::WAIT, nullptr, 0.3f},
    {Op::PANEL, "050"},
    {Op::SOUND, "ArtNext"},
    {Op::SOUND, "JustLocked"},
    {Op::UNBLACK, nullptr, 0.3f},
    {Op::NEXT},
    {Op::EXIT},
    {Op::WAIT, nullptr, 1.0f},
};

// CS_EVENT_020_00 from @StartComic (CS_EVENT_020_Vomit's splashes, then the comic's pictures).
const Step DEATH[] = {
    {Op::ENTER},
    {Op::WAIT, nullptr, 0.1f},
    {Op::MUSIC, "bgm200", 0.0f},  // @PlayBGM bgm200 bKeepAfterScriptEnd
    {Op::VOLUME, nullptr, 0.5f, 1.0f},
    {Op::WAIT, nullptr, 0.5f},
    {Op::SOUND, "PlayerVomit"},
    {Op::PANEL, "T_EVENT_020_001"},
    {Op::WAIT, nullptr, 0.6f},
    {Op::PANEL, "T_EVENT_020_002"},
    {Op::WAIT, nullptr, 0.4f},
    {Op::PANEL, "T_EVENT_020_003"},
    {Op::LINE, "EVE_END01_000"},
    {Op::BLACK, nullptr, 0.3f}, {Op::CLEAR}, {Op::WAIT, nullptr, 0.3f},  // CS_Comic_ImageOut
    {Op::PANEL, "T_EVENT_020_010"},
    {Op::UNBLACK, nullptr, 0.3f},  // CS_Comic_ImageIn
    {Op::LINE, "EVE_END01_010"},
    {Op::LINE, "EVE_END01_020"},
    {Op::LINE, "EVE_END01_030"},
    {Op::BLACK, nullptr, 0.3f}, {Op::CLEAR}, {Op::WAIT, nullptr, 0.3f},
    {Op::PANEL, "T_EVENT_020_020"},
    {Op::UNBLACK, nullptr, 0.3f},
    {Op::LINE, "EVE_END01_040"},
    {Op::LINE, "EVE_END01_050"},
    {Op::LINE, "EVE_END01_060"},
    {Op::BLACK, nullptr, 0.3f}, {Op::CLEAR}, {Op::WAIT, nullptr, 0.3f},
    {Op::PANEL, "T_EVENT_020_025"},
    {Op::UNBLACK, nullptr, 0.3f},
    {Op::NEXT},
    {Op::EXIT},
    {Op::WAIT, nullptr, 1.0f},  // CS_Comic_Exit's @Wait 1.35, 0.35 of it the close (EXIT)
};

// CS_Battle_GameOver: @ShowEnding T_ENDING_000, @FadeIn 0.5, @SetBGMVolume 0.3, @Wait 2, @WaitNext, @HideEnding 0.3.
const Step BAD_END[] = {
    {Op::ENDING},  // (its picture and words: the comic's EndingLook)
    {Op::VOLUME, nullptr, 0.3f, 0.3f},
    {Op::WAIT, nullptr, 2.0f},
    {Op::NEXT},
    {Op::ENDING_OUT, nullptr, 0.3f},
    {Op::WAIT, nullptr, 0.2f},
};

// END_100's (EndingLook::cut).
const Step CUT_END[] = {
    {Op::ENDING}, {Op::VOLUME, nullptr, 0.3f, 0.3f}, {Op::WAIT, nullptr, 2.5f}, {Op::NEXT},
    {Op::VOLUME, nullptr, 0.0f, 0.3f}, {Op::ENDING_OUT, nullptr, 0.3f}, {Op::WAIT, nullptr, 1.0f},
};

// CS_EVENT_000_01, from @StartComic (after the toast) to CS_Comic_ExitToSetup and the wait before the match.
const Step TOAST[] = {
    {Op::ENTER},
    {Op::BLACK, nullptr, 0.0f},
    {Op::PANEL, "080"},
    {Op::SOUND, "PutGlass"},
    {Op::UNBLACK, nullptr, 0.3f},
    {Op::NEXT},
    {Op::BLACK, nullptr, 0.3f}, {Op::CLEAR}, {Op::WAIT, nullptr, 0.6f},  // CS_Comic_ImageOutToMovie
    {Op::MOVIE},
    {Op::SOUND, "ArtNext"},
    {Op::UNBLACK, nullptr, 0.3f},
    {Op::LINE, "EVE_000_060"},
    {Op::LINE, "EVE_000_070"},
    {Op::LINE, "EVE_000_080"},
    {Op::MUSIC, "bgm150_2", 0.0f},  // Femme's true face (C009): the song back while its volume comes up from nothing
    {Op::VOLUME, nullptr, 1.0f, 1.0f},
    {Op::LINE, "EVE_000_090"},
    {Op::LINE, "EVE_000_100"},
    {Op::BLACK, nullptr, 0.3f}, {Op::CLEAR}, {Op::WAIT, nullptr, 0.9f},  // CS_Comic_MovieOut
    {Op::PANEL, "100"},
    {Op::SOUND, "ArtNext"},
    {Op::UNBLACK, nullptr, 0.3f},
    {Op::LINE, "EVE_000_110"},
    {Op::CHOICE, "EVE_000_CHOISE_010", 0, 0, "EVE_000_CHOISE_000"},
    {Op::BLACK, nullptr, 0.3f}, {Op::CLEAR}, {Op::WAIT, nullptr, 0.3f},
    {Op::PANEL, "120"},
    {Op::OFFSET, nullptr, -10.0f},
    {Op::SOUND, "ArtNext"},
    {Op::UNBLACK, nullptr, 0.3f},
    {Op::MOVE, nullptr, 10.0f, 10.0f},
    {Op::LINE_BY, "EVE_000_130", 0, 0, "EVE_000_120"},
    {Op::LINE, "EVE_000_140"},
    {Op::LINE, "EVE_000_150"},
    {Op::EXIT},
    {Op::WAIT, nullptr, 0.1f},
    {Op::WAIT, nullptr, 1.5f},  // @EndMainGame and its wait: the match is set up in the black
};

// The hand choice (WB_Choise): the player's two hands from the bottom, "I refuse." on the left hand and "Okay." on the
// right, left and right to choose. Timings from WB_Choise's animations (FadeIn, Focus_Hand*, Yes, No, FadeOut) and
// WB_PlayerAnimation (24 pictures a second, through each array's FrameToSlice).
constexpr float HAND_FPS = 24.0f;
constexpr float HANDS_IN = 0.5f, HANDS_LOCK = 0.5f, HAND_RISE = 0.25f, HANDS_OUT = 0.3f;
// WB_PlayerAnimation: its frame counter starts at -1 and steps every 1/24 s, so drawing f shows at (f + 1) / 24 and it
// finishes when the counter reaches MaxFrame (No 32, Yes 15).
constexpr float LEFT_DONE = 33 / HAND_FPS, RIGHT_DONE = 16 / HAND_FPS + 0.15f;

struct Hands {
    bool m_bActive = false;
    float m_flStart = 0;
    int m_iFocus = 0;               // 0 left ("I refuse."), 1 right ("Okay.")
    float m_aRise[2] = {0, 0};      // the focused hand's lift, 0 to 1
    int m_iChosen = -1;
    float m_flChosenAt = 0;
    bool m_bSecondSound = false;
    float m_flDoneAt = -1;              // when the choice is made (its animation over): the fade out
    const char *m_ppszLabels[2] = {nullptr, nullptr};
    std::vector<EventPicture> m_Wait, m_Act;
    EventPicture m_aObi[4];            // left, right, left focused, right focused
};

struct Comic {
    const Ui &m_Ui;
    const EventPack &m_Pack;
    std::map<std::string, EventPicture> m_Pictures;  // the panel shown (read when it comes up, the last one given back)
    EventPicture *m_pPanel = nullptr;
    Hands m_Hands;
    EventPicture m_Frame, m_Shadow;
    std::vector<EventPicture> m_Movie;
    bool m_bShowMovie = false;
    float m_flMovieStart = 0;
    float m_flClock = 0;
    // The frame: in (1) or out (0), moving from frameFrom at frameStart.
    float m_flFrameTarget = 0, m_flFrameFrom = 0, m_flFrameStart = -10;
    // The black inside the frame.
    float m_flBlack = 0, m_flBlackFrom = 0, m_flBlackTarget = 0, m_flBlackStart = 0, m_flBlackSeconds = 0;
    // The panel's offset (UMG units down), and its move.
    float m_flOffset = 0, m_flOffsetFrom = 0, m_flOffsetTarget = 0, m_flOffsetStart = 0, m_flOffsetSeconds = 0;
    std::string m_Line, m_Voice;
    float m_flLineStart = 0, m_flTyped = 0;
    bool m_bChoosing = false;
    const char *m_ppszChoices[2] = {nullptr, nullptr};
    int m_iFocus = 0, m_iChosen = 0;
    bool m_bSkipAsked = false;
    int m_iSkipFocus = 1;
    bool m_bScreenBlack = false;
    bool m_bPanelSeeThrough = false;  // the splashes have soft alpha: drawn blended over the black
    EventPicture m_Ending, m_EndingHead;  // the picture, and WB_Common_Frame's heading plate
    EndingLook m_Look;                    // which ending (T_ENDING_000's unless RunEnding gave another)
    float m_flEndingAt = -1, m_flEndingOutAt = -1;

    float FrameAmount() const
    {
        return m_flFrameFrom + (m_flFrameTarget - m_flFrameFrom) * Smooth((m_flClock - m_flFrameStart) / (m_flFrameTarget > m_flFrameFrom ? FRAME_IN : FRAME_SECONDS));
    }
    float BlackAmount() const
    {
        if (m_flBlackSeconds <= 0)
            return m_flBlackTarget;
        return m_flBlackFrom + (m_flBlackTarget - m_flBlackFrom) * Smooth((m_flClock - m_flBlackStart) / m_flBlackSeconds);
    }
    float Offset() const
    {
        if (m_flOffsetSeconds <= 0)
            return m_flOffsetTarget;
        return m_flOffsetFrom + (m_flOffsetTarget - m_flOffsetFrom) * Smooth((m_flClock - m_flOffsetStart) / m_flOffsetSeconds);
    }
};

void FreeList(std::vector<EventPicture> &list)
{
    for (EventPicture &picture : list)
        EventPack::Free(picture);
    list.clear();
}

void FreePanels(Comic &comic)
{
    for (auto &[name, picture] : comic.m_Pictures)
        EventPack::Free(picture);
    comic.m_Pictures.clear();
    comic.m_pPanel = nullptr;
    FreeList(comic.m_Movie);
}

// Loads prefix0, prefix1, ... (or prefix00, prefix01, ... with two digits, as make_event names the movie's) until one
// is missing.
void LoadList(const EventPack &pack, const char *pszPrefix, std::vector<EventPicture> &list, int iDigits = 1)
{
    FreeList(list);
    for (int i = 0;; i++) {
        char szName[16];
        std::snprintf(szName, sizeof szName, "%s%0*d", pszPrefix, iDigits, i);
        EventPicture picture;
        if (!pack.Load(szName, picture))
            break;
        list.push_back(picture);
    }
}

void FreeHands(Hands &hands)
{
    FreeList(hands.m_Wait);
    FreeList(hands.m_Act);
    for (EventPicture &obi : hands.m_aObi)
        EventPack::Free(obi);
    hands.m_bActive = false;
}

} // namespace

Colour BeginCutOut(const EventPicture &picture, float flOpacity)
{
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(picture.m_bCutOut ? GL_ONE : GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    float k = picture.m_bCutOut ? flOpacity : 1;
    return {k, k, k, flOpacity};
}

void EndCutOut()
{
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void DrawClipPicture(const EventPicture &picture, float flFrameHeight, float flOpacity, ClipSide side, float flMoveX)
{
    if (picture.m_Texture == 0)
        return;
    constexpr float WIDE = 1920, NARROW = 1440;  // the two screens' widths in UMG units; the layouts' 0 is the 4:3 screen's left edge
    const float k = 1080 / flFrameHeight;
    const float flLeft = side == ClipSide::RIGHT ? U(NARROW - WIDE) + g_flSideRoom : U((NARROW - WIDE) / 2);
    Colour colour = BeginCutOut(picture, flOpacity);
    DrawTexture(picture.m_Texture, flLeft + U(static_cast<float>(picture.m_iX) * k + flMoveX), U(static_cast<float>(picture.m_iY) * k),
                U(static_cast<float>(picture.m_iW) * k), U(static_cast<float>(picture.m_iH) * k), 1, 1, colour);
    EndCutOut();
}

// One hand: its picture placed in its widget's box (design units, on the 1440-wide screen) as the 1920 x 1080 picture
// is, mirrored or not.
void DrawHand(const EventPicture &picture, float x, float y, float w, float h, bool bMirrored, float flOpacity)
{
    if (picture.m_Texture == 0)
        return;
    float flSx = w / 1920.0f, flSy = h / 1080.0f;
    float flLeft = bMirrored ? x + (1920.0f - static_cast<float>(picture.m_iX + picture.m_iW)) * flSx : x + static_cast<float>(picture.m_iX) * flSx;
    float flTop = y + static_cast<float>(picture.m_iY) * flSy;
    float flPw = static_cast<float>(picture.m_iW) * flSx, flPh = static_cast<float>(picture.m_iH) * flSy;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, picture.m_Texture);
    Colour colour = BeginCutOut(picture, flOpacity);
    glColor4f(colour.m_flR, colour.m_flG, colour.m_flB, colour.m_flA);
    float flU0 = bMirrored ? 1.0f : 0.0f, flU1 = bMirrored ? 0.0f : 1.0f;
    glBegin(GL_QUADS);
    glTexCoord2f(flU0, 0);
    glVertex2f(U(flLeft), U(flTop));
    glTexCoord2f(flU1, 0);
    glVertex2f(U(flLeft + flPw), U(flTop));
    glTexCoord2f(flU1, 1);
    glVertex2f(U(flLeft + flPw), U(flTop + flPh));
    glTexCoord2f(flU0, 1);
    glVertex2f(U(flLeft), U(flTop + flPh));
    glEnd();
    EndCutOut();
}

// A label: its brush strip (w x h units) about (cx, cy), the text about (tx, cy), turned by degrees.
void DrawCostLabel(const Ui &ui, const EventPicture *pStrip, const EventPicture *pCoin, const char *pszKey, int iCost, float flCx, float flCy, float w,
                   float flTx, float flDegrees, bool bFocused, bool bCan, float flOpacity)
{
    // A box 200 wide holding two rows of the font's line (62.2): the word in the middle; a 10 spacer, the coin filling 0.3 of the
    // rest and the cost in the middle of the other 0.7.
    constexpr float ROW = 62.2f, COIN_W = 57;
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(U(flCx), U(flCy), 0);
    glRotatef(flDegrees, 0, 0, 1);
    if (pStrip != nullptr && pStrip->m_Texture != 0)
        DrawTexture(pStrip->m_Texture, U(-w / 2), U(-87.25f), U(w), U(174.5f), 1, 1, {1, 1, 1, flOpacity});
    if (const UiFont *pFont = FindFont(ui, "main36")) {
        float x = flTx - flCx, flDim = bCan ? 1.0f : 0.5f, flDown = (pFont->m_flAscent - pFont->m_flDescent) / 2;
        DrawText(*pFont, Text(ui, pszKey), U(x), std::round(U(-ROW / 2) + flDown), Align::CENTRE, {flDim, flDim, flDim, flOpacity});
        if (pCoin != nullptr && pCoin->m_Texture != 0)
            DrawTexture(pCoin->m_Texture, U(x - 90), 0, U(COIN_W), U(ROW), 1, 1, {1, 1, 1, flOpacity});
        // Linear (0.0097, 0.0070, 0.0097) on the pink strip, (1, 0, 0.1022) = #FF005A on the dark one.
        Colour colour = bFocused ? Colour{0.098f, 0.078f, 0.098f, flOpacity * flDim} : Colour{1, 0, 0.353f, flOpacity * flDim};
        DrawText(*pFont, std::to_string(iCost), U(x + 33.5f), std::round(U(ROW / 2) + flDown), Align::CENTRE, colour);
    }
    glPopMatrix();
}

void DrawCountLabel(const Ui &ui, const EventPicture &strip, const char *pszKey, int iCount, int iNeeded, float flCx, float flCy, float w, float flTx,
                    float flDegrees, float flOpacity)
{
    constexpr float ROW = 62.2f;  // a row of the font's line
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(U(flCx), U(flCy), 0);
    glRotatef(flDegrees, 0, 0, 1);
    if (strip.m_Texture != 0)
        DrawTexture(strip.m_Texture, U(-w / 2), U(-87.25f), U(w), U(174.5f), 1, 1, {1, 1, 1, flOpacity});
    if (const UiFont *pFont = FindFont(ui, "main36")) {
        float x = U(flTx - flCx), flDown = (pFont->m_flAscent - pFont->m_flDescent) / 2;
        DrawText(*pFont, Text(ui, pszKey), x, std::round(U(-ROW / 2) + flDown), Align::CENTRE, {1, 1, 1, flOpacity});
        std::string progress = "(" + std::to_string(iCount) + "/" + std::to_string(iNeeded) + ")";
        DrawText(*pFont, progress, x, std::round(U(ROW / 2) + flDown), Align::CENTRE, {1, 1, 1, flOpacity});
    }
    glPopMatrix();
}

void DrawHandLabel(const Ui &ui, const EventPicture &strip, const char *pszKey, float flCx, float flCy, float w, float h, float flTx, float flDegrees,
                   float flOpacity)
{
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(U(flCx), U(flCy), 0);
    glRotatef(flDegrees, 0, 0, 1);
    if (strip.m_Texture != 0)
        DrawTexture(strip.m_Texture, U(-w / 2), U(-h / 2), U(w), U(h), 1, 1, {1, 1, 1, flOpacity});
    if (const UiFont *pFont = FindFont(ui, "main36"))
        DrawText(*pFont, Text(ui, pszKey), U(flTx - flCx), std::round((pFont->m_flAscent - pFont->m_flDescent) / 2), Align::CENTRE, {1, 1, 1, flOpacity});
    glPopMatrix();
}

namespace {

void DrawHands(Comic &comic)
{
    Hands &hands = comic.m_Hands;
    if (!hands.m_bActive)
        return;
    float flNow = comic.m_flClock, t = flNow - hands.m_flStart;
    float flSlide = 400 * (1 - Smooth(t / HANDS_IN));
    float flOpacity = hands.m_flDoneAt >= 0 ? 1 - std::clamp((flNow - hands.m_flDoneAt) / HANDS_OUT, 0.0f, 1.0f) : 1;
    float flSince = flNow - hands.m_flChosenAt;
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    for (int iSide = 0; iSide < 2; iSide++) {
        bool bChosen = hands.m_iChosen == iSide, bOther = hands.m_iChosen >= 0 && !bChosen;
        Pinned pinned(iSide == 0 ? Side::LEFT : Side::RIGHT);
        float flLift = 60 * Smooth(hands.m_aRise[iSide]);
        float flDrop = bOther ? 500 * Smooth(flSince / 0.15f) : 0;
        float y = flSlide - flLift + flDrop;
        // The hands' boxes (Hand_L: -810 to 1164 across, 500 to 1560 down, mirrored; Hand_R: 1060 units in from the
        // right edge's 1884-wide box), the right one moved in with the screen's right edge on 4:3.
        const EventPicture *pPicture = nullptr;
        if (bChosen && !hands.m_Act.empty()) {
            int iFrame = std::max(0, static_cast<int>(flSince * HAND_FPS) - 1);
            int iSlice = iSide == 0 ? NO_SLICES[std::min(iFrame, 31)] : YES_SLICES[std::min(iFrame, 14)];
            pPicture = &hands.m_Act[std::min<size_t>(iSlice, hands.m_Act.size() - 1)];
        } else if (!hands.m_Wait.empty()) {
            int iFrame = static_cast<int>(t * HAND_FPS) % 24;
            pPicture = &hands.m_Wait[std::min<size_t>(WAIT_SLICES[iFrame], hands.m_Wait.size() - 1)];
        }
        if (pPicture != nullptr) {
            if (iSide == 0)
                DrawHand(*pPicture, -810, 500 + y, 1974, 1060, !bChosen, flOpacity);
            else
                DrawHand(*pPicture, 1440 - 1120, 500 + y, 1884, 1056, false, flOpacity);
        }
    }
    glDisable(GL_ALPHA_TEST);
    for (int iSide = 0; iSide < 2; iSide++) {
        bool bChosen = hands.m_iChosen == iSide, bOther = hands.m_iChosen >= 0 && !bChosen;
        Pinned pinned(iSide == 0 ? Side::LEFT : Side::RIGHT);
        float flLift = 60 * Smooth(hands.m_aRise[iSide]);
        float y = flSlide - flLift;
        float flLabel = flOpacity * (bOther ? 1 - std::clamp(flSince / 0.15f, 0.0f, 1.0f) : 1);
        float flMoved = bChosen ? Smooth((flSince - 0.2f) / (iSide == 0 ? 0.25f : 0.35f)) : 0;
        bool bFocused = hands.m_iChosen >= 0 ? bChosen : hands.m_iFocus == iSide;
        const EventPicture &strip = hands.m_aObi[iSide + (bFocused ? 2 : 0)];
        if (iSide == 0)
            DrawHandLabel(comic.m_Ui, strip, hands.m_ppszLabels[0], 222 - 540 * flMoved, 875 + y - 50 * flMoved, 496.5f, 113, 222 - 540 * flMoved, 4, flLabel);
        else
            DrawHandLabel(comic.m_Ui, strip, hands.m_ppszLabels[1], 1310 + 660 * flMoved, 866 + y - 50 * flMoved, 800, 113, 1268 + 660 * flMoved, -4, flLabel);
    }
}

void FreeAll(Comic &comic)
{
    FreeHands(comic.m_Hands);
    for (EventPicture &picture : comic.m_Movie)
        EventPack::Free(picture);
    comic.m_Movie.clear();
    for (auto &[name, picture] : comic.m_Pictures)
        EventPack::Free(picture);
    comic.m_Pictures.clear();
    comic.m_pPanel = nullptr;
    EventPack::Free(comic.m_Frame);
    EventPack::Free(comic.m_Shadow);
}

// A panel picture's place on the 640 x 480 screen: its 1920 x 1080 picture centred and scaled as the PC's frame does.
// full: ImageFull (FullMode=true), which fills the inside of the frame (ScaleToFill: a wide screen's width); else Image, fitted in it.
void PanelRectangle(const EventPicture &picture, bool bFull, float flOffset, float &x, float &y, float &w, float &h)
{
    float flAcross = (INSIDE_RIGHT - INSIDE_LEFT + (IsWidescreen() ? 480 : 0)) / 1920, flDown = (INSIDE_BOTTOM - INSIDE_TOP) / 1080;
    float k = bFull ? std::max(flAcross, flDown) : flDown;
    x = U(720 + (static_cast<float>(picture.m_iX) - 960) * k);
    y = U(540 + (static_cast<float>(picture.m_iY) - 540) * k + flOffset);
    w = U(static_cast<float>(picture.m_iW) * k);
    h = U(static_cast<float>(picture.m_iH) * k);
}

// SkipConfirmDim (black at 50%) and the question, YES and NO.
void DrawSkipQuestion(const Ui &ui, int iFocus)
{
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.5f});
    const char *ppszKeys[2] = {"SYS_05BTN_SET_061", "SYS_05BTN_SET_062"};
    if (const UiFont *pMain24 = FindFont(ui, "main24")) {
        std::vector<std::string> lines = SpokenLines(*pMain24, Text(ui, "SYS_CONTINUE_EVE_SKIP_NORMAL"), FRAME_TEXT);
        float y = U(330);
        for (const std::string &l : lines) {
            DrawText(*pMain24, l, 320, y, Align::CENTRE, {1, 1, 1, 1}, {0, 0, 0, 0.8f});
            y += pMain24->m_flLineHeight;
        }
    }
    DrawChoiceButtons(ui, ppszKeys, 2, iFocus, false);
}

void DrawComic(Comic &comic)
{
    const Ui &ui = comic.m_Ui;
    glViewport(0, 0, screen::WIDE, screen::TALL);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    Begin2D();
    float flFrame = comic.FrameAmount();
    // The frame and what is inside it grow from 1.06 times to their size as they come in (and back as they go).
    float flGrown = 1 + FRAME_SCALE * (1 - flFrame);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(320, 240, 0);
    glScalef(flGrown, flGrown, 1);
    glTranslatef(-320, -240, 0);
    if (flFrame > 0) {
        // The inside: the panel or the movie, cut to the frame's inside, the black over it.
        glEnable(GL_SCISSOR_TEST);
        ClipTo(U(INSIDE_LEFT) - g_flSideRoom, U(INSIDE_TOP), U(INSIDE_RIGHT - INSIDE_LEFT) + 2 * g_flSideRoom, U(INSIDE_BOTTOM - INSIDE_TOP));
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        const EventPicture *pShown = nullptr;
        if (comic.m_bShowMovie && !comic.m_Movie.empty()) {
            size_t nIndex = std::min(comic.m_Movie.size() - 1, static_cast<size_t>(std::max(0.0f, comic.m_flClock - comic.m_flMovieStart) * MOVIE_FPS));
            pShown = &comic.m_Movie[nIndex];
        } else if (comic.m_pPanel != nullptr && comic.m_pPanel->m_Texture != 0) {
            pShown = comic.m_pPanel;
        }
        if (pShown != nullptr) {
            float x, y, w, h;
            bool bFull = pShown == comic.m_pPanel && !comic.m_bPanelSeeThrough;  // (the first event's movie and the splashes are not)
            PanelRectangle(*pShown, bFull, comic.Offset(), x, y, w, h);
            if (!comic.m_bPanelSeeThrough)
                glDisable(GL_BLEND);
            DrawTexture(pShown->m_Texture, x, y, w, h, 1, 1, {flFrame, flFrame, flFrame, 1});
            glEnable(GL_BLEND);
        }
        float flBlack = std::max(comic.BlackAmount(), 1 - flFrame);
        if (flBlack > 0)
            DrawRectangle(0, 0, 640, 480, {0, 0, 0, flBlack});
        glDisable(GL_SCISSOR_TEST);
    }

    // Her line, over the shadow strip (DialogueShadow: the width of the screen, 145.6 units down, 160 tall).
    glPopMatrix();
    if (!comic.m_Line.empty()) {
        float flOpacity = Smooth((comic.m_flClock - comic.m_flLineStart) / LINE_FADE);
        if (comic.m_Shadow.m_Texture != 0)
            DrawTexture(comic.m_Shadow.m_Texture, 0, U(145.6f), 640, U(160), 1, 1, {1, 1, 1, flOpacity});
        // Every comic line waits for A: the arrow once it is all out.
        int iLength = CountCharacters(Text(ui, comic.m_Line.c_str()));
        float flWaiting = comic.m_flTyped >= static_cast<float>(iLength)
                            ? std::max(0.0f, comic.m_flClock - comic.m_flLineStart - static_cast<float>(std::max(0, iLength - 1)) / settings::CharactersPerSecond())
                            : -1;
        DrawEventLine(ui, Text(ui, comic.m_Line.c_str()), LINE_BOTTOM, static_cast<int>(comic.m_flTyped), flOpacity, flWaiting);
    }
    if (comic.m_Frame.m_Texture != 0 && flFrame > 0) {
        glPushMatrix();
        glTranslatef(320, 240, 0);
        glScalef(flGrown, flGrown, 1);
        glTranslatef(-320, -240, 0);
        DrawScreenFrame(comic.m_Frame.m_Texture, flFrame);
        glPopMatrix();
    }
    if (flFrame > 0.99f && !comic.m_bScreenBlack)
        DrawSkipButton(ui, 1, 190, 170, SDL_GAMEPAD_BUTTON_START);
    DrawHands(comic);  // WB_Choise is a widget of its own, over the comic's
    if (comic.m_flEndingAt >= 0) {
        // WB_Ending: black, the picture 812 x 475 in the middle (2 units up), WB_Common_Frame over it with the heading on its
        // plate (Font_Heading 38, #2CCD84) and her words under that, the ending's name at 850 (Font_Heading 44, #00B04F).
        // @HideEnding takes the picture and the words away first and leaves the black and the frame.
        float flBack = comic.m_Look.m_bCut ? 1.0f : Smooth((comic.m_flClock - comic.m_flEndingAt) / 0.3f);
        float a = flBack;
        if (comic.m_flEndingOutAt >= 0)
            a *= 1 - Smooth((comic.m_flClock - comic.m_flEndingOutAt) / 0.3f);
        const EndingLook &look = comic.m_Look;
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, flBack});
        float flAspect = static_cast<float>(comic.m_Ending.m_iW) / static_cast<float>(std::max(1, comic.m_Ending.m_iH));
        if (!look.m_bFull) {
            // PictureSizeBox 812 x 475 with a ScaleBox (fit): the picture in it, kept in proportion (the first ending's, nearly
            // the box's, fills it).
            float w = 812, h = 475;
            if (std::fabs(flAspect - 812.0f / 475.0f) > 0.12f) {
                if (flAspect < w / h)
                    w = h * flAspect;
                else
                    h = w / flAspect;
            }
            if (comic.m_Ending.m_Texture != 0)  // (an ending with no picture: its name and words over the black)
                DrawTexture(comic.m_Ending.m_Texture, U(720 - w / 2), U(538 - h / 2), U(w), U(h), 1, 1, {1, 1, 1, a});
        } else {
            // FullPictureScaleBox 1661 x 789 about (721, 545): the picture fitted, zoomed about its focus point, cut to the box.
            float flBw = 1661, flBh = 789, w = flBh * flAspect, h = flBh;
            if (w > flBw) {
                w = flBw;
                h = flBw / flAspect;
            }
            w *= look.m_flZoom;
            h *= look.m_flZoom;
            float flCx = 721 - (look.m_flFocusX - 0.5f) * w, flCy = 545 - (look.m_flFocusY - 0.5f) * h;
            glEnable(GL_SCISSOR_TEST);
            ClipTo(U(721 - flBw / 2), U(545 - flBh / 2), U(flBw), U(flBh));
            if (comic.m_Ending.m_Texture != 0)
                DrawTexture(comic.m_Ending.m_Texture, U(flCx - w / 2), U(flCy - h / 2), U(w), U(h), 1, 1, {1, 1, 1, a});
            glDisable(GL_SCISSOR_TEST);
        }
        if (comic.m_Frame.m_Texture != 0)
            DrawScreenFrame(comic.m_Frame.m_Texture, flBack);
        if (look.m_bFull) {
            // FullVoiceBand (black 70%, 1661 wide, 138 tall from 148 down) and FullNameBand (black, 1400 x 72 at 850).
            DrawRectangle(U(721 - 830.5f), U(148), U(1661), U(138), {0, 0, 0, 0.7f * a});
            DrawRectangle(U(720 - 700), U(850 - 36), U(1400), U(72), {0, 0, 0, a});
        }
        if (comic.m_EndingHead.m_Texture != 0)
            DrawTexture(comic.m_EndingHead.m_Texture, U(720 - 441.5f), 0, U(883), U(226), 1, 1, {1, 1, 1, a});
        if (const UiFont *pHeading = FindFont(ui, "heading38")) {
            DrawText(*pHeading, Text(ui, look.m_pszHeading), 320, U(28) + pHeading->m_flAscent, Align::CENTRE, {0x2C / 255.0f, 0xCD / 255.0f, 0x84 / 255.0f, a});
            constexpr float NAME = 44.0f / 38;  // (the 38-point letters drawn larger: another font page is not worth its memory)
            glPushMatrix();
            glTranslatef(320, U(810), 0);
            glScalef(NAME, NAME, 1);
            DrawText(*pHeading, Text(ui, look.m_pszName), 0, pHeading->m_flAscent, Align::CENTRE, {0, 0xB0 / 255.0f, 0x4F / 255.0f, a});
            glPopMatrix();
        }
        if (const UiFont *pMain24 = FindFont(ui, "main24"))
            DrawText(*pMain24, Text(ui, look.m_pszVoice), 320, U(look.m_bFull ? 221 : 143) + (look.m_bFull ? (pMain24->m_flAscent - pMain24->m_flDescent) / 2 : pMain24->m_flAscent), Align::CENTRE,
                     {1, 1, 1, a}, {0, 0, 0, 0.8f * a});
    }
    if (comic.m_bSkipAsked)
        DrawSkipQuestion(ui, comic.m_iSkipFocus);
    if (comic.m_bScreenBlack)
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, 1});
    End2D();
}

} // namespace

void (*g_fnComicOverlay)() = nullptr;
void (*g_fnEventLoadStep)(const char *pszStep) = nullptr;
int g_iComicStep = 0;
float g_flComicClock = 0, g_flComicFrameMs = 0, g_flComicDrawMs = 0;

// ---- Reading ahead --------------------------------------------------------------------------------------------------

// A picture's bytes read by the thread, kept until Load takes them.
struct PrefetchJob {
    const EventPack *m_pPack;
    std::string m_Name;
    uint32_t m_u32Offset, m_u32Bytes;
    std::vector<uint8_t> m_Data;
    bool m_bStarted = false, m_bDone = false, m_bOk = false;
    Uint64 m_Wanted = 0;  // when it was last asked for
};

struct Prefetcher {
    SDL_Mutex *m_pLock = SDL_CreateMutex();
    std::list<PrefetchJob> m_Jobs;  // (a job's address stays while the thread reads it)
    SDL_Thread *m_pThread = nullptr;
    const EventPack *m_pReading = nullptr;
};

namespace {

constexpr size_t PREFETCH_MOST = 8;       // pictures asked for and not yet taken
constexpr Uint64 PREFETCH_KEEP = 2000000000ull;  // ns

Prefetcher &Reader()
{
    static Prefetcher *s_pReader = new Prefetcher;  // (never freed: the thread may be reading at exit)
    return *s_pReader;
}

PrefetchJob *FindJob(const EventPack *pPack, const char *pszName)
{
    for (PrefetchJob &job : Reader().m_Jobs)
        if (job.m_pPack == pPack && job.m_Name == pszName)
            return &job;
    return nullptr;
}

int ReadAhead(void *)
{
    CRASH_GUARD_HERE;
    Prefetcher &reader = Reader();
    for (;;) {
        PrefetchJob *pJob = nullptr;
        SDL_LockMutex(reader.m_pLock);
        Uint64 now = SDL_GetTicksNS();
        for (auto it = reader.m_Jobs.begin(); it != reader.m_Jobs.end();) {
            if (!it->m_bStarted && pJob == nullptr && now - it->m_Wanted <= PREFETCH_KEEP) {
                pJob = &*it;
            } else if ((!it->m_bStarted || it->m_bDone) && now - it->m_Wanted > PREFETCH_KEEP) {
                it = reader.m_Jobs.erase(it);  // nobody asked again: the clip was cut short
                continue;
            }
            ++it;
        }
        if (pJob != nullptr) {
            pJob->m_bStarted = true;
            reader.m_pReading = pJob->m_pPack;
        }
        SDL_UnlockMutex(reader.m_pLock);
        if (pJob == nullptr) {
            SDL_Delay(4);
            continue;
        }
        std::vector<uint8_t> data(pJob->m_u32Bytes);
        bool bOk = pJob->m_pPack->ReadBytes(pJob->m_u32Offset, data);
        SDL_LockMutex(reader.m_pLock);
        pJob->m_Data = std::move(data);
        pJob->m_bOk = bOk;
        pJob->m_bDone = true;
        reader.m_pReading = nullptr;
        SDL_UnlockMutex(reader.m_pLock);
    }
    return 0;
}

// Takes a picture's bytes if it was asked for: waits for the thread when it is reading them now; an unstarted job is
// dropped and false returned (the caller reads it itself).
bool TakePrefetched(const EventPack *pPack, const char *pszName, std::vector<uint8_t> &data)
{
    Prefetcher &reader = Reader();
    SDL_LockMutex(reader.m_pLock);
    PrefetchJob *pJob = FindJob(pPack, pszName);
    while (pJob != nullptr && pJob->m_bStarted && !pJob->m_bDone) {
        SDL_UnlockMutex(reader.m_pLock);
        SDL_Delay(1);
        SDL_LockMutex(reader.m_pLock);
        pJob = FindJob(pPack, pszName);
    }
    bool bTaken = false;
    if (pJob != nullptr) {
        if (pJob->m_bDone && pJob->m_bOk) {
            data = std::move(pJob->m_Data);
            bTaken = true;
        }
        for (auto it = reader.m_Jobs.begin(); it != reader.m_Jobs.end(); ++it)
            if (&*it == pJob) {
                reader.m_Jobs.erase(it);
                break;
            }
    }
    SDL_UnlockMutex(reader.m_pLock);
    return bTaken;
}

} // namespace

bool EventPack::ReadBytes(uint32_t u32Offset, std::vector<uint8_t> &data) const
{
    // The file is read by the picture thread and the main thread: each piece seeks for itself.
    return m_pFile != nullptr && audio::ReadAtInPieces(m_pFile, u32Offset, data.data(), data.size());
}

void EventPack::Prefetch(const char *pszName) const
{
    auto found = m_Entries.find(pszName);
    if (found == m_Entries.end() || m_pFile == nullptr)
        return;
    Prefetcher &reader = Reader();
    SDL_LockMutex(reader.m_pLock);
    if (PrefetchJob *pJob = FindJob(this, pszName)) {
        pJob->m_Wanted = SDL_GetTicksNS();
    } else if (reader.m_Jobs.size() < PREFETCH_MOST) {
        PrefetchJob added{this, pszName, found->second.m_u32Offset, found->second.m_u32Bytes, {}};
        added.m_Wanted = SDL_GetTicksNS();
        reader.m_Jobs.push_back(std::move(added));
        if (reader.m_pThread == nullptr)
            reader.m_pThread = SDL_CreateThread(ReadAhead, "pictures", nullptr);
    }
    SDL_UnlockMutex(reader.m_pLock);
}

bool EventPack::Ready(const char *pszName) const
{
    Prefetcher &reader = Reader();
    SDL_LockMutex(reader.m_pLock);
    PrefetchJob *pJob = FindJob(this, pszName);
    bool bReady = pJob != nullptr && pJob->m_bDone && pJob->m_bOk;
    SDL_UnlockMutex(reader.m_pLock);
    return bReady;
}

EventPack::~EventPack()
{
    // Its jobs go (the one being read finishes first: it reads this file).
    Prefetcher &reader = Reader();
    for (;;) {
        SDL_LockMutex(reader.m_pLock);
        for (auto it = reader.m_Jobs.begin(); it != reader.m_Jobs.end();)
            it = (it->m_pPack == this && !(it->m_bStarted && !it->m_bDone)) ? reader.m_Jobs.erase(it) : std::next(it);
        bool bBusy = reader.m_pReading == this;
        SDL_UnlockMutex(reader.m_pLock);
        if (!bBusy)
            break;
        SDL_Delay(1);
    }
    if (m_pFile != nullptr) {
        audio::DiscLock lock;
        SDL_CloseIO(m_pFile);
    }
}

bool EventPack::Open(const std::string &path)
{
    m_Entries.clear();
    audio::DiscLock lock;
    SDL_IOStream *pIn = SDL_IOFromFile(path.c_str(), "rb");
    if (pIn == nullptr)
        return false;
    char szMagic[4];
    uint32_t u32Version = 0, u32Count = 0;
    bool bOk = SDL_ReadIO(pIn, szMagic, 4) == 4 && std::memcmp(szMagic, "EVP1", 4) == 0 && SDL_ReadIO(pIn, &u32Version, 4) == 4 && u32Version == 1 &&
              SDL_ReadIO(pIn, &u32Count, 4) == 4 && u32Count < 100000;
    // The table in one read (about 700 entries of 60 bytes).
    constexpr size_t ENTRY_BYTES = 32 + 10 * 2 + 2 * 4;
    std::vector<uint8_t> table(bOk ? size_t{u32Count} * ENTRY_BYTES : 0);
    bOk = bOk && SDL_ReadIO(pIn, table.data(), table.size()) == table.size();
    for (uint32_t i = 0; bOk && i < u32Count; i++) {
        const uint8_t *pu8At = table.data() + size_t{i} * ENTRY_BYTES;
        char szName[33] = {};
        uint16_t v[10];
        uint32_t aPlace[2];
        std::memcpy(szName, pu8At, 32);
        std::memcpy(v, pu8At + 32, sizeof v);
        std::memcpy(aPlace, pu8At + 32 + sizeof v, sizeof aPlace);
        m_Entries[szName] = Entry{v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], aPlace[0], aPlace[1]};
    }
    if (!bOk) {
        std::printf("event: %s is not an event pack\n", path.c_str());
        SDL_CloseIO(pIn);
        return false;
    }
    m_pFile = pIn;
    return true;
}

bool EventPack::Load(const char *pszName, EventPicture &picture) const
{
    auto trace = [&](const char *pszStep) {
        if (g_fnEventLoadStep != nullptr) {
            char szText[64];
            std::snprintf(szText, sizeof szText, "%s: %s", pszName, pszStep);
            g_fnEventLoadStep(szText);
        }
    };
    if (g_fnLoadTick != nullptr)
        g_fnLoadTick();
    const Uint64 began = SDL_GetTicksNS();
    // The GPU done with the frames drawn so far first: the old picture's memory is in use until then.
    if (picture.m_Texture != 0) {
        trace("finish");
        glFinish();
        trace("free");
        Free(picture);
    }
    auto found = m_Entries.find(pszName);
    if (found == m_Entries.end() || m_pFile == nullptr)
        return false;
    const Entry &e = found->second;
    std::vector<uint8_t> bytes;
    const bool bAhead = TakePrefetched(this, pszName, bytes);  // read ahead by the thread: only the upload is left
    bool bHave = bAhead;
    if (!bHave) {
        trace("read");
        bytes.resize(e.m_u32Bytes);
        bHave = ReadBytes(e.m_u32Offset, bytes);
    }
    if (bHave) {
        if (SDL_IOStream *pMemory = SDL_IOFromConstMem(bytes.data(), bytes.size())) {
            trace("upload");
            picture.m_Texture = Upload(pMemory, e.m_iTextureWidth, e.m_iTextureHeight, e.m_iFormat);
            SDL_CloseIO(pMemory);
        }
    }
    audio::NoteLoad(pszName, e.m_u32Bytes, bAhead, static_cast<float>(SDL_GetTicksNS() - began) / 1e6f);
    picture.m_iBytes = static_cast<int>(e.m_u32Bytes);
    memwatch::Loaded(pszName);
    trace("done");
    picture.m_iX = e.m_iX;
    picture.m_iY = e.m_iY;
    picture.m_iW = e.m_iW;
    picture.m_iH = e.m_iH;
    picture.m_iColumns = e.m_iColumns;
    picture.m_iRows = e.m_iRows;
    picture.m_bCutOut = e.m_iFormat == 2;
    return picture.m_Texture != 0;
}

void EventPack::Free(EventPicture &picture)
{
    if (picture.m_Texture != 0)
        glDeleteTextures(1, &picture.m_Texture);
    picture = EventPicture{};
}

void LoadPictures(const EventPack &pack, const char *pszPrefix, std::vector<EventPicture> &list, int iDigits)
{
    LoadList(pack, pszPrefix, list, iDigits);
}

void FreePictures(std::vector<EventPicture> &list)
{
    FreeList(list);
}

GLuint g_NoiseTexture = 0;

void FreeNoise()
{
    if (g_NoiseTexture != 0)
        glDeleteTextures(1, &g_NoiseTexture);
    g_NoiseTexture = 0;
}

// Another piece of one small picture every frame.
void DrawNoise(float flOpacity)
{
    GLuint &texture = g_NoiseTexture;
    static uint32_t s_u32Seed = 1;
    auto next = [] {
        s_u32Seed = s_u32Seed * 1664525 + 1013904223;
        return s_u32Seed >> 16;
    };
    constexpr int SIZE = 128;
    if (texture == 0) {
        std::vector<uint8_t> pixels(SIZE * SIZE * 4);
        for (size_t i = 0; i < pixels.size(); i += 4) {
            pixels[i] = pixels[i + 1] = pixels[i + 2] = static_cast<uint8_t>(next() & 255);
            pixels[i + 3] = 255;
        }
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    }
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glColor4f(1, 1, 1, flOpacity);
    float u = static_cast<float>(next() % SIZE) / SIZE, v = static_cast<float>(next() % SIZE) / SIZE;
    float flLeft = -g_flSideRoom, flRight = 640 + g_flSideRoom, flAcross = (flRight - flLeft) / SIZE / 2, flDown = 480.0f / SIZE / 2;
    glBegin(GL_QUADS);
    glTexCoord2f(u, v);
    glVertex2f(flLeft, 0);
    glTexCoord2f(u + flAcross, v);
    glVertex2f(flRight, 0);
    glTexCoord2f(u + flAcross, v + flDown);
    glVertex2f(flRight, 480);
    glTexCoord2f(u, v + flDown);
    glVertex2f(flLeft, 480);
    glEnd();
}

void DrawComicView(const Ui &ui, const ComicView &view)
{
    constexpr float FULL = 1620.0f / 1920.0f;  // ImageFull fills the 1620 units between the frame's sides
    float flAmount = std::clamp(view.m_flAmount, 0.0f, 1.0f), flGrown = 1 + FRAME_SCALE * (1 - flAmount);
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 1});
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(320, 240, 0);
    glScalef(flGrown, flGrown, 1);
    glTranslatef(-320, -240, 0);
    if (flAmount > 0) {
        glEnable(GL_SCISSOR_TEST);
        ClipTo(U(INSIDE_LEFT) - g_flSideRoom, U(INSIDE_TOP), U(INSIDE_RIGHT - INSIDE_LEFT) + 2 * g_flSideRoom, U(INSIDE_BOTTOM - INSIDE_TOP));
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        if (view.m_pPanel != nullptr && view.m_pPanel->m_Texture != 0) {
            const EventPicture &p = *view.m_pPanel;
            float k = FULL * view.m_flScale, x = 720 + (static_cast<float>(p.m_iX) - 960) * k + view.m_flMoveX / 100 * 1920 * FULL;
            float y = 540 + (static_cast<float>(p.m_iY) - 540) * k + view.m_flMoveY / 100 * 1080 * FULL;
            DrawTexture(p.m_Texture, U(x), U(y), U(static_cast<float>(p.m_iW) * k), U(static_cast<float>(p.m_iH) * k), 1, 1, {1, 1, 1, 1});
        }
        if (view.m_flBand > 0)
            DrawImage(ui, "Bacchus_GUI_28_MessageObi", U(720 - 810), U(540 - 121.5f * FULL), U(1620), U(243 * FULL), {1, 1, 1, view.m_flBand});
        float flBlack = std::max(std::clamp(view.m_flBlack, 0.0f, 1.0f), 1 - flAmount);
        if (flBlack > 0)
            DrawRectangle(0, 0, 640, 480, {0, 0, 0, flBlack});
        if (view.m_flNoise > 0)
            DrawNoise(view.m_flNoise);
        glDisable(GL_SCISSOR_TEST);
    }
    glPopMatrix();
    if (view.m_pszLine != nullptr) {
        const std::string &text = Text(ui, view.m_pszLine);
        float flBottom = LINE_BOTTOM;
        if (view.m_flLineAt > 0) {
            // Measured on the PC: a row's middle is 33 units under the place asked for, two rows are centred on the same height.
            const UiFont *pFont = FindFont(ui, "main24");
            float flRows = pFont != nullptr ? static_cast<float>(SpokenLines(*pFont, text, FRAME_TEXT).size()) * pFont->m_flLineHeight / U(1) : 0;
            flBottom = view.m_flLineAt * 10.8f + 28 + flRows / 2;
        } else if (view.m_pShadow != nullptr && view.m_pShadow->m_Texture != 0) {
            DrawTexture(view.m_pShadow->m_Texture, 0, U(145.6f), 640, U(160), 1, 1, {1, 1, 1, view.m_flLineOpacity});
        }
        DrawEventLine(ui, text, flBottom, view.m_iTyped, view.m_flLineOpacity, view.m_flWaiting);
    }
    if (view.m_pFrame != nullptr && view.m_pFrame->m_Texture != 0 && flAmount > 0) {
        glPushMatrix();
        glTranslatef(320, 240, 0);
        glScalef(flGrown, flGrown, 1);
        glTranslatef(-320, -240, 0);
        DrawScreenFrame(view.m_pFrame->m_Texture, flAmount);
        glPopMatrix();
    }
    if (flAmount > 0.99f && view.m_bSkip)
        DrawSkipButton(ui, 1, 190, 170, SDL_GAMEPAD_BUTTON_START);
    if (view.m_bSkipAsked)
        DrawSkipQuestion(ui, view.m_iSkipFocus);
}

void DrawWaitArrow(const Ui &ui, const std::vector<std::string> &lines, float flTop, float flWaiting, float flOpacity)
{
    const UiFont *pFont = FindFont(ui, "main24");
    if (pFont == nullptr || flWaiting < 0 || flOpacity <= 0)
        return;
    // The row is [38-unit spacer][text][arrow], centred: the text stays in the middle, the arrow just right of its widest
    // line. WaitLoop (1.05 s): down 5 units from 0.70 to 0.75 s and back by 0.90 s.
    float flWidest = 0;
    for (const std::string &line : lines)
        flWidest = std::max(flWidest, MeasureText(*pFont, line));
    float flPhase = std::fmod(0.7f + flWaiting, 1.05f), flBob = 0;
    if (flPhase >= 0.7f && flPhase < 0.75f)
        flBob = 5 * Smooth((flPhase - 0.7f) / 0.05f);
    else if (flPhase >= 0.75f && flPhase < 0.9f)
        flBob = 5 * (1 - Smooth((flPhase - 0.75f) / 0.15f));
    float flBottom = flTop + static_cast<float>(lines.size()) * pFont->m_flLineHeight;
    DrawImageFlipped(ui, "fam_serif_Wait_icon", 320 + flWidest / 2, flBottom - U(18) + U(flBob), U(38), U(18), {1, 1, 1, flOpacity});
}

void DrawEventLine(const Ui &ui, const std::string &text, float flBottom, int iTyped, float flOpacity, float flWaiting, float flWidth)
{
    const UiFont *pFont = FindFont(ui, "main24");
    if (pFont == nullptr || flOpacity <= 0)
        return;
    std::vector<std::string> lines = SpokenLines(*pFont, text, flWidth);
    float y = U(flBottom) - static_cast<float>(lines.size()) * pFont->m_flLineHeight;
    DrawWaitArrow(ui, lines, y, flWaiting, flOpacity);
    DrawSpoken(*pFont, lines, y, iTyped, flOpacity);
}

void DrawChoiceButtons(const Ui &ui, const char *const *pszKeys, int iCount, int iFocus, bool bPressed)
{
    const UiFont *pFont = FindFont(ui, "main28");
    if (pFont == nullptr)
        return;
    float w = U(469.5f), h = U(81.5f), flGap = U(12);
    float flTop = 240 - (static_cast<float>(iCount) * h + static_cast<float>(iCount - 1) * flGap) / 2;
    for (int i = 0; i < iCount; i++) {
        float x = 320 - w / 2, y = std::round(flTop + static_cast<float>(i) * (h + flGap));
        bool bFocused = i == iFocus;
        const char *pszImage = !bFocused ? "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Normal"
                            : bPressed ? "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Pressed"
                                      : "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Hovered";
        DrawImage(ui, pszImage, x, y, w, h);
        Colour text = bFocused ? Colour{1, 1, 1, 1} : Colour{0x4B / 255.0f, 0x50 / 255.0f, 0x5A / 255.0f, 1};
        DrawText(*pFont, Text(ui, pszKeys[i]), 320, std::round(y + h / 2 + (pFont->m_flAscent - pFont->m_flDescent) / 2), Align::CENTRE, text);
    }
}

ComicResult RunEnding(SDL_Window *pWindow, const Ui &ui, SDL_Gamepad *&pPad, const EventPack &pack, const EndingLook &look)
{
    return RunComic(pWindow, ui, pPad, pack, ComicScene::BAD_END, &look);
}

ComicResult RunComic(SDL_Window *pWindow, const Ui &ui, SDL_Gamepad *&pPad, const EventPack &pack, ComicScene scene, const EndingLook *pLook)
{
    const Step *pSteps = TOAST;
    size_t nCount = sizeof(TOAST) / sizeof(TOAST[0]);
    if (scene == ComicScene::DOOR) {
        pSteps = DOOR;
        nCount = sizeof(DOOR) / sizeof(DOOR[0]);
    } else if (scene == ComicScene::DEATH) {
        pSteps = DEATH;
        nCount = sizeof(DEATH) / sizeof(DEATH[0]);
    } else if (scene == ComicScene::BAD_END) {
        bool bCut = pLook != nullptr && pLook->m_bCut;
        pSteps = bCut ? CUT_END : BAD_END;
        nCount = bCut ? sizeof(CUT_END) / sizeof(CUT_END[0]) : sizeof(BAD_END) / sizeof(BAD_END[0]);
    }
    Comic comic{ui, pack};
    if (pLook != nullptr)
        comic.m_Look = *pLook;
    pack.Load("frame", comic.m_Frame);
    pack.Load("shadow", comic.m_Shadow);

    size_t nAt = 0;
    float flStepStart = 0;  // when the current step began (its wait counts from it)
    bool bStepBegun = false;
    ComicResult result = ComicResult::DONE;
    StickPresses stick;
    Uint64 last = SDL_GetTicksNS();
#ifdef TITLE_TEST
    float flTestPress = 0;
#endif
    while (nAt < nCount) {
        bool a = false, b = false, bStart = false, bUp = false, bDown = false, bLeft = false, bRight = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT)
                return ComicResult::QUIT;
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && pPad == nullptr)
                pPad = SDL_OpenGamepad(event.gdevice.which);
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && pPad != nullptr && SDL_GetGamepadID(pPad) == event.gdevice.which) {
                SDL_CloseGamepad(pPad);
                pPad = nullptr;
            }
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                switch (event.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_SOUTH: a = true; break;
                case SDL_GAMEPAD_BUTTON_EAST: b = true; break;
                case SDL_GAMEPAD_BUTTON_START: bStart = true; break;
                case SDL_GAMEPAD_BUTTON_DPAD_UP: bUp = true; break;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN: bDown = true; break;
                case SDL_GAMEPAD_BUTTON_DPAD_LEFT: bLeft = true; break;
                case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: bRight = true; break;
                default: break;
                }
            }
        }
        stick.Read(pPad, bLeft, bRight, bUp, bDown);
        Uint64 now = SDL_GetTicksNS();
        float flSeconds = std::min(static_cast<float>(now - last) / 1e9f, 0.1f);
        last = now;
        comic.m_flClock += flSeconds;
#ifdef TITLE_TEST
        // Unattended: A every 2.5 seconds.
        flTestPress += flSeconds;
        if (flTestPress > 2.5f) {
            flTestPress = 0;
            a = true;
        }
#endif

        // Skip (START, then YES): the rest of the scene is not shown; what it would have left playing is set.
        if (comic.m_bSkipAsked) {
            if (bUp || bDown) {
                comic.m_iSkipFocus ^= 1;
                audio::PlaySound("FocusButton");
            }
            if (b) {
                audio::PlaySound("CancelSelected");
                comic.m_bSkipAsked = false;
            } else if (a) {
                audio::PlaySound("ClickButton");
                comic.m_bSkipAsked = false;
                if (comic.m_iSkipFocus == 0) {
                    if (!comic.m_Voice.empty())
                        audio::StopSound(comic.m_Voice.c_str());
                    result = ComicResult::SKIPPED;
                    break;
                }
            }
            a = b = bUp = bDown = false;
        } else if (bStart && comic.FrameAmount() > 0.99f) {
            audio::PlaySound("ClickButton");
            comic.m_bSkipAsked = true;
            comic.m_iSkipFocus = 1;
            continue;
        }
        if (comic.m_bSkipAsked) {
            DrawComic(comic);
            SDL_GL_SwapWindow(pWindow);
            continue;
        }

        // Steps that do not wait run on until one that does.
        for (bool bAdvanced = true; bAdvanced && nAt < nCount;) {
            bAdvanced = false;
            const Step &step = pSteps[nAt];
            if (!bStepBegun) {
                bStepBegun = true;
                flStepStart = comic.m_flClock;
                switch (step.m_Op) {
                case Op::ENTER:
                    comic.m_flFrameFrom = comic.FrameAmount();
                    comic.m_flFrameTarget = 1;
                    comic.m_flFrameStart = comic.m_flClock;
                    break;
                case Op::EXIT:
                    comic.m_Line.clear();
                    comic.m_flFrameFrom = comic.FrameAmount();
                    comic.m_flFrameTarget = 0;
                    comic.m_flFrameStart = comic.m_flClock;
                    break;
                case Op::PANEL:
                    comic.m_bShowMovie = false;
                    FreePanels(comic);
                    pack.Load(step.m_pszA, comic.m_Pictures[step.m_pszA]);
                    comic.m_pPanel = &comic.m_Pictures[step.m_pszA];
                    comic.m_bPanelSeeThrough = std::strncmp(step.m_pszA, "T_EVENT_020_00", 14) == 0;
                    comic.m_flOffset = comic.m_flOffsetFrom = comic.m_flOffsetTarget = 0;
                    comic.m_flOffsetSeconds = 0;
                    break;
                case Op::MOVIE:
                    FreePanels(comic);
                    LoadList(pack, "movie", comic.m_Movie, 2);
                    if (comic.m_Movie.empty())
                        std::printf("comic: the movie's pictures are not in the pack\n");
                    comic.m_bShowMovie = true;
                    comic.m_flMovieStart = comic.m_flClock;
                    break;
                case Op::BLACK:
                case Op::UNBLACK:
                    comic.m_flBlackFrom = comic.BlackAmount();
                    comic.m_flBlackTarget = step.m_Op == Op::BLACK ? 1.0f : 0.0f;
                    comic.m_flBlackStart = comic.m_flClock;
                    comic.m_flBlackSeconds = step.m_flT;
                    break;
                case Op::CLEAR:
                    if (!comic.m_Voice.empty())
                        audio::StopSound(comic.m_Voice.c_str());
                    comic.m_Line.clear();
                    comic.m_Voice.clear();
                    break;
                case Op::LINE:
                case Op::LINE_BY: {
                    const char *pszKey = step.m_Op == Op::LINE_BY && comic.m_iChosen == 1 ? step.m_pszB : step.m_pszA;
                    if (!comic.m_Voice.empty())
                        audio::StopSound(comic.m_Voice.c_str());
                    comic.m_Line = pszKey;
                    comic.m_Voice = pszKey;
                    comic.m_flLineStart = comic.m_flClock;
                    comic.m_flTyped = 1;  // the first character at once
                    audio::PlaySound(pszKey);
                    break;
                }
                case Op::SOUND:
                    audio::PlaySound(step.m_pszA);
                    break;
                case Op::MUSIC:
                    audio::PlayMusic(step.m_pszA, step.m_flT, 1.0f);
                    break;
                case Op::VOLUME:
                    audio::SetMusicVolume(step.m_flU, step.m_flT);
                    break;
                case Op::CHOICE: {
                    Hands &hands = comic.m_Hands;
                    hands = Hands{};
                    hands.m_bActive = true;
                    hands.m_flStart = comic.m_flClock;
                    hands.m_ppszLabels[0] = step.m_pszA;
                    hands.m_ppszLabels[1] = step.m_pszB;
                    LoadList(pack, "wait", hands.m_Wait);
                    const char *ppszStrips[4] = {"obiL", "obiR", "obiLf", "obiRf"};
                    for (int i = 0; i < 4; i++)
                        pack.Load(ppszStrips[i], hands.m_aObi[i]);
                    break;
                }
                case Op::ENDING:
                    (comic.m_Look.m_pPictures != nullptr ? *comic.m_Look.m_pPictures : pack).Load(comic.m_Look.m_pszPicture, comic.m_Ending);
                    pack.Load("noteshead", comic.m_EndingHead);
                    comic.m_flEndingAt = comic.m_flClock;
                    audio::PlaySound(comic.m_Look.m_pszVoice);
                    break;
                case Op::ENDING_OUT:
                    comic.m_flEndingOutAt = comic.m_flClock;
                    break;
                case Op::OFFSET:
                    comic.m_flOffset = comic.m_flOffsetFrom = comic.m_flOffsetTarget = step.m_flT;
                    comic.m_flOffsetSeconds = 0;
                    break;
                case Op::MOVE:
                    comic.m_flOffsetFrom = comic.Offset();
                    comic.m_flOffsetTarget = step.m_flT;
                    comic.m_flOffsetStart = comic.m_flClock;
                    comic.m_flOffsetSeconds = step.m_flU;
                    break;
                default:
                    break;
                }
            }
            float flIn = comic.m_flClock - flStepStart;
            bool bDone = true;
            switch (step.m_Op) {
            case Op::EXIT:
                bDone = flIn >= FRAME_SECONDS;
                if (bDone)
                    comic.m_bScreenBlack = true;
                break;
            case Op::BLACK:
            case Op::WAIT:
            case Op::ENDING_OUT:
                bDone = flIn >= step.m_flT;
                break;
            case Op::NEXT:
                bDone = a;
                if (bDone)
                    audio::PlaySound("ClickButton");
                a = false;
                break;
            case Op::LINE:
            case Op::LINE_BY: {
                int iLength = CountCharacters(Text(ui, comic.m_Line.c_str()));
                comic.m_flTyped = std::min(static_cast<float>(iLength), comic.m_flTyped + flSeconds * settings::CharactersPerSecond());
                bool bAuto = step.m_flT > 0;
                if (a && comic.m_flTyped < static_cast<float>(iLength)) {
                    comic.m_flTyped = static_cast<float>(iLength);
                    a = false;
                }
                if (bAuto)
                    bDone = comic.m_flTyped >= static_cast<float>(iLength) && !audio::SoundPlaying(comic.m_Voice.c_str());
                else
                    bDone = a && comic.m_flTyped >= static_cast<float>(iLength);
                if (bDone && !bAuto)
                    a = false;
                break;
            }
            case Op::CHOICE: {
                // The line above stays and keeps typing while the hands are up.
                Hands &hands = comic.m_Hands;
                if (!comic.m_Line.empty()) {
                    int iLength = CountCharacters(Text(ui, comic.m_Line.c_str()));
                    comic.m_flTyped = std::min(static_cast<float>(iLength), comic.m_flTyped + flSeconds * settings::CharactersPerSecond());
                }
                bDone = false;
                for (int iSide = 0; iSide < 2; iSide++) {
                    bool bUp = hands.m_iChosen >= 0 ? hands.m_iChosen == iSide : hands.m_iFocus == iSide;
                    hands.m_aRise[iSide] = std::clamp(hands.m_aRise[iSide] + (bUp ? 1 : -1) * flSeconds / HAND_RISE, 0.0f, 1.0f);
                }
#ifdef TITLE_TEST
                // Unattended, it answers Femme "Okay.": the right hand, never "I refuse.".
                if (hands.m_iChosen < 0 && hands.m_iFocus == 0 && flIn >= HANDS_LOCK)
                    bRight = true;
#endif
                if (hands.m_iChosen < 0) {
                    bool bReady = flIn >= HANDS_LOCK;
                    if (bReady && (bLeft || bRight) && hands.m_iFocus != (bRight ? 1 : 0)) {
                        hands.m_iFocus = bRight ? 1 : 0;
                        audio::PlaySound("FocusHand");
                    }
                    if (bReady && a) {
                        a = false;
                        hands.m_iChosen = hands.m_iFocus;
                        hands.m_flChosenAt = comic.m_flClock;
                        audio::PlaySound("ClickHand");
                        if (!comic.m_Voice.empty())
                            audio::StopSound(comic.m_Voice.c_str());
                        LoadList(pack, hands.m_iChosen == 0 ? "no" : "yes", hands.m_Act);
                    }
                } else {
                    float flSince = comic.m_flClock - hands.m_flChosenAt;
                    if (!hands.m_bSecondSound && flSince >= (hands.m_iChosen == 0 ? 0.25f : 0.3f)) {
                        hands.m_bSecondSound = true;
                        audio::PlaySound(hands.m_iChosen == 0 ? "ClickLeftHand2" : "ClickRightHand2");
                    }
                    if (hands.m_flDoneAt < 0 && flSince >= (hands.m_iChosen == 0 ? LEFT_DONE : RIGHT_DONE))
                        hands.m_flDoneAt = comic.m_flClock;
                    if (hands.m_flDoneAt >= 0 && comic.m_flClock - hands.m_flDoneAt >= HANDS_OUT) {
                        comic.m_iChosen = hands.m_iChosen;
                        FreeHands(hands);
                        bDone = true;
                    }
                }
                break;
            }
            default:
                break;
            }
            if (bDone) {
                nAt++;
                bStepBegun = false;
                bAdvanced = true;
            }
        }

        Uint64 drawStart = SDL_GetTicksNS();
        DrawComic(comic);
        g_flComicDrawMs = static_cast<float>(SDL_GetTicksNS() - drawStart) / 1e6f;
        g_flComicFrameMs = flSeconds * 1000;
        g_iComicStep = static_cast<int>(nAt);
        g_flComicClock = comic.m_flClock;
        if (g_fnComicOverlay != nullptr)
            g_fnComicOverlay();
        SDL_GL_SwapWindow(pWindow);
    }
    if (result == ComicResult::SKIPPED && scene == ComicScene::DOOR)
        audio::PlayMusic("bgm070", 1.0f, 1.0f);
    glFinish();  // the GPU done with them before they go
    EventPack::Free(comic.m_Ending);
    EventPack::Free(comic.m_EndingHead);
    FreeAll(comic);
    return result;
}
