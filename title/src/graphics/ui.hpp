// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The game's UI on a 640 x 480 screen (tools/make_ui.py's data\ui.pkl): its textures in one atlas, its fonts baked at
// the sizes they are drawn at (with a glow for outlined text), the English strings, and Femme's pictures for the bar.
//
// Positions are in pixels; the widgets are laid out in UMG units on a 1440 x 1080 canvas (the PC game's layout at
// 4:3) and Ui::U turns units into pixels (4/9).
#pragma once

#include <GL/gl.h>
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

struct SDL_IOStream;

struct UiImage {
    float m_flU0, m_flV0, m_flU1, m_flV1;
    int m_iWidth, m_iHeight;  // pixels, as baked
};

struct UiGlyph {
    float m_flU0, m_flV0, m_flU1, m_flV1;  // the fill; the glow is the same place in the atlas's lower half
    int m_iWidth, m_iHeight;
    int m_iLeft, m_iTop;         // from the pen on the baseline to the glyph's top left
    float m_flAdvance;
};

struct UiFont {
    std::string m_Name;
    float m_flPixels = 0, m_flAscent = 0, m_flDescent = 0, m_flLineHeight = 0;
    GLuint m_Texture = 0;
    std::map<uint32_t, UiGlyph> m_Glyphs;
    std::map<uint64_t, float> m_Kerning;
};

enum class Align { LEFT, CENTRE, RIGHT };

struct Colour {
    float m_flR, m_flG, m_flB, m_flA;
};

struct Ui {
    GLuint m_Atlas = 0;
    int m_iAtlasWidth = 0, m_iAtlasHeight = 0;
    std::map<std::string, UiImage> m_Images;
    std::vector<UiFont> m_Fonts;
    std::map<std::string, std::string> m_Strings;
    // Femme behind the bar (BP_LookPlayerCamera's picture), and the drawings of the loop she plays while she talks.
    GLuint m_Standing = 0;
    int m_iStandingKind = 0;  // which of the two: 1 level 4's (DA_GameLevel_04's SearchFamTexture), 0 every other level's
    std::vector<GLuint> m_Talk;
    // Where the pack keeps them, for LoadBarStanding / LoadBarTalk (-1: read with the pack, kept as they are).
    std::string m_Path;
    SDL_IOStream *m_pFile = nullptr;  // the pack, kept open for them
    int m_iStandW = 0, m_iStandH = 0, m_iTalkW = 0, m_iTalkH = 0, m_iTalkFrames = 0;
    int64_t m_aStandingAt[2] = {-1, -1}, m_i64TalkAt = -1;
    float m_flTalkSeconds = 1.0f / 3.0f;  // each drawing
    float m_aTalkCrop[4] = {};            // the part of the movie's frame the drawings cover (0-1, top left origin)
    float m_aTalkUv[2] = {};              // how much of each texture the drawing fills
    // The title screen's own pictures by name (the logo, the frame): each its texture, the pixels it is drawn at.
    // FreeTitlePictures gives them back after the title.
    struct Picture {
        GLuint m_Texture = 0;
        int m_iWidth = 0, m_iHeight = 0;
    };
    std::map<std::string, Picture> m_Pictures;
    // Femme in the warning screen's corner: her distinct drawings, the drawing each of the loop's 24 pictures a second
    // shows, the part of the movie's frame they cover, and how much of each texture a drawing fills. FreeBootFemme
    // gives them back after the intro. The loading screen has them too, from a file of their own (LoadBootFemme).
    std::vector<GLuint> m_Boot;
    std::vector<uint8_t> m_BootOrder;
    float m_aBootCrop[4] = {};
    float m_aBootUv[2] = {};
};

// The picture is 640 x 480 pixels, shown 4:3, or 16:9 when the console is set to widescreen. The layouts are in the 4:3 screen's
// 640 x 480 in both; a wide screen shows more at the sides: from -g_flSideRoom to 640 + g_flSideRoom (106.7 each, the PC's 1920 x 1080
// canvas; 0 on 4:3). What the PC pins to the screen's left or right edge is drawn inside a Pinned.
extern float g_flSideRoom;
void FindScreenShape();  // reads the console's setting; once, after SDL_Init
inline bool IsWidescreen() { return g_flSideRoom > 0; }
enum class Side { LEFT, RIGHT };
struct Pinned {
    explicit Pinned(Side side)
    {
        glPushMatrix();
        glTranslatef(side == Side::LEFT ? -g_flSideRoom : g_flSideRoom, 0, 0);
    }
    ~Pinned() { glPopMatrix(); }
    Pinned(const Pinned &) = delete;
    Pinned &operator=(const Pinned &) = delete;
};
// A clip rectangle in the layouts' units.
void ClipTo(float x, float y, float flWidth, float flHeight);
// The horizontal angle of a camera that is flAcross degrees wide on the PC's 16:9 screen: that, or on 4:3 what keeps its height.
float ScreenFov(float flAcross);
// The film <name>.mpg in data's movies, or <name>_w.mpg on a wide screen.
std::string MoviePath(const char *pszName);
// WB_Common_Frame's picture round the whole screen (the 4:3 cut: on 16:9 the 480 units of plain moulding it leaves out are put back).
void DrawScreenFrame(GLuint texture, float flOpacity);

constexpr float UMG = 640.0f / 1440.0f;
inline float U(float flUnits) { return flUnits * UMG; }

// t from 0 to 1 (cut there), eased at both ends.
inline float Smooth(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// A value on its way to another: a fade, a camera's move. `flNow` is read from the clock that m_flStartedAt came from.
struct Transition {
    float m_flFrom = 0;
    float m_flTo = 0;
    float m_flStartedAt = 0;
    float m_flSeconds = 0;  // 0: there at once

    float Smoothed(float flNow) const { return m_flSeconds <= 0 ? m_flTo : m_flFrom + (m_flTo - m_flFrom) * Smooth((flNow - m_flStartedAt) / m_flSeconds); }
    float Linear(float flNow) const { return m_flSeconds <= 0 ? m_flTo : m_flFrom + (m_flTo - m_flFrom) * std::clamp((flNow - m_flStartedAt) / m_flSeconds, 0.0f, 1.0f); }
    void JumpTo(float flValue)
    {
        m_flFrom = m_flTo = flValue;
        m_flSeconds = 0;
    }
};

// A file of the title's data folder, with its whole path.
std::string DataPath(const std::string &file);

// bLazyBarFemme: Femme's standing picture and talk loop (2.8 MB) are not read until LoadBarStanding / LoadBarTalk; the bar
// keeps one or the other (never in a match), the memory being what it is.
bool LoadUi(const std::string &path, Ui &ui, std::string &error, bool bLazyBarFemme = false);
bool LoadBarStanding(Ui &ui, int iKind);  // in place of the other one, if that is loaded
void FreeBarStanding(Ui &ui);
bool LoadBarTalk(Ui &ui);
void FreeBarTalk(Ui &ui);
void FreeUi(Ui &ui);
bool LoadBootFemme(const std::string &path, Ui &ui);
void FreeBootFemme(Ui &ui);
// Her loop after so many seconds; the movie's whole frame (960 x 540 units) has its top left at x, y in units. Inside Begin2D.
void DrawBootFemme(const Ui &ui, float flSeconds, float x, float y, float flOpacity = 1);
// Called between the pieces as a scene or a UI pack is read, when set: the loading screen's next picture.
extern void (*g_fnLoadTick)();
void FreeTitlePictures(Ui &ui);
// A title picture at its own size, its top left at x, y; false when it is not loaded.
bool DrawPicture(const Ui &ui, const char *pszName, float x, float y, float flOpacity = 1);

const UiFont *FindFont(const Ui &ui, const char *pszName);
const std::string &Text(const Ui &ui, const char *pszKey);
// From the middle of a line of text down to its baseline, in pixels.
inline float HalfHeight(const UiFont &font) { return (font.m_flAscent - font.m_flDescent) / 2; }
// The baseline that puts a line in the middle of a row height units tall, top units down.
float RowBaseline(const UiFont &font, float flTop, float flHeight);

// 2D drawing in pixels from the top left: Begin2D sets the state (after the scene), End2D puts back what the scene
// expects.
void Begin2D();
void End2D();
// The bar's post-process volume's vignette (intensity 0.8 in the live dump), over the 3D view and under the UI; inside
// Begin2D / End2D.
void DrawPostVignette(float intensity);
void DrawImage(const Ui &ui, const char *pszName, float x, float y, float flWidth, float flHeight, Colour colour = {1, 1, 1, 1});
// An image turned half a turn (the wait arrow under her line is the icon at 180 degrees).
void DrawImageFlipped(const Ui &ui, const char *pszName, float x, float y, float flWidth, float flHeight, Colour colour = {1, 1, 1, 1});
void DrawRectangle(float x, float y, float flWidth, float flHeight, Colour colour);
// WB_CommonButton in UMG units with its text (a key) in the middle: red with white letters when it has the focus.
void DrawPlainButton(const Ui &ui, const char *pszKey, float x, float y, float w, float h, bool bFocused, float flOpacity);

// Width in pixels of a line of text (UTF-8, no line breaks), with its first characters count (-1: all).
float MeasureText(const UiFont &font, const std::string &text, int characters = -1);
// A line of text on the baseline at y, placed by align about x; the glow first when glow.a is above 0. The first
// characters count only (-1: all), for text that types itself out.
void DrawText(const UiFont &font, const std::string &text, float x, float flBaseline, Align align, Colour colour,
              Colour glow = {0, 0, 0, 0}, int characters = -1, float flSlant = 0);
// A spoken line's lean (WB_MainGame_DialogueText's SkewAmount).
constexpr float SPOKEN_SLANT = 0.15f;
// The characters (code points) in a UTF-8 string.
int CountCharacters(const std::string &text);
// The text's lines (at its line breaks), and each broken between words where it is wider than width (UMG's
// AutoWrapText).
std::vector<std::string> SplitLines(const std::string &text);
std::vector<std::string> WrapText(const UiFont &font, const std::string &text, float flWidth);
// A spoken line's rows. The PC's 16:9 screen holds the longest in one; on 4:3 one wider than width
// is broken into as few rows as hold it, about as wide as each other. A break takes a space's place, so the
// characters count the same.
std::vector<std::string> SpokenLines(const UiFont &font, const std::string &text, float flWidth = 576);
// Those lines from top down, typed letters of them out (-1: all): WB_MainGame_DialogueText's text block is centred, its lines start at one left edge.
void DrawSpoken(const UiFont &font, const std::vector<std::string> &lines, float flTop, int iTyped, float flOpacity);
// A texture over a rectangle, its texture coordinates 0 to u and 0 to v.
void DrawTexture(GLuint texture, float x, float y, float flWidth, float flHeight, float u, float v, Colour colour = {1, 1, 1, 1});

// One centred line, made smaller (to half at most) where it is wider than `flWidth` (BCS_FitTextBlock): flMiddle is the middle of its line.
void DrawFittedText(const UiFont &font, const std::string &text, float x, float flMiddle, float flWidth, Colour colour);
// A question with YES and NO under it (leaving, overwriting the save, applying the settings), the screen dimmed behind. iFocus: an Answer.
enum Answer { YES, NO };
void DrawQuestion(const Ui &ui, const char *pszKey, int iFocus, const char *pszFirst = "SYS_05BTN_SET_061", const char *pszSecond = "SYS_05BTN_SET_062");

// Test builds: a line of the memory left, drawn by each loop at the end of a frame (null in the release build).
extern void (*g_fnMemoryOverlay)();
