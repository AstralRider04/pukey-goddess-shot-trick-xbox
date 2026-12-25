// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The drinking match: see battle.hpp. Seconds below are from docs/battle/timeline.md unless said; positions are glTF
// metres (UE (X, Z, Y) / 100) from docs/battle/props.md.
#include "game/battle.hpp"
#include "maths.hpp"
#include "graphics/screen.hpp"

#include <GL/gl.h>
#include <GL/glext.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "system/audio.hpp"
#include "game/battle_data.hpp"
#include "graphics/drunk.hpp"
#include "menus/help.hpp"
#include "menus/intro.hpp"
#include "graphics/look.hpp"
#include "game/match.hpp"
#include "system/memwatch.hpp"
#include "game/mouth.hpp"
#include "graphics/post.hpp"
#include "game/rules.hpp"
#include "menus/settings.hpp"
#include "game/skill_movie.hpp"
#include "game/souls.hpp"
#include "game/story.hpp"
#include "game/tutorial.hpp"

namespace {

using battle_data::Clip;

float EaseOut(float t)  // cubic ease out (the curves the Blueprints' timelines use)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return 1 - (1 - t) * (1 - t) * (1 - t);
}

// ---- Places ----------------------------------------------------------------------------------------------------

// The camera, read from the PC game (PlayerCameraManager's POV, level 1), FOV 70 across
// the 16:9 filmback throughout; UE (x, y, z) cm is (x, z, y) / 100 here. Bottles: UE (0, 40, 170) level; from Lock In
// (0, 21, 165) tilted 15 degrees down at the glasses, a 0.5 s blend; the pick and after: (0, 2, 165) level; watching the
// board UE (60, -63, 175), a hard cut.
struct Pose {
    float m_flX, m_flY, m_flZ, m_flPitch;
};
constexpr Pose BOTTLE_POSE{0.0f, 1.70f, 0.40f, 0.0f}, LOCKED_POSE{0.0f, 1.648f, 0.207f, -0.2618f}, SEAT_POSE{0.0f, 1.65f, 0.02f, 0.0f};
// The openings' @SetCameraOffset {X=100, Y=-55, Z=25} from the seat: a metre in, 55 cm to the left, 25 up.
constexpr Pose CLOSE_POSE{-0.55f, 1.90f, -0.98f, 0.0f};
constexpr float POSE_BLEND = 0.5f;
// One Drink, One Chat (CS_Search_BarDrink): the glass picked from EVE_000's place, UE (0, 20, 150) level, vignette 1.25.
constexpr Pose BAR_POSE{0.0f, 1.50f, 0.20f, 0.0f};
// Her strong drink's clip (DA Drink.Strong's AnimationObjects, levels 1 to 3): the camera pulled back about 15 cm from
// 1.9 to 2.75 s into it (the PC's log: 17 cm out in 0.4 s, easing back 2 cm, then cut home).
constexpr float LEAN_AT = 1.9f, LEAN_BACK = 0.174f, LEAN_OUT = 0.4f, LEAN_CUT = 0.85f;
// CS_Search_BarDrink: after the pick 0.3 s, the camera to the seat over 0.2 s and 0.3 s more, then the toast; the board
// held 2.8 s once it counts, then the fade out 0.3 s.
constexpr float BAR_FADE_IN_AT = 0.2f, BAR_FADE_IN = 0.5f, BAR_GLASS_AT = 0.7f, BAR_PICK_READY = 1.2f;
constexpr float BAR_AFTER_PICK = 0.3f, BAR_TO_SEAT = 0.2f, BAR_BOARD_HOLD = 2.8f, BAR_FADE_OUT = 0.3f;
// CS_Battle_Glass_Wait_Select's @SetCameraOffset {X=20, Z=-20} (camera frame: 20 cm forward, 20 down).
constexpr float PICK_FORWARD = 0.20f, PICK_DOWN = 0.20f;
// The tutorial's look at the bottles (ours): close enough that they and their numbers fill the screen over the tip, in 0.6 s.
constexpr Pose TIP_POSE{0.0f, 1.635f, -0.25f, 0.0f};
constexpr float TIP_LOOK = 0.6f;
// And at the scoreboard: tilted down in 0.3 s, so that both its rows are above the tip.
constexpr float TIP_TILT = -0.105f, TIP_TILTING = 0.3f;
constexpr float WATCH_EYE[3] = {0.60f, 1.75f, -0.63f};

// BP_DrinkBoard: the shelf's bottom at 3.05 raised (as cooked in the bar), 1.55 lowered; it falls in 0.25 s.
constexpr float STATUS_SHELF_SIDE = -0.65f, STATUS_SHELF_SIDE_43 = -0.50f;  // BP_DrinkBoard's StatusCheckOffset (-65, 0, 0); 4:3 cuts a bottle off there
constexpr float SHELF_RAISED = 3.05f, SHELF_LOWERED = 1.55f, SHELF_Z = -1.40f, SHELF_SECONDS = 0.25f;
// The bar's draws that are the shelf (its plank and chains: x +-0.30, y 3.05 to 4.63, z -1.44 to -1.36).
constexpr float SHELF_LOW[3] = {-0.33f, 3.0f, -1.47f}, SHELF_HIGH[3] = {0.33f, 4.75f, -1.33f};
// BP_Drink: a 60 cm square plane standing on its point (Point00..02 at X -15, 0, 15); the number 35 cm up, its digits
// 7.5 x 10 cm (shown 1.3 times when focused; the shelf's numbers in the PC's picture are about that).
constexpr float BOTTLE_X[3] = {-0.15f, 0.0f, 0.15f};
constexpr float BOTTLE_SIZE = 0.60f, BOTTLE_LABEL = 0.45f, BOTTLE_DIGIT_W = 0.075f, BOTTLE_DIGIT_H = 0.10f;

// BP_GrassPlacementHandler at UE (0, -140, 141): the glasses at X -26, 0, 26; each sprite a 30 cm quad 10 cm below the
// actor, the art cut to GLASS_BOX of its 1200 x 1200 canvas.
constexpr float GLASS_SLOT = 0.26f, GLASS_Y = 1.41f, GLASS_Z = -1.40f, GLASS_QUAD = 0.30f, GLASS_SPRITE_DOWN = 0.10f;
// BP_Glass's number: the Scale component (0.6, 0.8 when focused) holding SM_DrinkPlane0/1 (13.125 x 17.5 cm at X -7 / 7,
// -5 / 5 focused, Z 9); one digit or "?" on Plane1 alone at X 0. Shown from 0.625 s into PlayerSelectGlass until the pick.
// NS_Glass: the turning circle 20 cm under an open glass, 21 cm across and up to a tenth more each 5 s, in over half a second, out in a tenth.
constexpr float CIRCLE_DOWN = 0.20f, CIRCLE_SIZE = 0.21f, CIRCLE_LINES = 0.8f, CIRCLE_LIGHT_WIDE = 1.2f, CIRCLE_LIGHT_DEEP = 2.2f, CIRCLE_IN = 0.5f, CIRCLE_OUT = 0.1f;
constexpr float GLOW_WIDER = 461.0f / 317, GLOW_TALLER = 582.0f / 438;  // a glow's picture against its number's (make_battle.py)
constexpr float GLASS_PLANE_W = 0.13125f, GLASS_PLANE_H = 0.175f, GLASS_PLANE_UP = 0.09f, GLASS_LABEL_DELAY = 0.625f;

// BP_Board at UE (71.06, -170.88, 170), yaw 35 (10 facing the camera); hidden 200 cm up; Show slides it down in 0.5 s.
constexpr float BOARD_AT[3] = {0.7106f, 1.70f, -1.7088f};
constexpr float BOARD_YAW = 35.0f, BOARD_FACE_YAW = 10.0f, BOARD_HIDE = 2.0f, BOARD_SHOW = 0.5f;
// Its liquids at (-20, 1, -19.5) (Femme, pink) and (20, 1, -19.5) (the player, green), filled by scale; the face widget
// (512 x 512 at scale 0.075: 38.4 cm) at (0, 4, 5).
constexpr float LIQUID_AT[2][3] = {{-0.20f, -0.195f, 0.01f}, {0.20f, -0.195f, 0.01f}};
// The light the match's lamps leave on it, all baked into one colour (the moving board is in no lightmap): the PC's wood,
// head and slate over the plain texture's, on a picture of the first match.
constexpr float BOARD_LIGHT[3] = {0.58f, 0.41f, 0.56f};
// The horned head's eyes (right, left, centre: BP_Board's EyeMeshs), lit one by one as Femme's rule gauge fills, at 0.1,
// 0.3 and 0.5 s of a change; their radius as drawn (the 0.7 and 0.5 cm spheres and the thick of their halos). Drawn as
// discs a little before the sockets, which slope back from the nose: the skull then covers each disc's inner edge, as on PC.
constexpr float EYE_AT[3][3] = {{0.032f, 0.26f, 0.060f}, {-0.032f, 0.26f, 0.060f}, {0.0f, 0.29f, 0.092f}};
constexpr float EYE_RADIUS[3] = {0.0085f, 0.0085f, 0.008f}, EYE_DELAY[3] = {0.1f, 0.3f, 0.5f}, EYE_OPEN = 0.15f;
constexpr int EYE_GAUGE = 3;  // FamRuleGaugeMax
static_assert(EYE_GAUGE == rules::GAUGE_MAX, "the head has one eye for each glass of the gauge");
constexpr float FACE_AT[3] = {0.0f, 0.05f, 0.045f}, FACE_UNIT = 0.384f / 512.0f;
// BP_Board's Rotate: BoardMesh's yaw + 180 in 0.25 s (CurveFloat_2, cubic with flat ends), its back widget (WB_MainGame_Board_Back,
// drawn at its desired size, scale 0.046875) at (0, -2, 0) facing away; WB_MainGame_Board_Drink inside it is 664 x 604.
constexpr float TURN_SECONDS = 0.25f, BACK_AT[3] = {0.0f, 0.0f, -0.02f}, BACK_UNIT = 0.00046875f;
constexpr float BACK_WIDTH = 664, BACK_HEIGHT = 604, BACK_BOTTLE = 440, BACK_LINE_HEIGHT = 36, BACK_LINE_PADDING = 5;
constexpr float BACK_NAME_SIZE = 84, BACK_PLUS_SIZE = 90;  // Font_Main 63 and 67.5 (points x 4/3)
constexpr Colour BACK_NAME_COLOUR = {1, 1, 0.83077f, 1}, BACK_PLUS_COLOUR = {0, 1, 0.304987f, 1};

// Femme's plane (BP_BT0000): centre (0, 1.70, -2.00); the movie plane 2.816 x 1.584 m, the flipbooks' 2.88 x 1.62 m.
constexpr float FEMME_CENTRE[3] = {0.0f, 1.70f, -2.0f};

// ---- Times ------------------------------------------------------------------------------------------------------

constexpr float COIN_SLIDE = 0.25f, COIN_CHANGE = 1.0f;  // WB_Coin: its slide in and out, ShowChangeValue
constexpr float FADE_START = 1.0f;          // GA_MainGameState_Start's StartCameraFade 1 > 0
constexpr float BOTTLES_AT = 1.0f;          // PlayDrinkToBoard's WaitDelay before the bottles
constexpr float LOCK_DELAY = 16 / 24.0f + 0.15f;  // the Yes hand's 15 frames, then OnPressedRight 0.15 s later
constexpr float CHANGE_DONE = 33 / 24.0f;   // the No hand's 32 frames
constexpr float RESHOW = 0.5f;              // a Change: the shelf up, new bottles down 0.5 s later
constexpr float GLASSES_AT = 0.4f, LOCK_END = 0.4f + 0.61f;
constexpr float SHUFFLE_LENGTH = 1.1667f, PICK_OPENS = 0.8f;
constexpr float PICK_FLIPBOOK = 0.375f, PICK_WAIT = 0.5f, FEMME_PICKS = 0.5f, FEMME_WAIT = 0.5f, BOTH_WAIT = 0.2f;
constexpr float CHEERS_AT = 0.4167f, DRINK_AT = 2.375f, DRINK_SE = 0.22f;
constexpr float RESULT_DELAY = 2 / 24.0f, DRINK_HOLD = 0.75f + 8 / 24.0f, APPLY_DELAY = 0.033f, JUDGE_HOLD = 1.0f, JUDGE_OUT = 0.25f;
constexpr float CENTRE_MOVE = 0.3f, DRAW_CARD = 0.5f;
constexpr float HANDS_IN = 0.5f, HANDS_READY = 0.5f, HAND_RISE = 0.25f, HANDS_OUT = 0.3f;
constexpr float LINE_FADE = 0.2f;

// GetAlcoholUpdateEffectDuration: 0.5 s, up to 1 s for a sum of 5 or more.
float UpdateSeconds(int iSum)
{
    return 0.5f + 0.5f * std::clamp((static_cast<float>(iSum) - 1) / 4, 0.0f, 1.0f);
}

// ---- Clips ------------------------------------------------------------------------------------------------------

constexpr int CHEER_CHANGES[] = {0, 3, 6, 9, 11, 13, 16};
constexpr int CHEER_SHOWS[] = {0, 1, 2, 3, 4, 5, 6};
constexpr Clip CHEER_CLIP = {"fcheer", 24, 24, false, 2560, 1440, battle_data::FCHEER_BOX[0], battle_data::FCHEER_BOX[1],
                             battle_data::FCHEER_BOX[2], battle_data::FCHEER_BOX[3], 7, 7, CHEER_CHANGES, CHEER_SHOWS, nullptr, 0, 512, 512};

const Clip &FindClip(const char *pszPrefix)
{
    if (std::strcmp(pszPrefix, CHEER_CLIP.prefix) == 0)
        return CHEER_CLIP;
    for (const Clip &clip : battle_data::CLIPS)
        if (std::strcmp(clip.prefix, pszPrefix) == 0)
            return clip;
    return battle_data::CLIPS[0];
}

// The picture a clip shows at frame (-1: none).
int ClipShows(const Clip &clip, int iFrame)
{
    int iShows = clip.shows[0];
    for (int i = 0; i < clip.changeCount; i++)
        if (clip.changes[i] <= iFrame)
            iShows = clip.shows[i];
    return iShows;
}

// ---- Femme's drawings by the level and her intoxication ---------------------------------------------------------

// CT_MovieSource_Fam_V3: the clip each of her animations is. Levels 1 to 3 and 5: A sober, B drunk, then (levels 3 and 5) C for what she does at
// the end of a turn; level 4 has its own throughout.
struct FemmeArt {
    const char *m_pszIdle = "fidle1", *m_pszCheer = "fcheer", *m_pszDrinkWeak = "fdrw", *m_pszDrinkStrong = "fdrs", *m_pszResultStrong = "fres";
    const char *m_pszResultBack = "frsab", *m_pszResultFront = "frsaf", *m_pszSuggest = "fsug", *m_pszYes = "fyes";
    const char *m_pszPukeBack = "fpukeb", *m_pszPukeFront = "fpukef";  // no front: a movie clip
    float m_flWeakVoice = 1.8f, m_flStrongVoice = 2.2f;                // seconds into the drink her voice comes (CS_FamAnim_Drink_*)
    bool m_bLean = true;                                               // the strong drink's camera (the RunEventScript of A and B)
};

// The level whose drawings she has: in the challenge its own phases' limits, or all of level 4's where the round has her as there.
int ArtLevel() { return match::TableLevel() == 4 ? 4 : match::Level(); }

// bSealed: CS_EVENT_230_00's toast (FinalCheers, FinalDrink, FinalResult).
FemmeArt ArtFor(int iLevel, int intoxication, bool bSealed)
{
    static const char *const IDLES[4] = {"fidle1", "fidle3", "fidleb", "fidled"};
    FemmeArt art;
    if (iLevel == 4) {
        art.m_pszIdle = intoxication >= 36 ? "fwander" : "fstare";
        art.m_pszCheer = "fchc";
        art.m_pszDrinkWeak = "fdwc";
        art.m_pszDrinkStrong = "fdsc";
        art.m_pszResultStrong = "fsquash";
        art.m_pszResultBack = "frollb";
        art.m_pszResultFront = "frollf";
        art.m_pszSuggest = "fhands";
        art.m_pszYes = "ftoss";
        art.m_pszPukeBack = "fpuks";
        art.m_pszPukeFront = nullptr;
        art.m_flWeakVoice = 3.2f;
        art.m_flStrongVoice = 3.4f;
        art.m_bLean = false;
        if (bSealed) {
            art.m_pszCheer = "fchz";
            art.m_pszDrinkWeak = "fdsc";
            art.m_flWeakVoice = art.m_flStrongVoice = 4.1f;
        }
        return art;
    }
    art.m_pszIdle = IDLES[std::clamp(match::FemmePhase(iLevel, intoxication), 0, 3)];
    if (iLevel <= 1) {
        art.m_pszResultBack = "frsbb";
        art.m_pszResultFront = "frsbf";
        return art;
    }
    if (iLevel == 2) {
        art.m_pszPukeBack = "fpukcb";
        art.m_pszPukeFront = "fpukcf";
    } else {
        art.m_pszPukeBack = "fpukd";
        art.m_pszPukeFront = nullptr;
    }
    if (intoxication >= (iLevel == 5 ? 36 : 27)) {
        art.m_pszCheer = "fchb";
        art.m_pszDrinkWeak = "fdwb";
        art.m_pszDrinkStrong = "fdsb";
        art.m_flWeakVoice = art.m_flStrongVoice = 2.6f;
        art.m_pszResultStrong = "fresb";
        art.m_pszResultBack = "frsbb";
        art.m_pszResultFront = "frsbf";
        art.m_pszSuggest = "fsugb";
        art.m_pszYes = "fyesb";
    }
    if (iLevel >= 3 && intoxication >= (iLevel == 5 ? 55 : 41)) {
        art.m_pszResultStrong = "fresc";
        art.m_pszResultBack = "frscb";
        art.m_pszResultFront = "frscf";
        art.m_pszSuggest = "fsugc";
        art.m_pszYes = "fyesc";
    }
    return art;
}

enum class FemmeClip { IDLE, CHEERS, DRINK, RESULT_STRONG, RESULT_WEAK, PUKE, WIN_A, WIN_B, HAGGARD, LAST_WORDS, HAPPY, SUGGEST, YES };

// ---- The end scripts --------------------------------------------------------------------------------------------

enum class Op {
    WAIT, LINE, LINE_AUTO, RANDOM_LINE,
    RANDOM_WAIT,  // a numbered line at random (as RANDOM_LINE) that waits for A (as LINE)
    PICK_WAIT,    // one of i '|'-separated keys at random, waiting for A
    FEMME, FEMME_STILL, SOUND, MUSIC, VOLUME, STOP_MUSIC, FADE_OUT, FADE_IN, COINS_WIN,
    HIDE_COINS, REMOVE_GLASSES, HIDE_BOARD, LOAD_END, SHAKE, RESTART, END_WON, END_LOST, END_LOST_LIFE,
    DRUNK,       // @SetDrunkEffectLevel i
    MOTES,       // @SpawnEffect NS_Firefly_Fam: t seconds on, at MOTE_PLACES[i]
    WIN_LINE,        // the later wins' line, by her phase
    WIN_GREETING,    // ... and the greeting after it, by the level
    OVERKILL_VOICE,  // one of the overkill's two voices (its text 3.35 s on, OVERKILL_TEXT: all of it at once)
    OVERKILL_TEXT,
    CLEAR_LINE,
    COUNT_MAX,   // @CountUpFamAlcoholMax: her maximum on the board from the last level's to this one's, over t seconds
    POSE,        // @SetCameraOffset: i 1 close to her, 0 back
    VIGNETTE,    // @SetVignette a hundredth of i, over t seconds
    OPENED,      // the opening is over: the match runs
    NOTE,        // the challenge's note (help.hpp), until it is closed
    SAY,         // a line that goes on over the next steps; LINE without a name waits for its end (A)
    KEYS,        // CS_EVENT_110_00: the key items on the counter, the player takes each (@WaitPickKeyItems); i 1: the third one, if this
                 // win brings it (as the two steps after it)
    ITEM,        // the third one's item panel, until A
    VANISH,      // ... and it goes (@VanishActor)
    MOTES_STOP,  // @StopEffect (i = 0: the motes live out) or @StopEffectImmediate (i = 1: gone)
};
struct Step {
    Op m_Op;
    const char *m_pszA = nullptr;
    float m_flT = 0;
    int m_iI = 0;
};

// The first match of a level (CS_Battle_Start, LevelAdvanced): CS_EVENT_040_01, _070_01 and _220_01.
const Step OPENING_2[] = {
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::HAGGARD)}, {Op::FADE_IN, nullptr, FADE_START}, {Op::COUNT_MAX, nullptr, 1.0f},
    {Op::WAIT, nullptr, 0.3f}, {Op::POSE, nullptr, 0, 1}, {Op::LINE, "EVE_040_020"}, {Op::LINE, "EVE_040_030"}, {Op::POSE, nullptr, 0, 0}, {Op::OPENED},
};
const Step OPENING_3[] = {
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::HAGGARD)}, {Op::FADE_IN, nullptr, FADE_START}, {Op::COUNT_MAX, nullptr, 1.0f},
    {Op::WAIT, nullptr, 0.3f}, {Op::POSE, nullptr, 0, 1}, {Op::LINE, "EVE_070_010"}, {Op::POSE, nullptr, 0, 0}, {Op::OPENED},
};
const Step OPENING_4[] = {  // (her drawings there are this level's own idle)
    {Op::VIGNETTE, nullptr, 2.0f, 80}, {Op::FADE_IN, nullptr, FADE_START}, {Op::COUNT_MAX, nullptr, 1.0f}, {Op::WAIT, nullptr, 1.7f},
    {Op::LINE, "EVE_220_070"}, {Op::LINE, "EVE_220_080"}, {Op::VIGNETTE, nullptr, 0.5f, 0}, {Op::OPENED},
};
// 99 Showdowns in Hell's first match (CS_EVENT_CHALLENGE_000_00), then its note.
const Step OPENING_5[] = {
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::HAPPY)}, {Op::FADE_IN, nullptr, FADE_START}, {Op::WAIT, nullptr, 0.3f}, {Op::LINE, "EVE_CHALLENGE_000_000"},
    {Op::LINE, "EVE_CHALLENGE_000_010"}, {Op::CLEAR_LINE}, {Op::NOTE}, {Op::OPENED},
};
// CS_EVENT_010_00, the first win (its PF_FAM_PUKE_A_02 stills and run are this pack's PUKE_A_01's nearest frames).
const Step FIRST_WIN[] = {
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::FEMME_STILL, nullptr, 0, 9}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::SOUND, "me002"},
    {Op::COINS_WIN}, {Op::WAIT, nullptr, 0.2f}, {Op::MUSIC, "bgm130"}, {Op::VOLUME, nullptr, 0.3f, 1},
    {Op::LINE, "EVE_010_000"}, {Op::FEMME_STILL, nullptr, 0, 10}, {Op::LINE, "EVE_010_010"},
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)}, {Op::MOTES, nullptr, 0.54f, 1}, {Op::LINE, "EVE_010_020"},
    {Op::HIDE_COINS}, {Op::FADE_OUT, nullptr, 1.0f}, {Op::MOTES_STOP, nullptr, 0, 1},
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::HAGGARD)},
    {Op::WAIT, nullptr, 0.5f}, {Op::FADE_IN, nullptr, 1.0f},
    {Op::LINE, "EVE_010_030"}, {Op::LINE, "EVE_010_040"}, {Op::LINE, "EVE_010_050"}, {Op::LINE, "EVE_010_060"},
    {Op::WAIT, nullptr, 1.0f}, {Op::FADE_OUT, nullptr, 1.0f}, {Op::STOP_MUSIC, nullptr, 1.0f}, {Op::WAIT, nullptr, 1.0f},
    {Op::END_WON},
};
// CS_Battle_Win (presentation.md section 8), the later wins.
#define QUIET_TAIL \
    {Op::WAIT, nullptr, 1.0f}, {Op::CLEAR_LINE}, {Op::FADE_OUT, nullptr, 1.0f}, {Op::MOTES_STOP, nullptr, 0, 1}, {Op::VOLUME, nullptr, 3.0f, 0}, \
    {Op::HIDE_COINS}, {Op::WAIT, nullptr, 2.0f}, {Op::END_WON}
// FamRetreatOnWin (an overkill from level 3 on): CS_EVENT_080_00 in the place of the greeting.
#define RETREAT_TAIL \
    {Op::WAIT, nullptr, 1.0f}, {Op::CLEAR_LINE}, {Op::FADE_OUT, nullptr, 0.2f}, {Op::MOTES_STOP, nullptr, 0, 1}, {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::HAGGARD)}, \
    {Op::WAIT, nullptr, 0.5f}, {Op::FADE_IN, nullptr, 0.2f}, {Op::LINE, "EVE_080_000"}, \
    {Op::WAIT, nullptr, 1.0f}, {Op::FADE_OUT, nullptr, 1.0f}, {Op::VOLUME, nullptr, 3.0f, 0}, {Op::HIDE_COINS}, \
    {Op::WAIT, nullptr, 2.0f}, {Op::END_WON}
#define WIN_TAIL \
    {Op::FADE_OUT, nullptr, 0.2f}, {Op::MOTES_STOP, nullptr, 0, 1}, {Op::CLEAR_LINE}, {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::HAGGARD)}, \
    {Op::WAIT, nullptr, 0.5f}, {Op::FADE_IN, nullptr, 0.2f}, {Op::WIN_GREETING}, \
    {Op::WAIT, nullptr, 1.0f}, {Op::FADE_OUT, nullptr, 1.0f}, {Op::VOLUME, nullptr, 3.0f, 0}, {Op::HIDE_COINS}, \
    {Op::WAIT, nullptr, 2.0f}, {Op::END_WON}
const Step WIN[] = {
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::SOUND, "me002"},
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)}, {Op::WAIT, nullptr, 0.96f}, {Op::MOTES}, {Op::COINS_WIN},
    {Op::MUSIC, "bgm130"}, {Op::VOLUME, nullptr, 1.0f, 1}, {Op::WIN_LINE}, WIN_TAIL,
};
// FamOverkill (her maximum passed by 10 or more): its own puke in the place of the usual one and its line; levels 1 to 3, then 4 and 5.
// (COINS_WIN knocks the board askew and shows the bonus's band.)
#define OVERKILL_BEGIN \
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::CLEAR_LINE}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::SOUND, "me002"}, \
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)}, {Op::OVERKILL_VOICE}, {Op::WAIT, nullptr, 3.35f}, {Op::OVERKILL_TEXT}, \
    {Op::WAIT, nullptr, 1.0f}, {Op::MOTES, nullptr, 0, 1}, {Op::COINS_WIN}, {Op::MUSIC, "bgm130"}, {Op::VOLUME, nullptr, 1.0f, 1}
#define OVERKILL_4_BEGIN \
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::CLEAR_LINE}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::SOUND, "me002"}, \
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)}, {Op::SOUND, "LEVEL4_OVERKILL_PUKE_SE"}, {Op::WAIT, nullptr, 4.75f}, \
    {Op::COINS_WIN}, {Op::MUSIC, "bgm130"}, {Op::VOLUME, nullptr, 1.0f, 1}
const Step WIN_OVERKILL[] = {OVERKILL_BEGIN, {Op::WAIT, nullptr, 2.0f}, WIN_TAIL};
const Step WIN_RETREAT[] = {OVERKILL_BEGIN, RETREAT_TAIL};
const Step WIN_RETREAT_4[] = {OVERKILL_4_BEGIN, RETREAT_TAIL};
// The wins a story scene follows (search's): no greeting here.
const Step WIN_OVERKILL_QUIET[] = {OVERKILL_BEGIN, QUIET_TAIL};
const Step WIN_OVERKILL_4_QUIET[] = {OVERKILL_4_BEGIN, QUIET_TAIL};
// Level 3's third (CS_EVENT_110_00): her stills, her vomit, both keys on the counter; with an overkill that one's vomit first. Then search's
// scene (CS_EVENT_110_01) under the same song.
#define KEYS_TAIL \
    {Op::CLEAR_LINE}, {Op::MOTES_STOP}, {Op::WAIT, nullptr, 1.0f}, {Op::VIGNETTE, nullptr, 0.5f, 15}, {Op::KEYS}, {Op::WAIT, nullptr, 0.5f}, \
    {Op::KEYS, nullptr, 0, 1}, {Op::ITEM}, {Op::VANISH}
const Step WIN_KEYS[] = {
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::CLEAR_LINE}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::FEMME_STILL, nullptr, 0, 9}, {Op::LINE, "EVE_110_000"},
    {Op::FEMME_STILL, nullptr, 0, 10}, {Op::SAY, "EVE_110_010"}, {Op::WAIT, nullptr, 0.25f}, {Op::SOUND, "me002"}, {Op::WAIT, nullptr, 0.87f},
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)}, {Op::MOTES, nullptr, 0.54f, 1}, {Op::LINE}, KEYS_TAIL,
    {Op::COINS_WIN}, {Op::MUSIC, "bgm130", 1.0f}, {Op::VOLUME, nullptr, 1.0f, 1}, {Op::WAIT, nullptr, 1.2f},
    {Op::FADE_OUT, nullptr, 0.15f}, {Op::HIDE_COINS}, {Op::MOTES_STOP, nullptr, 0, 1}, {Op::END_WON},
};
const Step WIN_KEYS_OVERKILL[] = {
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::CLEAR_LINE}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::SOUND, "me002"},
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)}, {Op::OVERKILL_VOICE}, {Op::WAIT, nullptr, 3.35f}, {Op::OVERKILL_TEXT},
    {Op::MOTES, nullptr, 0, 1}, {Op::COINS_WIN}, {Op::WAIT, nullptr, 0.6f}, KEYS_TAIL,
    {Op::MUSIC, "bgm130", 1.0f}, {Op::VOLUME, nullptr, 1.0f, 1}, {Op::FADE_OUT, nullptr, 0.15f}, {Op::HIDE_COINS}, {Op::MOTES_STOP, nullptr, 0, 1},
    {Op::END_WON},
};
// CS_EVENT_GoddessFragment_00, in the place of any other vomit.
#define FRAGMENT_BEGIN \
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::CLEAR_LINE}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::FEMME_STILL, nullptr, 0, 9}, {Op::WAIT, nullptr, 0.6f}, \
    {Op::FEMME_STILL, nullptr, 0, 10}, {Op::SAY, "EVE_110_010"}, {Op::WAIT, nullptr, 0.25f}, {Op::SOUND, "me002"}, {Op::WAIT, nullptr, 0.87f}, \
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)}, {Op::MOTES, nullptr, 0.54f, 1}, {Op::LINE}, {Op::CLEAR_LINE}, {Op::MOTES_STOP}, \
    {Op::WAIT, nullptr, 1.0f}, {Op::KEYS, nullptr, 0, 1}, {Op::ITEM}, {Op::VANISH}, {Op::WAIT, nullptr, 0.5f}, {Op::COINS_WIN}, \
    {Op::MUSIC, "bgm130", 1.0f}, {Op::VOLUME, nullptr, 1.0f, 1}
const Step WIN_FRAGMENT[] = {FRAGMENT_BEGIN, {Op::WIN_LINE}, WIN_TAIL};
const Step WIN_FRAGMENT_RETREAT[] = {FRAGMENT_BEGIN, RETREAT_TAIL};
// Level 4's third (CS_EVENT_230_00): the overkill's vomit whether it was one or not, the battle's music on, no coins.
const Step WIN_LAST[] = {
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::CLEAR_LINE}, {Op::SOUND, "me002"}, {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)},
    {Op::SOUND, "LEVEL4_OVERKILL_PUKE_SE"}, {Op::WAIT, nullptr, 5.0f}, {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::LAST_WORDS)},
    {Op::WAIT, nullptr, 0.5f}, {Op::LINE, "EVE_230_000"}, {Op::MUSIC, "bgm190", 2.0f, 15}, {Op::FADE_OUT, nullptr, 0.5f}, {Op::CLEAR_LINE}, {Op::END_WON},
};
// The 99th win in Hell (CS_EVENT_CHALLENGE_100_00): the same vomit and words, the music out, then search's scene.
const Step WIN_HELL[] = {
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::CLEAR_LINE}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::SOUND, "me002"},
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)}, {Op::SOUND, "LEVEL4_OVERKILL_PUKE_SE"}, {Op::WAIT, nullptr, 5.0f},
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::LAST_WORDS)}, {Op::WAIT, nullptr, 0.5f}, {Op::LINE, "EVE_230_000"},
    {Op::FADE_OUT, nullptr, 0.3f}, {Op::CLEAR_LINE}, {Op::END_WON},
};
const Step WIN_QUIET[] = {
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::CLEAR_LINE}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::SOUND, "me002"},
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)}, {Op::WAIT, nullptr, 0.96f}, {Op::MOTES}, {Op::COINS_WIN},
    {Op::MUSIC, "bgm130"}, {Op::VOLUME, nullptr, 1.0f, 1}, {Op::WAIT, nullptr, 1.0f}, QUIET_TAIL,
};
// CS_Battle_Draw: both bust; the same round again from turn 1.
const Step DRAW[] = {
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::SOUND, "me004"}, {Op::DRUNK, nullptr, 0, 3},
    {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::PUKE)}, {Op::WAIT, nullptr, 0.96f}, {Op::MOTES}, {Op::COINS_WIN},
    {Op::WAIT, nullptr, 2.0f}, {Op::FADE_OUT, nullptr, 1.0f}, {Op::MOTES_STOP}, {Op::HIDE_COINS}, {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::HAGGARD)},
    {Op::WAIT, nullptr, 0.5f}, {Op::FADE_IN, nullptr, 1.0f}, {Op::RANDOM_WAIT, "BATTLE_DRAW_0%d0", 0, 5},
    {Op::WAIT, nullptr, 1.0f}, {Op::FADE_OUT, nullptr, 1.0f}, {Op::DRUNK, nullptr, 0, 2}, {Op::RESTART},
};
// CS_EVENT_020_00 up to its comic (level 1 has no lives): Femme's punch, the screen out.
const Step DEATH[] = {
    {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::SOUND, "me004"}, {Op::SOUND, "Playerlimit"}, {Op::DRUNK, nullptr, 0, 3},
    {Op::HIDE_BOARD}, {Op::SHAKE, nullptr, 3.0f}, {Op::WAIT, nullptr, 2.0f}, {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::WIN_A)},
    {Op::WAIT, nullptr, 0.5f}, {Op::SOUND, "FamPunch"}, {Op::WAIT, nullptr, 0.125f}, {Op::DRUNK, nullptr, 0, 4}, {Op::SHAKE, nullptr, 0.4f, 1},
    {Op::WAIT, nullptr, 0.2f}, {Op::FADE_OUT, nullptr, 0.1f}, {Op::WAIT, nullptr, 0.5f}, {Op::END_LOST},
};

// CS_Battle_Lose (a loss with lives left; RemainLife is the lives before it: 1, 2 or 3): Femme's Win.B loop, the jingle, her
// lines, bgm150_2 fading in 1.5 s as the first is done, then the Blackout and the fade out. The drunk effect: level 3, back to 2
// under the black.
#define LOSE_START {Op::REMOVE_GLASSES}, {Op::LOAD_END}, {Op::VOLUME, nullptr, 0.3f, 0}, {Op::SOUND, "me004"}, {Op::DRUNK, nullptr, 0, 3}, \
                   {Op::FEMME, nullptr, 0, static_cast<int>(FemmeClip::WIN_B)}
#define LOSE_SONG {Op::MUSIC, "bgm150_2", 1.5f}, {Op::VOLUME, nullptr, 1.5f, 1}
#define LOSE_END {Op::SOUND, "Blackout"}, {Op::VOLUME, nullptr, 1.0f, 0}, {Op::FADE_OUT, nullptr, 1.0f}, {Op::DRUNK, nullptr, 0, 2}, \
                 {Op::WAIT, nullptr, 1.0f}, {Op::END_LOST_LIFE}
const Step LOSE_1[] = {LOSE_START, {Op::LINE, "EVE_021_000"}, LOSE_SONG, {Op::LINE, "EVE_021_010"}, LOSE_END};
const Step LOSE_2[] = {LOSE_START, {Op::LINE, "EVE_022_000"}, LOSE_SONG, {Op::LINE, "EVE_022_010"}, LOSE_END};
const Step LOSE_3[] = {LOSE_START, {Op::LINE, "EVE_023_000"}, LOSE_SONG, {Op::LINE, "EVE_023_010"}, {Op::LINE, "EVE_023_020"}, LOSE_END};

enum class Phase { START, BOTTLES, LOCKED, SHUFFLE, PICK, FEMME_PICK, BOTH, CHEER, TURN_END, SCRIPT, BAR, TRICK, CHECK, DRAW, RULE };
const char *const PHASE_NAMES[] = {"start", "bottles", "locked", "shuffle", "pick", "femme pick", "both", "cheer", "turn end", "script", "bar drink",
                                   "trick", "check", "draw card", "rule"};

// The trick cards' times (WB_MainGame_BeforeStart_V2, WB_MainGame_SkillCard, GA_MainGameState_DrawCard; rules.md 8).
constexpr float TRICK_LINE_AT = 0.5f;      // CS_Battle_Trick_Wait_Select: the camera and vignette 0.5 s, then her line
constexpr float TRICK_HAND_AT = 0.4f;      // BeforeStart_V2 waits 0.4 s before showing the hand
constexpr float CARD_IN = 0.2f, CARD_LIFT = 0.25f, HAND_FADE = 0.3f, INFO_IN = 0.2f;
constexpr float CARD_USE = 0.6f;           // PlayCardUseAnim (its length is not in the data: a guess)
constexpr float CHECK_FIRE_HOLD = 1.2f;    // the Check effect's wait before the glass shows
constexpr float COIN_RESULT = 2.0f;        // Heaven or Hell: the coin's face shown once stopped, then the drink changes
// The spinning coin's 12 drawings over its 18 frames (PF_COINFLIP_A_1212_*); heads on frames 0 to 5 and from 15 (IsCurrentFront?).
constexpr int COIN_FRAMES = 18, COIN_DRAWINGS[COIN_FRAMES] = {0, 0, 1, 2, 2, 3, 4, 4, 5, 6, 6, 7, 8, 8, 9, 10, 10, 11};
// The cards' framed clips (DA_SkillItemV2's movie), the sound at their start, their length; m_bCut: bNoFadeOnMovieFinish, no black at
// the end. A card that picks a glass plays its clip once the glass is picked (its effect waits for Skill.Movie.End), the others at once.
struct CardFilm {
    const char *m_pszName, *m_pszSound;
    float m_flSeconds;
    bool m_bCut;
};
constexpr CardFilm CARD_FILMS[match::CARD_KINDS] = {
    {"card_check", "Trick_Lighter", 3.375f, false},       {"card_twohand", "Trick_TwoHand", 5.958f, false},
    {"card_icepick", "Trick_IcePick", 3.375f, false},     {"card_pray", "Trick_DemonBlessing", 4.125f, false},
    {"card_bell", "Trick_Bell", 3.375f, true},            {"card_hammer", "Trick_Hammer", 3.375f, false},
    {"card_doping", "Trick_Doping", 4.167f, false},       {"card_coin", "Cointoss", 1.25f, false},
    {"kiss", "T_PLAYER_PUKEYKISS_A_SE", 12.25f, false},    {"card_reset", "Trick_ResetShot", 5.958f, false}};
constexpr float FILM_OUT = 0.2f, FILM_IN = 0.2f;  // to black before and at the end of a clip, and back (BCS_TrickMovieFadeSubsystem; a guess)
// The effects on a glass (24 frames a second): the drawing of each frame, -1 an empty one.
constexpr int8_t THUNDER_FRAMES[] = {0, 1, 2, 2, -1, 3, 3, 4, -1, 5, 6, -1, 7, 7, 8, -1, 9, 9, -1, 10, 10, -1, 11, 11};
constexpr int8_t HAMMER_FRAMES[] = {0, 1, 2, 2, 2, 3, 3, 4, 4, 5, 5};
constexpr int8_t SMOKE_FRAMES[] = {0, 0, 1, 2, 3, 3, 4, 5, 5, 5, 6, 6, 6};
constexpr float SWIRL_FADE = 0.5f, SWIRL_OPACITY = 0.8f, SWIRL_HEIGHT = 2.2f;  // the Bell's @PlayFullscreenFlipbook
// The Pukey Kiss scene (CS_Trick_PukeyKiss, by rank): when its two lines show and clear, seconds into the film.
constexpr int KISS_HELD = 4;
constexpr float KISS_HELD_MOST = 2.0f;
constexpr float KISS_LINES[4][3] = {{1.5f, 4.2f, 9.25f}, {1.3f, 4.25f, 9.45f}, {1.35f, 4.25f, 9.85f}, {1.35f, 4.25f, 9.2f}};
constexpr float FIRE_FPS = 24.0f;
// The flame's drawings, held from these frames of its 35 (PF_TRICKEFFECT_FIRE_A).
constexpr int FIRE_STARTS[17] = {0, 1, 3, 6, 8, 11, 13, 16, 19, 21, 23, 25, 27, 28, 29, 31, 34};
constexpr int FIRE_FRAMES = 35;
// The waits of GA_MainGameState_DrawCard: 0.5 s (or A), the turn, 0.5 s, the fall (0.3 s), then 1 s (or A).
constexpr float DRAW_IN = 0.25f, DRAW_TURN_AT = 0.5f, DRAW_FALL_AT = 1.0f, DRAW_FALL = 0.3f;
// ChangeToCard's keys, 30 a second, each held until the next (stepped, not blended).
constexpr float TURN_X[] = {1.39f, 1.39f, 0.91f, 1.02f, 1.13f, 1.13f, 1.09f, 1.05f, 1.0f, 1.0f};
constexpr float TURN_Y[] = {0.4f, 0.4f, 1.18f, 0.98f, 0.79f, 0.79f, 0.87f, 0.94f, 1.02f, 1.0f};
constexpr float DRAW_ADD_AT = 1.3f, DRAW_DONE_AT = 2.3f, DRAW_OUT = 0.3f, DISCARD_WAIT = 0.8f;

// GA_MainGameState_SuggestChangeRules (rules.md section 9): the panel 0.2 s after her gesture, the choice 0.4 s after it; Accept
// waits 0.5 s, then Suggest.Yes (8 frames), CS_Battle_FamRule_CutIn waits 0.33 s and plays the flipbook (42 frames at 24 a
// second, its last 8 blank). The state's own end (WaitDelay) was not read: the cut-in is taken to be over when its drawing is.
constexpr float RULE_PANEL_AT = 0.2f, RULE_HANDS_AT = 0.6f, RULE_GLOW_WAIT = 0.1f, RULE_ACCEPT_WAIT = 0.5f;
constexpr float RULE_CUT_WAIT = 0.33f, RULE_CUT_END = 34 / 24.0f, RULE_CHANGE_AT = 0.3f;

enum class GlassMode { HIDDEN, START, PICK };
struct GlassView {
    GlassMode m_Mode = GlassMode::HIDDEN;
    float m_flAt = 0;      // when the mode began (battle clock)
    float m_flX = 0;       // its place across (metres from the handler)
    bool m_bOpen = false;  // its number shown
    match::Drink m_Drink = match::Drink::HELLMOUTH;
    int m_iValue = 0;        // its number: the drink's ABV x what Demon's Blessing made of it
    bool m_bSmashed = false;
    float m_flCircle = 0;  // the circle under it: how far in (0 to 1)
    float m_flTurned = 0;  // ... and how long it has been there
};

enum class PlayerHand { NONE, WAIT, CHEER, DRINK };

// NS_Firefly_Fam, what Femme's puke gives off at level 1: blue motes (additive, untextured, User.Color (10, 10, 55, 0.3)
// in HDR, so a white-blue core in a blue bloom), about 10 a second, each living 2 to 5 s, 2 to 5 cm, drifting up in a
// slow swirl; each drops small trail motes (life 1 to 3 s, 1 to 3 cm) that wander on curl noise.
struct Mote {
    float m_flX = 0, m_flY = 0, m_flZ = 0, m_flVx = 0, m_flVy = 0, m_flVz = 0;
    float m_flBorn = 0, m_flLife = -1, m_flSize = 0;
    bool m_bTrail = false;
};
constexpr int MOTE_SLOTS = 160;

// Her keys (BP_EVE110_Key_*): a 30.4 x 54 cm plane leaning 18 degrees about its foot, which stands at KEY_AT; they fall 1.2 m, and once taken stand
// at their plate at 0.7 of the size.
constexpr float KEY_W = 0.30375f, KEY_H = 0.54f, KEY_FOOT = 0.036f, KEY_LEAN = 0.31416f, KEY_FALL = 0.5f, KEY_FROM = 1.2f, KEY_TAKE = 0.4f;
// BP_EVE_GoddessFragment: the same plane leaning the other way; it drops as a glass does (12 cm up for 2/24 s, then down).
constexpr float FRAGMENT_AT[3] = {0.055f, 1.197f, -1.68f}, FRAGMENT_UP = 0.12f, FRAGMENT_LANDS = 3 / 24.0f, FRAGMENT_VANISH = 0.375f;
constexpr float KEY_AT[2][3] = {{-0.17f, 1.177f, -1.68f}, {0.25f, 1.177f, -1.68f}};
constexpr float KEY_PLATE[2][3] = {{-0.80023f, 1.51621f, -1.55f}, {-0.96683f, 1.37214f, -1.28591f}};

// A bubble in the scoreboard's liquid: cm, its side in parts of the radius.
struct Bubble {
    float m_flSide = 0, m_flY = 0, m_flRise = 0, m_flSway = 0, m_flPhase = 0, m_flSize = 0, m_flAge = 0;
    bool m_bBurst = false;
};
// Where the effect is spawned (UE (-80, -250, 100) behind her at table level 1; (0, -170, 120), between her and the
// board, for the first win's EVE_010).
constexpr float MOTE_PLACES[2][3] = {{-0.80f, 1.00f, -2.50f}, {0.0f, 1.20f, -1.70f}};

// A time long before the match's clock starts: every movement that began then is over.
constexpr float LONG_AGO = -10;
// Battle::m_flPrevious in a phase's first frame: what happens at 0 seconds is still to come.
constexpr float NOT_BEGUN = -1;

// A panel that comes onto the screen and goes again.
struct Panel {
    float m_flShownAt = LONG_AGO;
    float m_flHiddenAt = LONG_AGO;

    void Show(float flNow)
    {
        m_flShownAt = flNow;
        m_flHiddenAt = LONG_AGO;
    }
    void Hide(float flNow) { m_flHiddenAt = flNow; }
    bool HasShown() const { return m_flShownAt >= 0; }
    bool Leaving() const { return m_flHiddenAt >= m_flShownAt; }

    // How far it is on its way in and out, 0 to 1, each way taking `flSeconds`.
    float In(float flNow, float flSeconds) const { return std::clamp((flNow - m_flShownAt) / flSeconds, 0.0f, 1.0f); }
    float Out(float flNow, float flSeconds) const { return Leaving() ? std::clamp((flNow - m_flHiddenAt) / flSeconds, 0.0f, 1.0f) : 0; }
    float Opacity(float flNow, float flInSeconds, float flOutSeconds) const
    {
        return HasShown() ? In(flNow, flInSeconds) * (1 - Out(flNow, flOutSeconds)) : 0;
    }
};

// What follows a win of this match.
struct WinStory {
    bool m_bFirst = true;
    bool m_bBeforeScene = false;  // a story scene comes next: no greeting
    bool m_bLastOfLevel = false;  // level 4's third
    bool m_bSealed = false;       // this toast is the one that wins it
    bool m_bHasFragment = false;  // the third key item is held already
};

// The scene that opens a level's first match.
struct LevelOpening {
    std::optional<int> m_Level;
    int m_iMaxFrom = 0;             // her maximum at the level before
    std::optional<int> m_MaxShown;  // ... counting up on the board
};

// CS_EVENT_110_00: the key items fall onto the counter.
struct KeyDrop {
    EventPicture m_aPictures[2];
    std::optional<float> m_StartedAt;
    std::optional<float> m_aTakenAt[2];
    std::optional<int> m_Focused = 0;  // empty once both are taken
    bool m_bLanded = false;
};

struct FragmentDrop {
    EventPicture m_Picture;
    std::optional<float> m_StartedAt;
    std::optional<float> m_VanishingAt;
    bool m_bLanded = false;
    bool m_bPanelOpen = false;
};

struct GlassDrawings {
    std::vector<EventPicture> m_Start, m_Loop, m_Select;
};

struct FemmeDrawings {
    std::vector<EventPicture> m_Idle, m_Haggard;
    std::vector<EventPicture> m_Cheer, m_Drink;
    std::vector<EventPicture> m_ResultStrong, m_ResultBack, m_ResultFront;
    std::vector<EventPicture> m_PukeBack, m_PukeFront;
    std::vector<EventPicture> m_WinBack, m_WinFront, m_WinB;
    std::vector<EventPicture> m_Suggest, m_Yes;
};

struct HandDrawings {
    std::vector<EventPicture> m_Cheer, m_Drink;
    std::vector<EventPicture> m_Wait, m_Yes, m_No;
    EventPicture m_aStrips[4];         // under the labels: left, right, left focused, right focused
    EventPicture m_aDiscardStrips[2];  // the right hand's with two rows: plain, focused
};

struct FemmeState {
    FemmeClip m_Clip = FemmeClip::IDLE;
    float m_flClipStartedAt = 0;
    std::optional<int> m_Still;            // the frame the clip is held on
    FemmeArt m_Art;                        // her clips, chosen as she is at the turn's start (the toast's are chosen before she drinks)
    const char *m_pszIdleName = "fidle1";  // the loop in her idle drawings
    bool m_bIdleGivenBack = false;         // its memory is the toast's for now
    bool m_bStrongDrink = false;           // the kind of her drink's drawings
    int m_iPhase = 0;                      // as of her last idle: it picks her lines
    bool m_bYesLoops = false;              // level 4's Suggest.Yes goes round behind the cut-in
    const char *m_pszOverkillLine = "";
};

struct BottleShelf {
    Transition m_Height;  // 0 raised, 1 lowered
    float m_flSide = 0;   // how far aside View Status puts it
    std::array<match::Drink, 3> m_Bottles{};
    std::optional<float> m_NewBottlesAt;  // a Change: when they come down
    SceneShift m_Shift{};
};

// One drinker's half of the scoreboard.
struct BoardSide {
    float m_flFillFrom = 0;  // the liquid, 0 to 1
    float m_flFillTo = 0;
    float m_flFillAt = LONG_AGO;
    std::vector<Bubble> m_Bubbles;
    float m_flBubblesDue = 0;
    float m_flBurstLeft = 0;  // a drink's bubbles, still to come within m_flBurstSeconds
    float m_flBurstSeconds = 0;
    float m_flBurstDue = 0;
    int m_iScore = 0;  // the number shown, on its way to m_iScoreTo one by one
    int m_iScoreTo = 0;
    int m_iStepsCounted = 0;
    float m_flStepSeconds = 0.5f;
    float m_flNextStepAt = 0;
    float m_flPoppedAt = LONG_AGO;
};

struct Scoreboard {
    Scene m_Scene;
    bool m_bLoaded = false;
    std::string m_Error;
    float m_flFrom = 0, m_flTo = 0;  // 0 hidden, 1 shown
    float m_flMovedAt = LONG_AGO;
    bool m_bFacesCamera = false;
    bool m_bFront = true;              // BP_Board's IsFront
    std::optional<float> m_TurnStart;  // the mesh's yaw as its last turn began (none: never turned)
    float m_flTurnedAt = LONG_AGO;
    std::optional<int> m_BackGlass;    // the open glass in focus whose drink the back shows
    match::Drink m_BackDrink = match::Drink::HELLMOUTH;
    float m_flShakenAt = LONG_AGO;
    std::optional<float> m_TiltedAt;  // an overkill knocks it askew
    bool m_aEyeLit[3] = {false, false, false};
    float m_aEyeChangedAt[3] = {LONG_AGO, LONG_AGO, LONG_AGO};
    float m_flGaugeChangedAt = LONG_AGO;
    GLuint m_Veins = 0, m_Flow = 0;  // the liquid's patterns
    GLuint m_Ring = 0;               // a bubble
    BoardSide m_aSides[2];           // Femme, the player
};

// NegaPulse: the screen's beat at the player's strong drink.
struct NegaPulse {
    float m_flStartedAt = LONG_AGO;
    float m_flStrength = 0.3f;
};

// The three glasses on the counter, from the shuffle to the last one left.
struct GlassPicking {
    int m_iFocused = 1;
    float m_flShuffledAt = LONG_AGO;
    bool m_bPlaced = false;  // the drinks are in their shuffled places
    std::optional<float> m_ChoosingSince;  // the glasses' numbers follow
    float m_flPickedAt = LONG_AGO;
    float m_flNextPickAt = LONG_AGO;  // Double-Fist: when the second can be taken
    std::optional<float> m_BarPickedAt;  // One Drink, One Chat's only glass
    std::optional<int> m_Leftover;
    float m_flCentredAt = LONG_AGO;
};

// WB_Choise: the left hand changes the bottles or the rule, the right one accepts them.
enum { CHANGE_HAND, ACCEPT_HAND };
struct ChoiceHands {
    bool m_bUp = false;
    float m_flUpAt = 0;
    std::optional<float> m_OutAt;
    int m_iFocused = ACCEPT_HAND;
    std::optional<int> m_Chosen;
    float m_flChosenAt = 0;
    bool m_bSecondClick = false;
    float m_aRise[2] = {0, 1};
    int m_iChangeCost = 0;
};

// WB_Coin: the number shown goes to the match's in 25 ticks of 0.02 s, with the change written over it.
struct Purse {
    Panel m_Panel;
    int m_iShown = 0;
    int m_iGoal = 0;
    int m_iStep = 1;
    int m_iChange = 0;
    float m_flNextTickAt = 0;
    float m_flChangedAt = LONG_AGO;
};

// What Femme [0] and the player [1] drank, at the sides of the board.
struct ToastResults {
    bool m_bVisible = false;
    float m_aShownAt[2] = {LONG_AGO, LONG_AGO};
    int m_aStrengths[2] = {0, 0};
    match::Drink m_aDrinks[2]{};
    int m_iFemmeGain = 0;
    int m_iPlayerGain = 0;
};

struct SpokenLine {
    std::string m_Key;
    float m_flStartedAt = 0;
    float m_flTyped = 0;
    bool m_bWaitsForA = false;
    bool m_bEndsWithVoice = false;
    std::optional<float> m_OutAt;
};

struct CameraWork {
    Pose m_From = BOTTLE_POSE;
    Pose m_To = BOTTLE_POSE;
    float m_flMovedAt = LONG_AGO;
    float m_flSeconds = POSE_BLEND;
    Transition m_LookDown;  // at the glasses, while one is picked
    bool m_bOnBoard = false;
    float m_flLeanAt = LONG_AGO;
    float m_flTipLook = 0;  // how far it is at TIP_POSE, and how far tilted by TIP_TILT
    float m_flTipTilt = 0;
    float m_flShakeUntil = 0;
    bool m_bShakeHard = false;
};

// View Hand (WB_MainGame_HandCheck, at Change / Lock In) and View Status (WB_MainGame_StatusCheck, with cards or glasses to pick: the
// shelf with the bottles comes down again beside her).
enum class View { NONE, HAND, STATUS };
constexpr float MENU_BUTTON_AFTER = 0.3f;  // UBCS_GameMenuOpenButton's tick
struct ViewScreens {
    View m_Open = View::NONE;
    float m_flOpenedAt = LONG_AGO;
    bool m_bAvailable = false;
    Panel m_Button;
    int m_iCardBefore = 0;  // the card in focus before View Hand
    float m_flMenuAllowedFor = 0;  // seconds START has opened the menu for
};

#ifdef VIEW_TEST
struct ViewTestRun {
    bool m_bRunning = false;
    int m_iStep = 0;
    float m_flWaited = 0;
    int m_iTurn = 0;
};
#endif

struct Motes {
    Mote m_aSlots[MOTE_SLOTS];
    bool m_bSpawning = false;
    float m_flFrom = 0;
    float m_flDue = 0;  // 10 a second
    int m_iPlace = 0;
    uint32_t m_u32Random = 0x9E3779B9u;
};

// The souls swallowed in the bar for this round (souls.hpp's ids).
struct SwallowedSouls {
    std::array<uint8_t, souls::PENDING_MAX> m_Ids{};
    int m_iCount = 0;
};

struct PlayerHandState {
    PlayerHand m_Shows = PlayerHand::NONE;
    float m_flSince = 0;
    float m_flFirstSince = LONG_AGO;  // Double-Fist: the first glass's, mirrored
};

struct BattleSong {
    std::string m_Name = story::BattleMusic(match::Level(), 0);
    bool m_bStopped = false;
};

struct RunningScript {
    const Step *m_pSteps = nullptr;
    int m_iLength = 0;
    int m_iIndex = 0;
    float m_flStepAt = 0;
    bool m_bStepStarted = false;
};

// The trick cards in the player's hand. m_iFocused: a card, or after the last one "Pick a Shot" (over the limit "Discard").
struct TrickCards {
    Panel m_Hand;
    float m_flDealtAt = LONG_AGO;
    int m_iFocused = 0;
    float m_flFocusedAt = LONG_AGO;
    float m_flRefusedAt = LONG_AGO;   // a press on a card that cannot be used
    float m_flPickShotAt = LONG_AGO;  // "Pick a Shot" pressed
    bool m_bInUse = false;
    match::Trick m_Used = match::Trick::CHECK;
    float m_flUsedAt = LONG_AGO;
    bool m_bApplied = false;  // its effect has happened, or its line has begun
};

// Heaven or Hell's.
struct SpinningCoin {
    std::optional<float> m_SpunAt;
    std::optional<float> m_StoppedAt;
    bool m_bHeads = false;
    std::vector<EventPicture> m_Drawings;
    EventPicture m_aFaces[2];  // heads, tails
};

// The Bell of Confusion's.
struct ScreenSwirl {
    EventPicture m_Picture;
    Panel m_Panel;
};

// What the card in use does to a glass, or to the screen.
struct CardEffect {
    std::optional<int> m_Glass;
    std::optional<int> m_OtherGlass;  // Check from rank 2 on may light another
    std::optional<float> m_StartedAt;
    std::vector<EventPicture> m_Fire;
    std::vector<EventPicture> m_Drawings;  // on the glass: the lightning, the hammer or the smoke
    const int8_t *m_pi8Frames = nullptr;
    int m_iFrameCount = 0;
    std::optional<float> m_DrawingsAt;
    SpinningCoin m_Coin;
    ScreenSwirl m_Swirl;
};

// A card's clip, or Pukey Kiss's film, with the screen black round it.
struct FilmShow {
    const CardFilm *m_pCard = nullptr;
    skill::Clip m_Clip;
    float m_flAskedAt = 0;
    std::optional<float> m_BlackAt;
    std::optional<float> m_StartedAt;
    std::optional<float> m_OverAt;
};

// Pukey Kiss, once both have drunk.
enum class KissStep { TO_COME, ON, DONE };
struct KissScene {
    KissStep m_Step = KissStep::TO_COME;
    bool m_bVoiceBegun = false;
    int m_iNextLine = 0;
    int m_iFramesHeld = 0;  // still to come in time before the black clears to the board, whose pictures are being read
    float m_flLastFrameAt = 0;
    float m_flOverAt = 0;
};

// After a turn: a card for each glass drunk, then those over the hand's limit go.
struct CardDraw {
    match::Trick m_aCards[match::DRAW_MAX] = {};
    match::Drink m_aFrom[match::DRAW_MAX] = {};
    int m_iCount = 0;
    std::optional<float> m_OutAt;
    bool m_bDiscarding = false;
    bool m_aMarked[match::HAND_MAX] = {};
    int m_iTooMany = 0;
    std::optional<float> m_DiscardedAt;
};

// Femme's rule, suggested when her gauge is full.
enum class RuleStep { SUGGESTING, CHOOSING, ACCEPTED };
struct RuleSuggestion {
    rules::Suggestion m_Suggestion;
    rules::Suggestion m_Refused;
    RuleStep m_Step = RuleStep::SUGGESTING;
    bool m_bChanged = false;
    int m_iChanges = 0;
    Panel m_Panel;
    std::vector<std::string> m_aPanelLines[2];  // the rule's and its partner's, wrapped (once: wrapping each frame was slow)
    float m_flChoiceAt = 0;
    std::string m_NextLine;  // said when the one before it is over
    std::optional<float> m_CutInAt;
    bool m_bCutInSounded = false;
    std::string m_CutInClip;
    std::vector<EventPicture> m_CutInDrawings;
};

} // namespace

struct Battle {
    const Ui &m_Ui;
    const EventPack &m_Events;
    EventPack m_Pack;      // battle.pkl
    EventPack m_CardPack;  // cardfx.pkl

    match::Match m_M;
    uint32_t m_u32Seed = 1;
    bool m_bBarDrink = false;  // One Drink, One Chat: one glass, the toast, the board's 0 > 1, then back to the bar
    SwallowedSouls m_Swallowed;
    match::Outcome m_Outcome = match::Outcome::GOING_ON;
    BattleEnd m_End = BattleEnd::GOING_ON;

    float m_flClock = 0;
    Phase m_Phase = Phase::START;
    float m_flT = 0;                 // since the phase began
    float m_flPrevious = NOT_BEGUN;  // ... a frame ago
    bool m_bFresh = true;            // the phase begins with the next frame

    LevelOpening m_Opening;
    RunningScript m_Script;
    WinStory m_Win;
    KeyDrop m_KeyDrop;
    FragmentDrop m_Fragment;

    std::map<std::string, EventPicture> m_Pictures;  // single ones by name: the panels', the bottles', the cards'
    GlassDrawings m_GlassDrawings;
    FemmeDrawings m_FemmeDrawings;
    HandDrawings m_HandDrawings;

    FemmeState m_Femme;
    SpokenLine m_Line;
    BattleSong m_Music;
    CameraWork m_Camera;
    Transition m_Vignette;
    Transition m_Fade{1, 1, 0, 1};
    NegaPulse m_Pulse;
    Motes m_Motes;

    Scoreboard m_Board;
    BottleShelf m_Shelf;
    GlassView m_aGlasses[3];
    GlassPicking m_Picking;
    PlayerHandState m_PlayerHand;
    ToastResults m_Results;

    ChoiceHands m_Hands;
    TrickCards m_Cards;
    CardEffect m_Effect;
    FilmShow m_Film;
    KissScene m_Kiss;
    CardDraw m_Draw;
    RuleSuggestion m_Rule;

    Panel m_Banner;
    Panel m_Plate;
    Purse m_Purse;
    match::Bonus m_Bonus;
    Panel m_BonusPanel;
    ViewScreens m_View;

    bool m_bAutoPlay = false;  // a test build plays by itself
    std::optional<float> m_AutoPressAt;
#ifdef VIEW_TEST
    ViewTestRun m_ViewTest;
#endif

    Battle(const Ui &u, const EventPack &e) : m_Ui(u), m_Events(e) {}
};

namespace {

float Fade(const Battle &b) { return b.m_Fade.Linear(b.m_flClock); }
void FadeTo(Battle &b, float flTo, float flSeconds) { b.m_Fade = {Fade(b), flTo, b.m_flClock, flSeconds}; }

float ShelfHeight(const Battle &b) { return b.m_Shelf.m_Height.Linear(b.m_flClock); }
void MoveShelf(Battle &b, float flTo)
{
    b.m_Shelf.m_Height = {ShelfHeight(b), flTo, b.m_flClock, SHELF_SECONDS};
    if (flTo > 0)
        audio::PlaySound("RackDown");
}

float BoardShown(const Battle &b) { return b.m_Board.m_flFrom + (b.m_Board.m_flTo - b.m_Board.m_flFrom) * EaseOut((b.m_flClock - b.m_Board.m_flMovedAt) / BOARD_SHOW); }
void ShowBoard(Battle &b, float flTo, float flSeconds = BOARD_SHOW)
{
    b.m_Board.m_flFrom = flSeconds <= 0 ? flTo : BoardShown(b);
    b.m_Board.m_flTo = flTo;
    b.m_Board.m_flMovedAt = flSeconds <= 0 ? LONG_AGO : b.m_flClock;
}

// The board mesh's own yaw (degrees, UE's way round), on top of the actor's.
float BoardMeshYaw(const Battle &b)
{
    if (!b.m_Board.m_TurnStart)
        return 0;
    float t = std::clamp((b.m_flClock - b.m_Board.m_flTurnedAt) / TURN_SECONDS, 0.0f, 1.0f);
    return *b.m_Board.m_TurnStart + 180 * t * t * (3 - 2 * t);
}

// BP_Board's Rotate: half a turn from where the last one ends (a turn still going is cut to its end), with RotateBoard.
void TurnBoard(Battle &b)
{
    b.m_Board.m_TurnStart = b.m_Board.m_TurnStart ? *b.m_Board.m_TurnStart + 180 : 0;
    b.m_Board.m_flTurnedAt = b.m_flClock;
    b.m_Board.m_bFront = !b.m_Board.m_bFront;
    audio::PlaySound("RotateBoard");
}

bool GlassFocused(const Battle &b, int i);

// Start Watch Glass Focus in the player's pick: a glass opened to the player (bIsOpenedToPlayer) puts its drink on the back
// (Change DrinkData) and turns the board to it when the focus comes to it, and back to the front when the focus leaves it.
void UpdateBoardTurn(Battle &b)
{
    std::optional<int> focused;
    for (int i = 0; i < 3; i++)
        if (b.m_Phase == Phase::PICK && GlassFocused(b, i) && b.m_aGlasses[i].m_bOpen)
            focused = i;
    if (focused == b.m_Board.m_BackGlass)
        return;
    if (b.m_Board.m_BackGlass && !b.m_Board.m_bFront)
        TurnBoard(b);  // the focus left it: ToFront
    b.m_Board.m_BackGlass = focused;
    if (focused) {
        b.m_Board.m_BackDrink = b.m_aGlasses[*focused].m_Drink;
        if (b.m_Board.m_bFront)
            TurnBoard(b);  // ToBack
    }
}

float Fill(const Battle &b, int iWho)
{
    const BoardSide &side = b.m_Board.m_aSides[iWho];
    // The native board's spring on the liquid (about 2.5 Hz, damping 0.7): it rises in about 0.3 s, overshoots by a
    // few percent and settles by about 0.6 s. A step from rest to the new level.
    constexpr float OMEGA = 2 * static_cast<float>(M_PI) * 2.5f, ZETA = 0.7f;
    float t = b.m_flClock - side.m_flFillAt;
    if (t <= 0)
        return side.m_flFillFrom;
    if (t > 1.5f)
        return side.m_flFillTo;
    float flDamped = OMEGA * std::sqrt(1 - ZETA * ZETA);
    float flLeft = std::exp(-ZETA * OMEGA * t) * (std::cos(flDamped * t) + ZETA / std::sqrt(1 - ZETA * ZETA) * std::sin(flDamped * t));
    return side.m_flFillTo + (side.m_flFillFrom - side.m_flFillTo) * flLeft;
}

// A side that begins with something drunk already.
void JumpFill(Battle &b, int iWho)
{
    const match::Drinker &drinker = iWho == 0 ? b.m_M.m_Femme : b.m_M.m_Player;
    BoardSide &side = b.m_Board.m_aSides[iWho];
    side.m_flFillFrom = side.m_flFillTo = static_cast<float>(drinker.m_iIntoxication) / static_cast<float>(drinker.m_iMax);
    side.m_iScore = side.m_iScoreTo = drinker.m_iIntoxication;
}
void SetFill(Battle &b, int iWho, const match::Drinker &drinker)
{
    BoardSide &side = b.m_Board.m_aSides[iWho];
    side.m_flFillFrom = Fill(b, iWho);
    side.m_flFillTo = drinker.m_iMax > 0 ? static_cast<float>(drinker.m_iIntoxication) / static_cast<float>(drinker.m_iMax) : 0;
    side.m_flFillAt = b.m_flClock;
    // WB_MainGame_Board_Score: one step per +1 / -1, the whole count lasting D(n) = 0.5 + 0.5 clamp((n - 1) / 4, 0, 1)
    // seconds; the first step at once.
    if (drinker.m_iIntoxication > side.m_iScoreTo) {
        side.m_flBurstLeft = std::min(side.m_flBurstLeft + 12, 30.0f);
        side.m_flBurstSeconds = 0.3f;
    }
    side.m_iScoreTo = drinker.m_iIntoxication;
    int n = std::abs(side.m_iScoreTo - side.m_iScore);
    if (n > 0) {
        float flWhole = 0.5f + 0.5f * std::clamp(static_cast<float>(n - 1) / 4.0f, 0.0f, 1.0f);
        side.m_flStepSeconds = flWhole / static_cast<float>(n);
        side.m_flNextStepAt = b.m_flClock;
        side.m_iStepsCounted = 0;
    }
}

// OnFamRuleGaugeChanged: each eye in its turn, with its sound when it lights.
void UpdateEyes(Battle &b)
{
    for (int i = 0; i < 3; i++) {
        bool bLit = b.m_M.m_iFemmeGlasses > i;
        if (b.m_Board.m_aEyeLit[i] == bLit || b.m_flClock < b.m_Board.m_flGaugeChangedAt + EYE_DELAY[i])
            continue;
        b.m_Board.m_aEyeLit[i] = bLit;
        b.m_Board.m_aEyeChangedAt[i] = b.m_flClock;
        if (bLit)
            audio::PlaySound("GainTP");
    }
}

void CountScores(Battle &b)
{
    for (BoardSide &side : b.m_Board.m_aSides) {
        if (side.m_iScore == side.m_iScoreTo || b.m_flClock < side.m_flNextStepAt)
            continue;
        bool bUp = side.m_iScoreTo > side.m_iScore;
        // (As many steps as are due: one a frame made a big drink's count outlast its time, and the board was left before it was done.)
        while (side.m_iScore != side.m_iScoreTo && b.m_flClock >= side.m_flNextStepAt) {
            side.m_iScore += bUp ? 1 : -1;
            side.m_iStepsCounted++;
            side.m_flNextStepAt += side.m_flStepSeconds;
        }
        // SC_MainGame_Board_Count_Up / _Down: a switch on the step's index, Baccuhs_NumberUp_1 to _9.
        char szName[32];
        std::snprintf(szName, sizeof(szName), "Baccuhs_Number%s_%d", bUp ? "Up" : "Down", std::min(side.m_iStepsCounted, 9));
        audio::PlaySound(szName);
        b.m_Board.m_flShakenAt = b.m_flClock;  // BP_Board.ShakeBoard
        side.m_flPoppedAt = b.m_flClock;
    }
}

// NS_BoardLiquidBubbles, from its compiled script: a bubble on the front of the liquid, rising with a small sway until just under the surface.
float MoteRandom(Battle &b);  // 0 to 1, below
constexpr float LIQUID_FULL = 39.47f, LIQUID_MOST = 40.97f;  // cm (H, Hmax)

void AddBubble(Battle &b, int iWho, bool bBurst)
{
    BoardSide &side = b.m_Board.m_aSides[iWho];
    if (side.m_Bubbles.size() >= 64)
        return;
    float flSurface = std::min(Fill(b, iWho) * LIQUID_FULL, LIQUID_MOST);
    auto random = [&](float flFrom, float flMore) { return flFrom + MoteRandom(b) * flMore; };
    Bubble bubble;
    bubble.m_bBurst = bBurst;
    bubble.m_flSize = bBurst ? random(0.46f, 0.1f) : random(0.36f, 0.08f);
    bubble.m_flSide = bBurst ? random(-0.5f, 1.0f) : random(-0.6f, 1.2f);
    float flFrom = bBurst ? 0.3f : 0.2f, flTo = bBurst ? std::min(2.5f, std::max(flSurface - 0.6f, 0.3f)) : std::max(flSurface - 0.4f, 0.2f);
    bubble.m_flY = random(flFrom, flTo - flFrom);
    bubble.m_flRise = bBurst ? random(7, 4) : random(3, 3);
    bubble.m_flSway = random(12.566f, 6.284f);
    bubble.m_flPhase = random(0, 6.283f);
    side.m_Bubbles.push_back(bubble);
}

void UpdateBubbles(Battle &b, float flSeconds)
{
    for (int iWho = 0; iWho < 2; iWho++) {
        BoardSide &side = b.m_Board.m_aSides[iWho];
        float flFill = Fill(b, iWho), flSurface = std::min(flFill * LIQUID_FULL, LIQUID_MOST);
        std::vector<Bubble> &list = side.m_Bubbles;
        for (Bubble &bubble : list) {
            bubble.m_flAge += flSeconds;
            bubble.m_flY += bubble.m_flRise * flSeconds;
        }
        list.erase(std::remove_if(list.begin(), list.end(), [&](const Bubble &bubble) { return bubble.m_flY > flSurface - 0.45f; }), list.end());
        side.m_flBubblesDue += (flFill > 0 ? 1 + 4 * std::clamp(flFill, 0.0f, 1.0f) : 0) * flSeconds;
        for (; side.m_flBubblesDue >= 1; side.m_flBubblesDue -= 1)
            AddBubble(b, iWho, false);
        // A drink's: what is waiting, over what is left of its 0.3 s.
        if (side.m_flBurstLeft > 0) {
            float flNow = side.m_flBurstSeconds > flSeconds ? side.m_flBurstLeft * flSeconds / side.m_flBurstSeconds : side.m_flBurstLeft;
            side.m_flBurstLeft -= flNow;
            side.m_flBurstSeconds = std::max(0.0f, side.m_flBurstSeconds - flSeconds);
            side.m_flBurstDue += flNow;
            for (; side.m_flBurstDue >= 0.999f; side.m_flBurstDue -= 1)
                AddBubble(b, iWho, true);
        }
    }
}

// WB_Coin's On Update Coin: a change is counted to on the counter, where it can be seen (while it slides in, the count waits for it).
void CountCoins(Battle &b)
{
    bool bIn = b.m_Purse.m_Panel.HasShown() && (!b.m_Purse.m_Panel.Leaving() || b.m_flClock < b.m_Purse.m_Panel.m_flHiddenAt + COIN_SLIDE);
    if (b.m_M.m_iCoins != b.m_Purse.m_iGoal) {
        if (bIn && b.m_flClock < b.m_Purse.m_Panel.m_flShownAt + COIN_SLIDE)
            return;
        b.m_Purse.m_iChange = b.m_M.m_iCoins - b.m_Purse.m_iShown;
        b.m_Purse.m_iGoal = b.m_M.m_iCoins;
        b.m_Purse.m_iStep = std::max(1, (std::abs(b.m_Purse.m_iChange) + 24) / 25);
        b.m_Purse.m_flNextTickAt = b.m_flClock;
        if (b.m_Purse.m_iChange != 0)
            audio::PlaySound(b.m_Purse.m_iChange < 0 ? "LoseCoins" : "GainCoins");
        if (bIn)
            b.m_Purse.m_flChangedAt = b.m_flClock;
        else
            b.m_Purse.m_iShown = b.m_Purse.m_iGoal;
    }
    for (; b.m_Purse.m_iShown != b.m_Purse.m_iGoal && b.m_flClock >= b.m_Purse.m_flNextTickAt; b.m_Purse.m_flNextTickAt += 0.02f)
        b.m_Purse.m_iShown = std::clamp(b.m_Purse.m_iGoal, b.m_Purse.m_iShown - b.m_Purse.m_iStep, b.m_Purse.m_iShown + b.m_Purse.m_iStep);
    // It goes out when the count is done (WaitEndCountTimer), and here with the change read too.
    if (b.m_Purse.m_Panel.Leaving() && b.m_Purse.m_flChangedAt >= b.m_Purse.m_Panel.m_flShownAt && b.m_flClock < b.m_Purse.m_flChangedAt + COIN_CHANGE)
        b.m_Purse.m_Panel.m_flHiddenAt = std::max(b.m_Purse.m_Panel.m_flHiddenAt, b.m_Purse.m_flChangedAt + COIN_CHANGE);
}

float LookDown(const Battle &b) { return b.m_Camera.m_LookDown.Smoothed(b.m_flClock); }
Pose CurrentPose(const Battle &b)
{
    float k = Smooth(std::clamp((b.m_flClock - b.m_Camera.m_flMovedAt) / b.m_Camera.m_flSeconds, 0.0f, 1.0f));
    auto mix = [k](float a, float c) { return a + (c - a) * k; };
    return {mix(b.m_Camera.m_From.m_flX, b.m_Camera.m_To.m_flX), mix(b.m_Camera.m_From.m_flY, b.m_Camera.m_To.m_flY), mix(b.m_Camera.m_From.m_flZ, b.m_Camera.m_To.m_flZ), mix(b.m_Camera.m_From.m_flPitch, b.m_Camera.m_To.m_flPitch)};
}
void MovePose(Battle &b, const Pose &to, float flSeconds = POSE_BLEND)
{
    b.m_Camera.m_From = CurrentPose(b);
    b.m_Camera.m_To = to;
    b.m_Camera.m_flMovedAt = b.m_flClock;
    b.m_Camera.m_flSeconds = flSeconds;
}
void LookDownTo(Battle &b, float flTo, float flSeconds) { b.m_Camera.m_LookDown = {LookDown(b), flTo, b.m_flClock, flSeconds}; }
float Vignette(const Battle &b) { return b.m_Vignette.Smoothed(b.m_flClock); }
void SetVignette(Battle &b, float flTo, float flSeconds) { b.m_Vignette = {Vignette(b), flTo, b.m_flClock, flSeconds}; }

void Say(Battle &b, const std::string &key, bool bWaits = false, bool bAuto = true)
{
    if (!b.m_Line.m_Key.empty())
        audio::StopSound(b.m_Line.m_Key.c_str());
    b.m_Line.m_Key = key;
    b.m_Line.m_flStartedAt = b.m_flClock;
    b.m_Line.m_flTyped = 0;
    b.m_Line.m_bWaitsForA = bWaits;
    b.m_Line.m_bEndsWithVoice = bAuto;
    b.m_Line.m_OutAt.reset();
    audio::PlaySound(key.c_str());
}

// A line's text only (its voice is playing already).
void SayText(Battle &b, const std::string &key)
{
    b.m_Line.m_Key = key;
    b.m_Line.m_flStartedAt = b.m_flClock;
    b.m_Line.m_flTyped = 0;
    b.m_Line.m_bWaitsForA = false;
    b.m_Line.m_bEndsWithVoice = false;
    b.m_Line.m_OutAt.reset();
}

std::string Numbered(Battle &b, const char *pszFormat, int iCount)
{
    char szKey[64];
    std::snprintf(szKey, sizeof(szKey), pszFormat, match::Below(b.m_M, iCount));
    return szKey;
}

void SetFemme(Battle &b, FemmeClip clip, std::optional<int> still = {})
{
    b.m_Femme.m_Clip = clip;
    b.m_Femme.m_flClipStartedAt = b.m_flClock;
    b.m_Femme.m_Still = still;
}

// One of the numbers at random, in her phase's list of lines.
std::string OneOf(Battle &b, const char *pszFormat, std::initializer_list<int> numbers)
{
    char szKey[64];
    std::snprintf(szKey, sizeof(szKey), pszFormat, *(numbers.begin() + match::Below(b.m_M, static_cast<int>(numbers.size()))));
    return szKey;
}

// CS_Battle_Bottle_Wait_Select, _Confirm, _Cancel, CS_Battle_Cheers, _Drink_High, _Drink_Low: their lists by CurrentPhase.
std::string BottleLine(Battle &b)
{
    switch (b.m_Femme.m_iPhase) {
    case 0:
        if (match::Level() == match::CHALLENGE) {  // her level's five and the challenge's own ten
            int iPick = match::Below(b.m_M, 15);
            char szKey[40];
            std::snprintf(szKey, sizeof szKey, "BATTLE_BOTTLE_PHASE000_%03d", iPick < 5 ? (match::TableLevel() - 1) * 100 + iPick * 10 : 400 + (iPick - 5) * 10);
            return szKey;
        }
        return match::Level() == 3   ? OneOf(b, "BATTLE_BOTTLE_PHASE000_%03d", {200, 210, 220, 230, 240})
               : match::Level() == 2 ? OneOf(b, "BATTLE_BOTTLE_PHASE000_%03d", {100, 110, 120, 130, 140})
                                     : OneOf(b, "BATTLE_BOTTLE_PHASE000_%03d", {0, 10, 20, 30, 40});
    case 1:
        return OneOf(b, "BATTLE_BOTTLE_PHASE010_%03d", {0, 10, 20});
    case 2:
        return OneOf(b, "BATTLE_BOTTLE_PHASE020_%03d", {0, 10, 20, 30});
    case 3:
        return OneOf(b, "BATTLE_BOTTLE_PHASE030_%03d", {0, 10, 20, 30});
    default:
        return b.m_M.m_Femme.m_iIntoxication * 2 >= b.m_M.m_Femme.m_iMax ? OneOf(b, "BATTLE_BOTTLE_PHASE040_%03d", {100, 110, 120, 130, 140})
                                                           : OneOf(b, "BATTLE_BOTTLE_PHASE040_%03d", {0, 10, 20, 30, 40});
    }
}
std::string ConfirmLine(Battle &b, const char *pszWhat)  // "CONFIRM" or "CANCEL"
{
    std::string head = std::string("BATTLE_B-") + pszWhat + "_PHASE0";
    return b.m_Femme.m_iPhase <= 1   ? OneOf(b, (head + "00_%03d").c_str(), {0, 10, 20, 30})
           : b.m_Femme.m_iPhase <= 3 ? OneOf(b, (head + "20_%03d").c_str(), {0, 10, 20, 30})
                               : OneOf(b, (head + "40_%03d").c_str(), {0, 10, 20, 30, 40, 50});
}
std::string CheersLine(Battle &b)
{
    if (b.m_bBarDrink && match::TableLevel() == 4)
        return OneOf(b, "BATTLE_CHEERS_PHASE040_%03d", {40, 50});
    if (b.m_bBarDrink)
        return OneOf(b, "BATTLE_CHEERS_PHASE000_%03d", {0, 10, 20});  // CS_Search_BarDrink_CheersVoice
    if (b.m_Win.m_bSealed)
        return "BATTLE_CHEERS_PHASE999_000";
    return b.m_Femme.m_iPhase <= 1   ? OneOf(b, "BATTLE_CHEERS_PHASE000_%03d", {0, 10, 20, 30, 40})
           : b.m_Femme.m_iPhase <= 3 ? OneOf(b, "BATTLE_CHEERS_PHASE020_%03d", {0, 10, 20, 30, 40, 50})
                               : OneOf(b, "BATTLE_CHEERS_PHASE040_%03d", {0, 10, 20, 30, 40, 50});
}
std::string DrinkLine(Battle &b, bool bStrong)
{
    if (b.m_bBarDrink)
        return OneOf(b, match::TableLevel() == 4 ? "BATTLE_D-HIGH_PHASE040_%03d" : "BATTLE_D-HIGH_PHASE000_%03d", {20, 30});  // _DrinkVoice
    if (b.m_Win.m_bSealed)
        return "BATTLE_D-HIGH_PHASE000_000";  // CS_FamAnim_Drink_Final_C_00
    if (bStrong)
        return b.m_Femme.m_iPhase <= 3 ? OneOf(b, "BATTLE_D-HIGH_PHASE000_%03d", {0, 10, 20, 30, 40}) : OneOf(b, "BATTLE_D-HIGH_PHASE040_%03d", {0, 10, 20, 30, 40, 50});
    return OneOf(b, b.m_Femme.m_iPhase <= 3 ? "BATTLE_D-LOW_PHASE000_%03d" : "BATTLE_D-LOW_PHASE040_%03d", {0, 10, 20, 30});
}

void Load(Battle &b, const char *pszName)
{
    EventPicture picture;
    if (b.m_Pack.Load(pszName, picture))
        b.m_Pictures[pszName] = picture;
    else
        std::printf("battle: %s is not in battle.pkl\n", pszName);
}

// The card's picture in battle.pkl: c<id>r<rank> (rank 0 to 3: Lv. 1 to MAX), cl<rank> the Demon's Liver, cb<rank> the Bad Buzz.
const char *CardPicture(const match::Match &m, match::Trick trick)
{
    static char s_szName[12];
    int i = static_cast<int>(trick);
    if (i < match::CARD_KINDS)
        std::snprintf(s_szName, sizeof(s_szName), "c%dr%d", i + 1, match::TrickRank(m, trick));
    else if (i < static_cast<int>(match::Trick::BUZZ_1))
        std::snprintf(s_szName, sizeof(s_szName), "cl%d", i - static_cast<int>(match::Trick::LIVER_1));
    else
        std::snprintf(s_szName, sizeof(s_szName), "cb%d", i - static_cast<int>(match::Trick::BUZZ_1));
    return s_szName;
}

// Reads a picture of the pack the first time it is wanted (a card now in the hand, a special drink's bottle): the game's
// pictures are read when they are shown. A missing one is noted once.
void Want(Battle &b, const char *pszName)
{
    if (b.m_Pictures.count(pszName) != 0)
        return;
    EventPicture picture;
    if (!b.m_Pack.Load(pszName, picture))
        std::printf("battle: %s is not in battle.pkl\n", pszName);
    b.m_Pictures[pszName] = picture;
}
void LoadCardPicture(Battle &b, match::Trick trick) { Want(b, CardPicture(b.m_M, trick)); }
void LoadBottlePicture(Battle &b, match::Drink drink) { Want(b, match::Info(drink).m_pszPicture); }

// KeyItemSpitOnWin: a Pukey Kiss used in the match, the item not held yet, not in 99 Showdowns in Hell.
bool Spits(const Battle &b) { return b.m_M.m_bKissUsed && !b.m_Win.m_bHasFragment && match::Level() != match::CHALLENGE; }
// The wins with the first win's vomit (Event_010_00 to _02), its pictures all read before.
bool EventVomit(const Battle &b) { return b.m_Script.m_pSteps == WIN_KEYS || b.m_Script.m_pSteps == WIN_FRAGMENT || b.m_Script.m_pSteps == WIN_FRAGMENT_RETREAT; }

void FreeList(std::vector<EventPicture> &list) { FreePictures(list); }

// ---- Clips read as they play ----------------------------------------------------------------------------------------

// A clip played once keeps only its drawings that show now or within STREAM_AHEAD seconds, up to their last showing: the thread of
// EventPack::Prefetch reads each one off the disc ahead of time, and it is given back once it has shown. (Whole, a toast's clips
// held 4.3 MB at once.) The list is as long as the clip has drawings; the ones not held have no texture.
constexpr float STREAM_AHEAD = 0.6f;
constexpr int STREAM_UPLOADS = 2;  // read-ahead drawings put on the GPU in one frame

// The held drawing at nIndex, else the nearest earlier one that is, else a later one: what a drawing that is late shows instead.
const EventPicture *Held(const std::vector<EventPicture> &list, size_t nIndex)
{
    if (list.empty())
        return nullptr;
    nIndex = std::min(nIndex, list.size() - 1);
    for (size_t i = nIndex + 1; i-- > 0;)
        if (list[i].m_Texture != 0)
            return &list[i];
    for (size_t i = nIndex + 1; i < list.size(); i++)
        if (list[i].m_Texture != 0)
            return &list[i];
    return nullptr;
}

// flSince: seconds into the clip (below 0 before it starts); shows(frame): the drawing at that frame of its `iFrames` at flFps (-1 none), the
// last held once the clip is over. bPrime: the drawings due in the window are read at once (a still moment before the clip).
void StreamClip(const EventPack &pack, const char *pszPrefix, std::vector<EventPicture> &list, int iPictures, int iFrames, float flFps,
                const std::function<int(int)> &shows, float flSince, bool bPrime, bool bLoops = false)
{
    constexpr int MOST = 64;  // (level 4's overkill has 54)
    iPictures = std::min(iPictures, MOST);
    if (static_cast<int>(list.size()) != iPictures)
        list.resize(static_cast<size_t>(iPictures));
    int aFirst[MOST], aLast[MOST];  // the frames a drawing shows from, and to (INT_MAX: held for good)
    for (int i = 0; i < iPictures; i++) {
        aFirst[i] = INT_MAX;
        aLast[i] = -1;
    }
    for (int iFrame = 0; iFrame < iFrames; iFrame++) {
        int iShown = shows(iFrame);
        if (iShown >= 0 && iShown < iPictures) {
            aFirst[iShown] = std::min(aFirst[iShown], iFrame);
            aLast[iShown] = iFrame + 1;
        }
    }
    int iHeld = shows(iFrames - 1);
    if (iHeld >= 0 && iHeld < iPictures)
        aLast[iHeld] = INT_MAX;
    float flNow = flSince * flFps, flAhead = STREAM_AHEAD * flFps;
    int iUploads = 0;
    for (int i = 0; i < iPictures; i++) {
        if (aFirst[i] == INT_MAX)
            continue;
        EventPicture &picture = list[static_cast<size_t>(i)];
        bool bOver = !bLoops && aLast[i] != INT_MAX && static_cast<float>(aLast[i]) <= flNow - 1;
        bool bWanted = static_cast<float>(aFirst[i]) <= flNow + flAhead && !bOver;
        if (picture.m_Texture != 0 && bOver) {
            EventPack::Free(picture);
        }
        if (picture.m_Texture != 0 || !bWanted)
            continue;
        char szName[24];
        std::snprintf(szName, sizeof szName, "%s%d", pszPrefix, i);
        bool bDue = bPrime || static_cast<float>(aFirst[i]) <= flNow + 1;
        if (bDue || (iUploads < STREAM_UPLOADS && pack.Ready(szName))) {
            pack.Load(szName, picture);
            iUploads++;
        } else {
            pack.Prefetch(szName);
        }
    }
}

// The hands: all of them (the Change and Lock In choice), or only the one that holds "Pick a Shot" (the trick cards: its waiting
// loop and its two label strips, 0.3 MB of the 1.2).
void LoadHands(Battle &b, bool bAll = true)
{
    Uint64 began = SDL_GetTicksNS();
    if (b.m_HandDrawings.m_Wait.empty())
        LoadPictures(b.m_Events, "wait", b.m_HandDrawings.m_Wait);
    const char *ppszStrips[4] = {"obiL", "obiR", "obiLf", "obiRf"};
    for (int i = 0; i < 4; i++)
        if ((bAll || i == 1 || i == 3) && b.m_HandDrawings.m_aStrips[i].m_Texture == 0)
            b.m_Events.Load(ppszStrips[i], b.m_HandDrawings.m_aStrips[i]);
    if (bAll && b.m_HandDrawings.m_Yes.empty()) {
        LoadPictures(b.m_Events, "yes", b.m_HandDrawings.m_Yes);
        LoadPictures(b.m_Events, "no", b.m_HandDrawings.m_No);
        for (const char *pszName : {"obiL2", "obiL2f"})
            Load(b, pszName);
    }
    std::printf("battle: the hands read in %.2f s\n", static_cast<double>(SDL_GetTicksNS() - began) / 1e9);
}

void FreeHands(Battle &b)
{
    glFinish();
    FreeList(b.m_HandDrawings.m_Wait);
    FreeList(b.m_HandDrawings.m_Yes);
    FreeList(b.m_HandDrawings.m_No);
    for (EventPicture &strip : b.m_HandDrawings.m_aStrips)
        EventPack::Free(strip);
    for (EventPicture &strip : b.m_HandDrawings.m_aDiscardStrips)
        EventPack::Free(strip);
    for (const char *pszName : {"obiL2", "obiL2f"}) {
        auto found = b.m_Pictures.find(pszName);
        if (found != b.m_Pictures.end()) {
            EventPack::Free(found->second);
            b.m_Pictures.erase(found);
        }
    }
}

// Her drink clip, strong or weak: its drawings come as it plays (StreamToast); a clip of the other kind is given back.
void LoadDrink(Battle &b, bool bStrong)
{
    if (b.m_Femme.m_bStrongDrink != bStrong) {
        glFinish();
        FreeList(b.m_FemmeDrawings.m_Drink);
    }
    b.m_Femme.m_bStrongDrink = bStrong;
}

void FreeResults(Battle &b)
{
    FreeList(b.m_FemmeDrawings.m_ResultStrong);
    FreeList(b.m_FemmeDrawings.m_ResultBack);
    FreeList(b.m_FemmeDrawings.m_ResultFront);
}

// The ends' pictures, in the memory the turn's drink and results used.
void LoadEnd(Battle &b)
{
    glFinish();
    FreeList(b.m_FemmeDrawings.m_Drink);
    bool bLost = b.m_Outcome == match::Outcome::FEMME_WINS;
    if (!bLost || match::Lives() > 0)  // (before CS_EVENT_020_00 her result loop goes on: Op::FEMME)
        FreeResults(b);
    FreeHands(b);
    Uint64 began = SDL_GetTicksNS();
    if (bLost && match::Lives() > 0) {
        LoadPictures(b.m_Pack, "fwinb", b.m_FemmeDrawings.m_WinB);  // CS_Battle_Lose plays Win.B: she laughs in a loop
    } else if (bLost) {
        LoadPictures(b.m_Pack, "fwinab", b.m_FemmeDrawings.m_WinBack);
        LoadPictures(b.m_Pack, "fwinaf", b.m_FemmeDrawings.m_WinFront);
    } else {
        // Her idle loop is not seen again before a restart (which reads it back); the haggard face is read when the
        // puke is over and given back (Op::FEMME): with all of them up at once the GPU's memory ran out (white drawings).
        FreeList(b.m_FemmeDrawings.m_Idle);
        b.m_Femme.m_Art = ArtFor(ArtLevel(), b.m_M.m_Femme.m_iIntoxication, false);
        if (EventVomit(b)) {  // Event_010_00 to _02: the first win's, PF_FAM_PUKE_A_02
            b.m_Femme.m_Art.m_pszPukeBack = "fpukcb";
            b.m_Femme.m_Art.m_pszPukeFront = "fpukcf";
            LoadPictures(b.m_Pack, b.m_Femme.m_Art.m_pszPukeBack, b.m_FemmeDrawings.m_PukeBack);
            LoadPictures(b.m_Pack, b.m_Femme.m_Art.m_pszPukeFront, b.m_FemmeDrawings.m_PukeFront);
        } else if (b.m_Script.m_pSteps == WIN_LAST || b.m_Script.m_pSteps == WIN_HELL || (b.m_Script.m_pSteps != FIRST_WIN && match::FemmeOverkill(b.m_M))) {
            b.m_Femme.m_Art.m_pszPukeBack = match::TableLevel() >= 4 || b.m_Script.m_pSteps == WIN_HELL ? "fpukx" : "fpuko";
            b.m_Femme.m_Art.m_pszPukeFront = nullptr;
        }
        // The first win shows two of its drawings as stills and then the run from its start: all of them are read. The later wins'
        // puke is read as it plays (StreamPuke, from the step that starts it).
        if (b.m_Script.m_pSteps == FIRST_WIN) {
            LoadPictures(b.m_Pack, "fpukeb", b.m_FemmeDrawings.m_PukeBack);
            LoadPictures(b.m_Pack, "fpukef", b.m_FemmeDrawings.m_PukeFront);
        }
    }
    std::printf("battle: the end's pictures read in %.2f s\n", static_cast<double>(SDL_GetTicksNS() - began) / 1e9);
}

// Her idle loop is not seen from the cheers to the end of the judgement (the toast's clips take its place): its drawings are given back
// meanwhile (0.5 MB), read ahead as the judgement ends, and put up again as she goes back to it.
void GiveBackIdle(Battle &b)
{
    if (b.m_FemmeDrawings.m_Idle.empty())
        return;
    glFinish();
    FreeList(b.m_FemmeDrawings.m_Idle);
    b.m_Femme.m_bIdleGivenBack = true;
}

// Her clips and phase for how drunk she is now, and the idle loop that goes with it.
void LoadIdle(Battle &b)
{
    b.m_Femme.m_Art = ArtFor(ArtLevel(), b.m_M.m_Femme.m_iIntoxication, false);
    b.m_Femme.m_iPhase = match::FemmePhase(b.m_M);
    b.m_Femme.m_bIdleGivenBack = false;
    if (!b.m_FemmeDrawings.m_Idle.empty() && std::strcmp(b.m_Femme.m_pszIdleName, b.m_Femme.m_Art.m_pszIdle) == 0)
        return;
    glFinish();
    FreeList(b.m_FemmeDrawings.m_Idle);
    LoadPictures(b.m_Pack, b.m_Femme.m_Art.m_pszIdle, b.m_FemmeDrawings.m_Idle);
    b.m_Femme.m_pszIdleName = b.m_Femme.m_Art.m_pszIdle;
}

void RestoreIdle(Battle &b, bool bNow)
{
    if (!b.m_Femme.m_bIdleGivenBack)
        return;
    if (bNow) {
        LoadIdle(b);
        return;
    }
    // (the loop for what she has drunk by now: it may be another one than before the toast)
    const char *pszIdle = ArtFor(ArtLevel(), b.m_M.m_Femme.m_iIntoxication, false).m_pszIdle;
    char szName[24];
    for (int i = 0; i < FindClip(pszIdle).pictures; i++) {
        std::snprintf(szName, sizeof szName, "%s%d", pszIdle, i);
        if (!b.m_Pack.Ready(szName))
            b.m_Pack.Prefetch(szName);
    }
}

const char *DrinkClip(const Battle &b) { return b.m_Results.m_iFemmeGain >= 4 ? b.m_Femme.m_Art.m_pszDrinkStrong : b.m_Femme.m_Art.m_pszDrinkWeak; }
float ClipSeconds(const char *pszPrefix)
{
    const Clip &clip = FindClip(pszPrefix);
    return static_cast<float>(clip.frames) / static_cast<float>(clip.fps);
}
// The drink starts 2.375 s into the toast; the sealed win's cheers are longer, and are played out.
float DrinkAt(const Battle &b) { return b.m_Win.m_bSealed ? std::max(DRINK_AT, CHEERS_AT + ClipSeconds(b.m_Femme.m_Art.m_pszCheer)) : DRINK_AT; }
// From the end of her drink clip to the results: its last picture is held, but not after Pukey Kiss's film (GA_MainGameState_Cheer).
float ResultDelay(const Battle &b) { return RESULT_DELAY + (b.m_M.m_bKiss ? 0 : DRINK_HOLD); }
bool StrongResult(const Battle &b) { return b.m_Results.m_iFemmeGain >= 4 || b.m_Results.m_iPlayerGain >= 4 || b.m_Win.m_bSealed; }

// The toast's clips (her and the player's cheers, the drink, the results) from the CHEER phase's clock t (below 0 in BOTH, before
// it): each one's drawings are held from shortly before they show to their last showing. bPrime: what is due soon is read at once.
void StreamToast(Battle &b, float t, bool bPrime)
{
    const EventPack &mine = b.m_Pack;
    bool bStrong = b.m_Results.m_iFemmeGain >= 4;
    const char *pszDrinkClip = DrinkClip(b);
    float flDrinkAt = DrinkAt(b), flDrinkEnd = flDrinkAt + ClipSeconds(pszDrinkClip);
    float flSwitchAt = b.m_bBarDrink ? flDrinkEnd + 0.6f : flDrinkEnd + ResultDelay(b);  // the results take the drink's place
    if (t >= CHEERS_AT && t < flSwitchAt)
        GiveBackIdle(b);
    if (t < flSwitchAt) {
        LoadDrink(b, bStrong);
        const Clip &drink = FindClip(pszDrinkClip);
        const Clip &cheers = FindClip(b.m_Femme.m_Art.m_pszCheer);
        if (t < flDrinkAt) {  // (her cheers and the raised hand are not seen once the drink begins)
            StreamClip(&cheers == &CHEER_CLIP ? b.m_Events : mine, b.m_Femme.m_Art.m_pszCheer, b.m_FemmeDrawings.m_Cheer, cheers.pictures, cheers.frames, static_cast<float>(cheers.fps),
                       [&](int iFrame) { return ClipShows(cheers, iFrame); }, t - CHEERS_AT, bPrime);
            StreamClip(b.m_Events, "pcheer", b.m_HandDrawings.m_Cheer, 7, 24, 24, [](int iFrame) { return PLAYER_CHEER_SLICES[iFrame]; }, t - CHEERS_AT - 1 / 24.0f, bPrime);
        } else if (!b.m_FemmeDrawings.m_Cheer.empty() || !b.m_HandDrawings.m_Cheer.empty()) {
            FreeList(b.m_FemmeDrawings.m_Cheer);
            FreeList(b.m_HandDrawings.m_Cheer);
        }
        StreamClip(mine, pszDrinkClip, b.m_FemmeDrawings.m_Drink, drink.pictures, drink.frames, static_cast<float>(drink.fps),
                   [&](int iFrame) { return ClipShows(drink, iFrame); }, t - flDrinkAt, bPrime);
        StreamClip(b.m_Events, "pdrink", b.m_HandDrawings.m_Drink, 12, 35, 24, [](int iFrame) { return PLAYER_DRINK_SLICES[iFrame]; }, t - flDrinkAt - 1 / 24.0f, bPrime);
    }
    if (!b.m_bBarDrink && b.m_M.m_bKiss && b.m_Kiss.m_Step != KissStep::DONE)
        return;  // Pukey Kiss's film comes first, over the scene: the results are read once it is over (0.8 MB more room for it)
    if (StrongResult(b)) {
        const Clip &result = FindClip(b.m_Femme.m_Art.m_pszResultStrong);
        StreamClip(mine, b.m_Femme.m_Art.m_pszResultStrong, b.m_FemmeDrawings.m_ResultStrong, result.pictures, result.frames, static_cast<float>(result.fps),
                   [&](int iFrame) { return ClipShows(result, iFrame); }, t - flSwitchAt, bPrime, result.loop);
    } else {
        const Clip &back = FindClip(b.m_Femme.m_Art.m_pszResultBack), &front = FindClip(b.m_Femme.m_Art.m_pszResultFront);
        StreamClip(mine, b.m_Femme.m_Art.m_pszResultBack, b.m_FemmeDrawings.m_ResultBack, back.pictures, back.frames, static_cast<float>(back.fps),
                   [&](int iFrame) { return ClipShows(back, iFrame); }, t - flSwitchAt, bPrime, back.loop);
        StreamClip(mine, b.m_Femme.m_Art.m_pszResultFront, b.m_FemmeDrawings.m_ResultFront, front.pictures, front.frames, static_cast<float>(front.fps),
                   [&](int iFrame) { return ClipShows(front, iFrame); }, t - flSwitchAt, bPrime, front.loop);
    }
}

// Her puke clip (a later win's, or the draw's) as it plays, its back and front drawings.
void StreamPuke(Battle &b, bool bPrime)
{
    float flSince = b.m_flClock - b.m_Femme.m_flClipStartedAt;
    const Clip &back = FindClip(b.m_Femme.m_Art.m_pszPukeBack);
    StreamClip(b.m_Pack, b.m_Femme.m_Art.m_pszPukeBack, b.m_FemmeDrawings.m_PukeBack, back.pictures, back.frames, static_cast<float>(back.fps),
               [&](int iFrame) { return ClipShows(back, iFrame); }, flSince, bPrime);
    if (b.m_Femme.m_Art.m_pszPukeFront == nullptr)
        return;
    const Clip &front = FindClip(b.m_Femme.m_Art.m_pszPukeFront);
    StreamClip(b.m_Pack, b.m_Femme.m_Art.m_pszPukeFront, b.m_FemmeDrawings.m_PukeFront, front.pictures, front.frames, static_cast<float>(front.fps),
               [&](int iFrame) { return ClipShows(front, iFrame); }, flSince, bPrime);
}

// Her drink held on the drawing its clip ends on (not the list's last one: the clip goes back to an earlier drawing).
void HoldDrink(Battle &b)
{
    const Clip &clip = FindClip(DrinkClip(b));
    size_t nShown = static_cast<size_t>(std::max(0, ClipShows(clip, clip.frames - 1)));
    glFinish();
    for (size_t i = 0; i < b.m_FemmeDrawings.m_Drink.size(); i++)
        if (i != nShown)
            EventPack::Free(b.m_FemmeDrawings.m_Drink[i]);
    b.m_Femme.m_Still = clip.frames - 1;
}

// DA_GameLevel_01 to _05's BattleBGMByAlcohol: the level's -1, -2 and -4 stems from two thresholds of alcohol (the higher
// of the two: which drinker picks it was not found).
void UpdateMusic(Battle &b)
{
    if (b.m_Music.m_bStopped)
        return;
    int iAlcohol = std::max(b.m_M.m_Player.m_iIntoxication, b.m_M.m_Femme.m_iIntoxication);
    const char *pszName = story::BattleMusic(match::Level(), iAlcohol);
    if (b.m_Music.m_Name != pszName) {
        b.m_Music.m_Name = pszName;
        audio::PlayMusic(pszName, 1.0f, 1.0f, true, true);
    }
}

float MoteRandom(Battle &b)
{
    b.m_Motes.m_u32Random = b.m_Motes.m_u32Random * 1664525u + 1013904223u;
    return static_cast<float>(b.m_Motes.m_u32Random >> 8) / 16777216.0f;
}

void SpawnMote(Battle &b, bool bTrail, float x, float y, float z)
{
    Mote *pSlot = nullptr;
    for (Mote &mote : b.m_Motes.m_aSlots)
        if (mote.m_flLife < 0) {
            pSlot = &mote;
            break;
        }
    if (pSlot == nullptr)
        return;
    Mote &m = *pSlot;
    m = Mote{};
    m.m_bTrail = bTrail;
    m.m_flBorn = b.m_flClock;
    float flSpread = bTrail ? 0.0f : 0.35f;
    m.m_flX = x + (MoteRandom(b) - 0.5f) * 2 * flSpread;
    m.m_flY = y + (MoteRandom(b) - 0.5f) * flSpread;
    m.m_flZ = z + (MoteRandom(b) - 0.5f) * 2 * flSpread;
    float flSpeed = bTrail ? 0.02f : 0.08f;
    m.m_flVx = (MoteRandom(b) - 0.5f) * 2 * flSpeed;
    m.m_flVy = (MoteRandom(b) - 0.5f) * 2 * flSpeed + (bTrail ? 0.0f : 0.08f);
    m.m_flVz = (MoteRandom(b) - 0.5f) * 2 * flSpeed;
    m.m_flLife = bTrail ? 1.0f + 2.0f * MoteRandom(b) : 2.0f + 3.0f * MoteRandom(b);
    // Sizes in metres: 2 to 5 cm (trail 1 to 3), times 2.5 for the bloom round each the PC draws.
    m.m_flSize = (bTrail ? 0.01f + 0.02f * MoteRandom(b) : 0.02f + 0.03f * MoteRandom(b)) * 2.5f;
}

void UpdateMotes(Battle &b, float flSeconds)
{
    const float *pflAt = MOTE_PLACES[b.m_Motes.m_iPlace];
    if (b.m_Motes.m_bSpawning && b.m_flClock >= b.m_Motes.m_flFrom) {
        b.m_Motes.m_flDue += flSeconds * 10.0f;
        while (b.m_Motes.m_flDue >= 1.0f) {
            b.m_Motes.m_flDue -= 1.0f;
            SpawnMote(b, false, pflAt[0], pflAt[1], pflAt[2]);
        }
    }
    float flDrag = std::max(0.0f, 1.0f - 0.8f * flSeconds);
    for (Mote &m : b.m_Motes.m_aSlots) {
        if (m.m_flLife < 0)
            continue;
        if (b.m_flClock - m.m_flBorn > m.m_flLife) {
            m.m_flLife = -1;
            continue;
        }
        if (!m.m_bTrail) {
            // VortexForce round the up axis through the emitter, a little lift, Drag.
            float flDx = m.m_flX - pflAt[0], flDz = m.m_flZ - pflAt[2];
            m.m_flVx += -flDz * 0.6f * flSeconds;
            m.m_flVz += flDx * 0.6f * flSeconds;
            m.m_flVy += 0.12f * flSeconds;  // terminal rise about 15 cm/s through the drag
            m.m_flVx *= flDrag;
            m.m_flVy *= flDrag;
            m.m_flVz *= flDrag;
            if (MoteRandom(b) < 3.0f * flSeconds)
                SpawnMote(b, true, m.m_flX, m.m_flY, m.m_flZ);
        } else {
            // CurlNoiseForce: a wander.
            m.m_flVx += (MoteRandom(b) - 0.5f) * 0.2f * flSeconds;
            m.m_flVy += (MoteRandom(b) - 0.5f) * 0.2f * flSeconds;
            m.m_flVz += (MoteRandom(b) - 0.5f) * 0.2f * flSeconds;
        }
        m.m_flX += m.m_flVx * flSeconds;
        m.m_flY += m.m_flVy * flSeconds;
        m.m_flZ += m.m_flVz * flSeconds;
    }
}

void Go(Battle &b, Phase phase)
{
    b.m_Phase = phase;
    b.m_flT = 0;
    b.m_flPrevious = NOT_BEGUN;
    b.m_bFresh = true;
}

// The phase's first frame.
bool Begins(const Battle &b) { return b.m_flPrevious < 0; }
bool At(const Battle &b, float flWhen) { return b.m_flPrevious < flWhen && b.m_flT >= flWhen; }

void StartMatch(Battle &b)
{
    match::Start(b.m_M, b.m_M.m_iRound, b.m_u32Seed++);
    match::ApplySouls(b.m_M, b.m_Swallowed.m_Ids.data(), b.m_Swallowed.m_iCount);  // the souls swallowed before this round (kept through a draw's restart: the same round)
    for (BoardSide &side : b.m_Board.m_aSides) {
        side.m_flFillFrom = side.m_flFillTo = 0;
        side.m_flFillAt = LONG_AGO;
        side.m_iScore = side.m_iScoreTo = 0;
    }
    for (GlassView &glass : b.m_aGlasses)
        glass.m_Mode = GlassMode::HIDDEN;
    b.m_Picking.m_Leftover.reset();
#ifdef RULE_TEST
    b.m_M.m_iFemmeGlasses = RULE_GAUGE;  // the test build for the rules: her gauge full (3), she suggests at once (2: after the first turn)
    b.m_Rule.m_iChanges = 0;
    if (RULE_FEMME > 0) {  // she starts drunk (the rules that look at her intoxication)
        b.m_M.m_Femme.m_iIntoxication = std::min(RULE_FEMME, b.m_M.m_Femme.m_iMax - 1);
        JumpFill(b, 0);
    }
#endif
#ifdef CARD_TEST
    // The test build for the cards (make CARD_TEST=<card 1 to 10> [CARD_RANK=0 to 3]): every soul's unlocks and ranks, the card
    // in hand twice and enough drunk to use it (the draw then goes over the limit).
    souls::UnlockAll(CARD_RANK_VALUE);
    for (int i = 0; i < 2; i++)
        match::AddTrick(b.m_M, static_cast<match::Trick>(CARD_TEST - 1));
    match::AddTrick(b.m_M, match::Trick::CHECK);
    constexpr auto TESTED = static_cast<match::Trick>(CARD_TEST - 1);
    b.m_M.m_Player.m_iIntoxication = 1000;  // (so that the card has its highest rank)
    if (TESTED != match::Trick::PUKEY_KISS)  // (a high rank asks for more than a beginner holds; the kiss asks for a distance from the maximum)
        b.m_M.m_Player.m_iMax = std::max(b.m_M.m_Player.m_iMax, std::max(1, match::TrickRequired(b.m_M, TESTED)) + 8);
    b.m_M.m_Player.m_iIntoxication = std::max(1, match::TrickRequired(b.m_M, TESTED));
#ifdef CARD_DRUNK
    b.m_M.m_Player.m_iIntoxication = CARD_DRUNK;
#endif
    JumpFill(b, 1);
#endif
#ifdef TRICK_TEST
    // The test build for the cards: all three in hand and enough drunk to use them (the draw then goes over the limit).
    match::AddTrick(b.m_M, match::Trick::DOUBLE_FIST);
    match::AddTrick(b.m_M, match::Trick::COOL_OFF);
    match::AddTrick(b.m_M, match::Trick::CHECK);
    b.m_M.m_Player.m_iIntoxication = 3;
    JumpFill(b, 1);
#endif
    b.m_Motes.m_bSpawning = false;
    for (Mote &mote : b.m_Motes.m_aSlots)
        mote.m_flLife = -1;
#ifdef FEMME_TEST
    // The test build for her drawings (make FEMME_TEST=<her intoxication> [RULE_LEVEL=n] [FEMME_LAST=yes]).
    b.m_M.m_Femme.m_iIntoxication = std::min(FEMME_TEST, b.m_M.m_Femme.m_iMax - 1);
    JumpFill(b, 0);
#endif
    b.m_Win.m_bSealed = false;
    LoadIdle(b);
    SetFemme(b, FemmeClip::IDLE);
    ShowBoard(b, 1);
    FadeTo(b, 1, 0);
    Go(b, Phase::START);
}

void HandsUp(Battle &b)
{
    b.m_Hands.m_bUp = true;
    b.m_Hands.m_flUpAt = b.m_flClock;
    b.m_Hands.m_OutAt.reset();
    b.m_Hands.m_Chosen.reset();
    b.m_Hands.m_iFocused = ACCEPT_HAND;
    b.m_Hands.m_aRise[0] = 0;
    b.m_Hands.m_aRise[1] = 1;
    b.m_Hands.m_iChangeCost = match::ChangeCost(b.m_M);
}

void ShowBottles(Battle &b)
{
    b.m_Shelf.m_Bottles = b.m_M.m_Bottles;
    b.m_Shelf.m_flSide = 0;
    for (match::Drink bottle : b.m_M.m_Bottles)
        LoadBottlePicture(b, bottle);  // the special ones are read when they are first dealt
    MoveShelf(b, 1);
    b.m_Bonus = match::DeckBonus(b.m_M);
    b.m_Bonus.m_iCoins = match::Gained(b.m_M, b.m_Bonus.m_iCoins);  // shown as paid (doubled under the Miser's Soul)
    b.m_BonusPanel.Show(b.m_flClock);
}

void StartScript(Battle &b, const Step *pScript, int iLength)
{
    b.m_Script.m_pSteps = pScript;
    b.m_Script.m_iLength = iLength;
    b.m_Script.m_iIndex = 0;
    b.m_Script.m_bStepStarted = false;
    Go(b, Phase::SCRIPT);
}

void UpdateLine(Battle &b, float flSeconds)
{
    if (b.m_Line.m_Key.empty())
        return;
    int iLength = CountCharacters(Text(b.m_Ui, b.m_Line.m_Key.c_str()));
    b.m_Line.m_flTyped = std::min(static_cast<float>(iLength), b.m_Line.m_flTyped + flSeconds * settings::CharactersPerSecond());
    if (b.m_Line.m_bEndsWithVoice && !b.m_Line.m_OutAt && b.m_Line.m_flTyped >= static_cast<float>(iLength) && !audio::SoundPlaying(b.m_Line.m_Key.c_str()))
        b.m_Line.m_OutAt = b.m_flClock;
    if (b.m_Line.m_OutAt && b.m_flClock - *b.m_Line.m_OutAt > LINE_FADE)
        b.m_Line.m_Key.clear();
}

// Whether the left hand (Change) can be pressed: the bottles' change, or the suggested rule's, is paid from the coins.
bool HandChangeable(const Battle &b)
{
    return b.m_Phase == Phase::RULE ? match::CanPayRule(b.m_M, b.m_Rule.m_Suggestion) : match::CanChange(b.m_M);
}

void UpdateHands(Battle &b, const BattleInput &in, float flSeconds)
{
    if (!b.m_Hands.m_bUp)
        return;
    for (int iSide = 0; iSide < 2; iSide++) {
        bool bUp = b.m_Hands.m_Chosen.value_or(b.m_Hands.m_iFocused) == iSide;
        b.m_Hands.m_aRise[iSide] = std::clamp(b.m_Hands.m_aRise[iSide] + (bUp ? 1 : -1) * flSeconds / HAND_RISE, 0.0f, 1.0f);
    }
    if (b.m_Hands.m_OutAt) {
        if (b.m_flClock - *b.m_Hands.m_OutAt >= HANDS_OUT)
            b.m_Hands.m_bUp = false;
        return;
    }
    float flSince = b.m_flClock - b.m_Hands.m_flChosenAt;
    if (!b.m_Hands.m_Chosen) {
        if (b.m_flClock - b.m_Hands.m_flUpAt < HANDS_READY || b.m_Shelf.m_NewBottlesAt)
            return;
        if ((in.m_bLeft || in.m_bRight) && b.m_Hands.m_iFocused != (in.m_bRight ? ACCEPT_HAND : CHANGE_HAND)) {
            b.m_Hands.m_iFocused = in.m_bRight ? ACCEPT_HAND : CHANGE_HAND;
            audio::PlaySound("FocusHand");
        }
        if (in.m_bA) {
            if (b.m_Hands.m_iFocused == CHANGE_HAND && !HandChangeable(b))
                return;  // the left hand is disabled when the coins do not cover the cost
            b.m_Hands.m_Chosen = b.m_Hands.m_iFocused;
            b.m_Hands.m_flChosenAt = b.m_flClock;
            b.m_Hands.m_bSecondClick = false;
            audio::PlaySound("ClickHand");
            if (b.m_Hands.m_Chosen == CHANGE_HAND && b.m_Phase == Phase::RULE) {
                // Change a rule: UpdateRule pays and draws the next.
            } else if (b.m_Hands.m_Chosen == CHANGE_HAND) {
                // Change: pay, the shelf up and the panel out at once, the new bottles 0.5 s later.
                match::Change(b.m_M);
                b.m_Hands.m_iChangeCost = match::ChangeCost(b.m_M);
                MoveShelf(b, 0);
                b.m_BonusPanel.Hide(b.m_flClock);
                b.m_Shelf.m_NewBottlesAt = b.m_flClock + RESHOW;
            }
        }
        return;
    }
    if (!b.m_Hands.m_bSecondClick && flSince >= (b.m_Hands.m_Chosen == CHANGE_HAND ? 0.25f : 0.3f)) {
        b.m_Hands.m_bSecondClick = true;
        audio::PlaySound(b.m_Hands.m_Chosen == CHANGE_HAND ? "ClickLeftHand2" : "ClickRightHand2");
    }
    if (b.m_Hands.m_Chosen == CHANGE_HAND && flSince >= CHANGE_DONE)
        b.m_Hands.m_Chosen.reset();
}

bool Picked(const Battle &b) { return b.m_Picking.m_flPickedAt >= b.m_Picking.m_flShuffledAt; }

// Whether the glass can be focused now: not one already taken; for Check, not one already showing its number.
bool GlassChoosable(const Battle &b, int i)
{
    if (b.m_aGlasses[i].m_Mode != GlassMode::START)
        return false;
    return b.m_Phase != Phase::CHECK || b.m_Cards.m_Used != match::Trick::CHECK || !b.m_aGlasses[i].m_bOpen;
}

void UpdateGlassFocus(Battle &b, const BattleInput &in)
{
    int iBefore = b.m_Picking.m_iFocused;
    if (!GlassChoosable(b, b.m_Picking.m_iFocused))
        for (int i = 0; i < 3; i++)
            if (GlassChoosable(b, i)) {
                b.m_Picking.m_iFocused = i;
                break;
            }
    int iStep = in.m_bLeft ? -1 : in.m_bRight ? 1 : 0;
    for (int i = b.m_Picking.m_iFocused + iStep; iStep != 0 && i >= 0 && i < 3; i += iStep)
        if (GlassChoosable(b, i)) {
            b.m_Picking.m_iFocused = i;
            break;
        }
    if (b.m_Picking.m_iFocused != iBefore)
        audio::PlaySound("FocusGlass");
}

// GlassPlacementHandler.Shuffle's end: the drinks in their new places.
void PlaceDrinks(Battle &b)
{
    audio::PlaySound("PutGlass");
    for (int i = 0; i < 3; i++) {
        b.m_aGlasses[i].m_Drink = b.m_M.m_Glasses[i];
        b.m_aGlasses[i].m_iValue = match::GlassValue(b.m_M, i);
    }
    b.m_Picking.m_bPlaced = true;
}

// SelectGlassPlayer: the camera down to the glasses, the vignette, the plate, her line.
void OpenPick(Battle &b)
{
    // TrickOveruse (CS_Battle_Glass_Wait_Select): the card a third time in a match, a scene that main plays (story.cpp).
    if (b.m_M.m_iCoolOffs >= 3) {
        b.m_End = BattleEnd::SELF_POLLUTION;
        return;
    }
    if (b.m_M.m_bBreakthrough) {
        // Breakthrough (tag Drink.Skip.Player until the turn's end): the player gets no glass; straight to Femme's pick.
        LookDownTo(b, 0, 0.2f);
        SetVignette(b, 0, 0.3f);
        Go(b, Phase::FEMME_PICK);
        return;
    }
    if (!b.m_HandDrawings.m_Wait.empty())
        FreeHands(b);  // the trick hand has gone: its drawings are not wanted again until the draw (read ahead from the turn's end)
    LookDownTo(b, 1, 0.5f);
    MovePose(b, SEAT_POSE);
    SetVignette(b, 0.7f, 0.5f);
    b.m_Picking.m_ChoosingSince = b.m_flClock;  // Bacchus.MainGame.State.PlayerSelectGlass: the glasses' labels follow
    b.m_Plate.Show(b.m_flClock);
    b.m_Picking.m_iFocused = 1;
    // Turn 1: "the first drink of the round"; later a random one of 010 to 050.
    char szKey[40];
    std::snprintf(szKey, sizeof(szKey), "BATTLE_B-CHOICE_PHASE000_0%d0", b.m_M.m_iTurn == 1 ? 0 : 1 + match::Below(b.m_M, 5));
    Say(b, szKey);
    bool bLate = b.m_Picking.m_bPlaced;
    Go(b, Phase::PICK);
    if (bLate && b.m_bAutoPlay)
        b.m_AutoPressAt = b.m_flClock + 1.5f;
}

// The hand up: focus on the first card.
void ShowTrickHand(Battle &b)
{
    LoadHands(b, false);  // "Pick a Shot" is the right hand
    b.m_Cards.m_Hand.Show(b.m_flClock);
    b.m_Cards.m_flDealtAt = b.m_flClock;
    b.m_Cards.m_iFocused = 0;
    b.m_Cards.m_flFocusedAt = b.m_flClock;
    b.m_Cards.m_bInUse = false;
    audio::PlaySound("OpenInfoPanel");
    if (b.m_bAutoPlay)
        b.m_AutoPressAt = b.m_flClock + 2.0f;
}

// The line she says when a card is played (BATTLE_TRICK_<name>_0<rank>0).
std::string TrickLine(const match::Match &m, match::Trick trick)
{
    static const char *const NAMES[match::CARD_KINDS] = {"CHECK", "TWOHAND", "COOLDOWN", "DEMONBLESSING", "MADNESSBELL",
                                                         "BREAKTHROUGH", "DOPING", "HEAVENHELL", "PUKEYKISS", "RESETSHOT"};
    char szKey[48];
    std::snprintf(szKey, sizeof(szKey), "BATTLE_TRICK_%s_0%d0", NAMES[static_cast<int>(trick)], match::TrickRank(m, trick));
    return szKey;
}

// CS_Battle_Trick_Wait_Select's line by her phase (0 to 1: PHASE000, to 3: PHASE020, 4: PHASE040).
void SayTrickWait(Battle &b)
{
    int iPhase = b.m_Femme.m_iPhase;
    char szKey[48];
    std::snprintf(szKey, sizeof(szKey), "BATTLE_D-TRICK_PHASE0%d0_0%d0", iPhase <= 1 ? 0 : iPhase <= 3 ? 2 : 4, match::Below(b.m_M, 4));
    Say(b, szKey);
}

// After a card's effect: the hand again while a card can be used (not after a card that goes straight to the pick:
// bForceMoveToSelectGlass), else the pick. Coming back runs CS_Battle_Trick_Wait_Select again (Setup Card UI): the vignette
// and a new line.
void AfterTrick(Battle &b, bool bForceMove = false)
{
    b.m_Cards.m_bInUse = false;
    if (!bForceMove && !b.m_M.m_bDoubleFist && match::AnyTrickUsable(b.m_M)) {
        SetVignette(b, 0.7f, 0.5f);
        SayTrickWait(b);
        ShowTrickHand(b);
    } else {
        b.m_Cards.m_Hand = {};
        OpenPick(b);
    }
}

// A glass is picked for the card in use (Check's flame, the Blessing, the Breakthrough, Heaven or Hell): the plate "Choose"
// and the glasses' focus (Phase::CHECK).
void StartSelect(Battle &b)
{
    b.m_Picking.m_ChoosingSince = b.m_flClock;
    b.m_Picking.m_flPickedAt = LONG_AGO;
    b.m_Plate.Show(b.m_flClock);
    b.m_Effect.m_Glass.reset();
    b.m_Effect.m_OtherGlass.reset();
    Go(b, Phase::CHECK);
    if (b.m_bAutoPlay)
        b.m_AutoPressAt = b.m_flClock + 1.5f;
}

// WB_MainGame_RunSkill: the card's clip asked for; it opens a step a frame, the screen goes black, then it plays.
void AskFilm(Battle &b, match::Trick trick, float flLead)
{
    skill::Close(b.m_Film.m_Clip);
    b.m_Film.m_pCard = &CARD_FILMS[static_cast<int>(trick)];
    b.m_Film.m_flAskedAt = b.m_flClock + flLead;
    b.m_Film.m_BlackAt.reset();
    b.m_Film.m_StartedAt.reset();
    b.m_Film.m_OverAt.reset();
}

bool FilmPlaying(const Battle &b) { return b.m_Film.m_pCard != nullptr && b.m_Film.m_StartedAt && !b.m_Film.m_OverAt; }

// Once a frame while a clip is waited for: true when it is over, skipped (A or B), or did not open.
bool FilmOver(Battle &b, const BattleInput &in)
{
    if (b.m_Film.m_pCard == nullptr || b.m_Film.m_OverAt)
        return true;
    if (!b.m_Film.m_StartedAt) {
        skill::Prepare(b.m_Film.m_Clip, b.m_Film.m_pCard->m_pszName);
        if (b.m_Film.m_Clip.m_bFailed) {
            audio::PlaySound(b.m_Film.m_pCard->m_pszSound);
            skill::Close(b.m_Film.m_Clip);
            b.m_Film.m_OverAt = b.m_flClock;
            return true;
        }
        if (!b.m_Film.m_BlackAt && skill::Ready(b.m_Film.m_Clip) && b.m_flClock >= b.m_Film.m_flAskedAt)
            b.m_Film.m_BlackAt = b.m_flClock;
        if (b.m_Film.m_BlackAt && b.m_flClock - *b.m_Film.m_BlackAt >= FILM_OUT) {
            b.m_Film.m_StartedAt = b.m_flClock;
            skill::Start(b.m_Film.m_Clip);
            audio::PlaySound(b.m_Film.m_pCard->m_pszSound);
        }
        return false;
    }
    bool bSkip = (in.m_bA || in.m_bB) && b.m_flClock - *b.m_Film.m_StartedAt > 0.3f;
    if (bSkip)
        audio::StopSound(b.m_Film.m_pCard->m_pszSound);
    if (!skill::Advance(b.m_Film.m_Clip) && !bSkip)
        return false;
    skill::Close(b.m_Film.m_Clip);
    b.m_Film.m_OverAt = b.m_flClock;
    return true;
}

// How black the screen is around a clip (its own first half second is skill::Draw's).
float FilmBlack(const Battle &b)
{
    if (b.m_Film.m_pCard == nullptr || !b.m_Film.m_BlackAt)
        return 0;
    if (b.m_Film.m_OverAt)
        return b.m_Film.m_pCard->m_bCut ? 0 : 1 - std::clamp((b.m_flClock - *b.m_Film.m_OverAt) / FILM_IN, 0.0f, 1.0f);
    if (b.m_Film.m_StartedAt)
        return b.m_Film.m_pCard->m_bCut ? 0 : std::clamp((b.m_flClock - *b.m_Film.m_StartedAt - b.m_Film.m_pCard->m_flSeconds) / FILM_OUT + 1, 0.0f, 1.0f);
    return std::clamp((b.m_flClock - *b.m_Film.m_BlackAt) / FILM_OUT, 0.0f, 1.0f);
}

// Her line on the card is over (the effect's script waits for it).
bool CardLineOver(const Battle &b) { return b.m_Cards.m_bApplied && b.m_flClock - b.m_Line.m_flStartedAt > 0.5f && b.m_Line.m_Key.empty(); }

// The drawings of what the card in use does to its glass, read before its clip opens.
void LoadEffect(Battle &b, match::Trick card)
{
    auto use = [&b](const char *pszPrefix, const int8_t *pi8Frames, size_t nCount) {
        FreeList(b.m_Effect.m_Drawings);
        LoadPictures(b.m_CardPack, pszPrefix, b.m_Effect.m_Drawings);
        b.m_Effect.m_pi8Frames = pi8Frames;
        b.m_Effect.m_iFrameCount = static_cast<int>(nCount);
    };
    if (card == match::Trick::CHECK && b.m_Effect.m_Fire.empty())
        LoadPictures(b.m_Pack, "fire", b.m_Effect.m_Fire);
    if (card == match::Trick::DEMON_BLESSING)
        use("thunder", THUNDER_FRAMES, std::size(THUNDER_FRAMES));
    if (card == match::Trick::BREAKTHROUGH)
        use("hammer", HAMMER_FRAMES, std::size(HAMMER_FRAMES));
    if (card == match::Trick::HEAVEN_HELL) {
        use("smoke", SMOKE_FRAMES, std::size(SMOKE_FRAMES));
        LoadPictures(b.m_CardPack, "coin", b.m_Effect.m_Coin.m_Drawings);
        b.m_CardPack.Load("coinA", b.m_Effect.m_Coin.m_aFaces[0]);
        b.m_CardPack.Load("coinB", b.m_Effect.m_Coin.m_aFaces[1]);
    }
    if (card == match::Trick::BELL && b.m_Effect.m_Swirl.m_Picture.m_Texture == 0)
        b.m_CardPack.Load("swirl", b.m_Effect.m_Swirl.m_Picture);
}

void FreeEffect(Battle &b)
{
    glFinish();
    FreeList(b.m_Effect.m_Fire);
    FreeList(b.m_Effect.m_Drawings);
    FreeList(b.m_Effect.m_Coin.m_Drawings);
    EventPack::Free(b.m_Effect.m_Coin.m_aFaces[0]);
    EventPack::Free(b.m_Effect.m_Coin.m_aFaces[1]);
    b.m_Effect.m_StartedAt.reset();
    b.m_Effect.m_DrawingsAt.reset();
    b.m_Effect.m_Coin.m_SpunAt.reset();
    b.m_Effect.m_Coin.m_StoppedAt.reset();
}

// GA_MainGameState_SelectTrickCard: her line, the hand, a card used (or "Pick a Shot").
void UpdateTrick(Battle &b, const BattleInput &in)
{
    if (Begins(b)) {
        b.m_flPrevious = 0;
        MovePose(b, SEAT_POSE);
        SetVignette(b, 0.7f, 0.5f);
    }
    if (!b.m_Picking.m_bPlaced && b.m_flClock - b.m_Picking.m_flShuffledAt >= SHUFFLE_LENGTH)
        PlaceDrinks(b);
    if (At(b, TRICK_HAND_AT))
        ShowTrickHand(b);
    if (At(b, TRICK_LINE_AT)) {
        // CS_Battle_Trick_Wait_Select: a line by her phase (0 to 1: PHASE000, to 3: PHASE020).
        SayTrickWait(b);
    }
    if (b.m_Cards.m_bInUse) {
        float u = b.m_flClock - b.m_Cards.m_flUsedAt;
        match::Trick trick = b.m_Cards.m_Used;
        // The cards that pick no glass: the clip at once, then the effect with her line, and on when she has said it.
        bool bNow = false;  // the frame its effect happens
        bool bClip = trick == match::Trick::DOUBLE_FIST || trick == match::Trick::COOL_OFF || trick == match::Trick::BELL ||
                    trick == match::Trick::DOPING || trick == match::Trick::RESET_SHOT;
        if (bClip) {
            if (!FilmOver(b, in))
                return;
            bNow = !b.m_Cards.m_bApplied;
            if (bNow) {
                Say(b, TrickLine(b.m_M, trick));
                b.m_Cards.m_bApplied = true;
            } else if (!CardLineOver(b)) {
                return;
            }
        }
        switch (trick) {
        case match::Trick::CHECK:
        case match::Trick::DEMON_BLESSING:
        case match::Trick::BREAKTHROUGH:
        case match::Trick::HEAVEN_HELL:
            if (u >= CARD_USE + 0.6f)
                StartSelect(b);  // their glass pick, then the effect (UpdateCheck)
            break;
        case match::Trick::DOUBLE_FIST:
            if (!bNow) {
                match::UseDoubleFist(b.m_M);  // bForceMoveToSelectGlass: straight to the pick
                AfterTrick(b, true);
            }
            break;
        case match::Trick::COOL_OFF:
            if (bNow) {
                match::CoolOff(b.m_M);  // bActivateAfterSkillMovie
                SetFill(b, 1, b.m_M.m_Player);
            } else {
                AfterTrick(b);
            }
            break;
        case match::Trick::BELL:
            // The swirl over the screen for as long as her line lasts.
            if (bNow) {
                match::UseBell(b.m_M);
                audio::PlaySound("Trick_MadnessBell_Fail");
                b.m_Effect.m_Swirl.m_Panel.Show(b.m_flClock);
            } else {
                b.m_Effect.m_Swirl.m_Panel.Hide(b.m_flClock);
                AfterTrick(b, true);
            }
            break;
        case match::Trick::DOPING:
            if (bNow)
                match::UseDoping(b.m_M);
            else
                AfterTrick(b);
            break;
        case match::Trick::PUKEY_KISS:
            // No movie now: the kiss is after the cheer (CS_Battle_Trick_PukeyKiss_AfterCheer); the card only goes to the pick.
            if (u >= CARD_USE + 0.3f) {
                match::UseKiss(b.m_M);
                AfterTrick(b, true);
            }
            break;
        case match::Trick::RESET_SHOT:
            if (bNow)
                match::UseResetShot(b.m_M, -1);
            else
                AfterTrick(b);
            break;
        default:
            AfterTrick(b);
            break;
        }
        return;
    }
    if (!b.m_Cards.m_Hand.HasShown() || b.m_flClock - b.m_Cards.m_Hand.m_flShownAt < CARD_IN + 0.1f)
        return;
    if (b.m_Cards.m_flPickShotAt >= b.m_Cards.m_Hand.m_flShownAt) {
        if (b.m_flClock - b.m_Cards.m_flPickShotAt >= HAND_FADE) {
            b.m_Cards.m_Hand = {};
            OpenPick(b);
        }
        return;
    }
    BattleInput use = in;
    if (b.m_bAutoPlay) {
        // Unattended: the first card that can be used, else Pick a Shot.
        int iWanted = b.m_M.m_iHandCount;
        for (int i = 0; i < b.m_M.m_iHandCount; i++)
            if (match::CanUseTrick(b.m_M, b.m_M.m_Hand[static_cast<size_t>(i)])) {
                iWanted = i;
                break;
            }
        if (b.m_Cards.m_iFocused != iWanted && b.m_flClock - b.m_Cards.m_flFocusedAt > 0.6f) {
            use.m_bRight = iWanted > b.m_Cards.m_iFocused;
            use.m_bLeft = iWanted < b.m_Cards.m_iFocused;
        }
    }
    int iBefore = b.m_Cards.m_iFocused;
    if (use.m_bLeft)
        b.m_Cards.m_iFocused = std::max(0, b.m_Cards.m_iFocused - 1);
    if (use.m_bRight)
        b.m_Cards.m_iFocused = std::min(b.m_M.m_iHandCount, b.m_Cards.m_iFocused + 1);
    if (b.m_Cards.m_iFocused != iBefore) {
        b.m_Cards.m_flFocusedAt = b.m_flClock;
        audio::PlaySound(b.m_Cards.m_iFocused < b.m_M.m_iHandCount ? "OpenInfoPanel" : "FocusHand");
    }
    if (!use.m_bA)
        return;
    if (b.m_Cards.m_iFocused >= b.m_M.m_iHandCount) {
        audio::PlaySound("ClickHand");
        b.m_Cards.m_flPickShotAt = b.m_flClock;
        b.m_Cards.m_Hand.Hide(b.m_flClock);
        return;
    }
    match::Trick trick = b.m_M.m_Hand[static_cast<size_t>(b.m_Cards.m_iFocused)];
    if (!match::CanUseTrick(b.m_M, trick)) {
        b.m_Cards.m_flRefusedAt = b.m_flClock;  // WB_MainGame_SkillCard Error: a shake and TrickCardError
        audio::PlaySound("TrickCardError");
        return;
    }
    audio::PlaySound("ClickButton");
    b.m_Cards.m_Used = trick;
    b.m_Cards.m_bInUse = true;
    b.m_Cards.m_flUsedAt = b.m_flClock;
    SetVignette(b, 0, 0.3f);  // CS_Battle_Trick_Select_End: @ResetVignette 0.3
    b.m_Cards.m_bApplied = false;
    b.m_Cards.m_flRefusedAt = LONG_AGO;
    b.m_Cards.m_Hand.Hide(b.m_flClock);
    match::RemoveTrick(b.m_M, b.m_Cards.m_iFocused);
    match::PayTrick(b.m_M);  // Trick Tax
    LoadEffect(b, trick == match::Trick::BELL ? trick : match::Trick::PUKEY_KISS);  // the Bell's swirl; the glasses' effects once one is picked
    if (trick != match::Trick::PUKEY_KISS)
        AskFilm(b, trick, CARD_USE);  // opened for a card that picks a glass only when it has (UpdateCheck asks again)
}

void ShowGlassValues(Battle &b)
{
    for (int i = 0; i < 3; i++)
        b.m_aGlasses[i].m_iValue = match::GlassValue(b.m_M, i);
}

// The glass a card in the glass pick has been set on: what the flame, the Blessing, the hammer or the coin then do.
void UpdateCheck(Battle &b, const BattleInput &in)
{
    match::Trick card = b.m_Cards.m_Used;
    if (!b.m_Effect.m_Glass) {
        UpdateGlassFocus(b, in);
        if (in.m_bA) {
            b.m_Effect.m_Glass = b.m_Picking.m_iFocused;
            b.m_Effect.m_StartedAt.reset();
            b.m_Plate.Hide(b.m_flClock);
            b.m_Picking.m_ChoosingSince.reset();
            b.m_Cards.m_bApplied = false;
            LoadEffect(b, card);
            AskFilm(b, card, 0.25f);  // the glass picked: the clip, then (Skill.Movie.End) the effect
        }
        return;
    }
    if (!b.m_Effect.m_StartedAt) {
        if (!FilmOver(b, in))
            return;
        b.m_Effect.m_StartedAt = b.m_flClock;
        if (card == match::Trick::CHECK) {
            audio::PlaySound("Trick_Check_Ignite");
            // 30 / 60 / 90 percent: another glass not shown yet, at random, in the same moment (GA_SkillEffect_SelectGlass_
            // CheckGlassAlcohol: OpenToPlayer, then RandomOpen).
            if (match::Below(b.m_M, 100) < match::CheckExtraChance(b.m_M)) {
                int aLeft[3], iCount = 0;
                for (int i = 0; i < 3; i++)
                    if (i != b.m_Effect.m_Glass && b.m_aGlasses[i].m_Mode == GlassMode::START && !b.m_aGlasses[i].m_bOpen && match::GlassPresent(b.m_M, i))
                        aLeft[iCount++] = i;
                if (iCount > 0)
                    b.m_Effect.m_OtherGlass = aLeft[match::Below(b.m_M, iCount)];
            }
        } else if (card == match::Trick::DEMON_BLESSING) {
            audio::PlaySound("Trick_DemonBlessing_Effect");
            b.m_Effect.m_DrawingsAt = b.m_flClock;
        } else if (card == match::Trick::BREAKTHROUGH) {
            b.m_Effect.m_DrawingsAt = b.m_flClock;
        } else if (card == match::Trick::HEAVEN_HELL) {
            b.m_Effect.m_Coin.m_SpunAt = b.m_flClock;
            b.m_Effect.m_Coin.m_StoppedAt.reset();
        }
    }
    float flSince = b.m_flClock - *b.m_Effect.m_StartedAt;
    int iGlass = *b.m_Effect.m_Glass;
    switch (card) {
    case match::Trick::CHECK:
        if (flSince >= CHECK_FIRE_HOLD && !b.m_aGlasses[iGlass].m_bOpen) {
            for (std::optional<int> lit : {b.m_Effect.m_Glass, b.m_Effect.m_OtherGlass})
                if (lit) {
                    b.m_aGlasses[*lit].m_bOpen = true;  // OpenToPlayer(true, PF_TRICKEFFECT_FIRE_A)
                    b.m_M.m_Opened[static_cast<size_t>(*lit)] = true;
                }
            Say(b, TrickLine(b.m_M, match::Trick::CHECK));
        }
        if (flSince >= static_cast<float>(FIRE_FRAMES) / FIRE_FPS + 0.6f) {
            b.m_Effect.m_Glass.reset();
            b.m_Effect.m_OtherGlass.reset();
            b.m_Effect.m_StartedAt.reset();
            FreeEffect(b);
            b.m_Phase = Phase::TRICK;  // back in the card state, past its start
            b.m_flT = b.m_flPrevious = 10;
            b.m_bFresh = false;
            AfterTrick(b);
        }
        break;
    case match::Trick::DEMON_BLESSING:
        // Trick_DemonBlessing_Effect: the glass's ABV x 2 to 5, shown to the player.
        if (!b.m_Cards.m_bApplied) {
            match::UseBlessing(b.m_M, iGlass);
            ShowGlassValues(b);
            b.m_aGlasses[iGlass].m_bOpen = true;
            Say(b, TrickLine(b.m_M, card));
            b.m_Cards.m_bApplied = true;
        }
        if (flSince >= 1.1f && CardLineOver(b)) {
            b.m_Effect.m_Glass.reset();
            FreeEffect(b);
            b.m_Phase = Phase::TRICK;
            b.m_flT = b.m_flPrevious = 10;
            b.m_bFresh = false;
            AfterTrick(b);
        }
        break;
    case match::Trick::BREAKTHROUGH:
        // The hammer's hit (Trick_Breakthrough_Shatter): the glass smashed; the player then no longer picks.
        if (!b.m_Cards.m_bApplied) {
            audio::PlaySound("Trick_Breakthrough_Shatter");
            match::UseBreakthrough(b.m_M, iGlass);
            b.m_aGlasses[iGlass].m_Mode = GlassMode::HIDDEN;
            b.m_aGlasses[iGlass].m_bSmashed = true;
            Say(b, TrickLine(b.m_M, card));
            b.m_Cards.m_bApplied = true;
        }
        if (flSince >= 1.1f && CardLineOver(b)) {
            b.m_Effect.m_Glass.reset();
            FreeEffect(b);
            b.m_Phase = Phase::TRICK;
            b.m_flT = b.m_flPrevious = 10;
            b.m_bFresh = false;
            AfterTrick(b, true);
        }
        break;
    case match::Trick::HEAVEN_HELL:
        // WB_CoinFlip spins until a press (WaitNextInput): the face showing then is the drink, 2 s later, in a puff of smoke.
        if (!b.m_Effect.m_Coin.m_StoppedAt) {
            if (flSince > 0.2f && (in.m_bA || in.m_bB || (b.m_bAutoPlay && flSince > 1.5f))) {
                int iFrame = static_cast<int>(flSince * match::CoinSpeed(match::TrickRank(b.m_M, card))) % COIN_FRAMES;
                b.m_Effect.m_Coin.m_bHeads = iFrame <= 5 || iFrame >= 15;
                b.m_Effect.m_Coin.m_StoppedAt = b.m_flClock;
                audio::PlaySound("Cointoss_Decided");
            }
            break;
        }
        if (b.m_flClock - *b.m_Effect.m_Coin.m_StoppedAt >= COIN_RESULT && !b.m_Cards.m_bApplied) {
            match::HeavenHell(b.m_M, iGlass, b.m_Effect.m_Coin.m_bHeads);
            b.m_Effect.m_DrawingsAt = b.m_flClock;
            audio::PlaySound(b.m_Effect.m_Coin.m_bHeads ? "Trick_HeavenHell_Water" : "Trick_HeavenHell_Spirytus");
            LoadBottlePicture(b, b.m_M.m_Glasses[static_cast<size_t>(iGlass)]);
            ShowGlassValues(b);
            b.m_aGlasses[iGlass].m_Drink = b.m_M.m_Glasses[static_cast<size_t>(iGlass)];
            b.m_aGlasses[iGlass].m_bOpen = true;
            Say(b, TrickLine(b.m_M, card));
            b.m_Cards.m_bApplied = true;
        }
        if (CardLineOver(b) && b.m_flClock - *b.m_Effect.m_DrawingsAt >= 0.6f) {
            b.m_Effect.m_Glass.reset();
            FreeEffect(b);
            b.m_Phase = Phase::TRICK;
            b.m_flT = b.m_flPrevious = 10;
            b.m_bFresh = false;
            AfterTrick(b);
        }
        break;
    default:
        break;
    }
}

// GA_MainGameState_DrawCard: a card for each glass drunk, turned up from a glass, dropped into the hand; over the
// limit, cards given up for coins; then the next turn.
void UpdateDraw(Battle &b, const BattleInput &in)
{
    if (Begins(b)) {
        b.m_flPrevious = 0;
        // A card for each glass drunk, a special drink's own, a Demon's Liver each under Doping, Breakthrough's Checks.
        b.m_Draw.m_iCount = match::DrawCards(b.m_M, b.m_Draw.m_aCards, b.m_Draw.m_aFrom);
        for (int i = 0; i < b.m_Draw.m_iCount; i++) {
            LoadCardPicture(b, b.m_Draw.m_aCards[i]);
            if (match::Info(b.m_Draw.m_aFrom[i]).m_bSpecial)
                LoadBottlePicture(b, b.m_Draw.m_aFrom[i]);
        }
        b.m_Draw.m_bDiscarding = false;
        b.m_Draw.m_DiscardedAt.reset();
        b.m_Draw.m_OutAt.reset();
        for (bool &bMark : b.m_Draw.m_aMarked)
            bMark = false;
        // ShowHandCards (Is Draw Card): the hand so far, without "Pick a Shot", for the new cards to drop into.
        b.m_Cards.m_Hand.Show(b.m_flClock);
        b.m_Cards.m_flDealtAt = b.m_flClock;
        b.m_Cards.m_bInUse = false;
        audio::PlaySound("Framein");
    } else if (in.m_bA && b.m_flT < DRAW_TURN_AT) {
        b.m_flT = DRAW_TURN_AT;
    } else if (in.m_bA && b.m_flPrevious >= DRAW_ADD_AT && b.m_flT < DRAW_DONE_AT) {
        b.m_flT = DRAW_DONE_AT;
    }
    if (At(b, DRAW_TURN_AT))
        audio::PlaySound("TakeTrickCard");
    if (At(b, DRAW_FALL_AT) && b.m_Draw.m_iCount > 1)
        audio::PlaySound("TrickCardServe");
    if (At(b, DRAW_ADD_AT)) {
        match::AgeBuffs(b.m_M);  // the Demon's Liver of the last turns, before this turn's join them
        for (int i = 0; i < b.m_Draw.m_iCount; i++) {
            if (match::IsBuff(b.m_Draw.m_aCards[i]))
                match::AddBuff(b.m_M, b.m_Draw.m_aCards[i]);
            else
                match::AddTrick(b.m_M, b.m_Draw.m_aCards[i]);
        }
        if (b.m_M.m_iHandReplace >= 0) {  // Pukey Kiss: the hand is now its Checks only
            match::ApplyHandReplace(b.m_M);
            audio::PlaySound("TrickCard_Lost");
        }
    }
    if (At(b, DRAW_DONE_AT)) {
        if (b.m_M.m_iHandCount > b.m_M.m_iHandLimit) {
            // EnterDiscardMode: "Hand Size Limit Exceeded", the hand to choose from, "Discard".
            b.m_Draw.m_bDiscarding = true;
            b.m_Draw.m_iTooMany = b.m_M.m_iHandCount - b.m_M.m_iHandLimit;
            b.m_Events.Load("obiR2", b.m_HandDrawings.m_aDiscardStrips[0]);
            b.m_Events.Load("obiR2f", b.m_HandDrawings.m_aDiscardStrips[1]);
            float flShown = b.m_Cards.m_flDealtAt;  // the cards are there already: only the hand comes in
            ShowTrickHand(b);
            b.m_Cards.m_flDealtAt = flShown;
        } else {
            b.m_Draw.m_OutAt = b.m_flClock;
            b.m_Cards.m_Hand.Hide(b.m_flClock);
        }
    }
    if (b.m_Draw.m_bDiscarding && !b.m_Draw.m_DiscardedAt && b.m_Cards.m_Hand.HasShown() && b.m_flClock - b.m_Cards.m_Hand.m_flShownAt >= CARD_IN + 0.1f) {
        int iOver = b.m_M.m_iHandCount - b.m_M.m_iHandLimit, iMarked = 0;
        for (int i = 0; i < b.m_M.m_iHandCount; i++)
            iMarked += b.m_Draw.m_aMarked[i] ? 1 : 0;
        BattleInput use = in;
        if (b.m_bAutoPlay && b.m_flClock - b.m_Cards.m_flFocusedAt > 0.8f) {
            // Unattended: the newest cards marked, then Discard.
            int iWanted = iMarked < iOver ? 0 : b.m_M.m_iHandCount;
            for (int i = b.m_M.m_iHandCount - 1; i >= 0 && iMarked < iOver; i--)
                if (!b.m_Draw.m_aMarked[i]) {
                    iWanted = i;
                    break;
                }
            use.m_bRight = iWanted > b.m_Cards.m_iFocused;
            use.m_bLeft = iWanted < b.m_Cards.m_iFocused;
            use.m_bA = iWanted == b.m_Cards.m_iFocused;
        }
        int iBefore = b.m_Cards.m_iFocused;
        if (use.m_bLeft)
            b.m_Cards.m_iFocused = std::max(0, b.m_Cards.m_iFocused - 1);
        if (use.m_bRight)
            b.m_Cards.m_iFocused = std::min(b.m_M.m_iHandCount, b.m_Cards.m_iFocused + 1);
        if (b.m_Cards.m_iFocused != iBefore) {
            b.m_Cards.m_flFocusedAt = b.m_flClock;
            audio::PlaySound("FocusHand");
        }
        if (use.m_bA && b.m_Cards.m_iFocused < b.m_M.m_iHandCount) {
            bool &bMark = b.m_Draw.m_aMarked[b.m_Cards.m_iFocused];
            if (bMark || iMarked < iOver) {
                bMark = !bMark;
                audio::PlaySound("ClickButton");
            } else {
                audio::PlaySound("TrickCardError");
            }
            b.m_Cards.m_flFocusedAt = b.m_flClock;
        } else if (use.m_bA && iMarked == iOver) {
            // ConfirmDiscard: the marked cards burn; HandDiscardCoinPerCard each.
            for (int i = b.m_M.m_iHandCount - 1; i >= 0; i--)
                if (b.m_Draw.m_aMarked[i]) {
                    match::RemoveTrick(b.m_M, i);
                    b.m_M.m_iCoins = std::min(999, b.m_M.m_iCoins + match::Gained(b.m_M, match::DISCARD_COINS));
                }
            for (bool &bMark : b.m_Draw.m_aMarked)
                bMark = false;
            audio::PlaySound("TrickCard_Lost");
            b.m_Draw.m_DiscardedAt = b.m_flClock;
            b.m_Cards.m_Hand.Hide(b.m_flClock);
            b.m_Purse.m_Panel.Show(b.m_flClock);
            b.m_Purse.m_Panel.Hide(b.m_flClock + COIN_SLIDE + COIN_CHANGE);
        } else if (use.m_bA) {
            audio::PlaySound("TrickCardError");
        }
    }
    if (b.m_Draw.m_DiscardedAt && !b.m_Draw.m_OutAt && b.m_flClock - *b.m_Draw.m_DiscardedAt >= DISCARD_WAIT)
        b.m_Draw.m_OutAt = b.m_flClock;
    if (b.m_Draw.m_OutAt && b.m_flClock - *b.m_Draw.m_OutAt >= DRAW_OUT + 0.2f) {
        b.m_Draw.m_bDiscarding = false;
        b.m_Cards.m_Hand = {};
        FreeHands(b);
        match::NextTurn(b.m_M);
        MovePose(b, BOTTLE_POSE);
        Go(b, match::GaugeFull(b.m_M) ? Phase::RULE : Phase::BOTTLES);  // SuggestChangeRules: a full gauge makes her suggest a rule
    }
}

// ---- Femme's rules (SuggestChangeRules, rules.md section 9) ---------------------------------------------------------------

// The cut-in flipbook of a suggestion (DA_FamTrickCutIn): its category (Bottle, Rule, Card), or for a pair the two together in
// that order (BottleBottle, BottleRule, BottleCard, RuleRule, RuleCard, CardCard); "" for a rule with no category.
std::string CutInPrefix(const rules::Suggestion &suggestion)
{
    auto letter = [](int iId) {
        const rules::Item *pItem = rules::Find(iId);
        return pItem == nullptr ? '\0' : pItem->m_Category == rules::Category::BOTTLE ? 'b' : pItem->m_Category == rules::Category::RULE ? 'r'
                                         : pItem->m_Category == rules::Category::CARD ? 'c' : '\0';
    };
    char a = letter(suggestion.m_iRule), b = suggestion.m_iPartner == rules::NONE ? '\0' : letter(suggestion.m_iPartner);
    if (a == '\0' || (suggestion.m_iPartner != rules::NONE && b == '\0'))
        return "";
    if (suggestion.m_iPartner == rules::NONE)
        return std::string("ci") + a;
    const char szOrder[] = "brc";  // the key's order: Bottle, Rule, Card
    if (std::strchr(szOrder, a) > std::strchr(szOrder, b))
        std::swap(a, b);
    return std::string("cx") + a + b;
}

// She names a rule (the first time ever, the line for that first too), the panel comes, she makes her gesture.
void ShowSuggestion(Battle &b, bool bAgain)
{
    b.m_Rule.m_Suggestion = match::SuggestRule(b.m_M, b.m_Rule.m_Refused);
#if defined(RULE_TEST) && RULE_TEST > 0
    if (b.m_Rule.m_iChanges == 0) {
        // The test build's rule (n >= 100: the pair n / 100 and n % 100, at the pair's 0.7 of their costs).
        int iRule = RULE_TEST >= 100 ? RULE_TEST / 100 : RULE_TEST, iPartner = RULE_TEST >= 100 ? RULE_TEST % 100 : rules::NONE;
        b.m_Rule.m_Suggestion = {iRule, iPartner, iPartner != rules::NONE ? rules::PairCost(match::Level(), iRule, iPartner) : rules::ChangeCost(match::Level(), iRule)};
    }
#endif
    bool bFirst = rules::MarkSuggestSeen();
    char szKey[48];
    if (b.m_Rule.m_Suggestion.m_iPartner != rules::NONE) {
        std::snprintf(szKey, sizeof(szKey), "BATTLE_F-TRICK_COMBO_%03d", match::Below(b.m_M, 10) * 10);
    } else {
        const rules::Item *pItem = rules::Find(b.m_Rule.m_Suggestion.m_iRule);
        std::snprintf(szKey, sizeof(szKey), "BATTLE_F-TRICK_%s_%03d", pItem != nullptr ? pItem->m_pszVoice : "DOUBLE", match::Below(b.m_M, 2) * 10);
    }
    if (bFirst) {
        Say(b, "BATTLE_F-TRICK_FIRST_000");
        b.m_Rule.m_NextLine = szKey;
    } else {
        Say(b, szKey);
        b.m_Rule.m_NextLine.clear();
    }
    SetFemme(b, FemmeClip::SUGGEST);
    // GA_MainGameState_SuggestChangeRules: her script is started and not waited for; with her gesture 0.2 s, the panel, 0.4 s more, then
    // WB_Choise with Change (its cost) and Accept, and the coins back. She goes on talking. Each wait is UIExtraDelay longer while the
    // head's eyes light up, which is over once a Change was asked for (GetFamTrickSuggestUIDelay).
    const float flExtra = bAgain ? 0 : RULE_GLOW_WAIT;
    b.m_Rule.m_Step = RuleStep::SUGGESTING;
    b.m_Rule.m_Panel.Show(b.m_flClock + RULE_PANEL_AT + flExtra);
    b.m_Rule.m_flChoiceAt = b.m_flClock + RULE_HANDS_AT + 2 * flExtra;
    b.m_Hands.m_iChangeCost = b.m_Rule.m_Suggestion.m_iCost;
    // The panel's lines: each of the text's lines (it breaks with \n) wrapped to the panel.
    for (int iPart = 0; iPart < 2; iPart++) {
        b.m_Rule.m_aPanelLines[iPart].clear();
        const rules::Item *pItem = rules::Find(iPart == 0 ? b.m_Rule.m_Suggestion.m_iRule : b.m_Rule.m_Suggestion.m_iPartner);
        const UiFont *pMain = FindFont(b.m_Ui, "main22");
        if (pItem == nullptr || pMain == nullptr)
            continue;
        std::string text = Text(b.m_Ui, pItem->m_pszDescription);
        for (size_t nStart = 0;;) {
            size_t nEnd = text.find('\n', nStart);
            for (const std::string &line : WrapText(*pMain, text.substr(nStart, nEnd == std::string::npos ? std::string::npos : nEnd - nStart), 385))
                b.m_Rule.m_aPanelLines[iPart].push_back(line);
            if (nEnd == std::string::npos)
                break;
            nStart = nEnd + 1;
        }
    }
    std::printf("battle: she suggests rule %d (+ %d), change cost %d\n", b.m_Rule.m_Suggestion.m_iRule, b.m_Rule.m_Suggestion.m_iPartner, b.m_Rule.m_Suggestion.m_iCost);
}

void UpdateRule(Battle &b)
{
    if (Begins(b)) {
        b.m_flPrevious = 0;
        b.m_Rule.m_Step = RuleStep::SUGGESTING;
        b.m_Rule.m_bChanged = false;
        b.m_Rule.m_Refused = {};
        b.m_Rule.m_bCutInSounded = false;
        b.m_Rule.m_CutInAt.reset();
        if (b.m_Picking.m_Leftover)
            b.m_aGlasses[*b.m_Picking.m_Leftover].m_Mode = GlassMode::HIDDEN;  // the turn's last glass is put away before she speaks [INFERRED]
        b.m_Picking.m_Leftover.reset();
        LoadHands(b);
        glFinish();
        LoadPictures(b.m_Pack, b.m_Femme.m_Art.m_pszSuggest, b.m_FemmeDrawings.m_Suggest);
        LoadPictures(b.m_Pack, b.m_Femme.m_Art.m_pszYes, b.m_FemmeDrawings.m_Yes);
        b.m_Purse.m_Panel.Hide(b.m_flClock);
        MovePose(b, BOTTLE_POSE);
        audio::PlaySound("GainTP");  // BeginFamTrickSuggestGlow: the head's eyes glow (FamTrickGlowSound)
        b.m_Board.m_flGaugeChangedAt = b.m_flClock;
        ShowSuggestion(b, false);
    }
    if (!b.m_Rule.m_NextLine.empty() && b.m_Line.m_Key.empty()) {
        Say(b, b.m_Rule.m_NextLine);
        b.m_Rule.m_NextLine.clear();
    }
    if (b.m_Rule.m_Step == RuleStep::SUGGESTING && b.m_flClock >= b.m_Rule.m_flChoiceAt) {
        HandsUp(b);
        b.m_Hands.m_iChangeCost = b.m_Rule.m_Suggestion.m_iCost;
        b.m_Purse.m_Panel.Show(b.m_flClock);
        b.m_Rule.m_Step = RuleStep::CHOOSING;
        if (b.m_bAutoPlay)
            b.m_AutoPressAt = b.m_flClock + 2.5f;
    }
    if (b.m_Rule.m_Step == RuleStep::CHOOSING) {
        if (b.m_bAutoPlay && b.m_Hands.m_bUp && !b.m_Hands.m_Chosen) {
            // Unattended: one Change when it is the random test (RULE_TEST=0) and paid for, then Accept.
            int iWanted = b.m_Rule.m_iChanges == 0 && match::CanPayRule(b.m_M, b.m_Rule.m_Suggestion)
#if defined(RULE_TEST) && RULE_TEST > 0
                                 && false
#endif
                             ? CHANGE_HAND : ACCEPT_HAND;
            if (b.m_Hands.m_iFocused != iWanted && b.m_flClock - b.m_Hands.m_flUpAt > 1.0f) {
                b.m_Hands.m_iFocused = iWanted;
                audio::PlaySound("FocusHand");
            }
        }
        float flSince = b.m_flClock - b.m_Hands.m_flChosenAt;
        if (b.m_Hands.m_Chosen == CHANGE_HAND && !b.m_Rule.m_bChanged && flSince >= RULE_CHANGE_AT) {
            // PayFamRuleChangeCost, the old panel removed, a new rule suggested (NotifyFamTrickSuggestChanged).
            b.m_Rule.m_bChanged = true;
            b.m_Rule.m_iChanges++;
            match::PayRuleChange(b.m_M, b.m_Rule.m_Suggestion);
            b.m_Rule.m_Refused = b.m_Rule.m_Suggestion;
            b.m_Hands.m_OutAt = b.m_flClock;  // the choice and panel go while she suggests again
            b.m_Hands.m_Chosen.reset();
            ShowSuggestion(b, true);
            if (b.m_bAutoPlay)
                b.m_AutoPressAt = b.m_flClock + 2.0f;
        }
        if (b.m_Hands.m_Chosen != CHANGE_HAND)
            b.m_Rule.m_bChanged = false;
        if (b.m_Hands.m_Chosen == ACCEPT_HAND && flSince >= RULE_ACCEPT_WAIT) {
            // Accept: the hands and panel go, she points (Suggest.Yes), ApplyFamSkill and the glow, then the cut-in.
            b.m_Rule.m_Step = RuleStep::ACCEPTED;
            b.m_Rule.m_NextLine.clear();  // (what she had not begun to say)
            b.m_Hands.m_OutAt = b.m_flClock;
            b.m_Rule.m_Panel.Hide(b.m_flClock);
            match::ApplyRule(b.m_M, b.m_Rule.m_Suggestion);
            SetFill(b, 0, b.m_M.m_Femme);  // Astaquila halves her intoxication: the board follows
            SetFemme(b, FemmeClip::YES);
            b.m_Femme.m_bYesLoops = false;
            audio::PlaySound("GainTP");
            b.m_Rule.m_CutInClip = CutInPrefix(b.m_Rule.m_Suggestion);
            if (!b.m_Rule.m_CutInClip.empty()) {
                glFinish();
                FreeList(b.m_FemmeDrawings.m_Suggest);  // her suggestion's clip is over: its pictures go before the cut-in's come
                LoadPictures(b.m_Pack, b.m_Rule.m_CutInClip.c_str(), b.m_Rule.m_CutInDrawings);
            }
            b.m_Rule.m_CutInAt = b.m_flClock + ClipSeconds(b.m_Femme.m_Art.m_pszYes) + RULE_CUT_WAIT;
        }
    }
    if (b.m_Rule.m_Step == RuleStep::ACCEPTED && b.m_Rule.m_CutInAt) {
        if (!b.m_Rule.m_bCutInSounded && b.m_flClock >= *b.m_Rule.m_CutInAt) {
            b.m_Rule.m_bCutInSounded = true;
            if (match::TableLevel() == 4) {  // CS_Battle_FamRule_CutIn: Idle_C_06_Loop, the tossed glass going round behind the cut-in
                b.m_Femme.m_bYesLoops = true;
                b.m_Femme.m_flClipStartedAt = b.m_flClock;
            }
            const rules::Item *pItem = rules::Find(b.m_Rule.m_Suggestion.m_iRule);
            // Two rules at once: Combo1 up to level 3, Combo2 from LEVEL4 (CS_Battle_FamRule_CutIn).
            const char *pszSe = b.m_Rule.m_Suggestion.m_iPartner != rules::NONE ? (match::Level() >= 4 ? "FemmeTrick_Combo2" : "FemmeTrick_Combo1")
                             : pItem == nullptr ? nullptr
                             : pItem->m_Category == rules::Category::BOTTLE ? "FemmeTrick_Bottle"
                             : pItem->m_Category == rules::Category::RULE ? "FemmeTrick_Rule"
                             : pItem->m_Category == rules::Category::CARD ? "FemmeTrick_Card" : nullptr;
            if (pszSe != nullptr)
                audio::PlaySound(pszSe);
        }
        if (b.m_flClock >= *b.m_Rule.m_CutInAt + (b.m_Rule.m_CutInClip.empty() ? 0.3f : RULE_CUT_END)) {
            // ResetFamRuleGauge, the eyes out, then PlayDrinkToBoard.
            match::ResetGauge(b.m_M);
            b.m_Board.m_flGaugeChangedAt = b.m_flClock;
            glFinish();
            FreeList(b.m_FemmeDrawings.m_Suggest);
            FreeList(b.m_FemmeDrawings.m_Yes);
            FreeList(b.m_Rule.m_CutInDrawings);
            b.m_Rule.m_CutInAt.reset();
            b.m_Rule.m_Panel = {};
            Go(b, Phase::BOTTLES);
        }
    }
}

void Judge(Battle &b)
{
    b.m_Camera.m_bOnBoard = false;
    b.m_Board.m_bFacesCamera = false;
    b.m_Results.m_bVisible = false;
    switch (b.m_Outcome) {
    case match::Outcome::PLAYER_WINS:
#ifdef DEBUG_MENU_TEST
        b.m_Win.m_bFirst = false;  // (with CARD_TEST=9 CS_EVENT_GoddessFragment_00 comes)
#endif
        if (b.m_Win.m_bFirst)
            StartScript(b, FIRST_WIN, static_cast<int>(sizeof(FIRST_WIN) / sizeof(FIRST_WIN[0])));
        else if (b.m_Win.m_bBeforeScene && match::Level() == 3)
            match::FemmeOverkill(b.m_M) ? StartScript(b, WIN_KEYS_OVERKILL, static_cast<int>(std::size(WIN_KEYS_OVERKILL)))
                                      : StartScript(b, WIN_KEYS, static_cast<int>(std::size(WIN_KEYS)));
        else if (b.m_Win.m_bBeforeScene && match::Level() == match::CHALLENGE)
            StartScript(b, WIN_HELL, static_cast<int>(std::size(WIN_HELL)));
        else if (b.m_Win.m_bBeforeScene && match::Level() == 4)
            StartScript(b, WIN_LAST, static_cast<int>(std::size(WIN_LAST)));
        else if (Spits(b))
            BattleFemmeRetreats(b) ? StartScript(b, WIN_FRAGMENT_RETREAT, static_cast<int>(std::size(WIN_FRAGMENT_RETREAT)))
                                   : StartScript(b, WIN_FRAGMENT, static_cast<int>(std::size(WIN_FRAGMENT)));
        else if (match::FemmeOverkill(b.m_M)) {
            bool bRetreat = BattleFemmeRetreats(b), bQuiet = b.m_Win.m_bBeforeScene;
            if (match::TableLevel() >= 4)  // (a retreat there always: it is past level 3)
                bQuiet ? StartScript(b, WIN_OVERKILL_4_QUIET, static_cast<int>(std::size(WIN_OVERKILL_4_QUIET)))
                      : StartScript(b, WIN_RETREAT_4, static_cast<int>(std::size(WIN_RETREAT_4)));
            else if (bQuiet)
                StartScript(b, WIN_OVERKILL_QUIET, static_cast<int>(std::size(WIN_OVERKILL_QUIET)));
            else if (bRetreat)
                StartScript(b, WIN_RETREAT, static_cast<int>(std::size(WIN_RETREAT)));
            else
                StartScript(b, WIN_OVERKILL, static_cast<int>(std::size(WIN_OVERKILL)));
        } else if (b.m_Win.m_bBeforeScene)
            StartScript(b, WIN_QUIET, static_cast<int>(std::size(WIN_QUIET)));
        else
            StartScript(b, WIN, static_cast<int>(sizeof(WIN) / sizeof(WIN[0])));
        break;
    case match::Outcome::FEMME_WINS:
        if (match::Lives() >= 3)
            StartScript(b, LOSE_3, static_cast<int>(sizeof(LOSE_3) / sizeof(LOSE_3[0])));
        else if (match::Lives() == 2)
            StartScript(b, LOSE_2, static_cast<int>(sizeof(LOSE_2) / sizeof(LOSE_2[0])));
        else if (match::Lives() == 1)
            StartScript(b, LOSE_1, static_cast<int>(sizeof(LOSE_1) / sizeof(LOSE_1[0])));
        else
            StartScript(b, DEATH, static_cast<int>(sizeof(DEATH) / sizeof(DEATH[0])));
        break;
    case match::Outcome::DRAW:
        StartScript(b, DRAW, static_cast<int>(sizeof(DRAW) / sizeof(DRAW[0])));
        break;
    default:
        break;
    }
}

void UpdateCheer(Battle &b, const BattleInput &in)
{
    const float flDrinkAt = DrinkAt(b);
    float flDrinkEnd = flDrinkAt + ClipSeconds(DrinkClip(b));
    float flResultAt = flDrinkEnd + ResultDelay(b);
    float flFemmeAt = flResultAt + APPLY_DELAY;
    float flPlayerAt = flFemmeAt + UpdateSeconds(b.m_Results.m_aStrengths[0]) + 0.2f;
    float flJudgeAt = flPlayerAt + UpdateSeconds(b.m_Results.m_aStrengths[1]) + JUDGE_HOLD;
    // The board is watched until both counts are done.
    float flCounted = flJudgeAt - JUDGE_HOLD;
    if (b.m_flT > flCounted && b.m_flPrevious >= flPlayerAt && (b.m_Board.m_aSides[0].m_iScore != b.m_Board.m_aSides[0].m_iScoreTo || b.m_Board.m_aSides[1].m_iScore != b.m_Board.m_aSides[1].m_iScoreTo))
        b.m_flT = std::max(flCounted, b.m_flPrevious);
    if (At(b, 0.0f))
        b.m_Kiss.m_Step = b.m_M.m_bKiss && !b.m_bBarDrink ? KissStep::TO_COME : KissStep::DONE;
    // Pukey Kiss (CS_Battle_Trick_PukeyKiss_AfterCheer): both have drunk, her intoxication has not moved on the board yet; its film
    // over the scene with its sound, the voice and two lines (CS_Trick_PukeyKiss), the cheer standing still. Then the board counts as
    // always (GA_MainGameState_Cheer: each side's drinks are shown and applied in their turn): hers, then the player's drink on his side,
    // which goes on her count.
    if (b.m_Kiss.m_Step != KissStep::DONE && b.m_flT >= flDrinkEnd) {
        b.m_flT = b.m_flPrevious = flDrinkEnd;
        char szKey[48];
        std::snprintf(szKey, sizeof(szKey), "BATTLE_TRICK_PUKEYKISS_0%d0", b.m_M.m_iKissRank);
        if (b.m_Kiss.m_Step == KissStep::TO_COME) {
            b.m_Kiss.m_Step = KissStep::ON;
            b.m_Kiss.m_bVoiceBegun = false;
            b.m_Kiss.m_iNextLine = 0;
            b.m_PlayerHand.m_Shows = PlayerHand::NONE;
            glFinish();  // room for the film: of the toast only her last drawing stays
            HoldDrink(b);
            FreeList(b.m_HandDrawings.m_Drink);
            FreeList(b.m_FemmeDrawings.m_Cheer);
            FreeList(b.m_HandDrawings.m_Cheer);
            AskFilm(b, match::Trick::PUKEY_KISS, 0);
        }
        bool bOver = FilmOver(b, in);
        if (FilmPlaying(b)) {
            if (!b.m_Kiss.m_bVoiceBegun) {
                b.m_Kiss.m_bVoiceBegun = true;
                audio::PlaySound(szKey);  // the voice: both lines in one file
            }
            if (b.m_Kiss.m_iNextLine < 3 && b.m_flClock - *b.m_Film.m_StartedAt >= KISS_LINES[b.m_M.m_iKissRank][b.m_Kiss.m_iNextLine]) {
                if (b.m_Kiss.m_iNextLine < 2) {
                    char szLine[48];
                    std::snprintf(szLine, sizeof(szLine), "BATTLE_TRICK_PUKEYKISS_0%d%d", b.m_M.m_iKissRank, b.m_Kiss.m_iNextLine);
                    SayText(b, szLine);  // @VoiceSyncDialogue: the text only, the voice is playing
                } else {
                    b.m_Line.m_Key.clear();
                }
                b.m_Kiss.m_iNextLine++;
            }
        }
        if (!bOver)
            return;
        audio::StopSound(szKey);
        b.m_Line.m_Key.clear();
        b.m_Kiss.m_Step = KissStep::DONE;
        b.m_flT = flResultAt;  // the board is there at once, under the black the film ended in, which then clears
        b.m_Kiss.m_iFramesHeld = KISS_HELD;
        b.m_Kiss.m_flLastFrameAt = b.m_Kiss.m_flOverAt = b.m_flClock;
    } else if (b.m_Kiss.m_iFramesHeld > 0) {
        // The black stays until the board's pictures are read, seen by frames that come in time again (the reading took the whole fade up),
        // and never longer than KISS_HELD_MOST.
        b.m_Kiss.m_iFramesHeld = b.m_flClock - b.m_Kiss.m_flOverAt > KISS_HELD_MOST ? 0 : b.m_flClock - b.m_Kiss.m_flLastFrameAt < 0.04f ? b.m_Kiss.m_iFramesHeld - 1 : KISS_HELD;
        b.m_Kiss.m_flLastFrameAt = b.m_flClock;
        b.m_flT = b.m_flPrevious = flResultAt;
        b.m_Film.m_OverAt = b.m_flClock;
    }
    StreamToast(b, b.m_flT, Begins(b));  // (the drawings are read as they come due, not all at once; not while the kiss film plays)
    if (At(b, CHEERS_AT)) {
        SetFemme(b, FemmeClip::CHEERS);
        Say(b, CheersLine(b));
        if (b.m_bBarDrink || b.m_M.m_iPlayerGlass >= 0) {  // after Breakthrough the player has no glass: no hands
            b.m_PlayerHand.m_Shows = PlayerHand::CHEER;
            b.m_PlayerHand.m_flSince = b.m_flClock;
        }
    }
    if (b.m_Results.m_iFemmeGain >= 4 && b.m_Femme.m_Art.m_bLean && At(b, flDrinkAt + LEAN_AT))
        b.m_Camera.m_flLeanAt = b.m_flClock;
    if (At(b, flDrinkAt)) {
        SetFemme(b, FemmeClip::DRINK);
        if (b.m_bBarDrink || b.m_M.m_iPlayerGlass >= 0) {
            b.m_PlayerHand.m_Shows = PlayerHand::DRINK;
            b.m_PlayerHand.m_flSince = b.m_flClock;
        }
    }
    if (At(b, flDrinkAt + DRINK_SE) || (!b.m_bBarDrink && b.m_M.m_iPlayerGlass2 >= 0 && At(b, flDrinkAt + DRINK_SE + 0.3f)))
        audio::PlaySound("Drinking");  // twice for two glasses
    // UBCS_NegaPulseSubsystem (DA_NegaPulse): the player's drink of 5 or more, 0.711 s into it; full strength when it
    // would bust them, with its beat SE DrinkingReaction louder.
    if (b.m_Results.m_iPlayerGain >= 5 && At(b, flDrinkAt + 0.711f)) {
        bool bBust = b.m_M.m_Player.m_iIntoxication + b.m_Results.m_iPlayerGain >= b.m_M.m_Player.m_iMax;
        b.m_Pulse.m_flStartedAt = b.m_flClock;
        b.m_Pulse.m_flStrength = bBust ? 1.0f : 0.3f;
        audio::PlaySound("DrinkingReaction", bBust ? 1.0f : 0.6f);
    }
    if (b.m_Results.m_iFemmeGain >= 4 && At(b, flDrinkAt + 1.5f))
        b.m_PlayerHand.m_Shows = PlayerHand::NONE;
    // The drink clips' own scripts: her drink voice, strong or weak.
    if (At(b, flDrinkAt + (b.m_Results.m_iFemmeGain >= 4 ? b.m_Femme.m_Art.m_flStrongVoice : b.m_Femme.m_Art.m_flWeakVoice)))
        Say(b, DrinkLine(b, b.m_Results.m_iFemmeGain >= 4));
    if (b.m_bBarDrink) {
        // CS_Search_BarDrink: her Strong reaction, the cut to the board, both 0 > 1 counting as it turns to the camera
        // (@ShowBoardDrinkPreview, @BoardFaceToCamera), 2.8 s, the fade out; the bar's talk follows (main).
        if (At(b, flDrinkEnd + 0.6f)) {  // @Wait 0.6 after her drink clip
            b.m_PlayerHand.m_Shows = PlayerHand::NONE;
            glFinish();
            FreeList(b.m_FemmeDrawings.m_Drink);
            FreeList(b.m_HandDrawings.m_Drink);
            FreeList(b.m_FemmeDrawings.m_Cheer);
            FreeList(b.m_HandDrawings.m_Cheer);
            SetFemme(b, FemmeClip::RESULT_STRONG);
            b.m_Camera.m_bOnBoard = true;
            b.m_Board.m_bFacesCamera = true;
            b.m_M.m_Femme.m_iIntoxication = b.m_M.m_Player.m_iIntoxication = 1;
            SetFill(b, 0, b.m_M.m_Femme);
            SetFill(b, 1, b.m_M.m_Player);
        }
        if (At(b, flDrinkEnd + 0.6f + BAR_BOARD_HOLD))
            FadeTo(b, 1, BAR_FADE_OUT);
        if (At(b, flDrinkEnd + 0.6f + BAR_BOARD_HOLD + BAR_FADE_OUT + 0.05f))
            b.m_End = BattleEnd::BAR_DONE;
        return;
    }
    if (At(b, flResultAt)) {
        b.m_PlayerHand.m_Shows = PlayerHand::NONE;
        glFinish();
        FreeList(b.m_FemmeDrawings.m_Drink);
        FreeList(b.m_HandDrawings.m_Drink);
        FreeList(b.m_FemmeDrawings.m_Cheer);
        FreeList(b.m_HandDrawings.m_Cheer);
        SetFemme(b, StrongResult(b) ? FemmeClip::RESULT_STRONG : FemmeClip::RESULT_WEAK);
        audio::PlaySound("CheersReaction");
        b.m_Camera.m_bOnBoard = true;
        b.m_Board.m_bFacesCamera = true;
        b.m_Board.m_flShakenAt = b.m_flClock;
        b.m_Results.m_bVisible = true;
    }
    if (At(b, flFemmeAt)) {
        b.m_Outcome = match::DrinkGlasses(b.m_M);
        b.m_Board.m_flGaugeChangedAt = b.m_flClock;
        SetFill(b, 0, b.m_M.m_FemmeOwn);  // (her own drink: a kiss's comes at the player's turn)
        b.m_Results.m_aShownAt[0] = b.m_flClock;
        audio::PlaySound("JudgeBottleSlotin");
    }
    if (At(b, flFemmeAt + 0.1f) && b.m_M.m_FemmeOwn.m_bBusted) {
        audio::StopMusic(1.0f);
        b.m_Music.m_bStopped = true;
    }
    if (At(b, flPlayerAt)) {
        if (b.m_M.m_iKissGain > 0)
            SetFill(b, 0, b.m_M.m_Femme);  // Pukey Kiss: his drink shows on his side and counts on hers
        SetFill(b, 1, b.m_M.m_Player);
        b.m_Results.m_aShownAt[1] = b.m_flClock;
        audio::PlaySound("JudgeBottleSlotin");
    }
    if (At(b, flPlayerAt + 0.1f) && b.m_Outcome != match::Outcome::GOING_ON && !b.m_Music.m_bStopped) {
        audio::StopMusic(1.0f);
        b.m_Music.m_bStopped = true;
    }
    if (b.m_Outcome == match::Outcome::GOING_ON) {
        if (b.m_flT >= flJudgeAt + JUDGE_OUT - 0.5f)
            RestoreIdle(b, false);
        if (At(b, flJudgeAt + JUDGE_OUT)) {
            b.m_Camera.m_bOnBoard = false;
            b.m_Board.m_bFacesCamera = false;
            b.m_Results.m_bVisible = false;
            RestoreIdle(b, true);
            SetFemme(b, FemmeClip::IDLE);
            UpdateMusic(b);
            Go(b, Phase::TURN_END);
        }
    } else if (At(b, flJudgeAt + 0.0833f)) {
        Judge(b);
    }
}

// One step of an end script: true when it is done.
bool RunStep(Battle &b, const BattleInput &in)
{
    const Step &step = b.m_Script.m_pSteps[b.m_Script.m_iIndex];
    bool bFirst = !b.m_Script.m_bStepStarted;
    b.m_Script.m_bStepStarted = true;
    float flIn = b.m_flClock - b.m_Script.m_flStepAt;
    switch (step.m_Op) {
    case Op::WAIT:
        return flIn >= step.m_flT;
    case Op::LINE:
    case Op::LINE_AUTO:
    case Op::RANDOM_LINE:
    case Op::RANDOM_WAIT:
    case Op::PICK_WAIT:
    case Op::WIN_LINE:
    case Op::WIN_GREETING: {
        bool bWaits = step.m_Op != Op::LINE_AUTO && step.m_Op != Op::RANDOM_LINE;
        if (bFirst && step.m_Op == Op::LINE && step.m_pszA == nullptr)  // (the one SAY began)
            return b.m_Line.m_Key.empty();
        if (bFirst) {
            std::string key;
            if (step.m_Op == Op::RANDOM_LINE || step.m_Op == Op::RANDOM_WAIT) {
                key = Numbered(b, step.m_pszA, step.m_iI);
            } else if (step.m_Op == Op::WIN_LINE) {
                // CS_Battle_Win's SWITCH: the level first, then her phase.
                key = match::TableLevel() >= 4 ? OneOf(b, "BATTLE_WIN_PHASE000_%03d", {10, 20})
                      : b.m_Femme.m_iPhase == 0 ? OneOf(b, "BATTLE_WIN_PHASE000_%03d", {0, 10, 20})
                      : b.m_Femme.m_iPhase <= 3 ? OneOf(b, "BATTLE_WIN_PHASE010_%03d", {0, 20, 40})
                                          : OneOf(b, "BATTLE_WIN_PHASE040_%03d", {0, 10});
            } else if (step.m_Op == Op::WIN_GREETING) {
                key = match::TableLevel() >= 4 ? OneOf(b, "BAR_F_START000_PHASE000_%03d", {40, 70, 80})
                                          : OneOf(b, "BAR_F_START000_PHASE000_%03d", {0, 10, 20, 30, 50, 60, 90, 100});
            } else if (step.m_Op == Op::PICK_WAIT) {
                std::string list = step.m_pszA;
                int iPick = match::Below(b.m_M, step.m_iI);
                size_t nFrom = 0;
                for (int n = 0; n < iPick && nFrom != std::string::npos; n++)
                    nFrom = list.find('|', nFrom) + 1;
                key = list.substr(nFrom, list.find('|', nFrom) - nFrom);
            } else {
                key = step.m_pszA;
            }
            Say(b, key, bWaits, !bWaits);
            return false;
        }
        int iLength = CountCharacters(Text(b.m_Ui, b.m_Line.m_Key.c_str()));
        if (!bWaits)
            return b.m_Line.m_Key.empty() || b.m_Line.m_OutAt;
        bool a = in.m_bA || (b.m_bAutoPlay && !audio::SoundPlaying(b.m_Line.m_Key.c_str()) && b.m_Line.m_flTyped >= static_cast<float>(iLength) &&
                          flIn > 1.0f);
        if (a && b.m_Line.m_flTyped < static_cast<float>(iLength)) {
            b.m_Line.m_flTyped = static_cast<float>(iLength);
            return false;
        }
        if (a) {
            audio::PlaySound("ClickButton");
            audio::StopSound(b.m_Line.m_Key.c_str());
            b.m_Line.m_Key.clear();
            return true;
        }
        return false;
    }
    case Op::FEMME: {
        FemmeClip clip = static_cast<FemmeClip>(step.m_iI);
        if ((clip == FemmeClip::HAGGARD || clip == FemmeClip::LAST_WORDS || clip == FemmeClip::HAPPY) && b.m_FemmeDrawings.m_Haggard.empty()) {
            glFinish();  // (under the fade out, or with the last vomit's last drawing held)
            FreeList(b.m_FemmeDrawings.m_PukeBack);
            FreeList(b.m_FemmeDrawings.m_PukeFront);
            LoadPictures(b.m_Pack, clip == FemmeClip::LAST_WORDS ? "flast" : clip == FemmeClip::HAPPY ? "fidle5" : "fidle4", b.m_FemmeDrawings.m_Haggard);
        }
        SetFemme(b, clip);
        if (clip == FemmeClip::WIN_A) {
            glFinish();
            FreeResults(b);
        }
        if (b.m_Femme.m_Clip == FemmeClip::PUKE && b.m_Script.m_pSteps != FIRST_WIN && !EventVomit(b))
            StreamPuke(b, true);
        return true;
    }
    case Op::CLEAR_LINE:
        audio::StopSound(b.m_Line.m_Key.c_str());
        b.m_Line.m_Key.clear();
        return true;
    case Op::OVERKILL_VOICE:
        b.m_Femme.m_pszOverkillLine = match::Below(b.m_M, 2) == 0 ? "BATTLE_WIN_PHASE010_010" : "BATTLE_WIN_PHASE010_030";
        audio::PlaySound(b.m_Femme.m_pszOverkillLine);
        return true;
    case Op::SAY:
        Say(b, step.m_pszA, true, false);
        return true;
    case Op::OVERKILL_TEXT:
        SayText(b, b.m_Femme.m_pszOverkillLine);
        b.m_Line.m_flTyped = static_cast<float>(CountCharacters(Text(b.m_Ui, b.m_Femme.m_pszOverkillLine)));
        return true;
    case Op::FEMME_STILL:
        SetFemme(b, FemmeClip::PUKE, step.m_iI);
        return true;
    case Op::NOTE:
        if (bFirst)
            help::Open(help::Kind::CHALLENGE, b.m_Ui, b.m_Events);
        return !bFirst && !help::Showing();
    case Op::SOUND:
        audio::PlaySound(step.m_pszA);
        return true;
    case Op::MUSIC:
        audio::PlayMusic(step.m_pszA, step.m_flT, step.m_iI != 0 ? static_cast<float>(step.m_iI) / 10 : 0.3f);  // (i: the old one's way out, tenths of a second)
        return true;
    case Op::VOLUME:
        audio::SetMusicVolume(static_cast<float>(step.m_iI), step.m_flT);
        return true;
    case Op::STOP_MUSIC:
        audio::StopMusic(step.m_flT);
        b.m_Music.m_bStopped = true;
        return true;
    case Op::FADE_OUT:
    case Op::FADE_IN:
        if (bFirst)
            FadeTo(b, step.m_Op == Op::FADE_OUT ? 1.0f : 0.0f, step.m_flT);
        return flIn >= step.m_flT;
    case Op::COINS_WIN:
        if (match::FemmeOverkill(b.m_M)) {  // @TiltBoard, @ShowOverkillBonus
            b.m_Board.m_TiltedAt = b.m_flClock;
            audio::PlaySound("Bodyfall");
        }
        b.m_M.m_iCoins = std::min(999, b.m_M.m_iCoins + match::VictoryCoins(b.m_M));
        b.m_Purse.m_Panel.Show(b.m_flClock);
        return true;
    case Op::HIDE_COINS:
        b.m_Purse.m_Panel.Hide(b.m_flClock);
        return true;
    case Op::REMOVE_GLASSES:
        for (GlassView &glass : b.m_aGlasses)
            glass.m_Mode = GlassMode::HIDDEN;
        b.m_PlayerHand.m_Shows = PlayerHand::NONE;
        return true;
    case Op::HIDE_BOARD:
        ShowBoard(b, 0);
        return true;
    case Op::COUNT_MAX: {
        int iShown = b.m_Opening.m_iMaxFrom + static_cast<int>(static_cast<float>(b.m_M.m_Femme.m_iMax - b.m_Opening.m_iMaxFrom) * std::min(1.0f, flIn / step.m_flT));
        if (iShown != b.m_Opening.m_MaxShown && !bFirst) {
            b.m_Opening.m_MaxShown = iShown;
            char szName[32];
            std::snprintf(szName, sizeof(szName), "Baccuhs_NumberUp_%d", std::clamp(iShown - b.m_Opening.m_iMaxFrom, 1, 9));
            audio::PlaySound(szName);
            b.m_Board.m_flShakenAt = b.m_flClock;
        }
        return flIn >= step.m_flT && b.m_Opening.m_MaxShown == b.m_M.m_Femme.m_iMax;
    }
    case Op::POSE: {
        Pose to = step.m_iI == 1 ? CLOSE_POSE : SEAT_POSE;
        if (!IsWidescreen())
            to.m_flX *= 0.65f;  // (a 4:3 screen's edge would cut her face: in as far as it takes)
        MovePose(b, to);
        return true;
    }
    case Op::VIGNETTE:
        SetVignette(b, static_cast<float>(step.m_iI) / 100, step.m_flT);
        return true;
    case Op::OPENED:
        glFinish();
        FreeList(b.m_FemmeDrawings.m_Haggard);
        SetFemme(b, FemmeClip::IDLE);
        b.m_Opening.m_MaxShown.reset();
        Go(b, match::GaugeFull(b.m_M) ? Phase::RULE : Phase::BOTTLES);
        return false;
    case Op::LOAD_END:
        LoadEnd(b);
        return true;
    case Op::SHAKE:
        b.m_Camera.m_flShakeUntil = b.m_flClock + step.m_flT;
        b.m_Camera.m_bShakeHard = step.m_iI == 1;
        return true;
    case Op::RESTART:
        // @RestartMainGame: the same round from turn 1, the coins kept; the battle's music again.
        glFinish();
        FreeList(b.m_FemmeDrawings.m_PukeBack);
        FreeList(b.m_FemmeDrawings.m_PukeFront);
        FreeList(b.m_FemmeDrawings.m_Haggard);
        b.m_Music.m_bStopped = false;
        b.m_Music.m_Name = story::BattleMusic(match::Level(), 0);
        audio::PlayMusic(b.m_Music.m_Name.c_str(), 0.0f, 0.3f);
        audio::SetMusicVolume(1.0f, 0.0f);
        StartMatch(b);
        return false;  // the match runs from here
    case Op::MOTES:
        b.m_Motes.m_bSpawning = true;
        b.m_Motes.m_flFrom = b.m_flClock + step.m_flT;
        b.m_Motes.m_flDue = 0;
        b.m_Motes.m_iPlace = match::TableLevel() >= 2 ? 1 : step.m_iI;  // from level 2 on she goes down in the middle
        return true;
    case Op::KEYS: {
        if (step.m_iI == 1) {
            if (!Spits(b))
                return true;
            if (bFirst) {
                b.m_Pack.Load("kfragment", b.m_Fragment.m_Picture);
                b.m_Fragment.m_StartedAt = b.m_flClock;
                b.m_Fragment.m_VanishingAt.reset();
                b.m_Fragment.m_bLanded = false;
                audio::PlaySound("KeyReveal");
            }
            if (!b.m_Fragment.m_bLanded && flIn >= FRAGMENT_LANDS) {
                b.m_Fragment.m_bLanded = true;
                audio::PlaySound("PutGlass");
            }
            if (flIn < FRAGMENT_LANDS + 0.3f || !(in.m_bA || (b.m_bAutoPlay && flIn > 2)))
                return false;
            audio::PlaySound("RewardKey");
            return true;
        }
        if (bFirst) {
            for (int i = 0; i < 2; i++) {
                if (b.m_KeyDrop.m_aPictures[i].m_Texture == 0)
                    b.m_Pack.Load(i == 0 ? "kgold" : "ksilver", b.m_KeyDrop.m_aPictures[i]);
                b.m_KeyDrop.m_aTakenAt[i].reset();
            }
            b.m_KeyDrop.m_StartedAt = b.m_flClock;
            b.m_KeyDrop.m_Focused = 0;
            b.m_KeyDrop.m_bLanded = false;
            audio::PlaySound("KeyReveal");
        }
        if (flIn < KEY_FALL)
            return false;
        if (!b.m_KeyDrop.m_bLanded) {
            b.m_KeyDrop.m_bLanded = true;
            audio::PlaySound("PutGlass");
        }
        if (flIn < KEY_FALL + 0.3f)
            return false;
        bool bBoth = !b.m_KeyDrop.m_aTakenAt[0] && !b.m_KeyDrop.m_aTakenAt[1];
        if (bBoth && (in.m_bLeft || in.m_bRight)) {
            int iFocus = in.m_bLeft ? 0 : 1;
            if (iFocus != b.m_KeyDrop.m_Focused)
                audio::PlaySound("FocusGlass");
            b.m_KeyDrop.m_Focused = iFocus;
        }
        if (b.m_KeyDrop.m_Focused && (in.m_bA || (b.m_bAutoPlay && flIn > (bBoth ? 2.0f : 3.5f)))) {
            b.m_KeyDrop.m_aTakenAt[*b.m_KeyDrop.m_Focused] = b.m_flClock;
            audio::PlaySound("RewardKey");
            if (bBoth)
                b.m_KeyDrop.m_Focused = 1 - *b.m_KeyDrop.m_Focused;
            else
                b.m_KeyDrop.m_Focused.reset();
        }
        return !b.m_KeyDrop.m_Focused && b.m_flClock >= std::max(*b.m_KeyDrop.m_aTakenAt[0], *b.m_KeyDrop.m_aTakenAt[1]) + KEY_TAKE;
    }
    case Op::ITEM:
        b.m_Fragment.m_bPanelOpen = Spits(b) && !(flIn > 0.3f && (in.m_bA || (b.m_bAutoPlay && flIn > 2.5f)));
        if (!b.m_Fragment.m_bPanelOpen && Spits(b))
            audio::PlaySound("ClickButton");
        return !b.m_Fragment.m_bPanelOpen;
    case Op::VANISH:
        if (bFirst && Spits(b)) {
            b.m_Fragment.m_VanishingAt = b.m_flClock;
            audio::PlaySound("SelectGlass");
        }
        if (Spits(b) && flIn < FRAGMENT_VANISH)
            return false;
        b.m_Fragment.m_StartedAt.reset();
        return true;
    case Op::MOTES_STOP:
        b.m_Motes.m_bSpawning = false;
        if (step.m_iI == 1)
            for (Mote &mote : b.m_Motes.m_aSlots)
                mote.m_flLife = -1;
        return true;
    case Op::DRUNK:
        drunk::SetLevel(step.m_iI);
        return true;
    case Op::END_WON:
        b.m_End = BattleEnd::WON;
        return false;
    case Op::END_LOST:
        b.m_End = BattleEnd::LOST;
        return false;
    case Op::END_LOST_LIFE:
        b.m_End = BattleEnd::LOST_LIFE;
        return false;
    }
    return true;
}

} // namespace

// ---- Public -----------------------------------------------------------------------------------------------------

namespace {
}

#ifdef MEMWATCH
// The test overlay's list of what is held (the memory's lowest points): each picture list's KB of texture.
static void DescribeHeld(void *pContext, char *pszText, int iSize)
{
    const Battle &b = *static_cast<const Battle *>(pContext);
    int iAt = 0;
    auto add = [&](const char *pszName, std::initializer_list<const std::vector<EventPicture> *> lists, int iExtra = 0) {
        int iBytes = iExtra;
        for (const std::vector<EventPicture> *list : lists)
            for (const EventPicture &picture : *list)
                iBytes += picture.m_Texture != 0 ? picture.m_iBytes : 0;
        if (iBytes > 0 && iAt < iSize - 10)
            iAt += std::snprintf(pszText + iAt, static_cast<size_t>(iSize - iAt), "%s%d ", pszName, (iBytes + 512) / 1024);
    };
    int iSingles = 0;
    for (const auto &[name, picture] : b.m_Pictures)
        iSingles += picture.m_Texture != 0 ? picture.m_iBytes : 0;
    int iStrips = 0;
    for (const EventPicture &strip : b.m_HandDrawings.m_aStrips)
        iStrips += strip.m_Texture != 0 ? strip.m_iBytes : 0;
    add("pic", {}, iSingles);
    add("gl", {&b.m_GlassDrawings.m_Start, &b.m_GlassDrawings.m_Loop, &b.m_GlassDrawings.m_Select});
    add("id", {&b.m_FemmeDrawings.m_Idle, &b.m_FemmeDrawings.m_Haggard});
    add("ch", {&b.m_FemmeDrawings.m_Cheer});
    add("pc", {&b.m_HandDrawings.m_Cheer});
    add("dr", {&b.m_FemmeDrawings.m_Drink});
    add("pd", {&b.m_HandDrawings.m_Drink});
    add("rs", {&b.m_FemmeDrawings.m_ResultStrong, &b.m_FemmeDrawings.m_ResultBack, &b.m_FemmeDrawings.m_ResultFront});
    add("pk", {&b.m_FemmeDrawings.m_PukeBack, &b.m_FemmeDrawings.m_PukeFront});
    add("wn", {&b.m_FemmeDrawings.m_WinBack, &b.m_FemmeDrawings.m_WinFront, &b.m_FemmeDrawings.m_WinB});
    add("hd", {&b.m_HandDrawings.m_Wait, &b.m_HandDrawings.m_Yes, &b.m_HandDrawings.m_No}, iStrips);
    add("fi", {&b.m_Effect.m_Fire});
    add("ru", {&b.m_FemmeDrawings.m_Suggest, &b.m_FemmeDrawings.m_Yes, &b.m_Rule.m_CutInDrawings});
    add("pl", {}, post::Bytes());  // the pulse's picture of the scene
}
#endif

namespace {
// data/vials.bin (make_vials.py): the liquid's veins (as alpha) and its flow (as a shade), and a bubble's ring, made here.
void LoadVials(Battle &b)
{
    constexpr int WIDE = 64, TALL = 256, FLOW = 64, RING = 16;
    std::vector<uint8_t> data(WIDE * TALL + FLOW * FLOW);
    audio::DiscLock lock;
    SDL_IOStream *pFile = SDL_IOFromFile(DataPath("vials.bin").c_str(), "rb");
    if (pFile == nullptr || SDL_ReadIO(pFile, data.data(), data.size()) != data.size()) {
        std::printf("battle: vials.bin did not load: the liquid without its patterns\n");
        std::fill(data.begin(), data.begin() + WIDE * TALL, uint8_t{0});
        std::fill(data.begin() + WIDE * TALL, data.end(), uint8_t{230});
    }
    if (pFile != nullptr)
        SDL_CloseIO(pFile);
    auto make = [](GLuint &texture, bool bRepeats) {
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
            glTexParameteri(GL_TEXTURE_2D, wrap, bRepeats ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    };
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    make(b.m_Board.m_Veins, true);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA8, WIDE, TALL, 0, GL_ALPHA, GL_UNSIGNED_BYTE, data.data());
    make(b.m_Board.m_Flow, true);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, FLOW, FLOW, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, data.data() + WIDE * TALL);
    // The ring, from 0.4 to 1 of the sprite, with its smaller pictures: far away it is two pixels.
    make(b.m_Board.m_Ring, false);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    for (int iSize = RING, iLevel = 0; iSize > 0; iSize /= 2, iLevel++) {
        std::vector<uint8_t> pixels(static_cast<size_t>(iSize * iSize * 4), 255);
        for (int i = 0; i < iSize * iSize; i++) {
            int iIn = 0;
            for (int k = 0; k < 64; k++) {
                float flDx = (static_cast<float>(i % iSize) + (static_cast<float>(k % 8) + 0.5f) / 8) / static_cast<float>(iSize) * 2 - 1;
                float flDy = (static_cast<float>(i / iSize) + (static_cast<float>(k / 8) + 0.5f) / 8) / static_cast<float>(iSize) * 2 - 1;
                float r = flDx * flDx + flDy * flDy;
                iIn += r >= 0.16f && r <= 1 ? 1 : 0;
            }
            pixels[static_cast<size_t>(i * 4 + 3)] = static_cast<uint8_t>(iIn * 255 / 64);
        }
        glTexImage2D(GL_TEXTURE_2D, iLevel, GL_RGBA, iSize, iSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    }
}
} // namespace

Battle *StartBattle(const Ui &ui, const EventPack &events, int iRound, int iCoins, bool bFirstWin, uint32_t u32Seed, bool bHeadStart,
                    bool bWithSouls)
{
#ifdef RULE_LEVEL
    match::SetLevel(RULE_LEVEL);  // the rule test builds: the story level whose rules are to be seen
#endif
    Battle *b = new Battle(ui, events);
#ifdef MEMWATCH
    memwatch::SetHeld(DescribeHeld, b);
#endif
    Uint64 began = SDL_GetTicksNS();
    if (!b->m_Pack.Open(DataPath("battle.pkl"))) {
        std::printf("battle: battle.pkl did not open\n");
        memwatch::SetHeld(nullptr, nullptr);
        delete b;
        return nullptr;
    }
    if (!b->m_CardPack.Open(DataPath("cardfx.pkl")))
        std::printf("battle: cardfx.pkl did not open: the cards without their effects\n");
    std::string error;
    b->m_Board.m_bLoaded = LoadScene(DataPath("props_board.pkl"), b->m_Board.m_Scene, error);
    std::copy(BOARD_LIGHT, BOARD_LIGHT + 3, b->m_Board.m_Scene.m_aTint);
    LoadVials(*b);
    if (!b->m_Board.m_bLoaded) {
        std::printf("battle: the scoreboard did not load: %s\n", error.c_str());
        b->m_Board.m_Error = error;
    }
    for (const char *pszName : {"plate", "obiwhite", "bonus", "bonusobi", "coin", "handcoin", "moneyobi", "digminus", "dig0", "dig1", "dig2", "num00", "num01", "num02",
                             "num03", "num04", "num05", "num06", "num07", "num08", "num09", "num10", "num11", "num12", "num13",
                             "num14", "num15", "num16", "num17", "num18", "num19", "num20", "num21", "num22", "num23",
                             "dig3", "dig4", "dig5", "dig6", "dig7", "dig8", "dig9", "divider", "underline", "lineabv", "pwait0",
                             "bottle_hellmouth", "bottle_hellquila", "bottle_water", "bottle_hellspirytus", "rule01", "ricon01",
                             "ricon02", "ricon03", "ricon05", "ricon06", "ricon08", "ricon09", "ricon_bowl", "cardback", "cardcheck",
                             "cardobi", "cardline", "circle", "circlelight", "glow11", "glow12", "glow13", "glow14", "glow15", "glow16", "glow17", "glow18", "glow19",
                             "glow20", "glow21", "glow23"})
        Load(*b, pszName);
    if (auto circle = b->m_Pictures.find("circle"); circle != b->m_Pictures.end()) {  // seen at a slant: its thin lines would blur to grey
        glBindTexture(GL_TEXTURE_2D, circle->second.m_Texture);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 4);
    }
    LoadPictures(b->m_Pack, "gstart", b->m_GlassDrawings.m_Start);
    LoadPictures(b->m_Pack, "gloop", b->m_GlassDrawings.m_Loop);
    LoadPictures(b->m_Pack, "gsel", b->m_GlassDrawings.m_Select);
    std::printf("battle: its pictures read in %.2f s\n", static_cast<double>(SDL_GetTicksNS() - began) / 1e9);
#if defined(TITLE_TEST) || defined(SPEED_TEST)
    b->m_bAutoPlay = true;
#endif
    b->m_Win.m_bFirst = bFirstWin;
    b->m_u32Seed = u32Seed;
    b->m_M.m_iRound = iRound;
    match::Start(b->m_M, iRound, u32Seed);
    b->m_M.m_iCoins = iCoins;
    b->m_Purse.m_iShown = b->m_Purse.m_iGoal = iCoins;
    if (bWithSouls) {
        const souls::State &owned = souls::Owned();
        b->m_Swallowed.m_iCount = owned.m_iPendingCount;
        std::copy(owned.m_Pending.begin(), owned.m_Pending.end(), b->m_Swallowed.m_Ids.begin());
    }
    b->m_Shelf.m_Shift = {{SHELF_LOW[0], SHELF_LOW[1], SHELF_LOW[2]}, {SHELF_HIGH[0], SHELF_HIGH[1], SHELF_HIGH[2]}, {0, 0, 0}};
    StartMatch(*b);
    drunk::Begin();  // GA_MainGame_UpdateDrunkEffect: the effect for the whole match, at level 0
    // The match's short sounds in memory before they are needed: a count's ticks, read at their first play, came late and bunched.
    for (int i = 1; i <= 9; i++)
        for (const char *pszWay : {"Up", "Down"})
            audio::Preload(("Baccuhs_Number" + std::string(pszWay) + "_" + std::to_string(i)).c_str());
    for (const char *pszName : {"ClickButton", "FocusHand", "FocusGlass", "SelectGlass", "PutGlass", "Drinking", "BottleChange", "OpenInfoPanel", "TrickCardError", "Framein", "RotateBoard"})
        audio::Preload(pszName);
    if (bHeadStart) {
        // One Drink, One Chat's reservation (@UseBarDrink, CS_Battle_Start's @ApplyBattleStartBonus): both start at 1.
        b->m_M.m_Femme.m_iIntoxication = b->m_M.m_Player.m_iIntoxication = 1;
        JumpFill(*b, 0);
        JumpFill(*b, 1);
    }
    // The board comes down with the screen still black (CS_Battle_Start's ShowBoard).
    return b;
}

Battle *StartBarDrink(const Ui &ui, const EventPack &events, int iRound, int iCoins, uint32_t u32Seed)
{
    Battle *b = StartBattle(ui, events, iRound, iCoins, false, u32Seed, false, false);
    if (b == nullptr)
        return nullptr;
    b->m_bBarDrink = true;
    b->m_Camera.m_From = b->m_Camera.m_To = BAR_POSE;
    SetVignette(*b, 1.25f, 0);
    SetFemme(*b, FemmeClip::CHEERS, 0);  // Cheers.1frame: her glass held, waiting
    b->m_Results.m_iFemmeGain = 5;  // her reaction is the strong one (Drink.Strong, Result.Strong)
    b->m_Results.m_iPlayerGain = match::Info(match::Drink::HELLMOUTH).m_iAbv;
    StreamToast(*b, -CHEERS_AT, true);  // the glass held: her first cheers drawing, with the next, read now
    Go(*b, Phase::BAR);
    return b;
}

void SetLastWin(Battle &battle, bool bLast) { battle.m_Win.m_bLastOfLevel = bLast; }

void SetStoryWin(Battle &battle, bool bFinal, bool bHasFragment)
{
    battle.m_Win.m_bBeforeScene = bFinal;
    battle.m_Win.m_bHasFragment = bHasFragment;
}

void SetOpening(Battle &battle, int iLevel)
{
    static const int BEFORE[3] = {6, 36, 66};  // the levels' first maxima
    if (iLevel < 2)
        return;
    battle.m_Opening.m_Level = iLevel;
    if (iLevel == match::CHALLENGE)
        return;
    battle.m_Opening.m_iMaxFrom = BEFORE[iLevel - 2] * (match::Strong() ? 3 : 2) / 2;
    battle.m_Opening.m_MaxShown = battle.m_Opening.m_iMaxFrom;
}

namespace {
void FreeMoteTexture();  // with the motes, below
} // namespace

void FreeBattle(Battle *b)
{
    if (b == nullptr)
        return;
    memwatch::SetHeld(nullptr, nullptr);
    glFinish();
    skill::Close(b->m_Film.m_Clip);
    FreeEffect(*b);
    EventPack::Free(b->m_Effect.m_Swirl.m_Picture);
    EventPack::Free(b->m_Fragment.m_Picture);
    for (EventPicture &key : b->m_KeyDrop.m_aPictures)
        EventPack::Free(key);
    for (auto &[name, picture] : b->m_Pictures)
        EventPack::Free(picture);
    for (auto *pList : {&b->m_GlassDrawings.m_Start, &b->m_GlassDrawings.m_Loop, &b->m_GlassDrawings.m_Select, &b->m_FemmeDrawings.m_Idle, &b->m_FemmeDrawings.m_Haggard, &b->m_FemmeDrawings.m_Cheer, &b->m_FemmeDrawings.m_Drink,
                       &b->m_FemmeDrawings.m_ResultStrong, &b->m_FemmeDrawings.m_ResultBack, &b->m_FemmeDrawings.m_ResultFront, &b->m_FemmeDrawings.m_PukeBack, &b->m_FemmeDrawings.m_PukeFront, &b->m_FemmeDrawings.m_WinBack, &b->m_FemmeDrawings.m_WinFront, &b->m_FemmeDrawings.m_WinB,
                       &b->m_HandDrawings.m_Cheer, &b->m_HandDrawings.m_Drink, &b->m_Effect.m_Fire, &b->m_FemmeDrawings.m_Suggest, &b->m_FemmeDrawings.m_Yes, &b->m_Rule.m_CutInDrawings})
        FreeList(*pList);
    FreeHands(*b);
    FreeScene(b->m_Board.m_Scene);
    for (GLuint texture : {b->m_Board.m_Veins, b->m_Board.m_Flow, b->m_Board.m_Ring})
        if (texture != 0)
            glDeleteTextures(1, &texture);
    post::Free();
    FreeMoteTexture();
    drunk::End();
    delete b;
}

// ---- View Hand, View Status and the "?" ----

// The player has something to choose, and nothing chosen yet: where the PC has its "?" buttons and its two views.
bool Choosing(const Battle &b)
{
    if (b.m_bBarDrink)
        return false;
    switch (b.m_Phase) {
    case Phase::BOTTLES:
    case Phase::RULE:
        return b.m_Hands.m_bUp && !b.m_Hands.m_Chosen && !b.m_Hands.m_OutAt && !b.m_Shelf.m_NewBottlesAt && b.m_flClock - b.m_Hands.m_flUpAt >= HANDS_READY;
    case Phase::TRICK:
        return b.m_Cards.m_Hand.HasShown() && !b.m_Cards.m_bInUse && b.m_Cards.m_flPickShotAt < b.m_Cards.m_Hand.m_flShownAt && b.m_flClock - b.m_Cards.m_Hand.m_flShownAt >= CARD_IN + 0.1f;
    case Phase::PICK:
        return b.m_Picking.m_bPlaced && !Picked(b) && b.m_flClock >= b.m_Picking.m_flNextPickAt;
    default:
        return false;
    }
}

// The notes of this screen's "?" buttons, the one in focus first.
std::vector<help::Page> HelpPages(const Battle &b)
{
    std::vector<help::Page> pages;
    auto add = [&](std::initializer_list<help::Kind> kinds) {
        for (help::Kind kind : kinds)
            pages.push_back(help::PageOf(b.m_Ui, kind));
    };
    auto rules = [&] {  // ActiveFamTrick: the rules that hold, in their own words
        for (int iId : {b.m_M.m_Rule.m_iRule, b.m_M.m_Rule.m_iPartner})
            if (const rules::Item *pItem = b.m_M.m_Rule.Any() && iId != rules::NONE ? rules::Find(iId) : nullptr)
                pages.push_back({Text(b.m_Ui, pItem->m_pszName), Text(b.m_Ui, pItem->m_pszDescription)});
    };
    if (b.m_Phase == Phase::RULE) {
        add({help::Kind::RULE, help::Kind::COIN});
    } else if (b.m_Phase == Phase::BOTTLES && b.m_View.m_Open == View::NONE) {
        if (b.m_Hands.m_iFocused == CHANGE_HAND)
            add({help::Kind::COIN, help::Kind::DECK});
        else
            add({help::Kind::DECK, help::Kind::COIN});
        rules();
        add({help::Kind::ROUND});
    } else if (b.m_Phase == Phase::TRICK || b.m_View.m_Open == View::HAND) {
        add({help::Kind::CARD});
        rules();
        add({help::Kind::ROUND});
    } else {
        add({help::Kind::ROUND});
        rules();
        add({help::Kind::CARD});
    }
    return pages;
}

#ifdef VIEW_TEST
// Test build (make VIEW_TEST=yes with a CARD_TEST): every key of this block once, 0.8 s apart, as soon as there is something to choose: at the
// bottles the notes and the hand, at the cards and at the glasses the notes and the status. ("-": on to the next screen by itself.)
BattleInput ViewTest(Battle &b, float flSeconds)
{
    static const char SCRIPT[] = "ayaaaxrybb-yaaxb-yaaxb-";
    BattleInput in;
    b.m_ViewTest.m_iTurn = 0;
    const char cKey = b.m_ViewTest.m_iStep < static_cast<int>(sizeof(SCRIPT)) - 1 ? SCRIPT[b.m_ViewTest.m_iStep] : 0;
    const int iScreen = static_cast<int>(std::count(SCRIPT, SCRIPT + std::min<size_t>(static_cast<size_t>(b.m_ViewTest.m_iStep), sizeof(SCRIPT) - 1), '-'));
    const Phase aPhases[3] = {Phase::BOTTLES, Phase::TRICK, Phase::PICK};
    b.m_ViewTest.m_bRunning = cKey != 0 && iScreen < 3 && b.m_Phase == aPhases[iScreen] && (Choosing(b) || b.m_View.m_Open != View::NONE || help::Showing());
    if (!b.m_ViewTest.m_bRunning)
        return in;
    if (b.m_AutoPressAt)
        b.m_AutoPressAt = b.m_flClock + 1.0f;
    b.m_ViewTest.m_flWaited += flSeconds;
    if (b.m_ViewTest.m_flWaited < 0.8f)
        return in;
    b.m_ViewTest.m_flWaited = 0;
    b.m_ViewTest.m_iStep++;
    in.m_bX = cKey == 'x';
    in.m_bY = cKey == 'y';
    in.m_bA = cKey == 'a';
    in.m_bB = cKey == 'b';
    in.m_bRight = cKey == 'r';
    b.m_ViewTest.m_iTurn = cKey == 'r' ? 1 : 0;
    return in;
}
#endif

void CloseView(Battle &b)
{
    audio::PlaySound("ClickButton");
    if (b.m_View.m_Open == View::HAND)
        b.m_Cards.m_iFocused = b.m_View.m_iCardBefore;
    else
        MoveShelf(b, 0);
    if (b.m_View.m_Open == View::STATUS && b.m_Phase == Phase::PICK)
        LookDownTo(b, 1, 0.2f);
    b.m_View.m_Open = View::NONE;
    b.m_View.m_Button.Show(b.m_flClock);
}

// The two views and the "?". True: the press was theirs, or a view is open: the match gets none of this frame's buttons.
bool UpdateView(Battle &b, const BattleInput &in)
{
    const bool bChoosing = Choosing(b);
    const bool bWanted = bChoosing && b.m_Phase != Phase::RULE && (b.m_Phase != Phase::BOTTLES || b.m_M.m_iHandCount > 0);
    if (bWanted != b.m_View.m_bAvailable) {  // BCS_StatusCheckButton: in from 500 units to the right over 0.3 s, out over 0.15 s
        b.m_View.m_bAvailable = bWanted;
        if (bWanted)
            b.m_View.m_Button.Show(b.m_flClock);
        else
            b.m_View.m_Button.Hide(b.m_flClock);
    }
    if (b.m_View.m_Open == View::NONE) {
        if (!bChoosing)
            return false;
        if (in.m_bY) {
            help::Open(HelpPages(b), b.m_Events);
            return true;
        }
        if (!in.m_bX || !bWanted)
            return false;
        audio::PlaySound("ClickButton");
        b.m_View.m_flOpenedAt = b.m_flClock;
        b.m_View.m_Button.Hide(b.m_flClock);
        if (b.m_Phase == Phase::BOTTLES) {
            b.m_View.m_Open = View::HAND;
            b.m_View.m_iCardBefore = b.m_Cards.m_iFocused;
            b.m_Cards.m_iFocused = 0;
            b.m_Cards.m_flFocusedAt = b.m_Cards.m_flDealtAt = b.m_flClock;
        } else {
            b.m_View.m_Open = View::STATUS;
            b.m_Shelf.m_flSide = IsWidescreen() ? STATUS_SHELF_SIDE : STATUS_SHELF_SIDE_43;
            MoveShelf(b, 1);
            if (b.m_Phase == Phase::PICK)
                LookDownTo(b, 0, 0.2f);  // (the look down at the glasses would cut the bottles' numbers off)
        }
        return true;
    }
    if (in.m_bY) {
        help::Open(HelpPages(b), b.m_Events);
    } else if (in.m_bB || in.m_bX || in.m_bA) {
        CloseView(b);
    } else if (b.m_View.m_Open == View::HAND && (in.m_bLeft || in.m_bRight)) {
        int iTo = std::clamp(b.m_Cards.m_iFocused + (in.m_bRight ? 1 : -1), 0, b.m_M.m_iHandCount - 1);
        if (iTo != b.m_Cards.m_iFocused) {
            b.m_Cards.m_iFocused = iTo;
            b.m_Cards.m_flFocusedAt = b.m_flClock;
            audio::PlaySound("OpenInfoPanel");
        }
    }
    return true;
}

// CanOpenGameMenu: the states PlayDrinkToBoard and SuggestChangeRules with the hands up, SelectTrickCard with the cards up, PlayerSelectGlass.
bool BattleMenuAllowed(const Battle &b) { return b.m_View.m_Open == View::NONE && Choosing(b) && !help::Showing(); }
int BattleTurn(const Battle &b) { return b.m_M.m_iTurn; }

#ifdef _DEBUG
match::Match *BattleMatch(Battle &b)
{
    bool bChoice = (b.m_Phase == Phase::BOTTLES && b.m_flT > BOTTLES_AT) || (b.m_Phase == Phase::PICK && b.m_Picking.m_bPlaced && !Picked(b)) ||
                  (b.m_Phase == Phase::TRICK && b.m_Cards.m_Hand.HasShown() && !b.m_Cards.m_bInUse && b.m_Cards.m_flPickShotAt < b.m_Cards.m_Hand.m_flShownAt);
    return bChoice ? &b.m_M : nullptr;
}

void BattleGaugesChanged(Battle &b)
{
    SetFill(b, 0, b.m_M.m_Femme);
    SetFill(b, 1, b.m_M.m_Player);
}

void BattleHandChanged(Battle &b) { b.m_Cards.m_iFocused = std::min(b.m_Cards.m_iFocused, b.m_M.m_iHandCount); }
#endif

// The tutorial's tip for this moment, if there is one still to come. True: it is open now, and the match stands still under it.
bool ShowTip(Battle &b)
{
    using tutorial::Tip;
    if (b.m_bBarDrink || b.m_View.m_Open != View::NONE)
        return false;
    auto show = [&b](Tip tip) { return tutorial::Show(tip, b.m_Ui, b.m_Events); };
    switch (b.m_Phase) {
    case Phase::BOTTLES:
        if (!Choosing(b) || b.m_flClock - b.m_Hands.m_flUpAt < HANDS_READY + 0.5f || b.m_flClock - b.m_Shelf.m_Height.m_flStartedAt < SHELF_SECONDS)
            return false;
        return show(Tip::GOAL) || show(Tip::BOTTLES) || show(Tip::LOCKIN) || (match::ChangeCost(b.m_M) > 0 && show(Tip::COINS)) ||
               (b.m_M.m_iTurn > 1 && show(Tip::BUTTONS));
    case Phase::RULE:
        return Choosing(b) && b.m_flClock - b.m_Hands.m_flUpAt > HANDS_READY + 0.3f && show(Tip::RULE);
    case Phase::TRICK:
        return Choosing(b) && show(Tip::USECARD);
    case Phase::PICK:
        return Choosing(b) && b.m_flClock - b.m_Camera.m_LookDown.m_flStartedAt > b.m_Camera.m_LookDown.m_flSeconds && show(Tip::GLASS);
    case Phase::CHEER:  // the board in close-up, both counts done
        return b.m_Outcome == match::Outcome::GOING_ON && b.m_Results.m_bVisible && b.m_Results.m_aShownAt[1] > b.m_Results.m_aShownAt[0] && b.m_flClock - std::max(b.m_Results.m_aShownAt[1], b.m_Board.m_flShakenAt) > 0.4f &&
               b.m_Board.m_aSides[0].m_iScore == b.m_Board.m_aSides[0].m_iScoreTo && b.m_Board.m_aSides[1].m_iScore == b.m_Board.m_aSides[1].m_iScoreTo && show(Tip::BOARD);
    case Phase::DRAW:
        if (b.m_Draw.m_bDiscarding)
            return !b.m_Draw.m_DiscardedAt && b.m_Cards.m_Hand.HasShown() && b.m_flClock - b.m_Cards.m_Hand.m_flShownAt >= CARD_IN + 0.1f && show(Tip::DISCARD);
        return b.m_flT >= DRAW_DONE_AT - 0.3f && !b.m_Draw.m_OutAt && b.m_M.m_iHandCount > 0 && show(Tip::CARD);
    default:
        return false;
    }
}

BattleEnd UpdateBattle(Battle &b, const BattleInput &input, float flSeconds)
{
    const bool bClose = tutorial::Showing(tutorial::Tip::BOTTLES) || (tutorial::Showing(tutorial::Tip::GOAL) && tutorial::Due(tutorial::Tip::BOTTLES));
    b.m_Camera.m_flTipLook = std::clamp(b.m_Camera.m_flTipLook + (bClose ? flSeconds : -flSeconds) / TIP_LOOK, 0.0f, 1.0f);
    b.m_Camera.m_flTipTilt = std::clamp(b.m_Camera.m_flTipTilt + (tutorial::Showing(tutorial::Tip::BOARD) ? flSeconds : -flSeconds) / TIP_TILTING, 0.0f, 1.0f);
    // The first choice of bottles there ever is: the note on what the match is, half a second after the hands can be pressed. The match waits.
    if (help::Showing()) {
#ifdef VIEW_TEST
        const BattleInput test = ViewTest(b, flSeconds);
        help::Update(test.m_bA, test.m_bB, flSeconds, b.m_ViewTest.m_iTurn);
#else
        help::Update(input.m_bA, input.m_bB || input.m_bY, flSeconds, input.m_bLeft ? -1 : input.m_bRight ? 1 : 0);
#endif
        return BattleEnd::GOING_ON;
    }
    b.m_View.m_flMenuAllowedFor = BattleMenuAllowed(b) ? b.m_View.m_flMenuAllowedFor + flSeconds : 0;
    if (ShowTip(b))
        return BattleEnd::GOING_ON;
    if (b.m_Phase == Phase::BOTTLES && b.m_Hands.m_bUp && !b.m_Hands.m_Chosen && !b.m_Hands.m_OutAt && !b.m_Shelf.m_NewBottlesAt && !b.m_bBarDrink &&
        !help::Seen(help::Kind::ROUND) && b.m_flClock - b.m_Hands.m_flUpAt > HANDS_READY + 0.5f)
        help::Open(help::Kind::ROUND, b.m_Ui, b.m_Events);
    b.m_flClock += flSeconds;
    for (GlassView &glass : b.m_aGlasses) {
        bool bGone = glass.m_Mode == GlassMode::HIDDEN ||
                    (glass.m_Mode == GlassMode::PICK && (b.m_flClock - glass.m_flAt) * battle_data::GLASS_FPS >= battle_data::GLASS_SELECT_COUNT);
        glass.m_flCircle = bGone ? 0 : std::clamp(glass.m_flCircle + (glass.m_bOpen ? flSeconds / CIRCLE_IN : -flSeconds / CIRCLE_OUT), 0.0f, 1.0f);
        glass.m_flTurned = glass.m_flCircle > 0 ? glass.m_flTurned + flSeconds : 0;
    }
    UpdateBoardTurn(b);
    for (int i = 0; i < b.m_M.m_iHandCount; i++)
        LoadCardPicture(b, b.m_M.m_Hand[static_cast<size_t>(i)]);
    for (int i = 0; i < b.m_M.m_iBuffCount; i++)
        LoadCardPicture(b, b.m_M.m_Buffs[static_cast<size_t>(i)].m_Card);
    b.m_flPrevious = b.m_bFresh ? NOT_BEGUN : b.m_flT;
    b.m_bFresh = false;
    b.m_flT += flSeconds;
    CountScores(b);
    CountCoins(b);
    UpdateEyes(b);
    UpdateMotes(b, flSeconds);
    drunk::Update(flSeconds, b.m_Board.m_aSides[1].m_flFillTo);
    UpdateBubbles(b, flSeconds);
    // Level 3's pool of light over the table (PoolLift, StaticPool) falls on the scoreboard: about 1.7 times there, for its dark colours.
    for (int c = 0; c < 3; c++)
        b.m_Board.m_Scene.m_aTint[c] = BOARD_LIGHT[c] * (match::Level() == 3 ? 1.7f : 1.0f);
#ifdef PULSE_TEST
    if (std::fmod(b.m_flClock, 3.0f) < flSeconds) {  // (a test build: a full pulse every 3 seconds, to see it on a screenshot)
        b.m_Pulse.m_flStartedAt = b.m_flClock;
        b.m_Pulse.m_flStrength = 1.0f;
    }
#endif
    // Her idle follows how drunk she is (a rule, a card or the debug menu may change it between two toasts).
    if (b.m_Femme.m_Clip == FemmeClip::IDLE && !b.m_FemmeDrawings.m_Idle.empty() && (b.m_Phase == Phase::BOTTLES || b.m_Phase == Phase::TRICK || b.m_Phase == Phase::TURN_END))
        LoadIdle(b);
    BattleInput in = input;
    if (b.m_bAutoPlay) {
        // Test builds play by themselves: a Change on the first turn, then Lock In; the middle glass.
        in = BattleInput{};
        if (b.m_AutoPressAt && b.m_flClock >= *b.m_AutoPressAt) {
            in.m_bA = true;
            b.m_AutoPressAt.reset();
        }
    }
#ifdef VIEW_TEST
    if (BattleInput pressed = ViewTest(b, flSeconds); b.m_ViewTest.m_bRunning)
        in = pressed;
#endif
    if (UpdateView(b, in))
        in = BattleInput{};
    UpdateLine(b, flSeconds);
    UpdateHands(b, in, flSeconds);

    switch (b.m_Phase) {
    case Phase::START:
        if (b.m_Opening.m_Level) {
            if (At(b, 0.5f)) {
                int iLevel = *b.m_Opening.m_Level;
                b.m_Opening.m_Level.reset();
                if (iLevel == 2)
                    StartScript(b, OPENING_2, static_cast<int>(std::size(OPENING_2)));
                else if (iLevel == 3)
                    StartScript(b, OPENING_3, static_cast<int>(std::size(OPENING_3)));
                else if (iLevel == match::CHALLENGE)
                    StartScript(b, OPENING_5, static_cast<int>(std::size(OPENING_5)));
                else
                    StartScript(b, OPENING_4, static_cast<int>(std::size(OPENING_4)));
            }
            break;
        }
        if (At(b, 0.5f))
            FadeTo(b, 0, FADE_START);
#ifdef LIVES_TEST
        // The test build of the lives: lost at once (Judge: CS_Battle_Lose with a life left, else CS_EVENT_020_00), 12 drunk.
        if (At(b, 0.55f)) {
            b.m_M.m_iDrunk = 12;
            b.m_Outcome = match::Outcome::FEMME_WINS;
#ifdef DEATH_LEVEL
            LoadPictures(b.m_Pack, b.m_Femme.m_Art.m_pszResultStrong, b.m_FemmeDrawings.m_ResultStrong);  // as from a toast: her result loop on
            SetFemme(b, FemmeClip::RESULT_STRONG);
#endif
            Judge(b);
        }
        break;
#endif
#ifdef OVERKILL_TEST
        // The test build of an overkill: Femme 12 over her maximum at once, not the first win.
        if (At(b, 0.55f)) {
            b.m_Win.m_bFirst = false;
#ifdef KISS_WIN_TEST
            b.m_M.m_bKissUsed = true;  // ... after a Pukey Kiss
            b.m_Win.m_bHasFragment = false;
#endif
#ifdef LAST_TEST
            b.m_M.m_Femme.m_iIntoxication = b.m_M.m_Femme.m_iMax;  // level 4's third win, no overkill
#else
            b.m_M.m_Femme.m_iIntoxication = b.m_M.m_Femme.m_iMax + 12;
#endif
            b.m_Outcome = match::Outcome::PLAYER_WINS;
            Judge(b);
        }
        break;
#endif
#ifdef WIN_TEST
        // The test build that watches the end: straight to the first win, its puke and motes.
        if (At(b, 0.55f)) {
#ifdef HELL_TEST
            b.m_M.m_Femme.m_iIntoxication = b.m_M.m_Femme.m_iMax;
            b.m_Outcome = match::Outcome::PLAYER_WINS;
            Judge(b);
#elif defined(LATER_WIN)
            StartScript(b, WIN, static_cast<int>(sizeof(WIN) / sizeof(WIN[0])));  // (LATER_WIN=yes: a later win's script)
#else
            StartScript(b, FIRST_WIN, static_cast<int>(sizeof(FIRST_WIN) / sizeof(FIRST_WIN[0])));
#endif
        }
        break;
#endif
        if (At(b, 0.55f))
            Go(b, match::GaugeFull(b.m_M) ? Phase::RULE : Phase::BOTTLES);
        break;
    case Phase::BOTTLES:
        if (Begins(b)) {
            SetFemme(b, FemmeClip::IDLE);
            LoadHands(b);
            b.m_flPrevious = 0;
        }
        if (At(b, BOTTLES_AT)) {
            if (b.m_Picking.m_Leftover)
                b.m_aGlasses[*b.m_Picking.m_Leftover].m_Mode = GlassMode::HIDDEN;  // back to the deck
            b.m_Picking.m_Leftover.reset();
            match::DealBottles(b.m_M);
            ShowBottles(b);
            b.m_Banner.Show(b.m_flClock);
            b.m_Purse.m_Panel.Show(b.m_flClock);
            HandsUp(b);
            Say(b, BottleLine(b));
            if (b.m_bAutoPlay)
                b.m_AutoPressAt = b.m_flClock + 2.5f;
        }
        if (b.m_Shelf.m_NewBottlesAt && b.m_flClock >= *b.m_Shelf.m_NewBottlesAt) {
            b.m_Shelf.m_NewBottlesAt.reset();
            ShowBottles(b);
            audio::PlaySound("BottleChange");
            Say(b, ConfirmLine(b, "CANCEL"));  // CS_Battle_Bottle_Cancel: once the new ones are up
            if (b.m_bAutoPlay)
                b.m_AutoPressAt = b.m_flClock + 2.0f;
        }
        if (b.m_bAutoPlay && b.m_Hands.m_bUp && !b.m_Hands.m_Chosen && !b.m_Shelf.m_NewBottlesAt) {
#if defined(RULE_TEST) && RULE_TEST > 0
            int iWanted = b.m_M.m_iTurn == 1 && b.m_M.m_iChanges < 3 && HandChangeable(b) ? CHANGE_HAND : ACCEPT_HAND;  // the rule test builds: three Changes to see the bottles the rule makes
#else
            int iWanted = b.m_M.m_iTurn == 1 && b.m_M.m_iChanges == 0 ? CHANGE_HAND : ACCEPT_HAND;
#endif
            if (b.m_Hands.m_iFocused != iWanted && b.m_flClock - b.m_Hands.m_flUpAt > 1.0f) {
                b.m_Hands.m_iFocused = iWanted;
                audio::PlaySound("FocusHand");
            }
        }
        if (b.m_Hands.m_Chosen == ACCEPT_HAND && !b.m_Hands.m_OutAt && b.m_flClock - b.m_Hands.m_flChosenAt >= LOCK_DELAY) {
            // Lock In: the shelf up, the hands and the panel out, the bonus paid, the glasses poured and shuffled.
            MoveShelf(b, 0);
            b.m_Hands.m_OutAt = b.m_flClock;
            b.m_BonusPanel.Hide(b.m_flClock);
            match::LockIn(b.m_M);
            Say(b, ConfirmLine(b, "CONFIRM"));
            MovePose(b, LOCKED_POSE);
            Go(b, Phase::LOCKED);
        }
        break;
    case Phase::LOCKED:
        if (At(b, GLASSES_AT)) {
            for (int i = 0; i < 3; i++) {
                b.m_aGlasses[i] = GlassView{GlassMode::START, b.m_flClock, (static_cast<float>(i) - 1) * GLASS_SLOT, true, b.m_M.m_Bottles[i],
                                         match::BottleAbv(b.m_M, b.m_M.m_Bottles[i]), false};
            }
            audio::PlaySound("PutGlass");
        }
        if (At(b, HANDS_OUT + 0.05f))
            FreeHands(b);
        if (At(b, LOCK_END)) {
            b.m_Banner.Hide(b.m_flClock);
            b.m_Purse.m_Panel.Hide(b.m_flClock);
            b.m_Picking.m_flShuffledAt = b.m_flClock;
            b.m_Picking.m_bPlaced = false;
            Go(b, Phase::SHUFFLE);
        }
        break;
    case Phase::SHUFFLE:
        if (At(b, 0.533f))
            for (GlassView &glass : b.m_aGlasses)
                glass.m_bOpen = false;
        if (At(b, 0.7f) || At(b, 0.7625f))
            audio::PlaySound("PutGlass");
        if (At(b, PICK_OPENS)) {
            // SelectTrickCard first when the player holds cards (it ends at once with none).
            if (b.m_M.m_iHandCount > 0)
                Go(b, Phase::TRICK);
            else
                OpenPick(b);
        }
        break;
    case Phase::PICK:
        if (b.m_flClock - b.m_Picking.m_flShuffledAt >= SHUFFLE_LENGTH) {
            if (!b.m_Picking.m_bPlaced) {
                PlaceDrinks(b);
                if (b.m_bAutoPlay)
                    b.m_AutoPressAt = b.m_flClock + 1.5f;
            }
            if (b.m_flClock < b.m_Picking.m_flNextPickAt) {
                // (the first of two glasses is on its way to the hand)
            } else if (!Picked(b)) {
                UpdateGlassFocus(b, in);
                if (in.m_bA && b.m_M.m_bDoubleFist && b.m_M.m_iPlayerGlass < 0) {
                    // Double-Fist: the first of two glasses taken, with the left hand (Only Use Reverse). The state runs again for
                    // the second once the first has been picked (GetPickDuration) and its WaitDelay is over.
                    match::PlayerTakes(b.m_M, b.m_Picking.m_iFocused);
                    b.m_aGlasses[b.m_Picking.m_iFocused].m_Mode = GlassMode::PICK;
                    b.m_aGlasses[b.m_Picking.m_iFocused].m_flAt = b.m_flClock;
                    audio::PlaySound("SelectGlass");
                    b.m_PlayerHand.m_Shows = PlayerHand::WAIT;
                    b.m_PlayerHand.m_flSince = b.m_PlayerHand.m_flFirstSince = b.m_flClock;
                    b.m_Picking.m_flNextPickAt = b.m_flClock + PICK_FLIPBOOK + PICK_WAIT;
                    if (b.m_bAutoPlay)
                        b.m_AutoPressAt = b.m_Picking.m_flNextPickAt + 0.5f;
                } else if (in.m_bA) {
                    b.m_Picking.m_flPickedAt = b.m_flClock;
                    match::PlayerTakes(b.m_M, b.m_Picking.m_iFocused);
                    b.m_aGlasses[b.m_Picking.m_iFocused].m_Mode = GlassMode::PICK;
                    b.m_aGlasses[b.m_Picking.m_iFocused].m_flAt = b.m_flClock;
                    audio::PlaySound("SelectGlass");
                    LookDownTo(b, 0, 0.2f);
                    b.m_Camera.m_LookDown.m_flStartedAt += 0.05f;
                    SetVignette(b, 0, 0.3f);
                    b.m_Plate.Hide(b.m_flClock);
                    b.m_PlayerHand.m_Shows = PlayerHand::WAIT;
                    b.m_PlayerHand.m_flSince = b.m_flClock;
                    b.m_flT = 0;
                    b.m_flPrevious = 0;
                }
            } else if (b.m_flT >= PICK_FLIPBOOK + PICK_WAIT) {
                Go(b, Phase::FEMME_PICK);
            }
        }
        break;
    case Phase::FEMME_PICK: {
        // Bell of Confusion, when it worked: she takes a second glass (Drink.Twice.Fam), 1.5 s after the first: the state waits 0.5 s,
        // sends Glass.Selected.Fam, waits 0.5 s and gives her pick again, with its own 0.5 s.
        float flSecond = b.m_M.m_bBell ? 3 * FEMME_WAIT : 0;
        if (At(b, FEMME_PICKS)) {
            int iGlass = match::FemmeTakes(b.m_M);
            if (iGlass >= 0) {
                b.m_aGlasses[iGlass].m_Mode = GlassMode::PICK;
                b.m_aGlasses[iGlass].m_flAt = b.m_flClock;
                audio::PlaySound("SelectGlass");
                b.m_Results.m_aDrinks[0] = b.m_M.m_Glasses[static_cast<size_t>(iGlass)];
            }
            b.m_Results.m_aDrinks[1] = b.m_M.m_iPlayerGlass >= 0 ? b.m_M.m_Glasses[static_cast<size_t>(b.m_M.m_iPlayerGlass)] : match::Drink::HELLMOUTH;
        }
        if (b.m_M.m_bBell && At(b, FEMME_PICKS + flSecond)) {
            int iGlass = match::FemmeTakesSecond(b.m_M);
            if (iGlass >= 0) {
                b.m_aGlasses[iGlass].m_Mode = GlassMode::PICK;
                b.m_aGlasses[iGlass].m_flAt = b.m_flClock;
                audio::PlaySound("SelectGlass");
            }
        }
        if (At(b, FEMME_PICKS + flSecond + FEMME_WAIT)) {
            b.m_Results.m_iFemmeGain = match::FemmeGain(b.m_M);
            b.m_Results.m_iPlayerGain = match::PlayerGain(b.m_M);  // Double-Fist: both glasses; the halving and the buffs
            b.m_Results.m_aStrengths[0] = b.m_Results.m_iFemmeGain;
            b.m_Results.m_aStrengths[1] = b.m_Results.m_iPlayerGain;
            // UpdateFamDefeatSealedOnCheer: looked at before they drink.
            b.m_Win.m_bSealed = false;
#ifdef FEMME_LAST
            b.m_Win.m_bLastOfLevel = true;
#endif
            if (b.m_Win.m_bLastOfLevel) {
                match::Match ahead = b.m_M;
#ifdef _DEBUG
                const int iOverkill = match::g_iOverkillNext;  // (the look ahead would use the debug menu's overkill up)
#endif
                b.m_Win.m_bSealed = match::DrinkGlasses(ahead) == match::Outcome::PLAYER_WINS;
#ifdef _DEBUG
                match::g_iOverkillNext = iOverkill;
#endif
            }
            b.m_Femme.m_Art = ArtFor(b.m_Win.m_bSealed ? 4 : ArtLevel(), b.m_M.m_Femme.m_iIntoxication, b.m_Win.m_bSealed);
            Go(b, Phase::BOTH);
        }
        break;
    }
    case Phase::BOTH:
        StreamToast(b, b.m_flT - BOTH_WAIT, false);  // the cheers' first drawings are read ahead while nothing moves but her idle
        if (At(b, BOTH_WAIT)) {
            b.m_Outcome = match::Outcome::GOING_ON;
            Go(b, Phase::CHEER);
        }
        break;
    case Phase::CHEER:
        UpdateCheer(b, in);
        break;
    case Phase::TURN_END:
        if (b.m_HandDrawings.m_Wait.empty()) {  // the drawn cards' hand is wanted in a moment: its pictures are read ahead
            for (const char *pszName : {"wait0", "wait1", "wait2", "wait3", "obiR", "obiRf"})
                b.m_Events.Prefetch(pszName);
        }
        if (Begins(b)) {
            if (int iGlass = match::LeftoverGlass(b.m_M); iGlass >= 0)
                b.m_Picking.m_Leftover = iGlass;
            else
                b.m_Picking.m_Leftover.reset();
            b.m_Picking.m_flCentredAt = b.m_flClock;
            b.m_flPrevious = 0;
            glFinish();
            FreeList(b.m_FemmeDrawings.m_ResultStrong);
            FreeList(b.m_FemmeDrawings.m_ResultBack);
            FreeList(b.m_FemmeDrawings.m_ResultFront);
            b.m_Win.m_bSealed = false;
        }
        if (At(b, CENTRE_MOVE) && b.m_Picking.m_Leftover) {
            b.m_aGlasses[*b.m_Picking.m_Leftover].m_bOpen = true;  // OpenToPlayer: the drink left over shown
            b.m_aGlasses[*b.m_Picking.m_Leftover].m_flX = 0;
        }
        if (At(b, CENTRE_MOVE + DRAW_CARD))
            Go(b, Phase::DRAW);  // DrawCard: a card for each glass the player drank
        break;
    case Phase::TRICK:
        UpdateTrick(b, in);
        break;
    case Phase::CHECK:
        UpdateCheck(b, in);
        break;
    case Phase::RULE:
        UpdateRule(b);
        break;
    case Phase::DRAW:
        UpdateDraw(b, in);
        break;
    case Phase::BAR:
        // CS_Search_BarDrink up to the toast: the fade in, one Hellmouth glass dropped with "1" on it, the pick.
        if (At(b, BAR_FADE_IN_AT))
            FadeTo(b, 0, BAR_FADE_IN);
        if (At(b, BAR_GLASS_AT)) {
            b.m_aGlasses[1] = GlassView{GlassMode::START, b.m_flClock, 0, true, match::Drink::HELLMOUTH, 1, false};
            audio::PlaySound("PutGlass");
            b.m_Picking.m_ChoosingSince = b.m_flClock;
            b.m_Plate.Show(b.m_flClock);
            b.m_Picking.m_iFocused = 1;
            if (b.m_bAutoPlay)
                b.m_AutoPressAt = b.m_flClock + 1.5f;
        }
        if (!b.m_Picking.m_BarPickedAt && b.m_flT >= BAR_PICK_READY && in.m_bA) {
            b.m_Picking.m_BarPickedAt = b.m_flClock;
            b.m_aGlasses[1].m_Mode = GlassMode::PICK;
            b.m_aGlasses[1].m_flAt = b.m_flClock;
            audio::PlaySound("SelectGlass");
            SetVignette(b, 0, 0.5f);  // @ResetVignette 0.5
            b.m_Plate.Hide(b.m_flClock);
            b.m_Picking.m_ChoosingSince.reset();
        }
        if (b.m_Picking.m_BarPickedAt) {
            float flSince = b.m_flClock - *b.m_Picking.m_BarPickedAt;
            StreamToast(b, -0.15f, false);  // the cheers' first drawings are read ahead while she waits for the toast
            if (flSince >= BAR_AFTER_PICK && b.m_aGlasses[1].m_Mode != GlassMode::HIDDEN) {
                b.m_aGlasses[1].m_Mode = GlassMode::HIDDEN;  // @RemoveAllGlasses
                b.m_PlayerHand.m_Shows = PlayerHand::WAIT;              // the cheer's first frame
                b.m_PlayerHand.m_flSince = b.m_flClock;
                MovePose(b, SEAT_POSE, BAR_TO_SEAT);
            }
            // The toast 0.5 s after that: CHEER's own clock puts her cheers at CHEERS_AT.
            if (flSince >= BAR_AFTER_PICK + BAR_TO_SEAT + 0.3f - CHEERS_AT) {
                b.m_Outcome = match::Outcome::GOING_ON;
                Go(b, Phase::CHEER);
            }
        }
        break;
    case Phase::SCRIPT:
        if (b.m_Femme.m_Clip == FemmeClip::PUKE && !b.m_Femme.m_Still && b.m_Script.m_pSteps != FIRST_WIN && !EventVomit(b))
            StreamPuke(b, false);
        while (b.m_Script.m_iIndex < b.m_Script.m_iLength && b.m_End == BattleEnd::GOING_ON && b.m_Phase == Phase::SCRIPT) {
            if (!b.m_Script.m_bStepStarted)
                b.m_Script.m_flStepAt = b.m_flClock;
            if (!RunStep(b, in))
                break;
            b.m_Script.m_iIndex++;
            b.m_Script.m_bStepStarted = false;
        }
        break;
    }
    return b.m_End;
}

namespace {

// Perlin noise along a line, about -1 to 1.
float Noise(float x)
{
    float flWhole = std::floor(x), f = x - flWhole;
    auto slope = [](int i) { return static_cast<float>((static_cast<uint32_t>(i) * 2654435761u) >> 28) / 7.5f - 1; };
    float a = slope(static_cast<int>(flWhole)) * f, b = slope(static_cast<int>(flWhole) + 1) * (f - 1);
    return 2 * (a + (b - a) * f * f * f * (f * (f * 6 - 15) + 10));
}

} // namespace

void BattleCamera(const Battle &b, float flEye[3], float &flYaw, float &flPitch)
{
    flYaw = 0;
    Pose pose = CurrentPose(b);
    flPitch = pose.m_flPitch;
    float k = LookDown(b);  // CS_Battle_Glass_Wait_Select's offset, in the level seat's frame
    flEye[0] = pose.m_flX;
    flEye[1] = pose.m_flY - k * PICK_DOWN;
    flEye[2] = pose.m_flZ - k * PICK_FORWARD;
    if (b.m_Camera.m_flTipLook > 0) {
        const float aTo[3] = {TIP_POSE.m_flX, TIP_POSE.m_flY, TIP_POSE.m_flZ}, flNear = Smooth(b.m_Camera.m_flTipLook);
        for (int i = 0; i < 3; i++)
            flEye[i] += (aTo[i] - flEye[i]) * flNear;
        flPitch *= 1 - flNear;
    }
    float flLean = b.m_flClock - b.m_Camera.m_flLeanAt;
    if (flLean >= 0 && flLean < LEAN_CUT)
        flEye[2] += flLean < LEAN_OUT ? LEAN_BACK * EaseOut(flLean / LEAN_OUT) : LEAN_BACK - 0.02f * (flLean - LEAN_OUT) / (LEAN_CUT - LEAN_OUT);
    if (b.m_Camera.m_bOnBoard)
        std::copy(WATCH_EYE, WATCH_EYE + 3, flEye);
    flPitch += TIP_TILT * Smooth(b.m_Camera.m_flTipTilt);
    if (b.m_flClock < b.m_Camera.m_flShakeUntil) {
        // CR_CameraShake_OnlyAxisY and its _Slow: Perlin noise across only, 10 cm at 10 a second and 1 cm at 1.
        flEye[0] += b.m_Camera.m_bShakeHard ? 0.10f * Noise(b.m_flClock * 10) : 0.01f * Noise(b.m_flClock);
    }
}

const SceneShift *BattleShelf(const Battle &b)
{
    Battle &Mutable = const_cast<Battle &>(b);
    Mutable.m_Shelf.m_Shift.m_aOffset[0] = b.m_Shelf.m_flSide;
    Mutable.m_Shelf.m_Shift.m_aOffset[1] = -(SHELF_RAISED - SHELF_LOWERED) * ShelfHeight(b);
    return &Mutable.m_Shelf.m_Shift;
}

int BattleCoins(const Battle &b) { return b.m_M.m_iCoins; }
int BattleDrunk(const Battle &b) { return b.m_M.m_iDrunk; }
bool BattleLostOverkill(const Battle &b) { return match::PlayerOverkill(b.m_M); }
bool BattleKissWin(const Battle &b) { return b.m_M.m_bKissUsed && match::Level() != match::CHALLENGE; }
// FamRetreatOnWin: FamRoomRetreatMinGameLevel 3, and any trick (FamRoomRetreatTrick is none now).
bool BattleFemmeRetreats(const Battle &b) { return match::FemmeOverkill(b.m_M) && match::Level() >= 3; }
int BattleRound(const Battle &b) { return b.m_M.m_iRound; }
const char *BattleStateName(const Battle &b)
{
    int iMotes = 0;
    for (const Mote &mote : b.m_Motes.m_aSlots)
        iMotes += mote.m_flLife >= 0 ? 1 : 0;
    if (iMotes == 0)
        return PHASE_NAMES[static_cast<int>(b.m_Phase)];
    static char s_szName[48];
    std::snprintf(s_szName, sizeof(s_szName), "%s, %d motes", PHASE_NAMES[static_cast<int>(b.m_Phase)], iMotes);
    return s_szName;
}

const char *BattleDebug(const Battle &b)
{
    static char s_szText[160];
    std::snprintf(s_szText, sizeof(s_szText), "board %s %.2f\n%s", b.m_Board.m_bLoaded ? "loaded" : "MISSING", static_cast<double>(BoardShown(b)),
                  b.m_Board.m_Error.c_str());
    return s_szText;
}

namespace {

void Translate(float *m, float x, float y, float z)
{
    const float t[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
    Multiply(m, t, m);
}

void RotateY(float *m, float flDegrees)
{
    float c = std::cos(flDegrees * static_cast<float>(M_PI) / 180), s = std::sin(flDegrees * static_cast<float>(M_PI) / 180);
    const float r[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1};
    Multiply(m, r, m);
}

void RotateZ(float *m, float flDegrees)
{
    float c = std::cos(flDegrees * static_cast<float>(M_PI) / 180), s = std::sin(flDegrees * static_cast<float>(M_PI) / 180);
    const float r[16] = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    Multiply(m, r, m);
}

void Scale(float *m, float x, float y, float z)
{
    const float s[16] = {x, 0, 0, 0, 0, y, 0, 0, 0, 0, z, 0, 0, 0, 0, 1};
    Multiply(m, s, m);
}

void Begin3D(const float *pflMatrix)
{
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(pflMatrix);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glActiveTexture(GL_TEXTURE1);
    glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glActiveTexture(GL_TEXTURE0);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
}

// While the glasses and the numbers are drawn: the scene's matrix, and look::GlassesBox hears where each quad is.
const float *g_pflGlassesView = nullptr;

void NoteGlasses(float flX0, float flY0, float flX1, float flY1, float z)
{
    const float *m = g_pflGlassesView;
    for (const auto &[x, y] : {std::pair{flX0, flY0}, std::pair{flX1, flY0}, std::pair{flX1, flY1}, std::pair{flX0, flY1}}) {
        const float w = m[3] * x + m[7] * y + m[11] * z + m[15];
        if (w <= 0.01f) {  // (behind the eye: anywhere)
            const float aAll[4] = {0, 0, 1, 1};
            look::GlassesBox(aAll);
            return;
        }
        const float u = 0.5f + 0.5f * (m[0] * x + m[4] * y + m[8] * z + m[12]) / w, v = 0.5f - 0.5f * (m[1] * x + m[5] * y + m[9] * z + m[13]) / w;
        const float aPoint[4] = {u, v, u, v};
        look::GlassesBox(aPoint);
    }
}

// A picture on an upright quad (flX0..flX1 across, flY0..flY1 down from the top), at depth z.
void Quad(GLuint texture, float flX0, float flY0, float flX1, float flY1, float z, float flU0 = 0, float flU1 = 1)
{
    if (texture == 0)
        return;
    if (g_pflGlassesView != nullptr)
        NoteGlasses(flX0, flY0, flX1, flY1, z);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBegin(GL_QUADS);
    glTexCoord2f(flU0, 0);
    glVertex3f(flX0, flY0, z);
    glTexCoord2f(flU1, 0);
    glVertex3f(flX1, flY0, z);
    glTexCoord2f(flU1, 1);
    glVertex3f(flX1, flY1, z);
    glTexCoord2f(flU0, 1);
    glVertex3f(flX0, flY1, z);
    glEnd();
}

// A clip's picture on her plane: the clip's box of its canvas placed on the plane (flPlaneW x flPlaneH metres), moved by place.
struct FemmePlace {
    float m_flX = 0, m_flY = 0, m_flZ = 0, m_flScale = 1;
    bool m_bInFront = false;  // drawn after the board and the glasses, without the depth test
};
void FemmePicture(const float *pflViewProjection, const Clip &clip, const EventPicture &picture, float flPlaneW, float flPlaneH, const FemmePlace &place)
{
    flPlaneW *= place.m_flScale;
    flPlaneH *= place.m_flScale;
    float flLeft = FEMME_CENTRE[0] + place.m_flX - flPlaneW / 2, flTop = FEMME_CENTRE[1] + place.m_flY + flPlaneH / 2;
    float flCw = static_cast<float>(clip.canvasW), flCh = static_cast<float>(clip.canvasH);
    float flX0 = flLeft + static_cast<float>(clip.boxX) / flCw * flPlaneW, flX1 = flLeft + static_cast<float>(clip.boxX + clip.boxW) / flCw * flPlaneW;
    float flY0 = flTop - static_cast<float>(clip.boxY) / flCh * flPlaneH, flY1 = flTop - static_cast<float>(clip.boxY + clip.boxH) / flCh * flPlaneH;
    (void)BeginCutOut(picture);
    glEnable(GL_ALPHA_TEST);  // what is cut away is not drawn at all: it must not be marked as hers (look::Subject)
    glAlphaFunc(GL_GREATER, 0.02f);
    if (picture.m_Texture != 0) {
        glBindTexture(GL_TEXTURE_2D, picture.m_Texture);
        float aBox[4];
        drunk::BentQuad(pflViewProjection, flX0, flY0, flX1, flY1, FEMME_CENTRE[2] + place.m_flZ, aBox);
        look::FemmeBox(aBox);
    }
    EndCutOut();
    glDisable(GL_BLEND);
    glAlphaFunc(GL_GREATER, 0.5f);
}

const EventPicture *ClipPicture(const Clip &clip, const std::vector<EventPicture> &own, const std::vector<EventPicture> *shared,
                                float flSeconds, std::optional<int> still)
{
    int iFrame = still.value_or(static_cast<int>(flSeconds * static_cast<float>(clip.fps)));
    iFrame = clip.loop ? iFrame % clip.frames : std::min(iFrame, clip.frames - 1);
    int iShows = ClipShows(clip, iFrame);
    if (iShows < 0)
        return nullptr;
    if (shared != nullptr) {
        if (iShows < clip.sharedCount)
            return static_cast<size_t>(iShows) < shared->size() ? Held(*shared, static_cast<size_t>(iShows)) : nullptr;
        iShows -= clip.sharedCount;
    }
    return static_cast<size_t>(iShows) < own.size() ? Held(own, static_cast<size_t>(iShows)) : nullptr;
}

// Femme: her back plane (or the movie plane), then (bFront = true) a flipbook's front plane over the table.
void DrawFemme(const Battle &b, const float *pflViewProjection, bool bFront)
{
    float flSince = b.m_flClock - b.m_Femme.m_flClipStartedAt;
    constexpr float MW = battle_data::MOVIE_PLANE_W / 100, MH = battle_data::MOVIE_PLANE_H / 100;
    constexpr float FW = battle_data::FLIPBOOK_PLANE_W / 100, FH = battle_data::FLIPBOOK_PLANE_H / 100;
    auto movie = [&](const char *pszPrefix, const std::vector<EventPicture> &list, const FemmePlace &place = FemmePlace{}) {
        if (bFront != place.m_bInFront || list.empty())
            return;
        const Clip &clip = FindClip(pszPrefix);
        if (const EventPicture *pPicture = ClipPicture(clip, list, nullptr, flSince, b.m_Femme.m_Still))
            FemmePicture(pflViewProjection, clip, *pPicture, MW, MH, place);
        int iFrame = b.m_Femme.m_Still.value_or(static_cast<int>(flSince * static_cast<float>(clip.fps)));
        mouth::Draw(pflViewProjection, pszPrefix, iFrame, FEMME_CENTRE[0] + place.m_flX - MW * place.m_flScale / 2, FEMME_CENTRE[1] + place.m_flY + MH * place.m_flScale / 2, MW * place.m_flScale, MH * place.m_flScale,
                    FEMME_CENTRE[2] + place.m_flZ);
    };
    auto flipbook = [&](const char *pszBack, const std::vector<EventPicture> &backs, const char *pszFore, const std::vector<EventPicture> &fores,
                        float flLift) {
        const Clip &clip = FindClip(bFront ? pszFore : pszBack);
        const std::vector<EventPicture> &list = bFront ? fores : backs;
        if (list.empty())
            return;
        if (const EventPicture *pPicture = ClipPicture(clip, list, nullptr, flSince, b.m_Femme.m_Still))
            FemmePicture(pflViewProjection, clip, *pPicture, FW, FH, FemmePlace{0, flLift});
    };
    switch (b.m_Femme.m_Clip) {
    case FemmeClip::IDLE: {
        // Level 4 from 36: her plane crosses the bar from one side to the other in 20 s, over and over (CurveVector_FamAnim_Idle_C_01).
        FemmePlace place;
        if (std::strcmp(b.m_Femme.m_pszIdleName, "fwander") == 0)
            place.m_flX = 2.0f - 4.0f * std::fmod(flSince, 20.0f) / 20.0f;
        movie(b.m_Femme.m_pszIdleName, b.m_FemmeDrawings.m_Idle, place);
        break;
    }
    case FemmeClip::CHEERS:
        movie(b.m_Femme.m_Art.m_pszCheer, b.m_FemmeDrawings.m_Cheer, FemmePlace{0, std::strcmp(b.m_Femme.m_Art.m_pszCheer, "fchc") == 0 ? 0.20f : 0.0f});  // (Cheer_C_00's Offset)
        break;
    case FemmeClip::DRINK: {
        // Drink_*_C: her plane 10 cm aside; the strong one's face, from 4.1 s, 1.2 times as big and in front of everything (DisplayTransform).
        const char *pszClip = DrinkClip(b);
        FemmePlace place;
        if (std::strcmp(pszClip, "fdwc") == 0 || std::strcmp(pszClip, "fdsc") == 0)
            place.m_flX = -0.10f;
        if (std::strcmp(pszClip, "fdsc") == 0 && flSince >= 4.1f) {
            place.m_flY = -0.12f;
            place.m_flZ = -0.05f;
            place.m_flScale = 1.2f;
            place.m_bInFront = true;
        }
        movie(pszClip, b.m_FemmeDrawings.m_Drink, place);
        break;
    }
    case FemmeClip::RESULT_STRONG:
        movie(b.m_Femme.m_Art.m_pszResultStrong, b.m_FemmeDrawings.m_ResultStrong);
        break;
    case FemmeClip::RESULT_WEAK:
        flipbook(b.m_Femme.m_Art.m_pszResultBack, b.m_FemmeDrawings.m_ResultBack, b.m_Femme.m_Art.m_pszResultFront, b.m_FemmeDrawings.m_ResultFront, 0);
        break;
    case FemmeClip::PUKE:
        if (b.m_Femme.m_Art.m_pszPukeFront != nullptr)
            flipbook(b.m_Femme.m_Art.m_pszPukeBack, b.m_FemmeDrawings.m_PukeBack, b.m_Femme.m_Art.m_pszPukeFront, b.m_FemmeDrawings.m_PukeFront, 0.05f);
        else
            movie(b.m_Femme.m_Art.m_pszPukeBack, b.m_FemmeDrawings.m_PukeBack);
        break;
    case FemmeClip::WIN_A:
        flipbook("fwinab", b.m_FemmeDrawings.m_WinBack, "fwinaf", b.m_FemmeDrawings.m_WinFront, 0);
        break;
    case FemmeClip::WIN_B:
        movie("fwinb", b.m_FemmeDrawings.m_WinB);
        break;
    case FemmeClip::HAGGARD:
        movie("fidle4", b.m_FemmeDrawings.m_Haggard);
        break;
    case FemmeClip::HAPPY:  // Idle.Happy
        movie("fidle5", b.m_FemmeDrawings.m_Haggard);
        break;
    case FemmeClip::LAST_WORDS:  // Idle_C_04
        movie("flast", b.m_FemmeDrawings.m_Haggard);
        break;
    case FemmeClip::SUGGEST:
        movie(b.m_Femme.m_Art.m_pszSuggest, b.m_FemmeDrawings.m_Suggest);
        break;
    case FemmeClip::YES:
        if (b.m_Femme.m_bYesLoops)
            flSince = std::fmod(flSince, ClipSeconds(b.m_Femme.m_Art.m_pszYes));
        movie(b.m_Femme.m_Art.m_pszYes, b.m_FemmeDrawings.m_Yes);
        break;
    }
}

const EventPicture *Picture(const Battle &b, const char *pszName)
{
    auto found = b.m_Pictures.find(pszName);
    return found != b.m_Pictures.end() && found->second.m_Texture != 0 ? &found->second : nullptr;
}

// BP_Drink's and BP_Glass's number (ApplyWideNumber): T2DA_Number slices on upright w x h planes centred on (x, y). One
// digit (or "?") on one plane; 10 and up, or below 0, on two planes step either side: the tens (or "-") and the units.
// A focused label takes the pink slices (+11).
enum class Slices { NUMBERS, GLOWS };

void Number3D(const Battle &b, int iValue, bool bQuestion, bool bFocused, float x, float y, float z, float w, float h, float flStep, Slices slices = Slices::NUMBERS)
{
    int iPink = bFocused ? 11 : 0;
    auto plane = [&](int iIndex, float flCx) {
        char szName[8];
        std::snprintf(szName, sizeof(szName), slices == Slices::GLOWS ? "glow%02d" : "num%02d", iIndex);
        const float flAcross = slices == Slices::GLOWS ? w * GLOW_WIDER : w, flDown = slices == Slices::GLOWS ? h * GLOW_TALLER : h;
        if (const EventPicture *pPicture = Picture(b, szName))
            Quad(pPicture->m_Texture, flCx - flAcross / 2, y + flDown / 2, flCx + flAcross / 2, y - flDown / 2, z);
    };
    if (bQuestion)
        plane(10 + iPink, x);
    else if (iValue >= 10 || iValue < 0) {
        plane(iValue < 0 ? 22 + (bFocused ? 1 : 0) : (iValue / 10) % 10 + iPink, x - flStep);
        plane(std::abs(iValue) % 10 + iPink, x + flStep);
    } else
        plane(iValue + iPink, x);
}

void DrawBottles(const Battle &b)
{
    float flShelf = ShelfHeight(b);
    if (flShelf <= 0)
        return;
    float flBottom = SHELF_RAISED - (SHELF_RAISED - SHELF_LOWERED) * flShelf;
    for (int i = 0; i < 3; i++) {
        const match::DrinkInfo &info = match::Info(b.m_Shelf.m_Bottles[static_cast<size_t>(i)]);
        if (const EventPicture *pPicture = Picture(b, info.m_pszPicture)) {
            float x = BOTTLE_X[i] + b.m_Shelf.m_flSide;
            Quad(pPicture->m_Texture, x - BOTTLE_SIZE / 2, flBottom + BOTTLE_SIZE, x + BOTTLE_SIZE / 2, flBottom, SHELF_Z - 0.001f * static_cast<float>(i));
        }
    }
}

void DrawBottleNumbers(const Battle &b)
{
    float flShelf = ShelfHeight(b);
    if (flShelf <= 0)
        return;
    float flBottom = SHELF_RAISED - (SHELF_RAISED - SHELF_LOWERED) * flShelf;
    for (int i = 0; i < 3; i++) {
        // BP_Drink's idle: the label rocks and bobs a little.
        float flBob = 0.004f * std::sin(b.m_flClock * 3.2f + static_cast<float>(i) * 2.1f);
        Number3D(b, match::BottleAbv(b.m_M, b.m_Shelf.m_Bottles[static_cast<size_t>(i)]), false, false, BOTTLE_X[i] + b.m_Shelf.m_flSide, flBottom + BOTTLE_LABEL + flBob,
                 SHELF_Z + 0.02f, BOTTLE_DIGIT_W, BOTTLE_DIGIT_H, 0.04f);
    }
}

// LS_GlassShuffle: a glass's offset (across, up) at t seconds into the sequence.
void ShuffleOffset(int iSlot, float t, float &flDx, float &flDy)
{
    struct Key { float m_flT, m_flV; };
    auto curve = [](const Key *pKeys, int iCount, float flTime) {
        if (flTime <= pKeys[0].m_flT)
            return pKeys[0].m_flV;
        for (int i = 1; i < iCount; i++)
            if (flTime < pKeys[i].m_flT) {
                float k = (flTime - pKeys[i - 1].m_flT) / (pKeys[i].m_flT - pKeys[i - 1].m_flT);
                return pKeys[i - 1].m_flV + (pKeys[i].m_flV - pKeys[i - 1].m_flV) * Smooth(k);
            }
        return pKeys[iCount - 1].m_flV;
    };
    static const Key LX[] = {{0.167f, -26}, {0.367f, 0}, {0.533f, 3}, {0.596f, 0}, {0.7f, -26}};
    static const Key LZ[] = {{0.167f, 0}, {0.367f, 20}, {0.596f, 20}, {0.7f, 0}};
    static const Key CZ[] = {{0.167f, 0}, {0.367f, 20}, {0.658f, 20}, {0.762f, 0}};
    static const Key RX[] = {{0.167f, 26}, {0.367f, 0}, {0.533f, -3}, {0.762f, 0}, {0.867f, 26}};
    static const Key RZ[] = {{0.167f, 0}, {0.367f, 20}, {0.762f, 20}, {0.867f, 0}};
    if (iSlot == 0) {
        flDx = curve(LX, 5, t) / 100 + GLASS_SLOT;
        flDy = curve(LZ, 4, t) / 100;
    } else if (iSlot == 1) {
        flDx = 0;
        flDy = curve(CZ, 4, t) / 100;
    } else {
        flDx = curve(RX, 5, t) / 100 - GLASS_SLOT;
        flDy = curve(RZ, 4, t) / 100;
    }
}

float ShuffleBrightness(float t)
{
    if (t < 0 || t > SHUFFLE_LENGTH)
        return 1;
    if (t < 0.367f)
        return 1 - t / 0.367f;
    if (t < 0.467f)
        return 0;
    return (t - 0.467f) / (SHUFFLE_LENGTH - 0.467f);
}

bool GlassFocused(const Battle &b, int i)
{
    if (b.m_Picking.m_iFocused != i)
        return false;
    return (b.m_Phase == Phase::PICK && !Picked(b) && b.m_flClock - b.m_Picking.m_flShuffledAt >= SHUFFLE_LENGTH && b.m_flClock >= b.m_Picking.m_flNextPickAt) ||
           (b.m_Phase == Phase::CHECK && !b.m_Effect.m_Glass);
}

void GlassPlace(const Battle &b, int i, float &x, float &y)
{
    const GlassView &glass = b.m_aGlasses[i];
    x = glass.m_flX;
    y = GLASS_Y;
    float flSt = b.m_flClock - b.m_Picking.m_flShuffledAt;
    if (flSt >= 0 && flSt < SHUFFLE_LENGTH) {
        float flDx, flDy;
        ShuffleOffset(i, flSt, flDx, flDy);
        x += flDx;
        y += flDy;
    }
    if (i == b.m_Picking.m_Leftover && b.m_Phase == Phase::TURN_END) {
        float k = EaseOut((b.m_flClock - b.m_Picking.m_flCentredAt) / CENTRE_MOVE);
        x = glass.m_flX * (1 - k);
    }
}

void DrawGlasses(const Battle &b)
{
    float flSt = b.m_flClock - b.m_Picking.m_flShuffledAt;
    float flBright = ShuffleBrightness(flSt);
    constexpr float C = battle_data::GLASS_CANVAS;
    const int *piBox = battle_data::GLASS_BOX;
    float flQx0 = -GLASS_QUAD / 2 + piBox[0] / C * GLASS_QUAD, flQx1 = -GLASS_QUAD / 2 + (piBox[0] + piBox[2]) / C * GLASS_QUAD;
    float flQy0 = GLASS_QUAD / 2 - piBox[1] / C * GLASS_QUAD, flQy1 = GLASS_QUAD / 2 - (piBox[1] + piBox[3]) / C * GLASS_QUAD;
    for (int i = 0; i < 3; i++) {
        const GlassView &glass = b.m_aGlasses[i];
        if (glass.m_Mode == GlassMode::HIDDEN)
            continue;
        float flSince = b.m_flClock - glass.m_flAt;
        const EventPicture *pPicture = nullptr;
        if (glass.m_Mode == GlassMode::PICK) {
            int iFrame = static_cast<int>(flSince * battle_data::GLASS_FPS);
            if (iFrame >= battle_data::GLASS_SELECT_COUNT)
                continue;  // HideAfterPick
            if (!b.m_GlassDrawings.m_Select.empty())
                pPicture = &b.m_GlassDrawings.m_Select[std::min<size_t>(static_cast<size_t>(battle_data::GLASS_SELECT_FRAMES[iFrame]), b.m_GlassDrawings.m_Select.size() - 1)];
        } else {
            int iFrame = static_cast<int>(flSince * battle_data::GLASS_FPS);
            int iIndex;
            if (iFrame < battle_data::GLASS_START_COUNT)
                iIndex = battle_data::GLASS_START_FRAMES[iFrame];
            else
                iIndex = 6 + battle_data::GLASS_LOOP_FRAMES[(iFrame - battle_data::GLASS_START_COUNT) % battle_data::GLASS_LOOP_COUNT];
            if (iIndex < 6 && static_cast<size_t>(iIndex) < b.m_GlassDrawings.m_Start.size())
                pPicture = &b.m_GlassDrawings.m_Start[static_cast<size_t>(iIndex)];
            else if (iIndex >= 6 && static_cast<size_t>(iIndex - 6) < b.m_GlassDrawings.m_Loop.size())
                pPicture = &b.m_GlassDrawings.m_Loop[static_cast<size_t>(iIndex - 6)];
        }
        if (pPicture == nullptr)
            continue;
        float x, y;
        GlassPlace(b, i, x, y);
        // The sprite's colour: 0.8 grey, twice that when focused, darkened while shuffled.
        bool bFocused = GlassFocused(b, i);
        float c = (bFocused ? 1.0f : 0.8f) * flBright;
        glColor4f(c, c, c, 1);
        float flCy = y - GLASS_SPRITE_DOWN;
        Quad(pPicture->m_Texture, x + flQx0, flCy + flQy0, x + flQx1, flCy + flQy1, GLASS_Z);
    }
    glColor4f(1, 1, 1, 1);
}

// A key's plane leaning about its foot.
void KeyPlane(GLuint texture, const float *pflAt, float flHalfW, float flHeight, float flLean)
{
    float c = std::cos(flLean), s = std::sin(flLean);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBegin(GL_QUADS);
    for (const auto &corner : {std::pair{0, 0}, std::pair{1, 0}, std::pair{1, 1}, std::pair{0, 1}}) {
        float x = corner.first == 0 ? -flHalfW : flHalfW, y = corner.second == 0 ? flHeight : 0;
        glTexCoord2f(static_cast<float>(corner.first), static_cast<float>(corner.second));
        glVertex3f(pflAt[0] + x * c + y * s, pflAt[1] + y * c - x * s, pflAt[2]);
    }
    glEnd();
}

void DrawFragment(const Battle &b)
{
    if (!b.m_Fragment.m_StartedAt || b.m_Fragment.m_Picture.m_Texture == 0)
        return;
    float flSince = b.m_flClock - *b.m_Fragment.m_StartedAt, flLanded = flSince - FRAGMENT_LANDS, flSquash = flLanded < 0 ? 0 : 0.18f * std::exp(-flLanded * 9) * std::cos(flLanded * 28);
    float flGone = !b.m_Fragment.m_VanishingAt ? 0 : std::clamp((b.m_flClock - *b.m_Fragment.m_VanishingAt) / FRAGMENT_VANISH, 0.0f, 1.0f);
    float aAt[3] = {FRAGMENT_AT[0], FRAGMENT_AT[1] + (flLanded < 0 ? FRAGMENT_UP : 0), FRAGMENT_AT[2]};
    glColor4f(1, 1, 1, 1 - flGone);
    KeyPlane(b.m_Fragment.m_Picture.m_Texture, aAt, KEY_W / 2 * (1 + flSquash), KEY_H * (1 - flSquash), -KEY_LEAN);
    glColor4f(1, 1, 1, 1);
}

void DrawKeys(const Battle &b)
{
    DrawFragment(b);
    if (!b.m_KeyDrop.m_StartedAt)
        return;
    float flSince = b.m_flClock - *b.m_KeyDrop.m_StartedAt, flFall = std::clamp(flSince / KEY_FALL, 0.0f, 1.0f);
    for (int i = 0; i < 2; i++) {
        if (b.m_KeyDrop.m_aPictures[i].m_Texture == 0)
            continue;
        float flTake = !b.m_KeyDrop.m_aTakenAt[i] ? 0 : Smooth((b.m_flClock - *b.m_KeyDrop.m_aTakenAt[i]) / KEY_TAKE);
        float aAt[3], flSize = 1 - 0.3f * flTake;
        for (int iAxis = 0; iAxis < 3; iAxis++)
            aAt[iAxis] = KEY_AT[i][iAxis] + (KEY_PLATE[i][iAxis] - KEY_AT[i][iAxis]) * flTake;
        aAt[1] += KEY_FOOT + KEY_FROM * (1 - flFall * flFall);
        // It squashes as it lands, as a glass does.
        float flLanded = flSince - KEY_FALL, flSquash = flLanded < 0 ? 0 : 0.18f * std::exp(-flLanded * 9) * std::cos(flLanded * 28);
        float flHalfW = KEY_W / 2 * flSize * (1 + flSquash), flHeight = KEY_H * flSize * (1 - flSquash);
        bool bFocused = b.m_KeyDrop.m_Focused == i && flLanded > 0.3f && !b.m_KeyDrop.m_aTakenAt[i];
        float flBright = bFocused || b.m_KeyDrop.m_aTakenAt[i] ? 1.0f : 0.65f;
        glColor4f(flBright, flBright, flBright, std::min(flSince * 8, 1.0f));
        KeyPlane(b.m_KeyDrop.m_aPictures[i].m_Texture, aAt, flHalfW, flHeight, KEY_LEAN);
    }
    glColor4f(1, 1, 1, 1);
}

// The circles under the open glasses, flat on the counter: one radian a second, clockwise from above.
void DrawCircles(const Battle &b)
{
    const EventPicture *pLines = Picture(b, "circle"), *pLight = Picture(b, "circlelight");
    if (pLines == nullptr || pLight == nullptr)
        return;
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glColor4f(1, 1, 1, 1);
    float flBreath = 1.05f + 0.05f * std::sin(b.m_flClock * 0.4f * static_cast<float>(M_PI));
    for (int i = 0; i < 3; i++) {
        const GlassView &glass = b.m_aGlasses[i];
        if (glass.m_flCircle <= 0)
            continue;
        float x, y, flHalf = CIRCLE_SIZE / 2 * flBreath * Smooth(glass.m_flCircle);
        GlassPlace(b, i, x, y);
        auto plane = [&](const EventPicture &picture, float flWide, float flDeep, float flTurned) {
            float c = std::cos(flTurned), s = std::sin(flTurned);
            glBindTexture(GL_TEXTURE_2D, picture.m_Texture);
            glBegin(GL_QUADS);
            for (int iCorner = 0; iCorner < 4; iCorner++) {
                float u = iCorner == 1 || iCorner == 2 ? 1.0f : 0.0f, v = iCorner >= 2 ? 1.0f : 0.0f, flCx = (2 * u - 1) * flWide, flCz = (2 * v - 1) * flDeep;
                glTexCoord2f(u, v);
                glVertex3f(x + flCx * c - flCz * s, y - CIRCLE_DOWN, GLASS_Z + flCx * s + flCz * c);
            }
            glEnd();
        };
        plane(*pLight, flHalf * CIRCLE_LIGHT_WIDE, flHalf * CIRCLE_LIGHT_DEEP, 0);
        plane(*pLines, flHalf * CIRCLE_LINES, flHalf * CIRCLE_LINES, glass.m_flTurned);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_ALPHA_TEST);
}

// An effect's drawing on a glass, flUp metres over it: its box in a canvas (4:3) of flCanvas pixels, flMetres across.
void DrawOnGlass(const Battle &b, int iGlass, const EventPicture &picture, float flCanvas, float flMetres, float flUp)
{
    float x, y, k = flMetres / flCanvas;
    GlassPlace(b, iGlass, x, y);
    float flLeft = x - flMetres / 2 + static_cast<float>(picture.m_iX) * k, flTop = y - GLASS_SPRITE_DOWN + flUp + flMetres * 0.375f - static_cast<float>(picture.m_iY) * k;
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glColor4f(1, 1, 1, 1);
    Quad(picture.m_Texture, flLeft, flTop, flLeft + static_cast<float>(picture.m_iW) * k, flTop - static_cast<float>(picture.m_iH) * k, GLASS_Z + 0.03f);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_ALPHA_TEST);
}

// Check's flame on its glass, and on the other one it lights: PF_TRICKEFFECT_FIRE_A (1280 x 960 sprites at scale 0.06, so 0.768 x 0.576 m), 16 cm up.
void DrawFire(const Battle &b)
{
    if (!b.m_Effect.m_StartedAt || b.m_Effect.m_Fire.empty() || !b.m_Effect.m_Glass)
        return;
    int iFrame = static_cast<int>((b.m_flClock - *b.m_Effect.m_StartedAt) * FIRE_FPS);
    if (iFrame >= FIRE_FRAMES - 1)
        return;
    int iShows = 0;
    for (int i = 0; i < 17; i++)
        if (iFrame >= FIRE_STARTS[i])
            iShows = i;
    if (static_cast<size_t>(iShows) >= b.m_Effect.m_Fire.size())
        return;
    for (std::optional<int> glass : {b.m_Effect.m_Glass, b.m_Effect.m_OtherGlass})
        if (glass)
            DrawOnGlass(b, *glass, b.m_Effect.m_Fire[static_cast<size_t>(iShows)], 640, 0.768f, 0.16f);
}

// The lightning, the hammer's hit or the smoke on the card's glass: 2000 x 1500 sprites at scale 0.06, so 1.2 m across (kept as
// 1024 x 768); the hammer is an actor of its own 20 cm up, the others are the glass's own (OpenToPlayer), 16 cm up.
void DrawEffect(const Battle &b)
{
    if (!b.m_Effect.m_DrawingsAt || !b.m_Effect.m_Glass)
        return;
    int iFrame = static_cast<int>((b.m_flClock - *b.m_Effect.m_DrawingsAt) * FIRE_FPS);
    if (iFrame < 0 || iFrame >= b.m_Effect.m_iFrameCount)
        return;
    int iShows = b.m_Effect.m_pi8Frames[iFrame];
    if (iShows >= 0 && static_cast<size_t>(iShows) < b.m_Effect.m_Drawings.size())
        DrawOnGlass(b, *b.m_Effect.m_Glass, b.m_Effect.m_Drawings[static_cast<size_t>(iShows)], 1024, 1.2f, b.m_Cards.m_Used == match::Trick::BREAKTHROUGH ? 0.20f : 0.16f);
}

void DrawGlassNumbers(const Battle &b, Slices slices = Slices::NUMBERS)
{
    bool bSelecting = b.m_Picking.m_ChoosingSince && b.m_flClock >= *b.m_Picking.m_ChoosingSince + GLASS_LABEL_DELAY && b.m_Picking.m_flPickedAt < *b.m_Picking.m_ChoosingSince;
    for (int i = 0; i < 3; i++) {
        const GlassView &glass = b.m_aGlasses[i];
        if (glass.m_Mode != GlassMode::START || !(glass.m_bOpen || bSelecting))
            continue;
        float x, y;
        GlassPlace(b, i, x, y);
        bool bFocused = GlassFocused(b, i);
        if (slices == Slices::GLOWS && !bFocused)
            continue;
        float flScale = bFocused ? 0.8f : 0.6f;
        Number3D(b, glass.m_iValue, !glass.m_bOpen, bFocused, x, y + GLASS_PLANE_UP * flScale, GLASS_Z + 0.02f,
                 GLASS_PLANE_W * flScale, GLASS_PLANE_H * flScale, (bFocused ? 0.05f : 0.07f) * flScale, slices);
    }
}

// The scoreboard's model matrix (into pflOut = pflViewProjection x model).
void BoardMatrix(const Battle &b, const float *pflViewProjection, float *pflOut)
{
    std::memcpy(pflOut, pflViewProjection, 16 * sizeof(float));
    float flShown = BoardShown(b);
    float flShake = 0;
    float flSt = b.m_flClock - b.m_Board.m_flShakenAt;
    if (flSt >= 0 && flSt < 0.2f) {
        // BP_Board's Shake: Z 0 > 0.185 cm at 0.082 > -0.089 at 0.119 > 0 at 0.2.
        flShake = flSt < 0.082f ? 0.185f * flSt / 0.082f : flSt < 0.119f ? 0.185f - 0.274f * (flSt - 0.082f) / 0.037f : -0.089f * (1 - (flSt - 0.119f) / 0.081f);
    }
    Translate(pflOut, BOARD_AT[0], BOARD_AT[1] + BOARD_HIDE * (1 - flShown) + flShake / 100, BOARD_AT[2]);
    RotateY(pflOut, -(b.m_Board.m_bFacesCamera ? BOARD_FACE_YAW : BOARD_YAW));
    if (b.m_Board.m_TiltedAt) {
        // ABCS_Board's tilt: 15 degrees on its own face in 0.18 s, the player's side down, a quarter too far on the way.
        float t = std::clamp((b.m_flClock - *b.m_Board.m_TiltedAt) / 0.18f, 0.0f, 1.0f), flLeft = 1 - t;
        RotateZ(pflOut, -15 * (1 - flLeft * flLeft * flLeft + 0.25f * t * std::sin(static_cast<float>(M_PI) * t)));
    }
    RotateY(pflOut, -BoardMeshYaw(b));
}

// True when what a matrix puts in the plane z = 0 (x right, y down) shows its front: then it is not drawn mirrored.
bool FacesCamera(const float *m)
{
    auto at = [m](float x, float y, float &flOutX, float &flOutY) {
        float w = m[3] * x + m[7] * y + m[15];
        flOutX = (m[0] * x + m[4] * y + m[12]) / w;
        flOutY = (m[1] * x + m[5] * y + m[13]) / w;
    };
    float x0, y0, x1, y1, x2, y2;
    at(0, 0, x0, y0);
    at(1, 0, x1, y1);
    at(0, 1, x2, y2);
    return (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0) < 0;
}

void DrawBoardFace(const Battle &b, const float *pflBoardMatrix)
{
    // WB_MainGame_Board's score page: "FEMME" and "YOU" columns (150 wide each, the divider between), the score over
    // its underline and the maximum under it. Widget units, y down, about the face's centre.
    float m[16];
    std::memcpy(m, pflBoardMatrix, sizeof(m));
    Translate(m, FACE_AT[0], FACE_AT[1], FACE_AT[2]);
    Scale(m, FACE_UNIT, -FACE_UNIT, FACE_UNIT);
    if (!FacesCamera(m))
        return;
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(m);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    const UiFont *pHeading = FindFont(b.m_Ui, "heading24");
    const UiFont *pScore = FindFont(b.m_Ui, "score");
    if (const EventPicture *pDivider = Picture(b, "divider")) {
        // Stored turned: u runs down the divider.
        glBindTexture(GL_TEXTURE_2D, pDivider->m_Texture);
        glColor4f(1, 1, 1, 1);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 1); glVertex2f(-5, -150);
        glTexCoord2f(0, 0); glVertex2f(5, -150);
        glTexCoord2f(1, 0); glVertex2f(5, 185);
        glTexCoord2f(1, 1); glVertex2f(-5, 185);
        glEnd();
    }
    const char *ppszNames[2] = {"SYS_05BTN_BOARD_000", "SYS_05BTN_BOARD_010"};
    const int aMaxima[2] = {b.m_Opening.m_MaxShown.value_or(b.m_M.m_Femme.m_iMax), b.m_M.m_Player.m_iMax};
    for (int iWho = 0; iWho < 2; iWho++) {
        float flCx = iWho == 0 ? -85.0f : 85.0f;
        auto text = [&](const UiFont *pFont, const std::string &s, float flBaseline, float flSize, float flPop = 1, float flTurn = 0) {
            if (pFont == nullptr)
                return;
            float k = flSize / pFont->m_flPixels * flPop;
            glPushMatrix();
            glTranslatef(flCx, flBaseline, 0);
            glRotatef(flTurn, 0, 0, 1);
            glScalef(k, k, 1);
            DrawText(*pFont, s, 0, 0, Align::CENTRE, {1, 1, 1, 1});
            glPopMatrix();
        };
        // Sizes in widget units: Font_Heading 27, Amarante 112.5 and 67.5 (points x 4/3).
        text(pHeading, Text(b.m_Ui, ppszNames[iWho]), -112, 36);
        // The step's Change animation (0.5 s at a play rate that fits the step): the number 1.2 > 1.0 times, turned
        // -5 > 1 degrees by 0.45 s, then 0.
        float flPop = 1, flTurn = 0, u = (b.m_flClock - b.m_Board.m_aSides[iWho].m_flPoppedAt) / std::min(b.m_Board.m_aSides[iWho].m_flStepSeconds, 0.5f) * 0.5f;
        if (u >= 0 && u < 0.5f) {
            flPop = 1.2f - 0.2f * u / 0.5f;
            flTurn = u < 0.45f ? -5.0f + 6.0f * u / 0.45f : 1.0f - (u - 0.45f) / 0.05f;
        }
        text(pScore, std::to_string(b.m_Board.m_aSides[iWho].m_iScore), 20, 150, flPop, flTurn);
        if (const EventPicture *pLine = Picture(b, "underline"))
            DrawTexture(pLine->m_Texture, flCx - 71.75f, 32, 143.5f, 17, 1, 1);
        text(pScore, std::to_string(aMaxima[iWho]), 125, 90);
    }
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
}

// WB_MainGame_Board_Drink on the back, its 664 x 604 box about the widget's middle: the drink's bottle (440 x 440) at the
// top, line_alcohol under it (turned 180 degrees, stretched across the box less 5 each side), then the drink's name and
// the green "+5" side by side, in the middle. The "+5" is the widget's own text: nothing on the PC changes it.
void DrawBoardBack(const Battle &b, const float *pflBoardMatrix)
{
    if (!b.m_Board.m_TurnStart)
        return;
    float m[16];
    std::memcpy(m, pflBoardMatrix, sizeof(m));
    Translate(m, BACK_AT[0], BACK_AT[1], BACK_AT[2]);
    Scale(m, -BACK_UNIT, -BACK_UNIT, BACK_UNIT);
    if (!FacesCamera(m))
        return;
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(m);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_TEXTURE_2D);
    const match::DrinkInfo &info = match::Info(b.m_Board.m_BackDrink);
    float flTop = -BACK_HEIGHT / 2;
    if (const EventPicture *pBottle = Picture(b, info.m_pszPicture))
        DrawTexture(pBottle->m_Texture, -BACK_BOTTLE / 2, flTop, BACK_BOTTLE, BACK_BOTTLE, 1, 1);
    flTop += BACK_BOTTLE;
    if (const EventPicture *pLine = Picture(b, "lineabv")) {
        float flLeft = -BACK_WIDTH / 2 + BACK_LINE_PADDING, flRight = BACK_WIDTH / 2 - BACK_LINE_PADDING, flBottom = flTop + BACK_LINE_HEIGHT;
        glBindTexture(GL_TEXTURE_2D, pLine->m_Texture);
        glColor4f(1, 1, 1, 1);
        glBegin(GL_QUADS);
        glTexCoord2f(1, 1); glVertex2f(flLeft, flTop);
        glTexCoord2f(0, 1); glVertex2f(flRight, flTop);
        glTexCoord2f(0, 0); glVertex2f(flRight, flBottom);
        glTexCoord2f(1, 0); glVertex2f(flLeft, flBottom);
        glEnd();
    }
    flTop += BACK_LINE_HEIGHT;
    if (const UiFont *pFont = FindFont(b.m_Ui, "main36plain")) {
        std::string name = Text(b.m_Ui, info.m_pszNameKey), plus = "+5";
        float flNameScale = BACK_NAME_SIZE / pFont->m_flPixels, flPlusScale = BACK_PLUS_SIZE / pFont->m_flPixels;
        float flTall = pFont->m_flAscent - pFont->m_flDescent, flRow = flTall * std::max(flNameScale, flPlusScale);
        float x = -(MeasureText(*pFont, name) * flNameScale + MeasureText(*pFont, plus) * flPlusScale) / 2;
        for (auto [pszWord, flScale, colour] : {std::tuple{name.c_str(), flNameScale, BACK_NAME_COLOUR}, std::tuple{plus.c_str(), flPlusScale, BACK_PLUS_COLOUR}}) {
            glPushMatrix();
            glTranslatef(x, flTop + (flRow - flTall * flScale) / 2 + pFont->m_flAscent * flScale, 0);
            glScalef(flScale, flScale, 1);
            DrawText(*pFont, pszWord, 0, 0, Align::LEFT, colour);
            glPopMatrix();
            x += MeasureText(*pFont, pszWord) * flScale;
        }
    }
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
}

// The head's lit eyes, on the board's matrix: a pink disc with its white spark (on PC up and toward the nose) and a soft
// glow added round it, wider for a moment as it lights. The head itself hides what is behind it.
void DrawEyes(const Battle &b)
{
    auto disc = [](const float *pflAt, float x, float y, float flRadius, const float flMiddle[4], const float flRim[4]) {
        glBegin(GL_TRIANGLE_FAN);
        glColor4fv(flMiddle);
        glVertex3f(pflAt[0] + x, pflAt[1] + y, pflAt[2]);
        glColor4fv(flRim);
        for (int i = 0; i <= 16; i++) {
            float flTurn = static_cast<float>(i) / 16 * 2 * static_cast<float>(M_PI);
            glVertex3f(pflAt[0] + x + std::cos(flTurn) * flRadius, pflAt[1] + y + std::sin(flTurn) * flRadius, pflAt[2]);
        }
        glEnd();
    };
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    for (int i = 0; i < 3; i++) {
        float flSince = b.m_flClock - b.m_Board.m_aEyeChangedAt[i], flOpen = std::clamp(flSince / EYE_OPEN, 0.0f, 1.0f);
        if (!b.m_Board.m_aEyeLit[i])
            flOpen = 1 - flOpen;
        if (flOpen <= 0)
            continue;
        float flFlash = b.m_Board.m_aEyeLit[i] ? std::clamp(1 - (flSince - EYE_OPEN) / 0.4f, 0.0f, 1.0f) * flOpen : 0;
        float flRadius = EYE_RADIUS[i] * flOpen, flInward = i == 0 ? -1.0f : i == 1 ? 1.0f : 0.0f;
        const float aGlow[4] = {1.0f, 0.31f, 0.69f, (0.35f + 0.45f * flFlash) * flOpen}, aNone[4] = {1.0f, 0.31f, 0.69f, 0};
        const float aPink[4] = {1.0f, 0.33f, 0.76f, 1}, aEdge[4] = {0.80f, 0.14f, 0.50f, 1};
        const float aWhite[4] = {1, 0.95f, 1, 1}, aSoft[4] = {1, 0.80f, 0.95f, 1};
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        disc(EYE_AT[i], 0, 0, flRadius * (2.2f + 3.0f * flFlash), aGlow, aNone);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        disc(EYE_AT[i], 0, 0, flRadius, aPink, aEdge);
        disc(EYE_AT[i], flInward * flRadius * 0.35f, flRadius * 0.45f, flRadius * 0.38f, aWhite, aSoft);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ALPHA_TEST);
    glColor4f(1, 1, 1, 1);
}

// The rule on the board (BP_Board: RuleIcon_Left, the card Bacchus_GUI_09_BOARDlayout_02_rule01 at UE (-9, 3, -17), 10 cm, and
// RuleIcon_Right, the rule's icon at (7, 3, -18), 17.5 x 10.75 cm, hidden until a rule is suggested: ChangeRuleIconRight is called
// when the suggestion is shown). Both stand on the board's face, under its scores, a little tilted on the PC (pitch 20 / -10: not here).
int BoardRule(const Battle &b)
{
    if (b.m_Phase == Phase::RULE && b.m_Rule.m_Step != RuleStep::ACCEPTED)
        return b.m_Rule.m_Suggestion.m_iRule;  // the suggestion, changing with each Change
    return b.m_M.m_Rule.m_iRule;
}

void DrawBoardRule(const Battle &b, const float *pflBoardMatrix)
{
    // RuleIcon_Left, the "no vomiting" notice, is always up (10 cm square, turned 20 degrees); RuleIcon_Right is the rule's, while one is on.
    const rules::Item *pItem = rules::Find(BoardRule(b));
    char szName[16] = "ricon_bowl";
    if (pItem != nullptr && pItem->m_pszIcon != nullptr)
        std::snprintf(szName, sizeof(szName), "ricon%s", pItem->m_pszIcon + std::strlen("RuleIcon_"));
    const EventPicture *pCard = Picture(b, "rule01"), *pIcon = Picture(b, szName);
    Begin3D(pflBoardMatrix);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_ALPHA_TEST);
    glColor4f(1, 1, 1, 1);
    auto notice = [](GLuint texture, float x, float y, float w, float h, float z, float flDegrees) {
        float c = std::cos(flDegrees * static_cast<float>(M_PI) / 180), n = std::sin(flDegrees * static_cast<float>(M_PI) / 180);
        glBindTexture(GL_TEXTURE_2D, texture);
        glBegin(GL_QUADS);
        for (const auto &k : {std::pair{0.0f, 0.0f}, std::pair{0.0f, 1.0f}, std::pair{1.0f, 1.0f}, std::pair{1.0f, 0.0f}}) {
            float flDx = (k.first - 0.5f) * w, flDy = (0.5f - k.second) * h;
            glTexCoord2f(k.first, k.second);
            glVertex3f(x + flDx * c - flDy * n, y + flDx * n + flDy * c, z);
        }
        glEnd();
    };
    if (pCard != nullptr)
        notice(pCard->m_Texture, -0.09f, -0.17f, 0.10f, 0.10f, 0.05f, 20);
    if (pItem != nullptr && pIcon != nullptr)
        notice(pIcon->m_Texture, 0.07f, -0.18f, 0.175f, 0.1075f, 0.052f, -10);
}

// The glass tubes and their liquid (M_BoardLiquid, MI_BoardLiquid_Fam / _Player, read from the compiled shader: docs/look.md): light at the
// foot and its own full colour from 23.7 cm up, darker at the sides, a bright line at the surface; a pattern that flows up in it, veins that
// turn and climb on it (both from data/vials.bin), the bubbles in front; the glass over it a fifth opaque. Only the half toward the viewer is
// drawn. On the board's matrix.
void DrawVials(const Battle &b)
{
    constexpr int SIDES = 8, RINGS = 16;
    constexpr float PI = static_cast<float>(M_PI), RADIUS = 1.04f, FLOW_TOP = 1.107f, PERIOD = 26, CM = 0.01f;
    static const float COLOUR[2][3] = {{0.738f, 0.044f, 0.227f}, {0.002f, 0.651f, 0.323f}};
    static const float GLOW[2][3] = {{0.922f, 0.479f, 0.680f}, {0.479f, 0.956f, 0.839f}};
    static const float VEIN[2][3] = {{1.0f, 0.1f, 0.68f}, {0.002f, 0.982f, 0.665f}};
    static const float RIM[2] = {0.75f, 0.65f};
    auto screen = [](float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(std::min(v, 1.0f), 1 / 2.4f) - 0.055f; };
    float aAcross[SIDES + 1], aToward[SIDES + 1], aTurns[SIDES + 1];
    for (int i = 0; i <= SIDES; i++) {
        float flTurn = (static_cast<float>(i) / SIDES - 0.5f) * 1.1f * PI;
        aTurns[i] = flTurn / (2 * PI);
        aAcross[i] = std::sin(flTurn);
        aToward[i] = std::cos(flTurn);
    }
    glDisable(GL_ALPHA_TEST);
    for (int iWho = 0; iWho < 2; iWho++) {
        const float *pflAt = LIQUID_AT[iWho];
        float flHeight = std::min(Fill(b, iWho) * LIQUID_FULL, LIQUID_MOST);
        if (flHeight > 0.05f) {
            float aRims[SIDES + 1];
            for (int i = 0; i <= SIDES; i++)
                aRims[i] = RIM[iWho] + (1 - RIM[iWho]) * Smooth((std::fabs(aToward[i]) - 0.25f) * 2.5f);
            float aRings[RINGS + 1];
            for (int iRing = 0; iRing <= RINGS - 2; iRing++)
                aRings[iRing] = std::max(flHeight - 0.2f, 0.0f) * static_cast<float>(iRing) / (RINGS - 2);
            aRings[RINGS - 1] = std::max(flHeight - 0.1f, 0.0f);
            aRings[RINGS] = flHeight;
            // The colour with the flow on it; then the veins over it.
            for (int iPass = 0; iPass < 2; iPass++) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, iPass == 0 ? b.m_Board.m_Flow : b.m_Board.m_Veins);
                if (iPass == 0)
                    glDisable(GL_BLEND);
                else {
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                }
                auto vertex = [&](int iRing, int iSide) {
                    float y = aRings[iRing], flGlow = 0.8f * std::pow(1 - Smooth((y - 5.9f) / (23.7f - 5.9f)), 1.3f);
                    float flShade = iRing >= RINGS - 1 ? 1.3f : aRims[iSide];
                    float aColour[3];
                    for (int c = 0; c < 3; c++) {
                        const float *pflFrom = iPass == 0 ? COLOUR[iWho] : VEIN[iWho];
                        float flLight = (pflFrom[c] + (GLOW[iWho][c] - pflFrom[c]) * flGlow) * flShade * (iPass == 0 ? 1.0f : 1.3f);
                        aColour[c] = std::min(1.0f, screen(flLight) * (iPass == 0 ? FLOW_TOP : 1.0f));
                    }
                    glColor4f(aColour[0], aColour[1], aColour[2], iPass == 0 ? 1.0f : 0.85f);
                    if (iPass == 0)
                        glTexCoord2f(aAcross[iSide] * RADIUS * 0.25f / 1.3f, (y - std::fmod(b.m_flClock * 1.5f, 5.2f)) * 0.25f / 1.3f);
                    else
                        glTexCoord2f(aTurns[iSide] + std::fmod(b.m_flClock * 0.35f / (2 * PI), 1.0f), (y - std::fmod(b.m_flClock * 0.8f, PERIOD)) / PERIOD);
                    glVertex3f(pflAt[0] + aAcross[iSide] * RADIUS * CM, pflAt[1] + y * CM, pflAt[2] + aToward[iSide] * RADIUS * CM);
                };
                for (int iRing = 0; iRing < RINGS; iRing++) {
                    glBegin(GL_QUAD_STRIP);
                    for (int iSide = 0; iSide <= SIDES; iSide++) {
                        vertex(iRing + 1, iSide);
                        vertex(iRing, iSide);
                    }
                    glEnd();
                }
            }
            // The bubbles: rings brighter than white, 4 mm across.
            glBindTexture(GL_TEXTURE_2D, b.m_Board.m_Ring);
            glDepthMask(GL_FALSE);
            glColor4f(1, 1, 1, 1);
            glBegin(GL_QUADS);
            for (const Bubble &bubble : b.m_Board.m_aSides[iWho].m_Bubbles) {
                float flSide = std::clamp(bubble.m_flSide + 0.04f * std::sin(bubble.m_flAge * bubble.m_flSway + bubble.m_flPhase), -0.95f, 0.95f);
                float flHalf = bubble.m_flSize / 2 * (1 + (bubble.m_bBurst ? 0.05f : 0.15f) * std::min(bubble.m_flAge / 4, 1.0f)) * CM;
                float x = pflAt[0] + flSide * RADIUS * CM, y = pflAt[1] + bubble.m_flY * CM;
                float z = pflAt[2] + (std::sqrt(1 - flSide * flSide) * RADIUS + (bubble.m_bBurst ? 0.22f : 0.02f)) * CM;
                glTexCoord2f(0, 0); glVertex3f(x - flHalf, y + flHalf, z);
                glTexCoord2f(0, 1); glVertex3f(x - flHalf, y - flHalf, z);
                glTexCoord2f(1, 1); glVertex3f(x + flHalf, y - flHalf, z);
                glTexCoord2f(1, 0); glVertex3f(x + flHalf, y + flHalf, z);
            }
            glEnd();
        }
        // SM_BoardTube01: 2.6 cm across, 43.6 tall.
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= SIDES; i++) {
            float x = pflAt[0] + aAcross[i] * 0.013f, z = 0.013f + aToward[i] * 0.013f;
            glColor4f(0.55f, 0.50f, 0.44f, 0.16f + 0.12f * (1 - std::max(aToward[i], 0.0f)));
            glVertex3f(x, 0.2221f, z);
            glVertex3f(x, -0.2135f, z);
        }
        glEnd();
        glDepthMask(GL_TRUE);
    }
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glColor4f(1, 1, 1, 1);
}

void DrawBoard(const Battle &b, const float *pflViewProjection)
{
    if (!b.m_Board.m_bLoaded || BoardShown(b) <= 0)
        return;
    float m[16];
    BoardMatrix(b, pflViewProjection, m);
    DrawScene(b.m_Board.m_Scene, m);
    Begin3D(m);
    glEnable(GL_DEPTH_TEST);
    DrawVials(b);
    DrawEyes(b);
    DrawBoardFace(b, m);
    DrawBoardBack(b, m);
    DrawBoardRule(b, m);
}

} // namespace

namespace {

GLuint g_MoteTexture = 0;

// A soft round spot (white, its alpha falling off from the middle), made at the first motes.
GLuint MoteTexture()
{
    if (g_MoteTexture != 0)
        return g_MoteTexture;
    constexpr int SIZE = 32;
    std::vector<uint8_t> pixels(SIZE * SIZE * 4);
    for (int y = 0; y < SIZE; y++)
        for (int x = 0; x < SIZE; x++) {
            float flDx = (static_cast<float>(x) + 0.5f) / SIZE * 2 - 1, flDy = (static_cast<float>(y) + 0.5f) / SIZE * 2 - 1;
            float r = std::sqrt(flDx * flDx + flDy * flDy);
            float a = std::clamp(1.0f - r, 0.0f, 1.0f);
            a = a * a;
            uint8_t *p = &pixels[static_cast<size_t>(y * SIZE + x) * 4];
            p[0] = p[1] = p[2] = 255;
            p[3] = static_cast<uint8_t>(a * 255.0f);
        }
    glGenTextures(1, &g_MoteTexture);
    glBindTexture(GL_TEXTURE_2D, g_MoteTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    return g_MoteTexture;
}

// The motes as camera-facing sprites, added to what is behind them (no depth written).
void DrawMotes(const Battle &b, const float *pflViewProjection)
{
    bool bAny = false;
    for (const Mote &m : b.m_Motes.m_aSlots)
        bAny = bAny || m.m_flLife >= 0;
    if (!bAny)
        return;
    // The view's right and up: the projection-times-view matrix's first two rows (a symmetric lens).
    float aRight[3] = {pflViewProjection[0], pflViewProjection[4], pflViewProjection[8]};
    float aUp[3] = {pflViewProjection[1], pflViewProjection[5], pflViewProjection[9]};
    for (float *v : {aRight, aUp}) {
        float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (l > 0)
            for (int i = 0; i < 3; i++)
                v[i] /= l;
    }
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, MoteTexture());
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    // XODK batches at most 1024 vertices between glBegin and glEnd: the sprites go in batches of 100 (400 vertices).
    int iSprites = 0;
    glBegin(GL_QUADS);
    auto sprite = [&](const Mote &m, float flHalf, float r, float g, float flBl, float a) {
        if (++iSprites % 100 == 0) {
            glEnd();
            glBegin(GL_QUADS);
        }
        glColor4f(r, g, flBl, a);
        float flRx = aRight[0] * flHalf, flRy = aRight[1] * flHalf, flRz = aRight[2] * flHalf;
        float flUx = aUp[0] * flHalf, flUy = aUp[1] * flHalf, flUz = aUp[2] * flHalf;
        glTexCoord2f(0, 0);
        glVertex3f(m.m_flX - flRx + flUx, m.m_flY - flRy + flUy, m.m_flZ - flRz + flUz);
        glTexCoord2f(1, 0);
        glVertex3f(m.m_flX + flRx + flUx, m.m_flY + flRy + flUy, m.m_flZ + flRz + flUz);
        glTexCoord2f(1, 1);
        glVertex3f(m.m_flX + flRx - flUx, m.m_flY + flRy - flUy, m.m_flZ + flRz - flUz);
        glTexCoord2f(0, 1);
        glVertex3f(m.m_flX - flRx - flUx, m.m_flY - flRy - flUy, m.m_flZ - flRz - flUz);
    };
    for (const Mote &m : b.m_Motes.m_aSlots) {
        if (m.m_flLife < 0)
            continue;
        float flAge = std::clamp((b.m_flClock - m.m_flBorn) / m.m_flLife, 0.0f, 1.0f);
        float flAlpha, flScale;
        if (!m.m_bTrail) {
            // Colour: in over the first 10%, held to half, out to nothing. Size: whole to 30%, then eased out to 0.
            flAlpha = flAge < 0.1f ? flAge / 0.1f : flAge < 0.5f ? 1.0f : 1.0f - (flAge - 0.5f) / 0.5f;
            float k = flAge < 0.3f ? 0.0f : (flAge - 0.3f) / 0.7f;
            flScale = 1.0f - k * k;
        } else {
            flAlpha = 0.5f * (1.0f - flAge);
            flScale = flAge < 0.13f ? flAge / 0.13f : 1.0f - (flAge - 0.13f) / 0.87f;
        }
        float flHalf = m.m_flSize * flScale * 0.5f;
        sprite(m, flHalf, 0.35f, 0.35f, 1.0f, 0.55f * flAlpha);        // the bloom
        sprite(m, flHalf * 0.35f, 0.75f, 0.8f, 1.0f, 0.9f * flAlpha);  // the hot core
    }
    glEnd();
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
    glEnable(GL_ALPHA_TEST);
    glColor4f(1, 1, 1, 1);
}

} // namespace

void DrawBattle3D(const Battle &b, const float *pflViewProjection)
{
    Begin3D(pflViewProjection);
    look::Subject(look::Part::PLACE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    bool bMotesBehind = MOTE_PLACES[b.m_Motes.m_iPlace][2] < FEMME_CENTRE[2];
    if (bMotesBehind)
        DrawMotes(b, pflViewProjection);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ALPHA_TEST);
    glDepthMask(GL_FALSE);
    look::Subject(look::Part::FEMME);
    DrawFemme(b, pflViewProjection, false);
    look::Subject(look::Part::FRONT);
    glDepthMask(GL_TRUE);
    if (!bMotesBehind) {
        look::Subject(look::Part::SEEN_THROUGH);
        DrawMotes(b, pflViewProjection);
        look::Subject(look::Part::FRONT);
    }
    glEnable(GL_TEXTURE_2D);
    DrawBottles(b);
    look::Subject(look::Part::BOARD);
    DrawBoard(b, pflViewProjection);
    look::Subject(look::Part::FRONT);
    Begin3D(pflViewProjection);
    glEnable(GL_DEPTH_TEST);
    look::Subject(look::Part::GLASSES);
    g_pflGlassesView = pflViewProjection;
    DrawGlasses(b);
    g_pflGlassesView = nullptr;
    look::Subject(look::Part::FRONT);
    DrawKeys(b);
    look::Subject(look::Part::SEEN_THROUGH);
    DrawCircles(b);
    DrawFire(b);
    DrawEffect(b);
    glDisable(GL_DEPTH_TEST);
    look::Subject(look::Part::FEMME);
    DrawFemme(b, pflViewProjection, true);  // BaseM_SpriteMaterial_DisableDepthTest: her flipbooks' front over everything
    look::Subject(look::Part::FRONT);
    // The numbers are see-through (BaseM_T2DArrayAnimation is translucent): the pink ones' glow is painted round them.
    // They are the glasses' to the level's look (stencil 3) where they are at least half solid (the material's OpacityMaskClipValue 0.5), so
    // first their marks alone; the faint glow keeps the marks of what it lies over.
    look::Subject(look::Part::GLASSES);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    g_pflGlassesView = pflViewProjection;
    DrawBottleNumbers(b);
    DrawGlassNumbers(b);
    g_pflGlassesView = nullptr;
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    look::Subject(look::Part::SEEN_THROUGH);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glAlphaFunc(GL_GREATER, 0.02f);
    DrawBottleNumbers(b);
    DrawGlassNumbers(b);
    look::Subject(look::Part::FRONT);
    glDisable(GL_BLEND);
    glAlphaFunc(GL_GREATER, 0.5f);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    glColor4f(1, 1, 1, 1);
}

// c + (1 - c) x colour x strength, the colour (1, 0, 0.3): red, then blue, each as a blend to white.
void DrawNumberGlow(const Battle &b, const float *pflViewProjection)
{
    if (match::Level() < 3)
        return;
    Begin3D(pflViewProjection);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColorMask(GL_TRUE, GL_FALSE, GL_FALSE, GL_FALSE);
    glColor4f(1, 1, 1, 1);
    DrawGlassNumbers(b, Slices::GLOWS);
    glColorMask(GL_FALSE, GL_FALSE, GL_TRUE, GL_FALSE);
    glColor4f(1, 1, 1, 0.3f);
    DrawGlassNumbers(b, Slices::GLOWS);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glColor4f(1, 1, 1, 1);
}

// ---- 2D ---------------------------------------------------------------------------------------------------------

namespace {

void Hud(const Battle &b, const char *pszName, float x, float y, float w, float h, Colour colour = {1, 1, 1, 1})
{
    if (const EventPicture *pPicture = Picture(b, pszName))
        DrawTexture(pPicture->m_Texture, U(x), U(y), U(w), U(h), 1, 1, colour);
}

// Text at a size of its own: the font's baked pixels scaled to flSize (pixels), on the baseline at (x, flBaseline) pixels.
void SizedText(const UiFont *pFont, const std::string &text, float x, float flBaseline, float flSize, Align align, Colour colour,
               Colour glow = {0, 0, 0, 0})
{
    if (pFont == nullptr)
        return;
    float k = flSize / pFont->m_flPixels;
    glPushMatrix();
    glTranslatef(x, flBaseline, 0);
    glScalef(k, k, 1);
    DrawText(*pFont, text, 0, 0, align, colour, glow);
    glPopMatrix();
}

void DrawVignette(float flAmount)
{
    if (flAmount <= 0.01f)
        return;
    // The post-process vignette raised to 0.7: the edges darkened, the middle as it is.
    glDisable(GL_TEXTURE_2D);
    const float LEFT = -g_flSideRoom, W = 640 + g_flSideRoom;
    constexpr float H = 480, X = 150, Y = 120;
    glBegin(GL_QUADS);
    auto band = [&](float flX0, float flY0, float flX1, float flY1, float flA0, float flA1, bool bAcross) {
        glColor4f(0, 0, 0, flA0);
        glVertex2f(flX0, flY0);
        glColor4f(0, 0, 0, bAcross ? flA1 : flA0);
        glVertex2f(flX1, flY0);
        glColor4f(0, 0, 0, flA1);
        glVertex2f(flX1, flY1);
        glColor4f(0, 0, 0, bAcross ? flA0 : flA1);
        glVertex2f(flX0, flY1);
    };
    float a = flAmount * 0.85f;
    band(LEFT, 0, LEFT + X, H, a, 0, true);
    band(W - X, 0, W, H, 0, a, true);
    band(LEFT, 0, W, Y, a, 0, false);
    band(LEFT, H - Y, W, H, 0, a, false);
    glEnd();
    glColor4f(1, 1, 1, 1);
}

void DrawPlayerHand(const Battle &b)
{
    const EventPicture *pPicture = nullptr;
    ClipSide side = ClipSide::RIGHT;  // the glass up is at the right edge, the drink in the middle
    float flMoveX = 0, flOpacity = 1;
    float flSince = b.m_flClock - b.m_PlayerHand.m_flSince;
    bool bBoth = !b.m_bBarDrink && b.m_M.m_iPlayerGlass2 >= 0;  // Double-Fist: WB_PlayerAnimation's Use Reverse, the same hand mirrored besides
    switch (b.m_PlayerHand.m_Shows) {
    case PlayerHand::NONE:
        return;
    case PlayerHand::WAIT:
        // WB_PlayerAnimation's WaitCheer (one picture), FadeIn 0.625 s.
        pPicture = Picture(b, "pwait0");
        flOpacity = std::clamp(flSince / 0.625f, 0.0f, 1.0f);
        break;
    case PlayerHand::CHEER: {
        int iFrame = std::clamp(static_cast<int>(flSince * 24) - 1, 0, 23);
        pPicture = Held(b.m_HandDrawings.m_Cheer, static_cast<size_t>(PLAYER_CHEER_SLICES[iFrame]));
        break;
    }
    case PlayerHand::DRINK: {
        int iFrame = std::clamp(static_cast<int>(flSince * 24) - 1, 0, 34);
        pPicture = Held(b.m_HandDrawings.m_Drink, static_cast<size_t>(PLAYER_DRINK_SLICES[iFrame]));
        side = ClipSide::MIDDLE;
        if (bBoth)
            flMoveX = 350;  // Image Offset (350, 0), the mirrored one's (-350, 0)
        break;
    }
    }
    if (pPicture == nullptr || pPicture->m_Texture == 0)
        return;
    EventPicture hand = *pPicture;
    if (b.m_PlayerHand.m_Shows == PlayerHand::WAIT) {
        // pwait0 is cut to its box (1338, 444, 582, 636) of the 1920 x 1080 picture.
        hand.m_iX = 1338;
        hand.m_iY = 444;
        hand.m_iW = 582;
        hand.m_iH = 636;
    }
    bool bWaiting = b.m_PlayerHand.m_Shows == PlayerHand::WAIT, bFirst = !b.m_bBarDrink && b.m_M.m_bDoubleFist && b.m_M.m_iPlayerGlass >= 0;
    if (!bWaiting || !bFirst || bBoth)
        DrawClipPicture(hand, 1080, flOpacity, side, flMoveX);
    if (bWaiting && bFirst)  // the left hand has been up since the first glass
        flOpacity = std::clamp((b.m_flClock - b.m_PlayerHand.m_flFirstSince) / 0.625f, 0.0f, 1.0f);
    if (bWaiting ? bFirst : bBoth) {
        // Mirrored about the middle of the screen (Image_Reverse: scale -1, over the first).
        glPushMatrix();
        glTranslatef(640, 0, 0);
        glScalef(-1, 1, 1);
        DrawClipPicture(hand, 1080, flOpacity, side, flMoveX);
        glPopMatrix();
    }
}

// WB_Choise: the hands (bLabels false), or their Change / Lock In labels (true).
void DrawHands(const Battle &b, bool bLabels)
{
    if (!b.m_Hands.m_bUp || b.m_HandDrawings.m_Wait.empty())
        return;
    float flNow = b.m_flClock, t = flNow - b.m_Hands.m_flUpAt;
    float flSlide = 400 * (1 - Smooth(t / HANDS_IN));
    float flOpacity = b.m_Hands.m_OutAt ? 1 - std::clamp((flNow - *b.m_Hands.m_OutAt) / HANDS_OUT, 0.0f, 1.0f) : 1;
    float flSince = flNow - b.m_Hands.m_flChosenAt;
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    for (int iSide = 0; iSide < 2 && !bLabels; iSide++) {
        bool bIsChosen = b.m_Hands.m_Chosen == iSide;
        Pinned pinned(iSide == 0 ? Side::LEFT : Side::RIGHT);
        float flLift = 60 * Smooth(b.m_Hands.m_aRise[iSide]);
        float y = flSlide - flLift;
        const EventPicture *pPicture = nullptr;
        const std::vector<EventPicture> &act = iSide == 0 ? b.m_HandDrawings.m_No : b.m_HandDrawings.m_Yes;
        if (bIsChosen && !act.empty()) {
            int iFrame = std::max(0, static_cast<int>(flSince * 24) - 1);
            int iSlice = iSide == 0 ? NO_SLICES[std::min(iFrame, 31)] : YES_SLICES[std::min(iFrame, 14)];
            pPicture = &act[std::min<size_t>(static_cast<size_t>(iSlice), act.size() - 1)];
        } else {
            int iFrame = static_cast<int>(t * 24) % 24;
            pPicture = &b.m_HandDrawings.m_Wait[std::min<size_t>(static_cast<size_t>(WAIT_SLICES[iFrame]), b.m_HandDrawings.m_Wait.size() - 1)];
        }
        if (iSide == 0)
            DrawHand(*pPicture, -810, 500 + y, 1974, 1060, !bIsChosen, flOpacity);
        else
            DrawHand(*pPicture, 1440 - 1120, 500 + y, 1884, 1056, false, flOpacity);
    }
    glDisable(GL_ALPHA_TEST);
    for (int iSide = 0; iSide < 2 && bLabels; iSide++) {
        bool bFocused = b.m_Hands.m_Chosen.value_or(b.m_Hands.m_iFocused) == iSide;
        Pinned pinned(iSide == 0 ? Side::LEFT : Side::RIGHT);
        float flLift = 60 * Smooth(b.m_Hands.m_aRise[iSide]);
        float y = flSlide - flLift;
        if (iSide == 1) {
            DrawHandLabel(b.m_Ui, b.m_HandDrawings.m_aStrips[bFocused ? 3 : 1], b.m_Phase == Phase::RULE ? "SYS_05BTN_ING_051" : "SYS_05BTN_ING_001", 1310, 866 + y, 800, 113, 1268, -4, flOpacity);
            continue;
        }
        DrawCostLabel(b.m_Ui, Picture(b, bFocused ? "obiL2f" : "obiL2"), Picture(b, "handcoin"),
                      b.m_Phase == Phase::RULE ? "SYS_05BTN_ING_050" : "SYS_05BTN_ING_000", b.m_Hands.m_iChangeCost, 222, 875 + y, 504, 222, 4, bFocused,
                      HandChangeable(b) || b.m_Hands.m_Chosen == CHANGE_HAND, flOpacity);
    }
}

void DrawCoins(const Battle &b)
{
    // WB_Coin at the left edge, 150 units over the middle: the strip, the count (Amarante), the coin.
    float v = b.m_Purse.m_Panel.Opacity(b.m_flClock, 0.25f, 0.25f);
    if (v <= 0)
        return;
    Pinned pinned(Side::LEFT);
    float x = -400 * (1 - Smooth(v));
    Hud(b, "moneyobi", x - 32, 392, 456, 107.5f, {1, 1, 1, v});
    // (Update: each step of the count starts 1.2 times as big; the change rises 30 units in 0.25 s and fades from 0.85 to 1 s.)
    float flPop = b.m_Purse.m_iShown != b.m_Purse.m_iGoal ? 1.1f : 1.0f;
    SizedText(FindFont(b.m_Ui, "score"), std::to_string(b.m_Purse.m_iShown), U(x + 195), U(470), U(75 * flPop), Align::CENTRE, {1, 1, 1, v});
    Hud(b, "coin", x + 321, 395, 100, 100, {1, 1, 1, v});
    if (Choosing(b) && (b.m_Phase == Phase::BOTTLES || b.m_Phase == Phase::RULE))
        help::DrawMark(b.m_Ui, x + 396, 406, 96, b.m_Phase == Phase::BOTTLES && b.m_Hands.m_iFocused == CHANGE_HAND, v);
    float flSince = b.m_flClock - b.m_Purse.m_flChangedAt;
    if (b.m_Purse.m_iChange != 0 && flSince >= 0 && flSince < COIN_CHANGE) {
        float a = std::min(flSince / 0.25f, 1.0f) * std::min((COIN_CHANGE - flSince) / 0.15f, 1.0f);
        float y = 420 + 30 * (1 - std::min(flSince / 0.25f, 1.0f));
        SizedText(FindFont(b.m_Ui, "score"), (b.m_Purse.m_iChange > 0 ? "+" : "") + std::to_string(b.m_Purse.m_iChange), U(x + 270), U(y), U(75), Align::CENTRE,
                  {1, 1, 1, v * a}, {0, 0, 0, v * a});
    }
}

// WB_OverkillBonus: its band over the coins, in from 120 units to the left in 0.15 s, out with them. [INF: the text in its middle]
void DrawOverkillBonus(const Battle &b)
{
    if (!b.m_Board.m_TiltedAt)
        return;
    float flIn = std::clamp((b.m_flClock - *b.m_Board.m_TiltedAt) / 0.15f, 0.0f, 1.0f);
    float v = b.m_Purse.m_Panel.m_flHiddenAt >= *b.m_Board.m_TiltedAt ? 1 - std::clamp((b.m_flClock - b.m_Purse.m_Panel.m_flHiddenAt) / 0.2f, 0.0f, 1.0f) : 1;
    if (v <= 0)
        return;
    Pinned pinned(Side::LEFT);
    float x = 36 - 120 * (1 - flIn);
    Hud(b, "bonusobi", x, 290, 430, 34, {1, 1, 1, v * flIn});
    if (const UiFont *pH22 = FindFont(b.m_Ui, "heading22"))
        SizedText(pH22, Text(b.m_Ui, "SYS_05BTN_ING_070"), U(x + 215), U(290 + 17 + 9), U(20 * 96 / 72.0f), Align::CENTRE, {1, 1, 1, v * flIn});
}

void DrawBanner(const Battle &b)
{
    // WB_MainGame_RountTurnCount: "Level 1  Round 1" on the white band, "TURN n" under it (In 0.1 s from the right, Out
    // 0.25 s).
    float flIn = b.m_Banner.In(b.m_flClock, 0.1f);
    float flOut = b.m_Banner.Out(b.m_flClock, 0.25f);
    if (!b.m_Banner.HasShown() || flOut >= 1)
        return;
    float flDx = 400 * (1 - flIn) + 500 * std::min(1.0f, flOut / 0.8f), a = 1 - flOut;
    Pinned pinned(Side::RIGHT);
    float flRight = 1440 - 50 + flDx, flTop = 207;
    Hud(b, "obiwhite", flRight - 500, flTop, 500, 34.5f, {1, 1, 1, a});
    if (Choosing(b))
        help::DrawMark(b.m_Ui, flRight - 52, flTop + 17, 90, false, a);
    const UiFont *pHeading = FindFont(b.m_Ui, "heading");
    if (pHeading != nullptr) {
        char szLevel[32], szRound[32];
        std::snprintf(szLevel, sizeof(szLevel), "Level %d", match::Level());
        std::snprintf(szRound, sizeof(szRound), "Round %d", b.m_M.m_iRound + 1);
        float flBaseline = U(flTop + 17.25f) + (pHeading->m_flAscent - pHeading->m_flDescent) / 2 - pHeading->m_flAscent * 0.15f;
        DrawText(*pHeading, std::string(szLevel) + "    " + szRound, U(flRight - 250), std::round(flBaseline), Align::CENTRE, {0, 0, 0, a});
    }
    const UiFont *pTurn = FindFont(b.m_Ui, "heading24");
    if (pTurn != nullptr) {
        float flBaseline = U(flTop + 100);
        Colour shadow = {0, 0, 0, a};
        for (int iPass = 0; iPass < 2; iPass++) {
            float o = iPass == 0 ? 1.5f : 0;
            Colour c = iPass == 0 ? shadow : Colour{1, 1, 1, a};
            DrawText(*pTurn, Text(b.m_Ui, "SYS_05BTN_TURN_020"), U(1067 + flDx) + o, flBaseline + o, Align::LEFT, c);
            DrawText(*pTurn, std::to_string(b.m_M.m_iTurn), U(1200 + flDx) + o, flBaseline + o, Align::LEFT, c);
        }
    }
}

void DrawBonus(const Battle &b)
{
    // WB_MainGame_DrinkDeckBonus under the middle: FadeIn 0.2 s (from 50 lower), FadeOut 0.3 s.
    float v = b.m_BonusPanel.Opacity(b.m_flClock, 0.2f, 0.3f);
    if (v <= 0)
        return;
    float flRise = b.m_BonusPanel.Leaving() ? 0 : 50 * (1 - Smooth(v));
    float flLeft = 720 - 492, flTop = 690 + flRise;
    Colour c = {1, 1, 1, v};
    Hud(b, "bonus", flLeft, flTop, 984, 234, c);
    Hud(b, "bonusobi", 720 - 285, flTop + 31, 570, 38, c);
    if (Choosing(b))
        help::DrawMark(b.m_Ui, flLeft + 930, flTop + 44, 102, b.m_Hands.m_iFocused == ACCEPT_HAND, v);
    if (const UiFont *pH22 = FindFont(b.m_Ui, "heading22"))
        DrawText(*pH22, Text(b.m_Ui, "SYS_05BTN_ING_010"), 320, std::round(U(flTop + 50) + (pH22->m_flAscent - pH22->m_flDescent) / 2 - 1), Align::CENTRE,
                 {0, 0, 0, v});
    const UiFont *pMain28 = FindFont(b.m_Ui, "main28");
    const UiFont *pMain36 = FindFont(b.m_Ui, "main36plain");
    if (pMain28 != nullptr) {
        char szType[32];
        std::snprintf(szType, sizeof(szType), "%s : \xC3\x97 %g", Text(b.m_Ui, "SYS_05BTN_ING_012").c_str(), static_cast<double>(b.m_Bonus.m_flType));
        DrawText(*pMain28, Text(b.m_Ui, "SYS_05BTN_ING_011") + " : " + std::to_string(b.m_Bonus.m_iBase), U(flLeft + 97), U(flTop + 138), Align::LEFT, c);
        DrawText(*pMain28, szType, U(flLeft + 370), U(flTop + 138), Align::LEFT, c);
        DrawText(*pMain28, Text(b.m_Ui, "SYS_05BTN_ING_013") + " : " + std::to_string(b.m_Bonus.m_iSpecial), U(flLeft + 97), U(flTop + 198), Align::LEFT, c);
    }
    Hud(b, "coin", flLeft + 685, flTop + 110, 80, 80, c);
    if (pMain36 != nullptr)
        DrawText(*pMain36, "+ " + std::to_string(b.m_Bonus.m_iCoins), U(flLeft + 790), U(flTop + 170), Align::LEFT, c);
}

void DrawPlate(const Battle &b)
{
    // WB_MainGame_SelectGlassGuide: the plate 670 x 90, 80 up from the bottom, "Choose" (Font_Main 28).
    float v = b.m_Plate.Opacity(b.m_flClock, 0.15f, 0.15f);
    if (v <= 0)
        return;
    Hud(b, "plate", 720 - 335, 910, 670, 90, {1, 1, 1, v});
    if (Choosing(b))
        help::DrawMark(b.m_Ui, 720 + 285, 953, 90, true, v);
    if (const UiFont *pMain28 = FindFont(b.m_Ui, "main28"))
        DrawText(*pMain28, Text(b.m_Ui, "SYS_BATTLE_GRASSCHOSEN"), 320, std::round(U(955) + (pMain28->m_flAscent - pMain28->m_flDescent) / 2 - U(4)),
                 Align::CENTRE, {1, 1, 1, v});
}

void DrawResults(const Battle &b)
{
    // WB_MainGame_DrinkResult: what each drank, her block at the bottom left, the player's at the bottom right; each
    // slides in (0.25 s) as the board takes it, the number fading in over 0.5 s.
    if (!b.m_Results.m_bVisible)
        return;
    for (int iWho = 0; iWho < 2; iWho++) {
        float flSince = b.m_flClock - b.m_Results.m_aShownAt[iWho];
        if (b.m_Results.m_aShownAt[iWho] < b.m_flClock - 30 || flSince < 0)
            continue;
        Pinned pinned(iWho == 0 ? Side::LEFT : Side::RIGHT);
        float flSlide = 100 * (1 - Smooth(flSince / 0.25f)) * (iWho == 0 ? -1 : 1);
        float a = Smooth(flSince / 0.25f);
        float flSize = 300;
        float x = (iWho == 0 ? 60 : 1440 - 60 - flSize) + flSlide, y = 1080 - 60 - flSize;
        Hud(b, match::Info(b.m_Results.m_aDrinks[iWho]).m_pszPicture, x, y, flSize, flSize, {1, 1, 1, a});
        float n = std::clamp((flSince - 0.1f) / 0.4f, 0.0f, 1.0f);
        std::string text = std::to_string(b.m_Results.m_aStrengths[iWho]);
        float w = battle_data::DIGIT_CELL_W * battle_data::DIGIT_SCALE, h = battle_data::DIGIT_CELL_H * battle_data::DIGIT_SCALE;
        float flLeft = x + flSize / 2 - w * static_cast<float>(text.size()) / 2, flTop = y + flSize / 2 - h / 2 - 50 + 40;
        for (char c : text) {
            char szName[12] = "digminus";
            if (c != '-')
                std::snprintf(szName, sizeof(szName), "dig%c", c);
            Hud(b, szName, flLeft, flTop, w, h, {1, 1, 1, n});
            flLeft += w;
        }
    }
}

void DrawLine(const Battle &b)
{
    // WB_MainGame_DialogueText at the top: her line typed out (Font_Main 24 with its glow), the arrow under it when it
    // waits for A.
    if (b.m_Line.m_Key.empty())
        return;
    const UiFont *pMain24 = FindFont(b.m_Ui, "main24");
    if (pMain24 == nullptr)
        return;
    float flOpacity = Smooth((b.m_flClock - b.m_Line.m_flStartedAt) / LINE_FADE);
    if (b.m_Line.m_OutAt)
        flOpacity *= 1 - Smooth((b.m_flClock - *b.m_Line.m_OutAt) / LINE_FADE);
    std::vector<std::string> lines = SpokenLines(*pMain24, Text(b.m_Ui, b.m_Line.m_Key.c_str()));
    float y = U(20 + 25);
    int iLength = CountCharacters(Text(b.m_Ui, b.m_Line.m_Key.c_str()));
    if (b.m_Line.m_bWaitsForA && b.m_Line.m_flTyped >= static_cast<float>(iLength))
        DrawWaitArrow(b.m_Ui, lines, y, std::max(0.0f, b.m_flClock - b.m_Line.m_flStartedAt - static_cast<float>(iLength) / settings::CharactersPerSecond()), flOpacity);
    DrawSpoken(*pMain24, lines, y, static_cast<int>(b.m_Line.m_flTyped), flOpacity);
}

} // namespace

namespace {
float SinIn(float x) { return 1.0f - std::cos(std::clamp(x, 0.0f, 1.0f) * static_cast<float>(M_PI / 2)); }
} // namespace

float BattleZoom(const Battle &b)
{
    // NegaPulse's zoom track: 6% in 0.05 s, back over 0.5 s.
    float t = b.m_flClock - b.m_Pulse.m_flStartedAt;
    if (t < 0 || t > 0.55f)
        return 0;
    return t < 0.05f ? 0.06f * t / 0.05f : 0.06f * (1 - (t - 0.05f) / 0.5f);
}

namespace {
// The scene while a pulse shows is drawn into post's target, then put on the screen through the register combiners.
bool PulseShowing(const Battle &b)
{
    float t = b.m_flClock - b.m_Pulse.m_flStartedAt;
    return t >= 0 && t <= 1.34f && settings::Now().m_iEffects != 0;
}

// NegaPulse's envelope: in 0.435 s, held 0.07 s, out 0.835 s (both SinusoidalIn), times NegaAmount.
float PulseAmount(const Battle &b)
{
    float t = b.m_flClock - b.m_Pulse.m_flStartedAt;
    if (t < 0 || t > 1.34f)
        return 0;
    float flEnv = t < 0.435f ? SinIn(t / 0.435f) : t < 0.505f ? 1.0f : 1.0f - SinIn((t - 0.505f) / 0.835f);
    return flEnv * b.m_Pulse.m_flStrength;
}

void FreeMoteTexture()
{
    if (g_MoteTexture != 0)
        glDeleteTextures(1, &g_MoteTexture);
    g_MoteTexture = 0;
}

// A vignette, as the PC shows it: nothing in the middle, the full amount at the rim (a 16 x 12 grid, the mask eased in
// from 35% of the way out). colour(mask, u, v) sets each corner's colour and texture coordinates.
template <typename F> void PulseGrid(F colour)
{
    constexpr int GX = 16, GY = 12;
    auto mask = [](float u, float v) {
        float x = (2 * u - 1) * 1.15f, y = (2 * v - 1) * 1.15f;
        return Smooth((std::sqrt(x * x + y * y) - 0.35f) / 0.85f);
    };
    glBegin(GL_QUADS);
    for (int j = 0; j < GY; j++)
        for (int i = 0; i < GX; i++) {
            const float aCorners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (const auto &c : aCorners) {
                float u = (static_cast<float>(i) + c[0]) / GX, v = (static_cast<float>(j) + c[1]) / GY;
                colour(mask(u, v), u, v);
                glVertex2f(-g_flSideRoom + u * (640 + 2 * g_flSideRoom), v * 480);
            }
        }
    glEnd();
}
} // namespace

bool BattlePulseShowing(const Battle &b) { return PulseShowing(b); }

void DrawBattlePulse(const Battle &b, bool bCaptured, bool bGraded)
{
    float a = PulseAmount(b);
    if (a <= 0 && (!bCaptured || bGraded))
        return;
    if (bCaptured) {
        // M_PP_NegaPulse: the scene's luminance turned negative and mapped from LightColor (#D7CFD2, where it was dark)
        // to DarkColor (0.85, 0.02, 0.22, where it was bright), mixed over the scene by NegaAmount through the mask.
        // General combiner 0: spare0 = the texel . (0.299, 0.587, 0.114); 1: spare0 = Dark x lum + Light x (1 - lum);
        // the final combiner: amount x spare0 + (1 - amount) x the texel, the amount in the vertex alpha.
        static const GLfloat WEIGHTS[4] = {0.299f, 0.587f, 0.114f, 0};
        static const GLfloat DARK[4] = {0.85f, 0.02f, 0.22f, 1};
        static const GLfloat LIGHT[4] = {0.6757f, 0.6209f, 0.6414f, 1};
        glDisable(GL_BLEND);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_TEXTURE_RECTANGLE_ARB);
        glBindTexture(GL_TEXTURE_RECTANGLE_ARB, post::Colour());
        glEnable(GL_REGISTER_COMBINERS_NV);
        glEnable(GL_PER_STAGE_CONSTANTS_NV);
        glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 2);
        glCombinerStageParameterfvNV(GL_COMBINER0_NV, GL_CONSTANT_COLOR0_NV, WEIGHTS);
        glCombinerInputNV(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_A_NV, GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glCombinerInputNV(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_B_NV, GL_CONSTANT_COLOR0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glCombinerInputNV(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_C_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glCombinerInputNV(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_D_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glCombinerOutputNV(GL_COMBINER0_NV, GL_RGB, GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV, GL_NONE, GL_NONE, GL_TRUE, GL_FALSE, GL_FALSE);
        glCombinerOutputNV(GL_COMBINER0_NV, GL_ALPHA, GL_DISCARD_NV, GL_DISCARD_NV, GL_DISCARD_NV, GL_NONE, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
        glCombinerStageParameterfvNV(GL_COMBINER1_NV, GL_CONSTANT_COLOR0_NV, DARK);
        glCombinerStageParameterfvNV(GL_COMBINER1_NV, GL_CONSTANT_COLOR1_NV, LIGHT);
        glCombinerInputNV(GL_COMBINER1_NV, GL_RGB, GL_VARIABLE_A_NV, GL_CONSTANT_COLOR0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glCombinerInputNV(GL_COMBINER1_NV, GL_RGB, GL_VARIABLE_B_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glCombinerInputNV(GL_COMBINER1_NV, GL_RGB, GL_VARIABLE_C_NV, GL_CONSTANT_COLOR1_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glCombinerInputNV(GL_COMBINER1_NV, GL_RGB, GL_VARIABLE_D_NV, GL_SPARE0_NV, GL_UNSIGNED_INVERT_NV, GL_RGB);
        glCombinerOutputNV(GL_COMBINER1_NV, GL_RGB, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV, GL_NONE, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
        glCombinerOutputNV(GL_COMBINER1_NV, GL_ALPHA, GL_DISCARD_NV, GL_DISCARD_NV, GL_DISCARD_NV, GL_NONE, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
        glFinalCombinerInputNV(GL_VARIABLE_A_NV, GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
        glFinalCombinerInputNV(GL_VARIABLE_B_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glFinalCombinerInputNV(GL_VARIABLE_C_NV, GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glFinalCombinerInputNV(GL_VARIABLE_D_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glFinalCombinerInputNV(GL_VARIABLE_E_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glFinalCombinerInputNV(GL_VARIABLE_F_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        glFinalCombinerInputNV(GL_VARIABLE_G_NV, GL_ZERO, GL_UNSIGNED_INVERT_NV, GL_ALPHA);
        if (bGraded) {  // the scene is on the screen already, through the level's look: only the pulse's own colour, by its amount
            glFinalCombinerInputNV(GL_VARIABLE_A_NV, GL_ZERO, GL_UNSIGNED_INVERT_NV, GL_RGB);
            glFinalCombinerInputNV(GL_VARIABLE_G_NV, GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        // The texture's rows run up from the bottom; the screen's down from the top.
        PulseGrid([a](float m, float u, float v) {
            glColor4f(1, 1, 1, m * a);
            glTexCoord2f(u * screen::WIDE, (1 - v) * screen::TALL);
        });
        glDisable(GL_PER_STAGE_CONSTANTS_NV);
        glDisable(GL_REGISTER_COMBINERS_NV);
        glDisable(GL_TEXTURE_RECTANGLE_ARB);
        glEnable(GL_TEXTURE_2D);
        return;
    }
    // Without the framebuffer: the scene turned negative by the amount where it is drawn, then tinted pink.
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE_MINUS_DST_COLOR, GL_ONE_MINUS_SRC_COLOR);  // m a (1 - dst) + (1 - m a) dst
    PulseGrid([a](float m, float, float) { glColor4f(m * a, m * a, m * a, 1); });
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    PulseGrid([a](float m, float, float) { float k = m * a; glColor4f(1, 1 - 0.55f * k, 1 - 0.4f * k, 1); });
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
}

// ---- The trick cards (2D) ----

// A card (225 x 400 units) centred on (flCx, flCy), turned by flDegrees, scaled, tinted.
void DrawCard(const Battle &b, const char *pszName, float flCx, float flCy, float flDegrees, float flSx, float flSy, Colour colour)
{
    const EventPicture *pPicture = Picture(b, pszName);
    if (pPicture == nullptr)
        return;
    glPushMatrix();
    glTranslatef(U(flCx), U(flCy), 0);
    glRotatef(flDegrees, 0, 0, 1);
    DrawTexture(pPicture->m_Texture, U(-112.5f * flSx), U(-200 * flSy), U(225 * flSx), U(400 * flSy), 1, 1, colour);
    glPopMatrix();
}

// WB_MainGame_BeforeStart_V2's pages: the card box 500 high on the bottom, moved (-150, 25); its centre at x 570 of the
// 4:3 view, y 855. One card: -1.8 degrees, (1, 13); two: -4.3 (3, 14) and 2.8 (5, -8), side by side.
void CardPlace(int iCount, int i, float &flCx, float &flCy, float &flDegrees)
{
    constexpr float X = 570, Y = 855, W = 225;
    if (iCount <= 1) {
        flCx = X + 1, flCy = Y + 13, flDegrees = -1.8f;
    } else if (iCount == 2) {
        flCx = X + (i == 0 ? -W / 2 + 3 : W / 2 + 5), flCy = Y + (i == 0 ? 14 : -8), flDegrees = i == 0 ? -4.3f : 2.8f;
    } else {
        // More (over the limit): a fan, as the many-card page (angles -25 to 30, rising to the middle).
        float t = static_cast<float>(i) / static_cast<float>(iCount - 1);
        flCx = X + (t - 0.5f) * W * static_cast<float>(iCount - 1) * 0.8f;
        flCy = Y + 40 * (2 * t - 1) * (2 * t - 1) - 20;
        flDegrees = -12 + 24 * t;
    }
}

bool HandShowing(const Battle &b)
{
    if (b.m_View.m_Open != View::NONE)
        return b.m_View.m_Open == View::HAND;
    return b.m_Cards.m_Hand.HasShown() && (b.m_Phase == Phase::TRICK || b.m_Phase == Phase::DRAW);
}
// The hand only shown, while a card is drawn: nothing in focus, no "Pick a Shot".
bool HandOnlyShown(const Battle &b) { return b.m_Phase == Phase::DRAW && !b.m_Draw.m_bDiscarding; }

void DrawTrickHand(const Battle &b)
{
    if (!HandShowing(b))
        return;
    float flIn = (b.m_flClock - b.m_Cards.m_flDealtAt) / CARD_IN;
    bool bViewed = b.m_View.m_Open == View::HAND;
    float flOpacity = bViewed ? 1 : 1 - b.m_Cards.m_Hand.Out(b.m_flClock, HAND_FADE);
    if (flOpacity <= 0)
        return;
    float flSlide = 300 * (1 - Smooth(flIn));  // Start: the image from 300 below in 0.2 s
    bool bOnlyShown = HandOnlyShown(b);
    int iCount = b.m_M.m_iHandCount;
    // Left to right, the focused card last (over its neighbours).
    int aOrder[match::HAND_MAX], n = 0;
    for (int i = 0; i < iCount; i++)
        if (i != b.m_Cards.m_iFocused)
            aOrder[n++] = i;
    if (b.m_Cards.m_iFocused < iCount)
        aOrder[n++] = b.m_Cards.m_iFocused;
    for (int k = 0; k < n; k++) {
        int i = aOrder[k];
        float flCx, flCy, flDegrees;
        CardPlace(iCount, i, flCx, flCy, flDegrees);
        bool bFocused = b.m_Cards.m_iFocused == i && !b.m_Cards.m_bInUse && !bOnlyShown;
        float flLift = bFocused ? 50 * Smooth((b.m_flClock - b.m_Cards.m_flFocusedAt) / CARD_LIFT) : 0;
        float flShake = 0;
        float e = b.m_flClock - b.m_Cards.m_flRefusedAt;
        if (bFocused && e >= 0 && e < 0.2f)
            flShake = e < 0.05f ? 10 * e / 0.05f : 10 * (1 - (e - 0.05f) / 0.15f);  // Error: down 10, back
        match::Trick trick = b.m_M.m_Hand[static_cast<size_t>(i)];
        float flTint = b.m_Draw.m_bDiscarding || match::CanUseTrick(b.m_M, trick) ? 1.0f : 0.5f;
        DrawCard(b, CardPicture(b.m_M, trick), flCx, flCy + flSlide - flLift + flShake, flDegrees, 1, 1, {flTint, flTint, flTint, flOpacity});
        if (b.m_Draw.m_bDiscarding && b.m_Draw.m_aMarked[i]) {
            // DiscardShade and DiscardCheck.
            DrawCard(b, "cardback", flCx, flCy + flSlide - flLift, flDegrees, 1, 1, {0, 0, 0, 0.4f * flOpacity});
            Hud(b, "cardcheck", flCx - 52, flCy + flSlide - flLift - 39, 104, 78, {1, 1, 1, flOpacity});
        }
    }
    // WB_ChoiseHandItem_Right: "Pick a Shot" (the discard's "Discard") on the right hand, last in the card order.
    bool bHandFocused = b.m_Cards.m_iFocused >= iCount;
    if (!b.m_HandDrawings.m_Wait.empty() && !bOnlyShown && !bViewed) {
        Pinned pinned(Side::RIGHT);
        float t = b.m_flClock - b.m_Cards.m_Hand.m_flShownAt;
        float flRise = bHandFocused ? 60 * Smooth(std::clamp((b.m_flClock - b.m_Cards.m_flFocusedAt) / CARD_LIFT, 0.0f, 1.0f)) : 0;
        float y = 400 * (1 - Smooth(std::clamp(t / HANDS_IN, 0.0f, 1.0f))) - flRise;
        int iFrame = static_cast<int>(t * 24) % 24;
        const EventPicture &picture = b.m_HandDrawings.m_Wait[std::min<size_t>(static_cast<size_t>(WAIT_SLICES[iFrame]), b.m_HandDrawings.m_Wait.size() - 1)];
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        DrawHand(picture, 1440 - 1120, 500 + y, 1884, 1056, false, flOpacity);
        glDisable(GL_ALPHA_TEST);
        if (b.m_Draw.m_bDiscarding) {
            // BCS_HandCardsWidget: the label's "{0}\n{1}", "Discard" and "({0}/{1})": the cards marked of those that have to go.
            int iMarked = static_cast<int>(std::count(std::begin(b.m_Draw.m_aMarked), std::end(b.m_Draw.m_aMarked), true));
            if (b.m_Draw.m_DiscardedAt)
                iMarked = b.m_Draw.m_iTooMany;  // they are gone: all of them
            DrawCountLabel(b.m_Ui, b.m_HandDrawings.m_aDiscardStrips[bHandFocused ? 1 : 0], "SYS_05BTN_ING_081", iMarked, b.m_Draw.m_iTooMany, 1310, 866 + y, 800, 1268, -4, flOpacity);
        } else {
            DrawHandLabel(b.m_Ui, b.m_HandDrawings.m_aStrips[bHandFocused ? 3 : 1], "SYS_05BTN_ING_030", 1310, 866 + y, 800, 113, 1268, -4, flOpacity);
        }
    }
}

// WB_CommonDialogue for the focused card: "Drunken Deception", its name on the strip, its text (green), the line, the
// intoxication it needs (red when the player has too little).
void DrawTrickInfo(const Battle &b)
{
    if (!HandShowing(b) || HandOnlyShown(b) || b.m_Draw.m_bDiscarding || b.m_Cards.m_bInUse || b.m_Cards.m_iFocused >= b.m_M.m_iHandCount)
        return;
    const Panel info = {b.m_Cards.m_flFocusedAt, b.m_View.m_Open == View::HAND ? LONG_AGO : b.m_Cards.m_Hand.m_flHiddenAt};
    float v = info.Opacity(b.m_flClock, INFO_IN, 0.35f);
    if (v <= 0)
        return;
    match::Trick trick = b.m_M.m_Hand[static_cast<size_t>(b.m_Cards.m_iFocused)];
    bool bUsable = match::CanUseTrick(b.m_M, trick);
    float flLeft = 720 - 492, flTop = 1070 - 234;
    Colour c = {1, 1, 1, v};
    Hud(b, "bonus", flLeft, flTop, 984, 234, c);
    help::DrawMark(b.m_Ui, flLeft + 930, flTop + 44, 102, true, v);
    if (const UiFont *pSmall = FindFont(b.m_Ui, "main22"))
        DrawText(*pSmall, Text(b.m_Ui, "SYS_05BTN_ING_020"), U(720), U(flTop + 30), Align::CENTRE, {0.8f, 0.8f, 0.8f, v});
    Hud(b, "cardobi", 720 - 285, flTop + 38, 570, 38, c);
    char szKey[24];
    int iRank = match::TrickRank(b.m_M, trick);
    std::snprintf(szKey, sizeof(szKey), "SYS_00TRK_%02d_00", match::TrickId(trick));
    std::string level = " " + Text(b.m_Ui, ("SYS_00TRK_00_0" + std::to_string(iRank + 1)).c_str());  // Lv. 1 to MAX
    if (const UiFont *pH22 = FindFont(b.m_Ui, "heading22"))
        DrawText(*pH22, Text(b.m_Ui, szKey) + level, U(720), std::round(U(flTop + 57) + (pH22->m_flAscent - pH22->m_flDescent) / 2 - 1), Align::CENTRE, {0, 0, 0, v});
    std::snprintf(szKey, sizeof(szKey), "SYS_00TRK_%02d_0%d", match::TrickId(trick), iRank + 1);
    if (const UiFont *pMain = FindFont(b.m_Ui, "main22")) {
        // Its lines (the text breaks with \n), centred in the 600 x 80 box under the strip; #00EC8B.
        std::string text = Text(b.m_Ui, szKey);
        std::vector<std::string> lines;
        for (size_t nStart = 0;;) {
            size_t nEnd = text.find('\n', nStart);
            lines.push_back(text.substr(nStart, nEnd == std::string::npos ? std::string::npos : nEnd - nStart));
            if (nEnd == std::string::npos)
                break;
            nStart = nEnd + 1;
        }
        // A line wider than the strip (the long texts have no breaks: the box wraps them) is broken at a space. [INF: width 900]
        for (size_t i = 0; i < lines.size(); i++) {
            while (MeasureText(*pMain, lines[i]) > U(900)) {
                size_t nCut = lines[i].size();
                do
                    nCut = lines[i].rfind(' ', nCut - 1);
                while (nCut != std::string::npos && MeasureText(*pMain, lines[i].substr(0, nCut)) > U(900));
                if (nCut == std::string::npos || nCut == 0)
                    break;
                lines.insert(lines.begin() + static_cast<long>(i) + 1, lines[i].substr(nCut + 1));
                lines[i].resize(nCut);
            }
        }
        float flStep = 30, y = flTop + 122 - flStep * static_cast<float>(lines.size() - 1) / 2;
        for (const std::string &line : lines) {
            DrawText(*pMain, line, U(720), U(y), Align::CENTRE, {0, 0.925f, 0.545f, v});
            y += flStep;
        }
    }
    Hud(b, "cardline", 720 - 453, flTop + 176, 906, 4, c);
    if (const UiFont *pMain = FindFont(b.m_Ui, "main24")) {
        // WidgetSwitcher_Bottom: the required intoxication (GetEffectiveTrickRequiredAlcohol: Brain Fog's 20 is in it), or "Unavailable"
        // for a card a rule locks (Limit). [INF: which EBCS_TrickUseDenyReason values the PC switches on, and its colours]
        bool bLocked = b.m_M.m_iLimitType >= 0 && static_cast<int>(trick) != b.m_M.m_iLimitType;
        std::string need = bLocked ? Text(b.m_Ui, "SYS_05BTN_ING_022")
                                  : Text(b.m_Ui, "SYS_05BTN_ING_021") + " : " + std::to_string(match::TrickRequired(b.m_M, trick));
        DrawText(*pMain, need, U(720), U(flTop + 212), Align::CENTRE, bUsable && !bLocked ? c : Colour{1, 0, 0, v});
    }
    // HorizontalBox_TrickCost (Trick Tax): the coin and the price, in #FF005A at 27, at the panel's top right (right 83, top 19.25).
    if (int iCost = match::TrickCost(b.m_M); iCost > 0) {
        if (const UiFont *pMain28 = FindFont(b.m_Ui, "main28")) {
            std::string price = std::to_string(iCost);
            float flRight = flLeft + 984 - 83, flWidth = MeasureText(*pMain28, price) / U(1);
            DrawText(*pMain28, price, U(flRight), U(flTop + 19.25f + 22) + (pMain28->m_flAscent - pMain28->m_flDescent) / 2, Align::RIGHT, {1, 0, 0.353f, v});
            Hud(b, "handcoin", flRight - flWidth - 6 - 44, flTop + 19.25f, 44, 44, c);
        }
    }
}

// PlayCardUseAnim: the card played, up from the hand to the middle and gone.
void DrawTrickUse(const Battle &b)
{
    if (!b.m_Cards.m_bInUse)
        return;
    float t = (b.m_flClock - b.m_Cards.m_flUsedAt) / CARD_USE;
    if (t >= 1)
        return;
    float k = EaseOut(std::clamp(t, 0.0f, 1.0f));
    float flScale = 1 + 0.3f * k;
    DrawCard(b, CardPicture(b.m_M, b.m_Cards.m_Used), 570 + (720 - 570) * k, 855 + (480 - 855) * k, -2 * (1 - k), flScale, flScale, {1, 1, 1, 1 - t * t});
}

// WB_MainGame_DrawCard: 0.75 black; per card a glass that turns into the card and drops into the hand.
void DrawDrawnCards(const Battle &b)
{
    if (b.m_Phase != Phase::DRAW)
        return;
    float t = b.m_flT;
    float flDark = Smooth(t / DRAW_IN);
    if (b.m_Draw.m_OutAt)
        flDark *= 1 - Smooth((b.m_flClock - *b.m_Draw.m_OutAt) / DRAW_OUT);
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.75f * flDark});
    if (t >= DRAW_ADD_AT)
        return;
    float flSpacing = b.m_Draw.m_iCount <= 2 ? 750.0f : 1500.0f / static_cast<float>(b.m_Draw.m_iCount);
    for (int i = 0; i < b.m_Draw.m_iCount; i++) {
        float flCx = 720 + (static_cast<float>(i) - (static_cast<float>(b.m_Draw.m_iCount) - 1) / 2) * flSpacing, flCy = 490;  // HorizontalBox_Card: 1500 wide, shared evenly
        if (t < DRAW_TURN_AT) {
            if (match::Info(b.m_Draw.m_aFrom[i]).m_bSpecial) {
                // A special drink's own card turns up from its bottle (DescriptionImage) in the glass's place.
                Hud(b, match::Info(b.m_Draw.m_aFrom[i]).m_pszPicture, flCx - 200, flCy - 200, 400, 400, {1, 1, 1, flDark});
                continue;
            }
            // T_GLASS_A_TYPEA_LOOP: the glass, 400 x 400.
            if (!b.m_GlassDrawings.m_Loop.empty()) {
                int iFrame = static_cast<int>(t * 24 / 3) % static_cast<int>(b.m_GlassDrawings.m_Loop.size());
                const EventPicture &glass = b.m_GlassDrawings.m_Loop[static_cast<size_t>(iFrame)];
                constexpr float C = battle_data::GLASS_CANVAS;
                const int *piBox = battle_data::GLASS_BOX;
                DrawTexture(glass.m_Texture, U(flCx - 200 + piBox[0] / C * 400), U(flCy - 200 + piBox[1] / C * 400), U(piBox[2] / C * 400), U(piBox[3] / C * 400), 1, 1,
                            {1, 1, 1, flDark});
            }
            continue;
        }
        // Change To Card, then Draw: 450 down in 0.3 s (eased at both ends), behind the hand, where the card then is.
        size_t nKey = std::min<size_t>(static_cast<size_t>((t - DRAW_TURN_AT) * 30), std::size(TURN_X) - 1);
        float flFall = Smooth((t - DRAW_FALL_AT) / DRAW_FALL);
        DrawCard(b, CardPicture(b.m_M, b.m_Draw.m_aCards[i]), flCx, flCy + 450 * flFall, 0, TURN_X[nKey], TURN_Y[nKey], {1, 1, 1, 1});
    }
}

// The Demon's Liver and Bad Buzz cards in play: small, in a row at the bottom left (they are not in the hand; they last two
// turns). [INF: the PC's row is not read]
void DrawBuffs(const Battle &b)
{
    if (b.m_bBarDrink || b.m_M.m_iBuffCount == 0 || b.m_Phase == Phase::START || b.m_Phase == Phase::BOTTLES || b.m_Phase == Phase::SCRIPT)
        return;
    Pinned pinned(Side::LEFT);
    for (int i = 0; i < b.m_M.m_iBuffCount; i++) {
        const match::Match::Buff &buff = b.m_M.m_Buffs[static_cast<size_t>(i)];
        float flCx = 70 + static_cast<float>(i) * 78, flCy = 960;
        DrawCard(b, CardPicture(b.m_M, buff.m_Card), flCx, flCy, 0, 0.32f, 0.32f, {1, 1, 1, 1});
    }
}

// Heaven or Hell's coin over half black: WB_CoinFlip, 512 x 512 in the middle 50 units up, spinning until the press; then
// WB_CoinFlipResult, its face in the middle fading in over 0.25 s, for 2 s.
void DrawCoin(const Battle &b)
{
    if (!b.m_Effect.m_Coin.m_SpunAt || b.m_Cards.m_bApplied || b.m_Effect.m_Coin.m_Drawings.empty())
        return;
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.5f});
    const EventPicture *pPicture = &b.m_Effect.m_Coin.m_aFaces[b.m_Effect.m_Coin.m_bHeads ? 0 : 1];
    float flCy = 540, v = b.m_Effect.m_Coin.m_StoppedAt ? std::clamp((b.m_flClock - *b.m_Effect.m_Coin.m_StoppedAt) / 0.25f, 0.0f, 1.0f) : 1;
    if (!b.m_Effect.m_Coin.m_StoppedAt) {
        int iFrame = static_cast<int>((b.m_flClock - *b.m_Effect.m_Coin.m_SpunAt) * match::CoinSpeed(match::TrickRank(b.m_M, match::Trick::HEAVEN_HELL))) % COIN_FRAMES;
        pPicture = &b.m_Effect.m_Coin.m_Drawings[std::min<size_t>(static_cast<size_t>(COIN_DRAWINGS[iFrame]), b.m_Effect.m_Coin.m_Drawings.size() - 1)];
        flCy = 490;
    }
    constexpr float K = 512.0f / 1000;
    if (pPicture->m_Texture != 0)
        DrawTexture(pPicture->m_Texture, U(720 - 256 + static_cast<float>(pPicture->m_iX) * K), U(flCy - 256 + static_cast<float>(pPicture->m_iY) * K),
                    U(static_cast<float>(pPicture->m_iW) * K), U(static_cast<float>(pPicture->m_iH) * K), 1, 1, {1, 1, 1, v});
    if (!b.m_Effect.m_Coin.m_StoppedAt)
        DrawButtonGlyph(b.m_Ui, "glyph28", SDL_GAMEPAD_BUTTON_SOUTH, U(720) - 7, U(flCy + 190), 1);  // what stops it
}

// The Bell's swirl (PF_TRICKEFFECT_CONFUSE_A): 2.2 screens high, turning 360 / 35 degrees a frame, 24 a second.
void DrawSwirl(const Battle &b)
{
    if (!b.m_Effect.m_Swirl.m_Panel.HasShown() || b.m_Effect.m_Swirl.m_Picture.m_Texture == 0)
        return;
    float v = b.m_Effect.m_Swirl.m_Panel.Opacity(b.m_flClock, SWIRL_FADE, SWIRL_FADE);
    if (v <= 0)
        return;
    constexpr float SIZE = 480 * SWIRL_HEIGHT;
    glPushMatrix();
    glTranslatef(320, 240, 0);
    glRotatef(static_cast<float>(static_cast<int>((b.m_flClock - b.m_Effect.m_Swirl.m_Panel.m_flShownAt) * FIRE_FPS) % 35) * (360.0f / 35), 0, 0, 1);
    DrawTexture(b.m_Effect.m_Swirl.m_Picture.m_Texture, -SIZE / 2, -SIZE / 2, SIZE, SIZE, 1, 1, {1, 1, 1, SWIRL_OPACITY * v});
    glPopMatrix();
}

// The discard's message: "Hand Size Limit Exceeded" in a 645 x 85 box over the middle.
void DrawDiscardMessage(const Battle &b)
{
    if (!b.m_Draw.m_bDiscarding || b.m_Draw.m_DiscardedAt || !HandShowing(b))
        return;
    float v = b.m_Cards.m_Hand.In(b.m_flClock, 0.2f);
    Hud(b, "bonus", 720 - 322.5f, 530 - 42.5f - 10, 645, 85, {1, 1, 1, v});
    if (const UiFont *pMain = FindFont(b.m_Ui, "main24"))
        DrawText(*pMain, Text(b.m_Ui, "SYS_05BTN_ING_080"), U(720), U(530 - 10 + 8), Align::CENTRE, {1, 1, 1, v});
}

// WB_MainGame_SuggestFamRule: WB_CommonDialogue's "Rule Change" panel (a rule: its name on the pink strip, its text in red; a pair:
// the partner's panel 244 above, ShowSuggestPartnerDialog), where the Challenge Bonus is.
void DrawRuleItem(const Battle &b, int iId, const std::vector<std::string> &lines, float flTop, float v)
{
    const rules::Item *pItem = rules::Find(iId);
    if (pItem == nullptr)
        return;
    float flLeft = 720 - 492;
    Colour c = {1, 1, 1, v};
    Hud(b, "bonus", flLeft, flTop, 984, 234, c);
    if (const UiFont *pSmall = FindFont(b.m_Ui, "main22"))
        DrawText(*pSmall, Text(b.m_Ui, "SYS_05BTN_ING_040"), U(720), U(flTop + 30), Align::CENTRE, {0.8f, 0.8f, 0.8f, v});
    Hud(b, "bonusobi", 720 - 285, flTop + 38, 570, 38, c);
    if (const UiFont *pH22 = FindFont(b.m_Ui, "heading22"))
        DrawText(*pH22, Text(b.m_Ui, pItem->m_pszName), U(720), std::round(U(flTop + 57) + (pH22->m_flAscent - pH22->m_flDescent) / 2 - 1), Align::CENTRE, {0, 0, 0, v});
    if (const UiFont *pMain = FindFont(b.m_Ui, "main22")) {
        // The text's lines (wrapped in ShowSuggestion); (1, 0, 0.102) linear is #FF005A.
        float flStep = 28, y = flTop + 140 - flStep * static_cast<float>(lines.size() - 1) / 2;
        for (const std::string &line : lines) {
            DrawText(*pMain, line, U(720), U(y), Align::CENTRE, {1, 0, 0.353f, v});
            y += flStep;
        }
    }
}

void DrawRulePanel(const Battle &b)
{
    if (b.m_Phase != Phase::RULE || !b.m_Rule.m_Panel.HasShown())
        return;
    float v = b.m_Rule.m_Panel.Opacity(b.m_flClock, 0.2f, 0.25f);
    if (v <= 0)
        return;
    float flTop = 690 + (b.m_Rule.m_Panel.Leaving() ? 0 : 50 * (1 - Smooth(v)));
    DrawRuleItem(b, b.m_Rule.m_Suggestion.m_iRule, b.m_Rule.m_aPanelLines[0], flTop, v);
    help::DrawMark(b.m_Ui, 720 - 492 + 930, flTop + 44, 102, true, v);
    if (b.m_Rule.m_Suggestion.m_iPartner != rules::NONE)
        DrawRuleItem(b, b.m_Rule.m_Suggestion.m_iPartner, b.m_Rule.m_aPanelLines[1], flTop - 244, v);
}

// WB_MainGame_CurrentFamRule at the left (anchor top left, 50 / 187, render scale 0.5): "Femme's Deception" over the pink strip
// with the rule's name; In 0.1 s from the left, Out 0.25 s, with the round banner's turn (PlayDrinkToBoard / SelectGlassPlayer).
void DrawRuleBar(const Battle &b)
{
    if (!b.m_M.m_Rule.Any())
        return;
    float flIn = b.m_Banner.In(b.m_flClock, 0.1f);
    float flOut = b.m_Banner.Out(b.m_flClock, 0.25f);
    if (!b.m_Banner.HasShown() || flOut >= 1)
        return;
    float flDx = -400 * (1 - flIn) - 500 * std::min(1.0f, flOut / 0.8f), a = 1 - flOut;
    Pinned pinned(Side::LEFT);
    float flLeft = 50 + flDx, flTop = 223;
    Hud(b, "obiwhite", flLeft, flTop, 500, 34.5f, {1, 0, 0.353f, a});
    if (Choosing(b))
        help::DrawMark(b.m_Ui, flLeft + 418, flTop + 16, 64, false, a);
    if (const UiFont *pHeading = FindFont(b.m_Ui, "heading"))
        DrawText(*pHeading, Text(b.m_Ui, "SYS_05BTN_ING_060"), U(flLeft + 250), U(flTop - 6), Align::CENTRE, {0.91f, 0.91f, 0.91f, a});
    if (const UiFont *pName = FindFont(b.m_Ui, "heading24")) {
        std::string text = Text(b.m_Ui, rules::Find(b.m_M.m_Rule.m_iRule)->m_pszName);
        if (b.m_M.m_Rule.m_iPartner != rules::NONE)
            text += " + " + Text(b.m_Ui, rules::Find(b.m_M.m_Rule.m_iPartner)->m_pszName);
        float flBaseline = U(flTop + 17.25f) + pName->m_flPixels * 0.3f;
        DrawText(*pName, text, U(flLeft + 250), std::round(flBaseline), Align::CENTRE, {0, 0, 0, a});
    }
}

// CS_Battle_FamRule_CutIn: the flipbook of her rule's category (PF_FAM_TRICK_TYPE-*, 42 frames at 24 a second, sprites centred on a
// 1280 x 720 canvas that fills the 1920 x 1080 screen [where the PC places it was not found]).
void DrawCutIn(const Battle &b)
{
    if (b.m_Phase != Phase::RULE || !b.m_Rule.m_CutInAt || b.m_Rule.m_CutInDrawings.empty() || b.m_flClock < *b.m_Rule.m_CutInAt)
        return;
    const Clip &clip = FindClip(b.m_Rule.m_CutInClip.c_str());
    if (const EventPicture *pPicture = ClipPicture(clip, b.m_Rule.m_CutInDrawings, nullptr, b.m_flClock - *b.m_Rule.m_CutInAt, {})) {
        EventPicture drawing = *pPicture;  // (the box is the clip's)
        drawing.m_iX = clip.boxX;
        drawing.m_iY = clip.boxY;
        drawing.m_iW = clip.boxW;
        drawing.m_iH = clip.boxH;
        DrawClipPicture(drawing, 720);
    }
}

// WB_MainGame_HandCheckButton / StatusCheckButton at the right edge: over the hands' choice 523 down, over the cards 17 above the middle, over
// the glasses 615 down. X presses it (the PC's is clicked, or reached with the stick). On 4:3 the scoreboard is there: at the left edge, under the coins.
void DrawViewButton(const Battle &b)
{
    float flIn = b.m_View.m_Button.In(b.m_flClock, 0.3f);
    float flOut = b.m_View.m_Button.Out(b.m_flClock, 0.15f);
    if (!b.m_View.m_Button.HasShown() || flOut >= 1 || b.m_View.m_Open != View::NONE)
        return;
    Pinned pinned(Side::RIGHT);
    const bool bCards = b.m_Phase == Phase::TRICK, bHands = b.m_Phase == Phase::BOTTLES || b.m_Phase == Phase::LOCKED;
    const bool bLeft = !IsWidescreen() && (bCards || bHands);
    const float flAway = 500 * std::max(1 - Smooth(flIn), Smooth(flOut));
    const float x = bLeft ? -40 - flAway : 1440 + (bCards ? -40 : 80) - 440 + flAway, y = (bLeft ? 565 : bCards || bHands ? 523 : 615) - 43.0f;
    DrawImage(b.m_Ui, "T_StatusCheckButton_Fill", U(x), U(y), U(440), U(86), {0, 0, 0, 0.55f});
    DrawImage(b.m_Ui, "title03_Button_Normal_", U(x), U(y), U(440), U(86), {1, 1, 1, 1});
    const UiFont *pFont = FindFont(b.m_Ui, "main24plain"), *pGlyphs = FindFont(b.m_Ui, "glyph28");
    if (pFont == nullptr || pGlyphs == nullptr)
        return;
    const std::string &label = Text(b.m_Ui, bHands ? "SYS_05BTN_ING_091" : "SYS_05BTN_ING_090");
    float w = MeasureText(*pFont, label), flMiddle = U(y + 41);
    DrawText(*pFont, label, U(x + 215), std::round(flMiddle + HalfHeight(*pFont)), Align::CENTRE, {1, 1, 1, 1});
    DrawButtonGlyph(b.m_Ui, "glyph28", SDL_GAMEPAD_BUTTON_WEST, std::round(U(x + 215) - w / 2) - 22, std::round(flMiddle + HalfHeight(*pGlyphs)), 1);
}

// The open view's Back button, at the bottom right as both screens have it.
void DrawViewBack(const Battle &b)
{
    Pinned pinned(Side::RIGHT);
    float v = std::clamp((b.m_flClock - b.m_View.m_flOpenedAt) / 0.2f, 0.0f, 1.0f);
    float x = 1440 - 120 - 310, y = 1080 - 60 - 56;
    DrawImage(b.m_Ui, "title03_Button_Hovered_", U(x), U(y), U(310), U(56), {1, 1, 1, v});
    if (const UiFont *pFont = FindFont(b.m_Ui, "main24plain"))
        DrawText(*pFont, Text(b.m_Ui, "SYS_05BTN_MNU_014"), U(x + 155), std::round(U(y + 27) + HalfHeight(*pFont)), Align::CENTRE, {1, 1, 1, v});
    if (const UiFont *pGlyphs = FindFont(b.m_Ui, "glyph28"))
        DrawText(*pGlyphs, "⇒", U(x + 262), std::round(U(y + 27) + HalfHeight(*pGlyphs)), Align::LEFT, {0.15f, 0.15f, 0.15f, v});  // (dark, as the PC's)
}

void DrawBattleUi(const Battle &b)

{
    Begin2D();
    DrawVignette(Vignette(b));
    if (b.m_View.m_Open != View::NONE) {  // a view has the screen to itself
        if (b.m_View.m_Open == View::HAND) {
            DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.6f * std::clamp((b.m_flClock - b.m_View.m_flOpenedAt) / 0.2f, 0.0f, 1.0f)});
            DrawTrickHand(b);
            DrawTrickInfo(b);
        }
        DrawViewBack(b);
        help::Draw(b.m_Ui);
        End2D();
        return;
    }
    if (b.m_Camera.m_flTipLook > 0.35f) {  // the tutorial's look at the bottles: they have the screen to themselves
        help::Draw(b.m_Ui);
        End2D();
        return;
    }
    DrawPlayerHand(b);
    DrawResults(b);
    // The game adds WB_Choise (the hands) over WB_MainGame_DrinkDeckBonus (ZOrder 10000 over 0); at 16:9 they hardly meet,
    // but on 4:3 the hands come in over the panel's text: there the panel goes between the hands and their labels.
    DrawHands(b, false);
    DrawBonus(b);
    DrawHands(b, true);
    DrawCoins(b);
    DrawOverkillBonus(b);
    DrawBanner(b);
    DrawRuleBar(b);
    DrawRulePanel(b);
    DrawPlate(b);
    DrawDrawnCards(b);
    DrawTrickHand(b);
    DrawTrickInfo(b);
    DrawTrickUse(b);
    DrawBuffs(b);
    DrawCoin(b);
    DrawDiscardMessage(b);
    DrawViewButton(b);
    if (BattleMenuAllowed(b) && b.m_View.m_flMenuAllowedFor >= MENU_BUTTON_AFTER)
        DrawMenuButton(b.m_Ui);
    DrawCutIn(b);
    DrawSwirl(b);
    if (!FilmPlaying(b))
        DrawLine(b);
    if (b.m_Fragment.m_bPanelOpen)
        story::DrawItemPanel(b.m_Ui, b.m_Fragment.m_Picture.m_Texture, "SYS_00KEY_03");
    float flFade = Fade(b);
    if (flFade > 0)
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, flFade});
    if (FilmPlaying(b)) {
        // Pukey Kiss leads to the board: its clip fades out over black, not over the toast it began in.
        if (b.m_Kiss.m_Step == KissStep::ON && b.m_flClock - *b.m_Film.m_StartedAt > b.m_Film.m_pCard->m_flSeconds / 2)
            DrawRectangle(0, 0, 640, 480, {0, 0, 0, 1});
        skill::Draw(b.m_Film.m_Clip, b.m_flClock - *b.m_Film.m_StartedAt, b.m_Film.m_pCard->m_flSeconds);
    }
    if (float flBlack = FilmBlack(b); flBlack > 0)
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, flBlack});
    if (FilmPlaying(b))
        DrawLine(b);  // Pukey Kiss's lines are over its film
    help::Draw(b.m_Ui);
    End2D();
}
