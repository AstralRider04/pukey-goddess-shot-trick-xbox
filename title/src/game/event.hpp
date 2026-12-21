// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The first event, after New Game (the ChobiScripts CS_EVENT_000_00 and CS_EVENT_000_01): its pictures (data\event.pkl,
// made by tools/make_event.py), the comic scenes in the frame (WB_ComicEvent) at the door and after the toast, and
// what the bar's part of it shares with them (her line at the top, the choice buttons).
#pragma once

#include <GL/gl.h>
#include <SDL3/SDL.h>
#include <map>
#include <string>
#include <vector>

#include "graphics/ui.hpp"

// A picture of the pack, as a texture: where its drawn part sits in its 1920 x 1080 picture (a panel), or its sheet's
// cells (the arm).
struct EventPicture {
    GLuint m_Texture = 0;
    int m_iX = 0, m_iY = 0, m_iW = 0, m_iH = 0;
    int m_iColumns = 1, m_iRows = 1;
    int m_iBytes = 0;  // the texture's memory (test overlays)
    bool m_bCutOut = false;  // DXT1 with its 1-bit alpha: what is cut out is black (see BeginCutOut)
};

// Draws a picture cut out of its green screen with a soft edge: a hard cut at half made Femme and the hands jagged. The texture
// filter blends the empty texels, which are black, into the edge, so its colour comes premultiplied by its alpha: added to what
// is left of the background. A picture with an alpha of its own (DXT5) is blended as usual. Returns the colour to draw with.
// Blending stays on after EndCutOut, with the usual function; the alpha test is off.
Colour BeginCutOut(const EventPicture &picture, float flOpacity = 1);
void EndCutOut();

// One picture of a 16:9 clip that fills the screen's height, drawn where it lies in the clip's frame (flFrameHeight lines tall:
// CLIP_HEIGHT for the movies, 1080 for the drawn hands). A wide screen shows the whole frame. 4:3 shows its middle, or with
// ClipSide::RIGHT its right part (a hand that comes in from the right edge). flMoveX shifts it, in UMG units.
// All full-screen clips are placed here: no scene works out the screen's shape by itself.
enum class ClipSide { MIDDLE, RIGHT };
constexpr float CLIP_HEIGHT = 1440;
void DrawClipPicture(const EventPicture &picture, float flFrameHeight, float flOpacity = 1, ClipSide side = ClipSide::MIDDLE, float flMoveX = 0);

// The pack's table; each picture is read from the disc when wanted and given back when done (the bar has little memory).
// The file stays open while the title runs: closing it after a picture once hung the title on xemu (SDL_CloseIO did
// not return on the third picture of a comic, with the music streaming).
class EventPack {
public:
    ~EventPack();
    bool Open(const std::string &path);
    bool Load(const char *pszName, EventPicture &picture) const;
    static void Free(EventPicture &picture);
    // Reading ahead for a clip that is played in order (battle.cpp keeps only the drawings about to show): Prefetch has a thread of
    // its own read the picture's bytes from the disc (asked again each frame while it is wanted: one not asked for within two seconds
    // is dropped), Ready says they are in memory, and Load then only uploads them (a picture not read ahead is read there and then).
    void Prefetch(const char *pszName) const;
    bool Ready(const char *pszName) const;
    bool ReadBytes(uint32_t u32Offset, std::vector<uint8_t> &data) const;  // (in pieces, the disc's lock taken for each)

private:
    struct Entry {
        int m_iX, m_iY, m_iW, m_iH, m_iColumns, m_iRows, m_iTextureWidth, m_iTextureHeight, m_iFormat;
        uint32_t m_u32Offset, m_u32Bytes;
    };
    SDL_IOStream *m_pFile = nullptr;
    std::map<std::string, Entry> m_Entries;
};

// A picture over a rectangle in UMG units; nothing when it is not loaded.
inline void DrawEventPicture(const EventPicture &picture, float x, float y, float w, float h, float flOpacity)
{
    if (picture.m_Texture != 0)
        DrawTexture(picture.m_Texture, U(x), U(y), U(w), U(h), 1, 1, {1, 1, 1, flOpacity});
}

// WB_PlayerAnimation's hands: the picture each frame (24 a second) shows, by animation (the arrays' BCS_TextureArrayFrameMap).
constexpr int WAIT_SLICES[24] = {0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3};
constexpr int YES_SLICES[15] = {0, 0, 0, 1, 1, 1, 2, 2, 3, 3, 4, 4, 4, 4, 4};
constexpr int NO_SLICES[32] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3};
constexpr int PLAYER_CHEER_SLICES[24] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 4, 4, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6};
constexpr int PLAYER_DRINK_SLICES[35] = {0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 6, 7, 7, 7, 8, 8, 8, 9, 9, 9, 10, 10, 11, 11, 11};

enum class ComicScene {
    DOOR,   // CS_EVENT_000_00: Femme at the door, the door shut and locked
    TOAST,  // CS_EVENT_000_01: the glass put down, her laugh, "Let's die", the choice, her answer
    DEATH,  // CS_EVENT_020_00 from its @StartComic: the splashes, the comic, the last picture
    BAD_END,  // CS_Battle_GameOver: the ending's picture (T_ENDING_000), its name and her voice, A to go on
};

enum class ComicResult { DONE, SKIPPED, QUIT };

// An ending's screen (WB_Ending): its picture (in `m_pPictures` when that is set, else in the comic's pack), the heading, the
// ending's name and her words (text keys; the words are also the voice's sound), and the Full layout's zoom into the picture.
struct EndingLook {
    const char *m_pszPicture = "T_ENDING_000";
    const char *m_pszHeading = "END_HEADING_BAD";
    const char *m_pszName = "END_000";
    const char *m_pszVoice = "END_000_VOICE";
    bool m_bFull = false;
    float m_flZoom = 1, m_flFocusX = 0.5f, m_flFocusY = 0.5f;
    const EventPack *m_pPictures = nullptr;
    bool m_bCut = false;  // END_100: the picture at once (FadeSeconds 0), the black and the frame a second longer (KeepBackSeconds 1)
};

// Plays the comic scene on the window (the screen black behind it), the music and voices with it. pPad as RunIntro's.
ComicResult RunComic(SDL_Window *pWindow, const Ui &ui, SDL_Gamepad *&pPad, const EventPack &pack, ComicScene scene,
                     const EndingLook *pLook = nullptr);
// CS_Battle_GameOver's @ShowEnding ... @HideEnding for any ending: the screen with its voice, A to go on.
ComicResult RunEnding(SDL_Window *pWindow, const Ui &ui, SDL_Gamepad *&pPad, const EventPack &pack, const EndingLook &look);

// WB_ComicEvent as a picture of a moment, for the scenes that run in the bar's state machine (story.cpp): all black, the frame, inside it a
// full panel (ImageFull: 1620 of 1920 units) under the frame's own black, the message band, her line and the Skip button.
struct ComicView {
    const EventPicture *m_pFrame = nullptr, *m_pShadow = nullptr, *m_pPanel = nullptr;
    float m_flAmount = 1;                               // the frame: 0 away, 1 there
    float m_flBlack = 0;                                // the black inside it
    float m_flBand = 0;                                 // Bacchus_GUI_28_MessageObi over the picture
    float m_flMoveX = 0, m_flMoveY = 0, m_flScale = 1;  // @MoveComicImage: percent of the picture, times its size
    float m_flNoise = 0;                                // @ShowNoise
    const char *m_pszLine = nullptr;                    // her line's text key
    float m_flLineOpacity = 1, m_flWaiting = -1;
    int m_iTyped = 0;
    float m_flLineAt = 0;                       // @SetComicDialoguePosition's Y in percent (0: at the top, over its shadow)
    bool m_bSkip = true, m_bSkipAsked = false;
    int m_iSkipFocus = 1;
};
constexpr float COMIC_IN = 0.5f, COMIC_OUT = 0.35f;  // the frame's entrance and exit
void DrawComicView(const Ui &ui, const ComicView &view);
void DrawNoise(float flOpacity);  // @ShowNoise: television snow over the screen
void FreeNoise();                 // before the graphics go

// Test builds: drawn over each frame of the comic (the memory left).
extern void (*g_fnComicOverlay)();
extern void (*g_fnEventLoadStep)(const char *pszStep);  // test builds: each part of loading a picture
extern int g_iComicStep;  // the step the comic is on (shown by the overlay)
extern float g_flComicClock, g_flComicFrameMs, g_flComicDrawMs;

// Loads the pack's prefix0, prefix1, ... (prefix00, ... with digits 2) until one is missing; and gives them back.
void LoadPictures(const EventPack &pack, const char *pszPrefix, std::vector<EventPicture> &list, int iDigits = 1);
void FreePictures(std::vector<EventPicture> &list);

// Her line at the top of the screen (WB_MainGame_DialogueText: Font_Main 24 with its glow, centred), its last line's
// bottom at flBottom (UMG units), iTyped characters of it out (-1: all), at flOpacity.
void DrawEventLine(const Ui &ui, const std::string &text, float flBottom, int iTyped, float flOpacity, float flWaiting = -1, float flWidth = 500);
// WB_MainGame_DialogueText's Image_WaitNext under a line that waits for A, once it is all out: the arrow (pointing down)
// right of the text, its bottom at the text's, bobbing (WaitLoop, from 0.7 s in). flWaiting: seconds since it showed.
void DrawWaitArrow(const Ui &ui, const std::vector<std::string> &lines, float flTop, float flWaiting, float flOpacity);
// WB_Choise's hands (the comic's choice and the match's Change / Lock In): one hand's picture placed in its widget's box
// (UMG units on the 1440-wide screen) as its 1920 x 1080 picture is, mirrored or not.
void DrawHand(const EventPicture &picture, float x, float y, float w, float h, bool bMirrored, float flOpacity);
// A hand's label: its brush strip (w x h units) about (flCx, flCy), the text (Font_Main 36) about (flTx, flCy), turned by flDegrees.
void DrawHandLabel(const Ui &ui, const EventPicture &strip, const char *pszKey, float flCx, float flCy, float w, float h, float flTx, float flDegrees,
                   float flOpacity);
// WB_Choise's two-line label (the word over the coin and the cost) on its strip w wide, both centred on flTx: the cost red, dark on
// the focused strip; dimmed when it cannot be paid.
void DrawCostLabel(const Ui &ui, const EventPicture *pStrip, const EventPicture *pCoin, const char *pszKey, int iCost, float flCx, float flCy, float w,
                   float flTx, float flDegrees, bool bFocused, bool bCan, float flOpacity);
// The same of two rows: the word, and "(count/needed)" under it (the discard's right hand).
void DrawCountLabel(const Ui &ui, const EventPicture &strip, const char *pszKey, int iCount, int iNeeded, float flCx, float flCy, float w, float flTx,
                    float flDegrees, float flOpacity);
// A column of choice buttons (WB_ChoiseSimple) in the middle of the screen, the focused one red.
void DrawChoiceButtons(const Ui &ui, const char *const *pszKeys, int iCount, int iFocus, bool bPressed);
