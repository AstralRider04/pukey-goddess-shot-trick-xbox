// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/search.hpp"
#include "maths.hpp"

#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>

#include "system/audio.hpp"
#include "game/faces_data.hpp"
#include "menus/help.hpp"
#include "game/lose.hpp"
#include "game/match.hpp"
#include "game/mouth.hpp"
#include "graphics/outline_data.hpp"
#include "menus/settings.hpp"
#include "menus/soul_result.hpp"
#include "game/souls.hpp"
#include "game/story.hpp"
#include "game/walker.hpp"
#include "menus/intro.hpp"

// glTF metres: x = UE X, y = UE Z, z = UE Y (centimetres / 100). Seated, the camera is the stool's (STOOL_EYE, facing
// her) moved by the script's @SetCameraOffset {X forward, Y right, Z up}: CS_Serach_ConfirmFinishSearch's {90, -60, 10}
// for talking to her.
const float SEAT_EYE[3] = {-0.60f, 1.9615f, -0.90f};
const float STOOL_EYE[3] = {0.0f, 1.86f, 0.0f};
// CS_EVENT_000_01's: {100, -55, 25} for the face close-up while she talks; back to none ({0, 0, 0} over 0.2 s) for the
// toast.
const float SWALLOW_EYE[3] = {0.0f, 1.70f, -0.32f};  // @SetCameraOffset {X=32, Y=0, Z=-16}
const float EVENT_SEAT_EYE[3] = {-0.55f, 2.11f, -1.0f};
constexpr float TOAST_CAMERA_BACK = 0.2f;

namespace {

constexpr int LINES = 10;  // BAR_F_NEXTBATTLE_PHASE000_000 to _090
// What the stool's choices do (search.stool.chosen): the match, on exploring, One Drink, One Chat (until it is used this visit); in the challenge the
// rounds ahead for coins and Change the Mood with its five.
constexpr int TO_MATCH = 0, TO_EXPLORE = 1, TO_DRINK = 2, SKIP_5 = 3, SKIP_10 = 4, CHANGE_MOOD = 5, MOOD_1 = 6;
constexpr int MAX_CHOICES = 6;
constexpr float TALK_BLACK = 0.2f, TALK_FADE_IN = 0.5f, TALK_FADE_OUT = 0.3f, LOSE_DOOR_FADE = 0.5f;

// CS_Serach_ConfirmFinishSearch and CS_Search_FamTalk_Normal's timings.
constexpr float SIT_FADE_OUT = 0.2f, SIT_BLACK = 0.2f, SIT_FADE_IN = 0.5f;
constexpr float LINE_FADE = 0.2f;          // WB_MainGame_DialogueText's FadeIn (12000 ticks at 60000 a second)
constexpr float CHALLENGE_FADE = 0.3f;     // Challenge Femme: @FadeOut 0.3
constexpr float LEAVE_FADE = 0.2f, STAND_BLACK = 0.2f, STAND_FADE_IN = 0.2f;  // Continue Exploring
constexpr float BELT_SECONDS = 2.25f, BELT_FADE = 0.25f;  // WB_MessageBlackBelt's Start: in 0.25 s, held to 2.0 s, out 0.25 s
constexpr float PRESSED_SECONDS = 0.12f;
// DA_Soul_Special_Silver01: AppearCondition AllowedGameLevels [1] and RequiredLevelWinCount 3, bGuaranteedWhenAvailable,
// FixedSpotCandidates [WallMirror], no RequiredCoin, AcquireEffect GrantKeyItems Silver, AcquireScript CS_Search_GetKey_Silver.
constexpr int SILVER_KIND = souls::SILVER, GOLD_KIND = souls::GOLD, SILVER_SPOT = 4, SILVER_WINS = 3;  // (spot 4 is the WallMirror's)
// CS_Search_GetKey_Silver's timeline from its @FadeOut (the 3D only goes black; the clip and the item's image are over it):
// @FadeOut 0.35 (waits), the camera pitched to -60, @Wait 0.65, KeyPuke (t 1.0), @Wait 0.25, @PlayFullscreenMovie
// T_PLAYER_BLOODVOMIT_A chroma keyed (t 1.25; its first frame shows about 0.25 s later, the comment's 0.2 to 0.3), @Wait 1.2,
// @FadeIn 0.5 (t 2.45: the clip is all black then, the bar comes back under its keyed-out parts), @Wait 0.9, KeyReveal with
// the item's image (fade 0.7, t 3.85), @WaitNext; @WhiteOut 0.35 in black, clip and image gone, ResetCamera, @Wait 0.6, me006,
// @HideWhiteOut 0.3 over WB_ItemGet. The clip is kept on its last frame (KeepOnEnd) until the black.
constexpr float KEY_FADE_OUT = 0.35f, KEY_PUKE_AT = 1.0f, KEY_CLIP_AT = 1.5f, KEY_FADE_IN_AT = 2.45f, KEY_FADE_IN = 0.5f;
constexpr float KEY_IMAGE_FADE = 0.7f, KEY_BLACK = 0.35f, KEY_BLACK_HOLD = 0.6f, ITEM_BLACK_OUT = 0.3f;
constexpr float KEY_REVEAL_AT = KEY_FADE_IN_AT + KEY_FADE_IN + 0.9f;
// The clip's drawings by frame (24 a second): {first frame, drawing}; -1 nothing (green), -2 all black. tools/make_event.py
// packs "vomit0" to "vomit9" from the frames 2, 3, 5, 8, 28, 32, 36, 41, 46, 50.
constexpr int VOMIT_CHANGES[][2] = {{0, -1}, {2, 0}, {3, 1}, {5, 2}, {8, 3}, {14, -2}, {28, 4}, {32, 5}, {36, 6}, {41, 7}, {46, 8}, {50, 9}};
constexpr int VOMIT_FRAMES = 69;
constexpr float KEY_PITCH = -1.0472f;  // -60 degrees
// CS_EVENT_030_00's talk: its lines (EVE_030_000 to _040), the two choices (_045 "cheers again", _055 "had enough") and her answers (_050, _060).
constexpr const char *KEY_TALK_LINES[5] = {"EVE_030_000", "EVE_030_010", "EVE_030_020", "EVE_030_030", "EVE_030_040"};
constexpr const char *KEY_CHOICE_KEYS[2] = {"EVE_030_045", "EVE_030_055"};
constexpr float KEY_TALK_OUT = 0.3f, ADVANCE_FADE = 1.0f;  // the fade to the seat (@FadeOut), and CS_EVENT_040_00's @FadeOut 1 with the BGM

// The interact trace (DT_TargetPreset_Interact: a 5 cm sphere, 1 m along the view, from 11 cm under the eye).
constexpr float TRACE_LENGTH = 1.0f, TRACE_RADIUS = 0.05f, TRACE_DROP = 0.11f;

// The interactables, from LV_Sandbox_MainGame_InteractObject: each one's interact box (the Box component, as a world
// box in glTF metres) and the prop that glows (its OutlineActor's mesh, as the box round its draws in the cooked bar).
// The trace (DT_TargetPreset_Interact) takes the nearest box it meets.
enum class Tint : uint8_t { FOCUS, GRAY, MIRROR, NONE };
struct Spot {
    SpotKind m_Kind;
    float m_aLow[3], m_aHigh[3];          // the interact box
    float m_aGlowLow[3], m_aGlowHigh[3];  // the glowing prop's draws lie inside this
    Tint m_Tint;
};
const Spot SPOTS[SPOT_COUNT] = {
    // Reward_1, DA_InteractPoint_Stool: SM_Counterchair01.
    {SpotKind::STOOL, {-0.25f, 1.21f, -2.60f}, {0.39f, 1.85f, -1.18f}, {-0.20f, 0.0f, -1.0f}, {0.20f, 0.81f, -0.60f}, Tint::FOCUS},
    // Reward_5, DA_InteractPoint_BookPile: the pile on the side table (Focus_Glow_Gray).
    {SpotKind::BOOKS, {2.68f, 1.47f, -1.49f}, {3.42f, 2.11f, -0.75f}, {2.83f, 1.35f, -1.75f}, {3.43f, 1.70f, -1.09f}, Tint::GRAY},
    // The soul spots: the levels' SoulSpotCandidates (BCS_GameLevelDataAsset's constructor; no DA_GameLevel changes them) are
    // the left and right painting, the gramophone and the armour. GramophoneBox, CounterShelf and FamWallet never get one.
    // Gramophone (Reward_2), GramophoneBox (Reward_4, the chest under it), WallMirror (Reward_6, Glow_Mirror),
    // PaintingRight (Reward_7, SM_Picture08), PaintingLeft (Reward_8, SM_Picture01), Armor (Reward_9, SM_GothicKnight01),
    // CounterShelf (Reward_11, the bottle picture behind the bar), FamWallet (Reward_12, no prop of its own).
    {SpotKind::SOUL, {-3.45f, 1.52f, -1.62f}, {-2.22f, 2.48f, -0.39f}, {-3.19f, 1.52f, -1.72f}, {-2.60f, 2.33f, -1.10f}, Tint::FOCUS},
    {SpotKind::UNUSED, {-3.42f, -0.01f, -1.65f}, {-2.24f, 1.11f, -0.34f}, {-3.31f, 0.0f, -1.59f}, {-2.65f, 0.25f, -1.13f}, Tint::FOCUS},
    {SpotKind::WALL_MIRROR, {-0.40f, 1.98f, 0.88f}, {0.24f, 2.62f, 1.52f}, {-0.87f, 1.60f, 1.15f}, {0.71f, 3.59f, 1.23f}, Tint::MIRROR},
    {SpotKind::SOUL, {-3.08f, 1.60f, 1.04f}, {-2.12f, 2.72f, 2.32f}, {-3.13f, 1.80f, 1.15f}, {-2.12f, 2.66f, 1.23f}, Tint::FOCUS},
    {SpotKind::SOUL, {2.99f, 1.12f, 0.94f}, {3.95f, 2.16f, 1.82f}, {3.18f, 1.69f, 1.19f}, {3.78f, 2.09f, 1.21f}, Tint::FOCUS},
    {SpotKind::SOUL, {2.07f, 1.42f, -4.66f}, {3.42f, 2.38f, -3.31f}, {2.04f, -0.02f, -4.49f}, {2.84f, 2.21f, -3.65f}, Tint::FOCUS},
    {SpotKind::UNUSED, {-0.32f, 1.78f, -4.32f}, {0.32f, 2.42f, -3.68f}, {-0.32f, 1.56f, -4.20f}, {0.33f, 1.85f, -4.20f}, Tint::FOCUS},
    {SpotKind::UNUSED, {2.06f, 0.68f, -2.24f}, {2.94f, 1.32f, -1.36f}, {0, 0, 0}, {0, 0, 0}, Tint::NONE},
    // Reward_16, the back room's door (bInteractOnlyFromFront; no glow).
    {SpotKind::BACK_DOOR, {-2.70f, 0.27f, -3.48f}, {-1.76f, 2.07f, -2.49f}, {0, 0, 0}, {0, 0, 0}, Tint::NONE},
    // KeyItemSpot00 (CS_Search_KeyItem_Silver's table; the box at UE (-96.7, -128.6, 128.3), no outline): the first key item, once owned.
    {SpotKind::KEY_TABLE, {-1.19f, 1.23f, -1.44f}, {-0.89f, 1.83f, -1.14f}, {0, 0, 0}, {0, 0, 0}, Tint::NONE},
    // LV_Sandbox_SearchMode_Toilet's (the same world: UE x, z, y in metres): ToiletMirror (Reward_14, yaw 30, a 48 x 64 x 64 box 8 behind its root,
    // bCanInteractWhenLose), ToiletPainting (Reward_21, yaw -150) and the bar's BarPainting (Reward_20, yaw 60, beside the armour).
    // They outline SM_Mirror01, SM_Picture05 (StaticMeshActor_14) and SM_Picture05 (StaticMeshActor_12).
    {SpotKind::MIRROR, {-15.37f, -4.57f, -6.62f}, {-14.63f, -3.93f, -5.83f}, {-14.96f, -4.57f, -6.33f}, {-14.75f, -3.97f, -5.98f}, Tint::FOCUS},
    {SpotKind::PAINTING_TOILET, {-13.50f, -4.32f, -6.62f}, {-12.74f, -3.77f, -5.63f}, {-13.10f, -4.26f, -6.24f}, {-12.87f, -3.98f, -5.85f}, Tint::FOCUS},
    {SpotKind::PAINTING_BAR, {2.77f, 1.75f, -5.43f}, {4.35f, 2.56f, -3.78f}, {2.96f, 1.85f, -5.14f}, {3.84f, 2.51f, -4.62f}, Tint::FOCUS},
    // SpecialPoint00 (root UE (91.5, -136.4, 129.8), yaw 90): its box 15 x 15 x 30 cm at 24.66 cm up, the third key item.
    {SpotKind::FRAGMENT_TABLE, {0.76f, 1.24f, -1.51f}, {1.06f, 1.84f, -1.21f}, {0, 0, 0}, {0, 0, 0}, Tint::NONE},
    // KeyItemSpot01 (root UE (-80, -155, 142.8), the tall stand): the same box, the second key item.
    {SpotKind::GOLD_TABLE, {-0.95f, 1.38f, -1.70f}, {-0.65f, 1.98f, -1.40f}, {0, 0, 0}, {0, 0, 0}, Tint::NONE},
    // The back room: FamRoomDoorInside (Reward_17 at UE (-279, -331.6, 117), yaw -150, the back room door's box) and FamRoomPainting
    // (Reward_22 at (-763.3, -425.4, 189), yaw 30, a 48 x 52 x 39 box 16 behind its root), which outlines SM_Picture05 (StaticMeshActor_16).
    {SpotKind::ROOM_DOOR, {-3.26f, 0.27f, -3.81f}, {-2.32f, 2.07f, -2.82f}, {0, 0, 0}, {0, 0, 0}, Tint::NONE},
    {SpotKind::PAINTING_ROOM, {-8.45f, 1.50f, -5.02f}, {-7.10f, 2.28f, -3.64f}, {-8.35f, 1.45f, -5.00f}, {-7.45f, 2.35f, -3.83f}, Tint::FOCUS},
};
// The key items on their stands (KeyImagePivot and KeyImage of the three spots): where each one's foot is, and how far that is to the left of the
// pivot as seen; a 30.4 x 54 cm plane at 0.7, turned to the player about the upright, leaning 18 degrees to the right.
constexpr float STAND_FOOT[3][3] = {{-0.96683f, 1.3852f, -1.28591f}, {-0.80023f, 1.5306f, -1.55f}, {0.91483f, 1.403f, -1.364f}};
constexpr float STAND_LEFT[3] = {0.0067f, 0.0035f, 0.0128f}, KEY_PLANE_W = 0.30375f * 0.7f, KEY_PLANE_H = 0.54f * 0.7f, STAND_LEAN = 0.31416f;
constexpr int STOOL_SPOT = 0;

// The bar's rabbits (BP_InteractObject_Rabbit in LV_Sandbox_MainGame_InteractObject; the other areas' are
// not here): each one's InteractBox (its centre, half its size: 30 cm, or the class's 55 x 55 x 100) and its sprite's
// SpriteColor (sRGB). The sprite (S_Rabbit_Temp: GUI_Item_340pxSQ_StuffedAnimal at 6.87 pixels a unit, 49.5 cm) and the
// puff of smoke (PF_RabbitSmoke_Temp: six 384-pixel drawings at 4 a unit, 96 cm, 12 a second) sit on the box's centre.
struct RabbitSpot {
    float m_aCentre[3], m_aHalf[3], m_flTint;
};
enum RabbitId { BAR_TABLE, BOX, FAM_ROOM_SIDE, UNDER_FAM_TABLE, TREASURE_BOX, ARMOR_STOOL, RABBIT_COUNT };
const RabbitSpot RABBITS[RABBIT_COUNT] = {
    {{-1.35f, 1.46f, -1.28f}, {0.30f, 0.30f, 0.30f}, 0xE8 / 255.0f},  // RabbitBarTable
    {{-2.98f, 0.45f, -1.36f}, {0.55f, 1.00f, 0.55f}, 0x95 / 255.0f},  // RabbitBox, by the chest
    {{-2.50f, 0.26f, -2.45f}, {0.55f, 1.00f, 0.55f}, 0x95 / 255.0f},  // RabbitFamRoomSide
    {{1.20f, 0.26f, -2.15f}, {0.55f, 1.00f, 0.55f}, 0x95 / 255.0f},   // RabbitUnderFamTable
    {{4.69f, 1.32f, -4.49f}, {0.30f, 0.30f, 0.30f}, 0x95 / 255.0f},   // RabbitTreasureBox
    {{3.48f, 1.03f, -4.18f}, {0.30f, 0.30f, 0.30f}, 0xAA / 255.0f},   // RabbitArmorStool
};
constexpr int RABBIT_SPOT = SPOT_COUNT;  // search.look.spot when the rabbit is looked at
constexpr int DOOR_SPOT = SPOT_COUNT + 1;  // ... and DoorToBar
constexpr float RABBIT_SIZE = 3.40f / 6.8686867f, SMOKE_SIZE = 3.84f / 4.0f, SMOKE_FPS = 12;
// UBCS_MainGameRuleDataAsset's defaults (its constructor; DA_MainGameRule keeps them): the RabbitRules this port has
// (the one of the search after a loss, the back room's chair and the box under the counter from level 3), and the coin rabbits.
//  "最初（ダレカのメモ）": RabbitArmorStool, Memo000, Chance 1, ForbiddenIDs Memo000, bRequiresFamWin.
//  "バーのなか": RabbitBarTable, Box, FamRoomSide, UnderFamTable, TreasureBox; Memo010 to 090 and 110; Chance 0.5;
//  RequiredIDs Memo000.
//  CoinRabbitSpots BarTable, FamRoomSide, UnderFamTable, TreasureBox; CoinRabbitChance 0.5. (RabbitAppearChance 0.3 is
//  there too; how the native draw uses it is not read: it is left out.)
constexpr int BAR_RABBITS[] = {BAR_TABLE, BOX, FAM_ROOM_SIDE, UNDER_FAM_TABLE, TREASURE_BOX};
constexpr int COIN_RABBITS[] = {BAR_TABLE, FAM_ROOM_SIDE, UNDER_FAM_TABLE, TREASURE_BOX};
constexpr int BAR_MEMOS[] = {12, 3, 10, 6, 9, 15, 4, 7, 1, 16};  // DA_Tips' places of Memo010, 020, ..., 090, 110
constexpr float RULE_CHANCE = 0.5f, COIN_RABBIT_CHANCE = 0.5f;
constexpr int RABBIT_COINS = 50;
// CS_Search_Rabbit: @PlaySE TrickCardVanish, PlayVanish, @Wait 0.7; ShowCoinPanel, @Wait 0.4; @AddCoin 50, @Wait 1.0;
// HideCoinPanel; with a note, @ShowBlackBelt, @Wait 2.0, @PlaySE Memo_Open, @ShowRabbitMemo.
constexpr float RABBIT_PANEL_AT = 0.7f, RABBIT_COIN_AT = 1.1f, RABBIT_HIDE_AT = 2.1f, RABBIT_MEMO_AT = RABBIT_HIDE_AT + 2.0f;
// WB_Coin: In 0.65 s (slid 500 units in from the left over 0.25 to 0.55 s, faded in over 0.25 to 0.35 s), End the
// same backwards at twice the speed; the count a step every 0.02 s, ceil(change / 25) a step; ShowChangeValue 1 s.
constexpr float COIN_IN = 0.65f, COIN_TICK = 0.02f;

// The approach messages (BCS_ApproachMessageActor, WB_ApproachMessage): standing in the trigger (90 x 90 x 120 cm half
// sizes, OverlapOnlyPawn) shows the text. BP_Event000_DoorMessage at the entrance (some of its lines are for level 3),
// BP_ApproachMessage by DoorToBar.
struct Approach {
    float m_aCentre[2];
    const char *m_pszKey;
};
const Approach APPROACHES[] = {
    {{6.90f, -1.15f}, "SYS_BAR_DOOR"},
    {{-3.95f, 0.22f}, "SYS_BAR_TOILET_DOOR"},
};
constexpr float APPROACH_HALF = 0.90f, WALKER_RADIUS = 0.30f, APPROACH_FADE = 0.25f;
constexpr int SOULS_PER_VISIT = 3;  // SoulDropCount (the same constructor)
constexpr float PROMPT_IN = 0.15f, PROMPT_OUT = 0.25f;  // WB_InteractInputButton's FadeIn / FadeOut
constexpr float NOTES_FADE = 0.2f;  // the notes' list in and out (not read: about the PC's)

// Femme behind the bar (BP_LookPlayerCamera in LV_Sandbox_SearchMode_Fam): 1.11 x 2.156 m, its middle at UE
// (0,-244,106.8), turned to the camera about the vertical.
constexpr float STAND_CENTRE[3] = {0.0f, 1.068f, -2.44f}, STAND_WIDTH = 1.11f, STAND_HEIGHT = 2.156f;
// The movie plane she talks on while you sit (BP_BT0000's PlaneMovie): 2.816 x 1.584 m about UE (0,-200,170.1),
// facing the seat.
constexpr float TALK_CENTRE[3] = {0.0f, 1.701f, -2.0f}, TALK_WIDTH = 2.816f, TALK_HEIGHT = 1.584f;

struct LookLine {
    float m_aOrigin[3], m_aDirection[3];
};
LookLine LineOfLook(const float flEye[3], float flYaw, float flPitch)
{
    return {{flEye[0], flEye[1] - TRACE_DROP, flEye[2]}, {-std::sin(flYaw) * std::cos(flPitch), std::sin(flPitch), -std::cos(flYaw) * std::cos(flPitch)}};
}

// How far along the trace it meets the box (-1: it does not).
float TraceDistance(const float flEye[3], float flYaw, float flPitch, const float flLo[3], const float flHi[3])
{
    const auto [origin, direction] = LineOfLook(flEye, flYaw, flPitch);
    float flEnter = 0, flLeave = TRACE_LENGTH;
    for (int iAxis = 0; iAxis < 3; iAxis++) {
        float a = flLo[iAxis] - TRACE_RADIUS, b = flHi[iAxis] + TRACE_RADIUS;
        if (std::fabs(direction[iAxis]) < 1e-6f) {
            if (origin[iAxis] < a || origin[iAxis] > b)
                return -1;
            continue;
        }
        float flT0 = (a - origin[iAxis]) / direction[iAxis], flT1 = (b - origin[iAxis]) / direction[iAxis];
        if (flT0 > flT1)
            std::swap(flT0, flT1);
        flEnter = std::max(flEnter, flT0);
        flLeave = std::min(flLeave, flT1);
        if (flEnter > flLeave)
            return -1;
    }
    return flEnter;
}

// Each key item stands on its own stand while it is owned.
bool OnStand(const Search &search, int i) { return i == 0 ? search.m_bHasKey : i == 1 ? search.m_bHasGold : search.m_bHasFragment; }

// Whether the spot can be looked at now: the first event's scene has only the stool (OnStartSearchMode's SetCanInteract
// false on the rest), a soul spot only with a soul in it.
bool InToilet(SpotKind kind) { return kind == SpotKind::MIRROR || kind == SpotKind::PAINTING_TOILET; }
bool InRoom(SpotKind kind) { return kind == SpotKind::ROOM_DOOR || kind == SpotKind::PAINTING_ROOM; }
// Each area's spots only in that area.
bool IsHere(const Search &search, SpotKind kind) { return InToilet(kind) == search.m_bRestroom && InRoom(kind) == search.m_bInRoom; }
bool IsSoulSpot(SpotKind kind) { return kind == SpotKind::SOUL || kind == SpotKind::WALL_MIRROR || kind == SpotKind::MIRROR; }

bool SpotOpen(const Search &search, int i)
{
    if (search.m_FirstEvent.m_bRunning)
        return i == STOOL_SPOT;
    if (SPOTS[i].m_Kind == SpotKind::UNUSED)
        return false;
    if (!IsHere(search, SPOTS[i].m_Kind))
        return false;
    if (SPOTS[i].m_Kind == SpotKind::FRAGMENT_TABLE)
        return search.m_bHasFragment;
    if (SPOTS[i].m_Kind == SpotKind::KEY_TABLE)
        return search.m_bHasKey;
    if (SPOTS[i].m_Kind == SpotKind::GOLD_TABLE)
        return search.m_bHasGold;
    // RefreshPaintingDisplays: each painting of the series shows once the one before it was seen.
    if (SPOTS[i].m_Kind == SpotKind::PAINTING_TOILET)
        return (search.m_u8Paintings & 1) != 0;
    if (SPOTS[i].m_Kind == SpotKind::PAINTING_BAR)
        return (search.m_u8Paintings & 2) != 0;
    return !IsSoulSpot(SPOTS[i].m_Kind) || search.m_aSpotSouls[i].m_bThere;
}

const char *SpotPrompt(int i)
{
    if (i == DOOR_SPOT)
        return "SYS_05BTN_INT_010";  // "Back to the Bar" (InteractActionText of DoorToBar)
    return i < SPOT_COUNT && SPOTS[i].m_Kind == SpotKind::STOOL ? "SYS_BAR_FEMME" : "SYS_05BTN_INT_000";
}

bool RabbitOut(const Search &search) { return search.m_Rabbit.m_Spot && !search.m_Rabbit.m_bFound && !search.m_FirstEvent.m_bRunning; }

// The back room's door stands at an angle, and the player starts inside the upright box round it: traced with the room turned until the door lies straight.
float RoomDoorDistance(const float flEye[3], float flYaw, float flPitch)
{
    constexpr float TURN = -1.0472f, CENTRE[2] = {-2.79f, -3.315f}, LOW[3] = {-0.387f, 0.27f, -0.319f}, HIGH[3] = {0.387f, 2.07f, 0.319f};
    const float flDx = flEye[0] - CENTRE[0], flDz = flEye[2] - CENTRE[1], c = std::cos(TURN), s = std::sin(TURN);
    const float aTurned[3] = {flDx * c + flDz * s, flEye[1], flDz * c - flDx * s};
    return TraceDistance(aTurned, flYaw + TURN, flPitch, LOW, HIGH);
}

// A box the trace met, and how far along.
struct Meeting {
    int m_iSpot;
    float m_flDistance;
    float m_aLow[3], m_aHigh[3];
};

// BCS_TargetingFilterTask_Occluded: a box does not count with something between the trace's start and the point where its surface was met,
// unless the trace began inside it.
bool InSight(Walker &walker, const float flEye[3], float flYaw, float flPitch, const Meeting &meeting)
{
    const LookLine look = LineOfLook(flEye, flYaw, flPitch);
    float aMet[3];
    for (int iAxis = 0; iAxis < 3; iAxis++)
        aMet[iAxis] = std::clamp(look.m_aOrigin[iAxis] + look.m_aDirection[iAxis] * meeting.m_flDistance, meeting.m_aLow[iAxis], meeting.m_aHigh[iAxis]);
    return meeting.m_flDistance == 0 || walker.Clear(look.m_aOrigin, aMet);
}

// The trace each frame (GA_SearchMode_Player_SearchInteractObject): the nearest open spot it meets. A new one starts its
// focus (SearchFocus) and the prompt's text; the old one fades out of its glow.
void Target(Search &search, Walker &walker, const float flEye[3], float flYaw, float flPitch, bool bCan)
{
    std::optional<Meeting> nearest;
    auto consider = [&](int iSpot, float flDistance, const float flLow[3], const float flHigh[3]) {
        if (flDistance >= 0 && (!nearest || flDistance < nearest->m_flDistance))
            nearest = Meeting{iSpot, flDistance, {flLow[0], flLow[1], flLow[2]}, {flHigh[0], flHigh[1], flHigh[2]}};
    };
    if (search.m_bRestroom && bCan)
        consider(DOOR_SPOT, TraceDistance(flEye, flYaw, flPitch, lose::DOOR_LOW, lose::DOOR_HIGH), lose::DOOR_LOW, lose::DOOR_HIGH);  // the search after a loss has its door, its mirror and its painting (the rest of the spots are the bar's)
    for (int i = 0; bCan && i < SPOT_COUNT; i++) {
        if (!SpotOpen(search, i))
            continue;
        float d = SPOTS[i].m_Kind == SpotKind::ROOM_DOOR ? RoomDoorDistance(flEye, flYaw, flPitch) : TraceDistance(flEye, flYaw, flPitch, SPOTS[i].m_aLow, SPOTS[i].m_aHigh);
        consider(i, d, SPOTS[i].m_aLow, SPOTS[i].m_aHigh);
    }
    if (bCan && !search.m_bRestroom && !search.m_bInRoom && RabbitOut(search)) {
        const RabbitSpot &r = RABBITS[*search.m_Rabbit.m_Spot];
        float aLow[3], aHigh[3];
        for (int iAxis = 0; iAxis < 3; iAxis++)
            aLow[iAxis] = r.m_aCentre[iAxis] - r.m_aHalf[iAxis], aHigh[iAxis] = r.m_aCentre[iAxis] + r.m_aHalf[iAxis];
        consider(RABBIT_SPOT, TraceDistance(flEye, flYaw, flPitch, aLow, aHigh), aLow, aHigh);
    }
    std::optional<int> best;
    if (nearest && InSight(walker, flEye, flYaw, flPitch, *nearest))
        best = nearest->m_iSpot;
    if (best != search.m_Look.m_Spot) {
        if (search.m_Look.m_Spot) {
            search.m_Look.m_LastSpot = search.m_Look.m_Spot;
            search.m_Look.m_flLeftAt = search.m_flClock;
        }
        if (best) {
            search.m_Look.m_flFocusedAt = search.m_flClock;
            search.m_Look.m_pszPromptKey = *best < SPOT_COUNT && SPOTS[*best].m_Kind == SpotKind::STOOL && search.m_bFamInRoom ? "SYS_BAR_NOFEMME" : SpotPrompt(*best);  // bFamInRoom
            if (!search.m_FirstEvent.m_bRunning)
                audio::PlaySound("SearchFocus");
        }
        search.m_Look.m_Spot = best;
    }
    search.m_Look.m_bAtStool = best == STOOL_SPOT;
}

// What is looked at; UNUSED for nothing, the rabbit and DoorToBar.
SpotKind KindLookedAt(const Search &search) { return search.m_Look.m_Spot && *search.m_Look.m_Spot < SPOT_COUNT ? SPOTS[*search.m_Look.m_Spot].m_Kind : SpotKind::UNUSED; }

// BAR_F_NEXTBATTLE_PHASE000_0N0 (N 0 to 9); with the first key item at level 1 the stool's talk is CS_EVENT_040_00's EVE_040_000.
constexpr int MOOD_LINE = 102;  // Change the Mood: "Sure?", then the five
constexpr int KEY_LINE = 100, GOLD_LINE = 101;  // CS_EVENT_040_00's EVE_040_000, CS_EVENT_070_00's EVE_060_000
std::string LineKey(int iLine)
{
    if (iLine == KEY_LINE)
        return "EVE_040_000";
    if (iLine == GOLD_LINE)
        return "EVE_060_000";
    if (iLine == MOOD_LINE)
        return "BATTLE_B-CANCEL_PHASE000_010";
    char szKey[40];
    std::snprintf(szKey, sizeof szKey, "BAR_F_NEXTBATTLE_PHASE000_%03d", iLine * 10);
    return szKey;
}

const std::string &LineText(const Search &search)
{
    static const std::string s_None;
    return search.m_pUi != nullptr ? Text(*search.m_pUi, LineKey(search.m_Stool.m_iLine).c_str()) : s_None;
}

void Go(Search &search, SearchState state)
{
    if (search.m_State == SearchState::EXPLORE && search.m_Spoken.m_pszKey != nullptr) {  // her greeting goes as something else begins
        audio::StopSound(search.m_Spoken.m_pszKey);
        search.m_Spoken.m_pszKey = nullptr;
    }
    search.m_State = state;
    search.m_flSeconds = 0;
}

// The choices in their order, top to bottom; returns how many.
int ListChoices(const Search &search, int *piList)
{
    int iCount = 0;
    if (search.m_Stool.m_iLine == MOOD_LINE) {
        for (int i = 0; i < 5; i++)
            piList[iCount++] = MOOD_1 + i;
        return iCount;
    }
    bool bChallenge = search.m_iLevel == match::CHALLENGE;
    piList[iCount++] = TO_MATCH;
    for (int i = 0; i < 2 && bChallenge; i++)
        if (match::CanSkip(match::ROUND_SKIPS[i], search.m_iRound, search.m_iCoins))
            piList[iCount++] = SKIP_5 + i;
    piList[iCount++] = TO_EXPLORE;
    if (!search.m_bBarDrinkUsed)
        piList[iCount++] = TO_DRINK;
    if (bChallenge)
        piList[iCount++] = CHANGE_MOOD;
    return iCount;
}

int ChoiceCount(const Search &search)
{
    int aList[MAX_CHOICES];
    return ListChoices(search, aList);
}

const char *ChoiceKey(const Search &search, int iChoice)
{
    static const char *const KEYS[] = {"SYS_05BTN_CHO_000", "SYS_05BTN_CHO_010", "SYS_05BTN_CHO_020", "SYS_DIALOGUE_99inHELL_CHOICE02",
                                       "SYS_DIALOGUE_99inHELL_CHOICE03", "SYS_05BTN_CHO_99", "SYS_05BTN_CHO_99_LEVEL1", "SYS_05BTN_CHO_99_LEVEL2",
                                       "SYS_05BTN_CHO_99_LEVEL3", "SYS_05BTN_CHO_99_LEVEL4", "SYS_05BTN_CHO_99_LEVEL5"};
    return iChoice == TO_MATCH && search.m_iLevel == match::CHALLENGE ? "SYS_DIALOGUE_99inHELL_CHOICE01" : KEYS[iChoice];
}

// CS_Search_DoorToBar's lines for the lives left after the loss: none 021_020 to 040, one 022_020 and 030, two or more 023_030 to 050.
int ReturnLines(const Search &search) { return search.m_Talk.m_LivesLeft == 1 ? 2 : 3; }

std::string TalkKey(const Search &search)
{
    char szKey[40];
    if (search.m_Talk.m_LivesLeft) {
        int iGroup = search.m_Talk.m_LivesLeft == 0 ? 21 : search.m_Talk.m_LivesLeft == 1 ? 22 : 23;
        int iFirst = search.m_Talk.m_LivesLeft >= 2 ? 3 : 2;  // _020 (or _030 for EVE_023) is the first of its lines
        std::snprintf(szKey, sizeof szKey, "EVE_0%d_%03d", iGroup, (iFirst + search.m_Talk.m_iLine) * 10);
        return szKey;
    }
    std::snprintf(szKey, sizeof szKey, "%s_%03d_%03d", search.m_Talk.m_pszSet, search.m_Talk.m_iNumber, search.m_Talk.m_iLine * 10);
    return szKey;
}

// The first event's timings (CS_EVENT_000_00 and _01).
constexpr float ARRIVE_FADE = 0.3f, WAVE_AT = 0.5f, WAVE_SECONDS = 2.0f, WALK_AFTER = 1.0f;
constexpr float EVENT_SIT_OUT = 0.5f, EVENT_SIT_BLACK = 0.3f, EVENT_SIT_IN = 0.5f;
// From the toast's line (EVE_000_050, Auto) on: the drink's sound, the music down over 2 s, the fade (CS_Comic_Enter).
constexpr float TOAST_DRINK = 2.12f, TOAST_MUSIC_DOWN = 4.12f, TOAST_FADE_AT = 4.12f, TOAST_FADE = 0.3f;
constexpr float TOAST_BLACK = 1.0f;  // CS_Comic_Enter: @FadeOut 0.3, @Dialogue "", @Wait 1.0, then @StartComic
const char *const EVENT_SEATED_LINES[3] = {"EVE_000_030", "EVE_000_040", "EVE_000_050"};
// The toast's timeline from its line (each @Wait after it): Femme's cheers at once, the player's cheers 0.1 s in;
// Femme's drink at 1.8 s, the player's at 1.9 s; the drunk effect with the drinking sound, at level 3 0.3 s later.
constexpr float TOAST_PLAYER_CHEER = 0.1f, TOAST_FAM_DRINK = 1.8f, TOAST_PLAYER_DRINK = 1.9f, TOAST_DRUNK_FULL = 2.42f;
// Where Femme's clips change drawing, in frames of 24 a second (tools/make_event.py packs those drawings).
constexpr int FAM_CHEER_CHANGES[] = {0, 3, 6, 9, 11, 13, 16};
constexpr int FAM_DRINK_CHANGES[] = {0, 2, 5, 8, 12, 15, 18, 21, 24};

bool Toasting(const Search &search)
{
    return search.m_State == SearchState::EVENT_SEAT && search.m_FirstEvent.m_bToasting;
}

// The drawing of a clip of the given changes at seconds in (its last held once it is done).
template <size_t N> int ClipDrawing(const int (&iChanges)[N], float flSeconds)
{
    int iFrame = static_cast<int>(flSeconds * 24), iDrawing = 0;
    for (size_t i = 0; i < N; i++)
        if (iFrame >= iChanges[i])
            iDrawing = static_cast<int>(i);
    return iDrawing;
}

void SayEventLine(Search &search, const char *pszKey)
{
    FaceFor(search, pszKey);
    if (search.m_Spoken.m_pszKey != nullptr)
        audio::StopSound(search.m_Spoken.m_pszKey);
    search.m_Spoken = {.m_pszKey = pszKey, .m_flStartedAt = search.m_flSeconds, .m_flTyped = 1};  // the first character at once
    if (pszKey != nullptr)
        audio::PlaySound(pszKey);
}

int EventLineLength(const Search &search)
{
    return search.m_pUi != nullptr && search.m_Spoken.m_pszKey != nullptr ? CountCharacters(Text(*search.m_pUi, search.m_Spoken.m_pszKey)) : 0;
}

// The black over the screen in each state (0 clear, 1 black).
float FadeAmount(const Search &search)
{
    float t = search.m_flSeconds;
    switch (search.m_State) {
    case SearchState::SITTING:
        if (t < SIT_FADE_OUT)
            return Smooth(t / SIT_FADE_OUT);
        if (t < SIT_FADE_OUT + SIT_BLACK)
            return 1;
        return 1 - Smooth((t - SIT_FADE_OUT - SIT_BLACK) / SIT_FADE_IN);
    case SearchState::LEAVING: {
        float flFade = search.m_Stool.m_iChosen != TO_EXPLORE ? CHALLENGE_FADE : LEAVE_FADE;  // the match's and the drink's @FadeOut 0.3
        return Smooth((t - PRESSED_SECONDS) / flFade);
    }
    case SearchState::BAR_DRINK:
        return 1;
    case SearchState::LOSE_DOOR:
        return Smooth(t / LOSE_DOOR_FADE);  // CS_Search_DoorToBar: @FadeOut 0.5
    case SearchState::BAR_TALK:
        if (search.m_Talk.m_LeavingAt)
            return Smooth((t - *search.m_Talk.m_LeavingAt) / TALK_FADE_OUT);
        return t < TALK_BLACK ? 1 : 1 - Smooth((t - TALK_BLACK) / TALK_FADE_IN);
    case SearchState::STANDING:
        return t < search.m_Standing.m_flBlackSeconds ? 1 : 1 - Smooth((t - search.m_Standing.m_flBlackSeconds) / search.m_Standing.m_flFadeSeconds);
    case SearchState::ARRIVING:
        return 1 - Smooth(t / ARRIVE_FADE);
    case SearchState::LINE:
        return search.m_Stool.m_bFadingIn ? 1 - Smooth(t / SIT_FADE_IN) : 0;
    case SearchState::EVENT_SEAT:
        if (!search.m_FirstEvent.m_bToasting) {
            if (search.m_FirstEvent.m_iSeatedLine == 0 && t < EVENT_SIT_OUT)
                return Smooth(t / EVENT_SIT_OUT);
            if (search.m_FirstEvent.m_iSeatedLine == 0 && t < EVENT_SIT_OUT + EVENT_SIT_BLACK)
                return 1;
            if (search.m_FirstEvent.m_iSeatedLine == 0)
                return 1 - Smooth((t - EVENT_SIT_OUT - EVENT_SIT_BLACK) / EVENT_SIT_IN);
            return 0;
        }
        return Smooth((t - TOAST_FADE_AT) / TOAST_FADE);
    case SearchState::TOAST_COMIC:
        return 1;
    case SearchState::KEY:
        if (search.m_Key.m_Step != KeyStep::VOMIT)
            return 0;
        if (t < KEY_FADE_OUT)
            return Smooth(t / KEY_FADE_OUT);
        return t < KEY_FADE_IN_AT ? 1 : 1 - Smooth((t - KEY_FADE_IN_AT) / KEY_FADE_IN);
    case SearchState::STORY:
        return story::Fade(search);
    case SearchState::KEY_TALK: {
        if (search.m_KeyTalk.m_Step == KeyTalk::Step::LEAVING)
            return Smooth((t - search.m_KeyTalk.m_flLeavingAt) / (search.m_KeyTalk.m_bIsChallenge ? ADVANCE_FADE : TALK_FADE_OUT));
        if (search.m_KeyTalk.m_bIsChallenge)
            return 0;
        if (t < KEY_TALK_OUT)
            return Smooth(t / KEY_TALK_OUT);
        return t < KEY_TALK_OUT + TALK_BLACK ? 1 : 1 - Smooth((t - KEY_TALK_OUT - TALK_BLACK) / TALK_FADE_IN);
    }
    default:
        return 0;
    }
}

bool Seated(const Search &search)
{
    switch (search.m_State) {
    case SearchState::SITTING:
        return search.m_flSeconds >= SIT_FADE_OUT;
    case SearchState::LINE:
    case SearchState::CHOICES:
    case SearchState::LEAVING:
    case SearchState::MATCH:
    case SearchState::TOAST_COMIC:
    case SearchState::BAR_DRINK:
    case SearchState::BAR_TALK:
        return true;
    case SearchState::KEY_TALK:
        return search.m_KeyTalk.m_bIsChallenge || search.m_flSeconds >= KEY_TALK_OUT;
    case SearchState::STORY:
        return search.m_Plot.m_bSeated;
    case SearchState::EVENT_SEAT:
        return search.m_FirstEvent.m_iSeatedLine > 0 || search.m_flSeconds >= EVENT_SIT_OUT;
    default:
        return false;
    }
}

} // namespace

// Femme's two bar pictures, one at a time: her talk loop while she talks to the seated player (not in a match or its
// comic, and not under the toast's own drawings), her standing picture while the player is on their feet.
bool BarWantsTalkLoop(const Search &search)
{
    if (!Seated(search))
        return false;
    switch (search.m_State) {
    case SearchState::MATCH:
    case SearchState::BAR_DRINK:
    case SearchState::TOAST_COMIC:
        return false;
    default:
        return !(Toasting(search) && search.m_Toast.m_bLoaded);
    }
}

bool BarWantsStanding(const Search &search)
{
    return !Seated(search) && !search.m_bFamInRoom;  // (@HideSubLevel LV_Sandbox_SearchMode_Fam while she is not in the bar)
}

float DrunkAmount(const Search &search)
{
    if (!Toasting(search))
        return 0;
    return std::clamp((search.m_flSeconds - TOAST_DRINK) / (TOAST_DRUNK_FULL - TOAST_DRINK), 0.0f, 1.0f);
}

void DrawDrunkLight(const Search &search)
{
    float flAmount = DrunkAmount(search);
    if (flAmount <= 0)
        return;
    // The colour times 1 + 0.27: the screen's colour added to itself, a 0.27 part.
    Begin2D();
    glEnable(GL_BLEND);
    glBlendFunc(GL_DST_COLOR, GL_ONE);
    DrawRectangle(0, 0, 640, 480, {0.27f * flAmount, 0.27f * flAmount, 0.27f * flAmount, 1});
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    End2D();
}

bool EventLighting(const Search &search)
{
    if (!search.m_FirstEvent.m_bRunning)
        return false;
    return search.m_State == SearchState::ARRIVING || search.m_State == SearchState::EXPLORE ||
           (search.m_State == SearchState::EVENT_SEAT && search.m_FirstEvent.m_iSeatedLine == 0 && search.m_flSeconds < EVENT_SIT_OUT);
}

void DrawEventShaft(const float *pflViewProjection, const float flEye[3])
{
    // UE: the engine's cone at (-2, -78, 210) scaled (1.04, 1.04, 4.2): 0.52 m round at the floor, its tip at the spot
    // 4.2 m up. M_EventLightShaft: unlit, additive, two-sided, opacity 0.24, faded at its silhouette (power 2.5), at
    // the floor (2.5) and sharply at the ceiling (33). The spot's colour FFE0C4.
    constexpr float CX = -0.02f, CZ = -0.78f, HEIGHT = 4.2f, RADIUS = 0.52f, OPACITY = 0.24f;
    constexpr int SIDES = 24, RINGS = 8;
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(pflViewProjection);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    auto vertex = [&](int iSide, int iRing) {
        float flAngle = static_cast<float>(iSide) / SIDES * static_cast<float>(2 * M_PI), flHeight = static_cast<float>(iRing) / RINGS;
        float flNx = std::cos(flAngle), flNz = std::sin(flAngle), r = RADIUS * (1 - flHeight);
        float x = CX + flNx * r, y = flHeight * HEIGHT, z = CZ + flNz * r;
        float flVx = flEye[0] - x, flVz = flEye[2] - z, flLength = std::sqrt(flVx * flVx + flVz * flVz);
        float flFacing = flLength > 1e-4f ? std::fabs(flNx * flVx + flNz * flVz) / flLength : 0;
        float flAlpha = OPACITY * std::pow(flFacing, 2.5f) * std::min(1.0f, flHeight * 2.5f) * std::min(1.0f, (1 - flHeight) * 33 / 4);
        glColor4f(1.0f, 0xE0 / 255.0f, 0xC4 / 255.0f, flAlpha);
        glVertex3f(x, y, z);
    };
    for (int iRing = 0; iRing < RINGS; iRing++) {
        glBegin(GL_QUAD_STRIP);
        for (int iSide = 0; iSide <= SIDES; iSide++) {
            vertex(iSide, iRing);
            vertex(iSide, iRing + 1);
        }
        glEnd();
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glColor4f(1, 1, 1, 1);
}

void StartArrival(Search &search)
{
    search.m_FirstEvent.m_bRunning = true;
    search.m_Spoken.m_pszKey = nullptr;
    search.m_FirstEvent.m_WaveSeconds.reset();
    search.m_FirstEvent.m_bMoveGuide = false;
    Go(search, SearchState::ARRIVING);
}

void StartBarTalk(Search &search, uint32_t u32Seed)
{
    search.m_bBarDrinkUsed = true;
    search.m_bHeadStart = true;
    // CS_Search_BarDrinkTalk: two lines each. Level 1 has 26, level 2 19, level 3 14 (one more once the note SYS_MEMO_010 is found; another is for
    // who had the first key item, as everyone there), level 4, and Femme as she is there, 12 (13 with the tip LustSoul), the challenge 27.
    static constexpr int HELL[27] = {0, 10, 20, 30, 40, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 99, 100, 101, 103};
    int iPick = static_cast<int>(u32Seed >> 4);
    if (match::TableLevel() == 4) {
        search.m_Talk.m_pszSet = "BAR_TALK_PHASE030";
        bool bLust = souls::Owned().m_bLustTip;
        search.m_Talk.m_iNumber = iPick % (bLust ? 13 : 12);
        search.m_Talk.m_iNumber = (search.m_Talk.m_iNumber >= 9 && !bLust ? search.m_Talk.m_iNumber + 1 : search.m_Talk.m_iNumber) * 10;
    } else if (search.m_iLevel == match::CHALLENGE) {
        search.m_Talk.m_pszSet = "BAR_TALK_CHALLENGE";
        search.m_Talk.m_iNumber = HELL[iPick % 27];
    } else if (search.m_iLevel == 3) {
        search.m_Talk.m_pszSet = "BAR_TALK_PHASE020";
        bool bMemo = search.m_aTipKnown[12];
        search.m_Talk.m_iNumber = iPick % (bMemo ? 15 : 14);
        search.m_Talk.m_iNumber = (search.m_Talk.m_iNumber == 13 && !bMemo ? 14 : search.m_Talk.m_iNumber) * 10;
    } else {
        search.m_Talk.m_pszSet = search.m_iLevel == 2 ? "BAR_TALK_PHASE010" : "BAR_TALK_PHASE000";
        search.m_Talk.m_iNumber = iPick % (search.m_iLevel == 2 ? 19 : 26) * 10;
    }
    search.m_Talk.m_iLine = 0;
    search.m_Talk.m_LeavingAt.reset();
    search.m_Spoken.m_pszKey = nullptr;
    Go(search, SearchState::BAR_TALK);
}

void StartRestroom(Search &search)
{
    // CS_Search_StartFromLose: the search begins as lost (main has loaded its area and plays LS_PukePlayer first).
    search.m_bRestroom = true;
    search.m_Look.m_Spot.reset();
    search.m_Look.m_flPromptShown = 0;
    search.m_Spoken.m_pszKey = nullptr;
    // DA_Soul_Unique_Ice01 to 03 (AppearOn Lose, guaranteed, FixedSpotCandidates ToiletMirror): the next one waits at the mirror.
    for (SpotSoul &soul : search.m_aSpotSouls)
        soul.m_bThere = false;
    if (int iCursed = souls::NextCursed(); iCursed != 0) {
        search.m_aSpotSouls[MIRROR_SPOT].m_bThere = true;
        search.m_aSpotSouls[MIRROR_SPOT].m_u8Kind = static_cast<uint8_t>(iCursed);
    }
    Go(search, SearchState::EXPLORE);
}

void StartReturnTalk(Search &search, int iLivesAfter)
{
    search.m_Talk.m_LivesLeft = std::clamp(iLivesAfter, 0, 3);
    search.m_bRestroom = false;
    search.m_aSpotSouls[MIRROR_SPOT].m_bThere = false;  // (that soul comes again after the next loss)
    search.m_Talk.m_iLine = 0;
    search.m_Talk.m_LeavingAt.reset();
    search.m_Spoken.m_pszKey = nullptr;
    audio::PlaySound("OpenBarDoor_Entrance");  // under the black, a second after the warp
    Go(search, SearchState::BAR_TALK);
}

void EndToastComic(Search &search)
{
    search.m_FirstEvent.m_bRunning = false;
    search.m_Spoken.m_pszKey = nullptr;
#ifdef BAR_DRINK_TEST
    // The test build of One Drink, One Chat: straight to it after the opening toast.
    Go(search, SearchState::BAR_DRINK);
    return;
#endif
    audio::StopMusic(1.0f);  // @StopBGM 1, then @StartMainGame
    audio::PlayMusic("bgm020-1", 0.0f, 1.0f);
    audio::SetMusicVolume(1.0f, 0.0f);
    Go(search, SearchState::MATCH);
}

// Femme's puked-up souls for this visit ("You sense the presence of souls Femme puked up."), as the PC draws them: the soul
// spots shuffled, the first SOULS_PER_VISIT of them filled, no soul twice.
void PlaceSouls(Search &search, uint32_t u32Seed)
{
    for (SpotSoul &soul : search.m_aSpotSouls)
        soul.m_bThere = false;
    uint32_t r = u32Seed * 2654435761u + ++search.m_u32SoulDraws * 40503u;
    int aSpots[SPOT_COUNT], iCount = 0;
    for (int i = 0; i < SPOT_COUNT; i++)
        if (SPOTS[i].m_Kind == SpotKind::SOUL)
            aSpots[iCount++] = i;
    for (int i = iCount - 1; i > 0; i--) {
        r = r * 1664525u + 1013904223u;
        std::swap(aSpots[i], aSpots[(r >> 16) % static_cast<uint32_t>(i + 1)]);
    }
    uint8_t aTaken[SOULS_PER_VISIT] = {};
    for (int iPlaced = 0; iPlaced < std::min(SOULS_PER_VISIT, iCount); iPlaced++) {
        int iId = souls::Draw(r, search.m_iLevel, aTaken, iPlaced);
        if (iId == 0)
            break;
        search.m_aSpotSouls[aSpots[iPlaced]].m_bThere = true;
        search.m_aSpotSouls[aSpots[iPlaced]].m_u8Kind = static_cast<uint8_t>(iId);
        aTaken[iPlaced] = static_cast<uint8_t>(iId);
    }
}

// A save from before the PC's spots were known may hold a soul where none belongs: it moves to a free soul spot.
void MoveStraySouls(Search &search)
{
    for (int i = 0; i < SPOT_COUNT; i++) {
        bool bStray = SPOTS[i].m_Kind == SpotKind::UNUSED || (SPOTS[i].m_Kind == SpotKind::WALL_MIRROR && souls::Get(search.m_aSpotSouls[i].m_u8Kind).m_Kind != souls::Kind::KEY);
        if (!search.m_aSpotSouls[i].m_bThere || !bStray)
            continue;
        search.m_aSpotSouls[i].m_bThere = false;
        for (int iTo = 0; iTo < SPOT_COUNT; iTo++)
            if (SPOTS[iTo].m_Kind == SpotKind::SOUL && !search.m_aSpotSouls[iTo].m_bThere) {
                search.m_aSpotSouls[iTo].m_bThere = true;
                search.m_aSpotSouls[iTo].m_u8Kind = search.m_aSpotSouls[i].m_u8Kind;
                break;
            }
    }
}

// This visit's rabbit (the rules above, in their order; after a win, as every visit here is): the first one on the armour's
// stool with someone's notes; then, half the time, one on one of the five spots with a note not found yet; otherwise,
// half the time, one with only coins.
void PlaceRabbit(Search &search, uint32_t u32Seed, std::optional<int> forceSpot, std::optional<int> forceNote)
{
    search.m_Rabbit.m_Spot.reset();
    search.m_Rabbit.m_Note.reset();
    search.m_Rabbit.m_bFound = false;
    uint32_t r = u32Seed * 2246822519u + ++search.m_Rabbit.m_u32Draws * 3266489917u;
    auto roll = [&r] {
        r = r * 1664525u + 1013904223u;
        return static_cast<float>(r >> 8) / 16777216.0f;
    };
    auto pick = [&r](int iCount) {
        r = r * 1664525u + 1013904223u;
        return static_cast<int>((r >> 16) % static_cast<uint32_t>(iCount));
    };
    if (forceSpot) {
        search.m_Rabbit.m_Spot = forceSpot;
        search.m_Rabbit.m_Note = forceNote;
        return;
    }
    if (search.m_iLevel != match::CHALLENGE && !search.m_aTipKnown[0]) {  // (no notes in the challenge)
        search.m_Rabbit.m_Spot = ARMOR_STOOL;
        search.m_Rabbit.m_Note = 0;
        return;
    }
    int aUnknown[std::size(BAR_MEMOS)], iCount = 0;
    for (int iTip : BAR_MEMOS)
        if (!search.m_aTipKnown[iTip])
            aUnknown[iCount++] = iTip;
    if (search.m_iLevel != match::CHALLENGE && iCount > 0 && roll() < RULE_CHANCE) {
        search.m_Rabbit.m_Spot = BAR_RABBITS[pick(static_cast<int>(std::size(BAR_RABBITS)))];
        search.m_Rabbit.m_Note = aUnknown[pick(iCount)];
        return;
    }
    if (roll() < COIN_RABBIT_CHANCE)
        search.m_Rabbit.m_Spot = COIN_RABBITS[pick(static_cast<int>(std::size(COIN_RABBITS)))];
}

bool FinalMatch(const Search &search)
{
    return search.m_iLevel == match::CHALLENGE ? search.m_iRound >= match::CHALLENGE_ROUNDS : search.m_iLevel >= 3 && search.m_iWins + 1 == 3;
}

void EndMatch(Search &search, bool bFirstWin)
{
    search.m_iWins++;
    PlaceSouls(search, static_cast<uint32_t>(SDL_GetTicks()));
    // DA_Soul_Special_Silver01: after the third win of level 1, guaranteed, until it is swallowed.
    if (search.m_iLevel == 1 && search.m_iWins >= SILVER_WINS && !search.m_bHasKey) {
        search.m_aSpotSouls[SILVER_SPOT].m_bThere = true;
        search.m_aSpotSouls[SILVER_SPOT].m_u8Kind = SILVER_KIND;
    }
    // DA_Soul_Special_Gold01: AllowedGameLevels [2], RequiredLevelWinCount 3, guaranteed, the same WallMirror.
    if (search.m_iLevel == 2 && search.m_iWins >= SILVER_WINS && !search.m_bHasGold) {
        search.m_aSpotSouls[SILVER_SPOT].m_bThere = true;
        search.m_aSpotSouls[SILVER_SPOT].m_u8Kind = GOLD_KIND;
    }
    PlaceRabbit(search, static_cast<uint32_t>(SDL_GetTicks()));
    // @StartSearchMode, @StopBGM 1, @Wait 1, @EnablePlayerControl, @FadeIn 1, @ShowBlackBelt, @Dialogue EVE_010_070 (Auto).
    search.m_bBarDrinkUsed = false;  // a new visit: One Drink, One Chat on offer again
    match::SetChallengeRound(search.m_iRound);
    const int iWonTable = match::TableLevel();
    match::ChallengeRoundWon();
    audio::SetMusicVolume(1.0f, 0.0f);
    audio::PlayMusic(story::SearchMusic(search.m_iLevel), 0.0f, 1.0f);  // the level's SearchBGM (DA_GameLevel_01 to _05)
    if (search.m_iRound < (search.m_iLevel == match::CHALLENGE ? match::CHALLENGE_ROUNDS : 3))
        search.m_iRound++;
    match::SetChallengeRound(search.m_iRound);
    // CS_EVENT_010_00 after the first win; CS_Battle_Win's greeting after the others, by the level of the round won (FamTableLevel).
    static const char *const GREETINGS[] = {"BAR_F_START010_PHASE000_000", "BAR_F_START010_PHASE000_010", "BAR_F_START010_PHASE000_020",
                                            "BAR_F_START010_PHASE000_040", "BAR_F_START010_PHASE000_060"};
    static const char *const GREETINGS_4[] = {"BAR_F_START010_PHASE000_030", "BAR_F_START010_PHASE000_040", "BAR_F_START010_PHASE000_050"};
    search.m_Belt = {.m_pszKey = "SYS_BAR_SEARCHSTART"};
    if (!search.m_bFamInRoom)  // (FamRetreatOnWin: no greeting)
        SayEventLine(search, bFirstWin ? "EVE_010_070" : iWonTable >= 4 ? GREETINGS_4[SDL_GetTicks() % 3] : GREETINGS[SDL_GetTicks() % 5]);
    search.m_Standing.m_flBlackSeconds = 1.0f;   // @StartSearchMode, @Wait 1, @EnablePlayerControl, @FadeIn 1
    search.m_Standing.m_flFadeSeconds = 1.0f;
    Go(search, SearchState::STANDING);
}

void ResumeSearch(Search &search, bool bInBar)
{
    match::SetChallengeRound(search.m_iRound);
    story::g_iMood = search.m_iMood;
    audio::SetMusicVolume(1.0f, 0.0f);
    if (!bInBar) {  // ELSE: @StartMainGame
        audio::PlayMusic(story::BattleMusic(search.m_iLevel, 0), 0.0f, 1.0f);
        Go(search, SearchState::MATCH);
        return;
    }
    audio::PlayMusic(story::SearchMusic(search.m_iLevel), 0.0f, 1.0f);
    search.m_Standing.m_flBlackSeconds = 1.0f;  // @ResumeSearchMode, @Wait 1, @FadeIn 1
    search.m_Standing.m_flFadeSeconds = 1.0f;
    Go(search, SearchState::STANDING);
}

// The souls (the DA_Soul_* of souls.cpp: RequiredCoin 50 each, the special ones free).
int OfferedKind(const Search &search) { return search.m_Offer.m_Spot ? search.m_aSpotSouls[*search.m_Offer.m_Spot].m_u8Kind : 0; }  // 0: none
int SoulCost(const Search &search) { return search.m_Offer.m_Spot ? souls::Get(OfferedKind(search)).m_u8Cost : 0; }
// Swallowing wants the coins, and a next-round soul a free place among the SoulCapacity.
bool CanSwallowSoul(const Search &search)
{
    return search.m_Offer.m_Spot && search.m_iCoins >= SoulCost(search) && souls::CanSwallow(OfferedKind(search));
}
// A special soul is on offer: it costs nothing and gives its key item.
bool KeyOffered(const Search &search)
{
    return OfferedKind(search) == SILVER_KIND || OfferedKind(search) == GOLD_KIND;
}
constexpr float GHOST_FADE = 0.5f;          // ShowSoulWithFade / HideSoulWithFade (not read: about the PC's)
constexpr float SOUL_HANDS_IN = 0.5f, SOUL_HANDS_READY = 0.5f, SOUL_HAND_RISE = 0.25f, SOUL_HANDS_OUT = 0.3f;
constexpr float SOUL_NO_DONE = 33 / 24.0f, SOUL_YES_DONE = 16 / 24.0f + 0.15f;  // the hands' "no" and "yes" played out
constexpr float SOUL_DRINKING_SE = 0.22f, SOUL_GAIN = SOUL_DRINKING_SE + 1.5f;  // from the drink's first drawing (its 35 play meanwhile)
constexpr float SOUL_END = SOUL_GAIN + 1.0f;  // Soul_Gain, then its result (soul_result.cpp)

std::string SoulKey(const Search &search, const char *pszPart)
{
    return std::string(souls::Get(std::max(OfferedKind(search), 1)).m_pszKey) + "_" + pszPart;
}

// The soul's prayer (T_PLAYER_PRAY_SOUL_A), and those before the two keys (CS_Search_GetKey_*), which go to black and stay so for a second.
struct Prayer {
    const char *m_pszFilm, *m_pszSound;
    float m_flSeconds, m_flBlackAt;
};
constexpr Prayer PRAYER = {"prayer", "Soul_Confess", 4.08f, 0}, CRIME = {"crime", "CRIME", 6.233f, 5.25f},
                 PUNISHMENT = {"punishment", "T_PRERENDER_PUNISHMENT", 6.467f, 5.4f};
const Prayer &PrayerOf(const Search &search) { return !KeyOffered(search) ? PRAYER : OfferedKind(search) == GOLD_KIND ? PUNISHMENT : CRIME; }
constexpr float PRAYER_BLACK = 0.65f, PRAYER_BLACK_HOLD = 1.0f, PRAYER_LINE_AT = PRAYER_BLACK_HOLD + 0.25f;

// The prayer over (or its film not there): the soul has become the drink, its last line begins.
void EndPrayer(Search &search)
{
    skill::Close(search.m_Offer.m_Prayer);
    search.m_Offer.m_GhostGoneAt = search.m_flSeconds;
    audio::PlaySound("TextType_SOUL");
}

void UpdateSoul(Search &search, const Presses &presses, float flSeconds)
{
    float t = search.m_flSeconds - search.m_Offer.m_flStepAt;
    if (search.m_Offer.m_PaidAt && search.m_flSeconds - *search.m_Offer.m_PaidAt >= 1.0f && search.m_CoinPanel.Open())
        search.m_CoinPanel.m_HiddenAt = search.m_flClock;  // HideDialogueForSearch's End, once the count is done
    const std::string line = search.m_pUi != nullptr ? Text(*search.m_pUi, SoulKey(search, search.m_Offer.m_Step == OfferStep::OFFER ? "010" : "020").c_str()) : "";
    int iLength = CountCharacters(line);
    search.m_Offer.m_flTyped = std::min(static_cast<float>(iLength), search.m_Offer.m_flTyped + flSeconds * settings::CharactersPerSecond());
    for (int iSide = 0; iSide < 2; iSide++) {
        bool bUp = search.m_Offer.m_TakenHand ? search.m_Offer.m_TakenHand == iSide : search.m_Offer.m_iFocusedHand == iSide;
        search.m_Offer.m_aRaised[iSide] = std::clamp(search.m_Offer.m_aRaised[iSide] + (bUp ? 1 : -1) * flSeconds / SOUL_HAND_RISE, 0.0f, 1.0f);
    }
    if (search.m_Offer.m_Step == OfferStep::OFFER) {
        if (!search.m_Offer.m_ChoiceShownAt) {
            // A shows the whole line, A again the description and the choices (the line stays).
            if (presses.m_bA && search.m_Offer.m_flTyped < static_cast<float>(iLength))
                search.m_Offer.m_flTyped = static_cast<float>(iLength);
            else if (presses.m_bA) {
                search.m_Offer.m_ChoiceShownAt = search.m_flSeconds;
                if (SoulCost(search) > 0) {
                    // WB_Coin's Start, right after WB_Choise is shown: the strip comes in with the count.
                    search.m_Offer.m_bShowsCoins = true;
                    search.m_CoinPanel.m_ShownAt = search.m_flClock;
                    search.m_CoinPanel.m_HiddenAt.reset();
                    search.m_CoinPanel.m_CountedAt.reset();
                    search.m_Offer.m_PaidAt.reset();
                }
            }
            return;
        }
        // SoulAura_Loop plays from the choice's coming up until a soul is turned down or swallowed (it is not looped by the sound
        // pool: played again when it has ended; its ends are silent).
        static float s_flAuraStarted = -10;
        if (search.m_Offer.m_TakenHand != DONT_SWALLOW && search.m_flClock - s_flAuraStarted > 0.5f && !audio::SoundPlaying("SoulAura_Loop")) {
            audio::PlaySound("SoulAura_Loop");
            s_flAuraStarted = search.m_flClock;
        }
        if (!search.m_Offer.m_TakenHand) {
            if (search.m_flSeconds - *search.m_Offer.m_ChoiceShownAt < SOUL_HANDS_READY)
                return;
            if ((presses.m_bLeft || presses.m_bRight) && search.m_Offer.m_iFocusedHand != (presses.m_bRight ? SWALLOW : DONT_SWALLOW)) {
                search.m_Offer.m_iFocusedHand = presses.m_bRight ? SWALLOW : DONT_SWALLOW;
                audio::PlaySound("FocusHand");
            }
            if (presses.m_bA && !(search.m_Offer.m_iFocusedHand == SWALLOW && !CanSwallowSoul(search))) {  // Swallow wants its coins and a place
                search.m_Offer.m_TakenHand = search.m_Offer.m_iFocusedHand;
                search.m_Offer.m_flTakenAt = search.m_flSeconds;
                audio::PlaySound("ClickHand");
                if (search.m_Offer.m_TakenHand == DONT_SWALLOW)
                    audio::StopSound("SoulAura_Loop");  // OnReject: the aura's sound out
            }
            return;
        }
        float flSince = search.m_flSeconds - search.m_Offer.m_flTakenAt;
        const float flClickAt = search.m_Offer.m_TakenHand == DONT_SWALLOW ? 0.25f : 0.3f;  // WB_Choise: the finger's "no" or the "yes" after ClickHand
        if (flSince >= flClickAt && flSince - flSeconds < flClickAt)
            audio::PlaySound(search.m_Offer.m_TakenHand == DONT_SWALLOW ? "ClickLeftHand2" : "ClickRightHand2");
        if (search.m_Offer.m_TakenHand == DONT_SWALLOW) {
            // Don't swallow: the soul hidden with its fade, the aura's sound out; the soul stays in its spot.
            if (!search.m_Offer.m_GhostGoneAt && flSince >= SOUL_NO_DONE) {
                search.m_Offer.m_GhostGoneAt = search.m_flSeconds;
                audio::StopSound("TextType_SOUL");
                if (search.m_Offer.m_bShowsCoins)
                    search.m_CoinPanel.m_HiddenAt = search.m_flClock;  // WB_Coin's End a moment after the reject
            }
            if (search.m_Offer.m_GhostGoneAt && search.m_flSeconds - *search.m_Offer.m_GhostGoneAt >= std::max(GHOST_FADE, SOUL_HANDS_OUT)) {
                search.m_Offer.m_bPicturesWanted = false;
                search.m_Offer.m_Spot.reset();
                Go(search, SearchState::EXPLORE);
            }
        } else if (flSince < SOUL_YES_DONE) {
            skill::Prepare(search.m_Offer.m_Prayer, PrayerOf(search).m_pszFilm);  // ahead, a step a frame
        } else {
            // Swallow: the coins paid; CS_Search_AcquireSoul: the panel away, Soul_Confess and the prayer's film to its end; then
            // the soul hidden, the drinking hand up and the soul's last line.
            if (SoulCost(search) > 0) {  // WB_Coin counts the price down ("-50")
                search.m_CoinPanel.m_iFrom = search.m_iCoins;
                search.m_iCoins -= SoulCost(search);
                search.m_CoinPanel.m_iTo = search.m_iCoins;
                search.m_CoinPanel.m_CountedAt = search.m_flClock;
                search.m_Offer.m_PaidAt = search.m_flSeconds;
            }
            audio::StopSound("SoulAura_Loop");  // HideDialogueForSearch's FadeOut
            if (SoulCost(search) > 0)
                audio::PlaySound("LoseCoins");
            if (KeyOffered(search)) {
                search.m_Key.m_bIsGold = OfferedKind(search) == GOLD_KIND;  // GrantKeyItems Silver / Gold (and the soul's PassiveEffect, in souls.cpp)
                (search.m_Key.m_bIsGold ? search.m_bHasGold : search.m_bHasKey) = true;
            }
            souls::Swallow(OfferedKind(search));
            search.m_aSpotSouls[*search.m_Offer.m_Spot].m_bThere = false;
            audio::StopSound("TextType_SOUL");
            audio::PlaySound(PrayerOf(search).m_pszSound);
            search.m_Offer.m_bPraying = skill::Ready(search.m_Offer.m_Prayer);
            search.m_Offer.m_flPrayerAt = search.m_flSeconds;
            if (search.m_Offer.m_bPraying)
                skill::Start(search.m_Offer.m_Prayer);
            else
                EndPrayer(search);
            search.m_Offer.m_Step = OfferStep::LAST_LINE;
            search.m_Offer.m_flStepAt = search.m_flSeconds;
            search.m_Offer.m_flTyped = 0;
        }
        return;
    }
    if (search.m_Offer.m_bPraying) {
        bool bSkip = (presses.m_bA || presses.m_bB) && search.m_flSeconds - search.m_Offer.m_flPrayerAt > 0.3f;  // A or B skips it
        if (bSkip)
            audio::StopSound(PrayerOf(search).m_pszSound);
        if (skill::Advance(search.m_Offer.m_Prayer) || bSkip) {
            search.m_Offer.m_bPraying = false;
            EndPrayer(search);
        }
        search.m_Offer.m_flStepAt = search.m_flSeconds;
        search.m_Offer.m_flTyped = 0;
        return;
    }
    if (search.m_Offer.m_Step == OfferStep::LAST_LINE && KeyOffered(search) && t < PRAYER_LINE_AT) {
        search.m_Offer.m_flTyped = 0;
        return;
    }
    if (search.m_Offer.m_Step == OfferStep::LAST_LINE) {
        // @AcceptDialogue: A shows the whole line, A again drinks.
        if (presses.m_bA && search.m_Offer.m_flTyped < static_cast<float>(iLength)) {
            search.m_Offer.m_flTyped = static_cast<float>(iLength);
        } else if (presses.m_bA && t > 0.3f) {
            search.m_Offer.m_Step = OfferStep::DRINK;
            search.m_Offer.m_flStepAt = search.m_flSeconds;
        }
        return;
    }
    if (search.m_Offer.m_Step == OfferStep::RESULT) {
        // @ShowSoulResult: the result screen, until it is closed.
        if (soulresult::Update(flSeconds, presses.m_bA, presses.m_bB, presses.m_bLeft, presses.m_bRight, presses.m_bUp, presses.m_bDown)) {
            search.m_Offer.m_Spot.reset();
            Go(search, SearchState::EXPLORE);
        }
        return;
    }
    // The drink (@PlayPlayerAnim does not wait): Drinking 0.22 s into it, Soul_Gain 1.5 s after that.
    if (t >= SOUL_DRINKING_SE && t - flSeconds < SOUL_DRINKING_SE)
        audio::PlaySound("Drinking");
    if (t >= SOUL_GAIN && t - flSeconds < SOUL_GAIN && !KeyOffered(search))
        audio::PlaySound("Soul_Gain");
    if (KeyOffered(search) && t >= SOUL_GAIN) {
        // The drink done, the script goes on (CS_Search_GetKey_Silver's @FadeOut).
        search.m_Offer.m_bPicturesWanted = false;
        search.m_Offer.m_Spot.reset();
        search.m_Key.m_Step = KeyStep::VOMIT;
        search.m_Key.m_ViewBefore.reset();
        search.m_Key.m_bFromTable = false;
        Go(search, SearchState::KEY);
        return;
    }
    if (t >= SOUL_GAIN && soulresult::Begin(OfferedKind(search))) {
        search.m_Offer.m_bPicturesWanted = false;  // its pictures are given back before the result's are read
        search.m_Offer.m_Step = OfferStep::RESULT;
        return;
    }
    if (t >= SOUL_END) {  // a soul without a result screen
        search.m_Offer.m_bPicturesWanted = false;
        search.m_Offer.m_Spot.reset();
        Go(search, SearchState::EXPLORE);
    }
}

// The coin count shown now: it moves a step each COIN_TICK, ceil(change / 25) a step.
int CoinShown(const Search &search)
{
    if (!search.m_CoinPanel.m_CountedAt)
        return search.m_iCoins;
    int iChange = search.m_CoinPanel.m_iTo - search.m_CoinPanel.m_iFrom, iStep = std::max(1, (std::abs(iChange) + 24) / 25);
    int iTicks = static_cast<int>((search.m_flClock - *search.m_CoinPanel.m_CountedAt) / COIN_TICK);
    int iMoved = std::min(std::abs(iChange), std::max(0, iTicks) * iStep);
    return search.m_CoinPanel.m_iFrom + (iChange < 0 ? -iMoved : iMoved);
}

// CS_Search_Rabbit, from A on the rabbit (BP_InteractObject_Rabbit's InteractSound CheckButton, no search spent).
void UpdateRabbit(Search &search, const Presses &presses)
{
    float t = search.m_flSeconds - search.m_Rabbit.m_flFoundAt, flBefore = t - search.m_flFrameSeconds;
    auto at = [&](float flWhen) { return t >= flWhen && flBefore < flWhen; };
    if (at(RABBIT_PANEL_AT))
        search.m_CoinPanel.m_ShownAt = search.m_flClock;  // ShowCoinPanel: WB_Coin's Start
    if (at(RABBIT_COIN_AT)) {
        // @AddCoin 50: WB_Coin counts up with GainCoins once, "+50" coming up over it.
        search.m_CoinPanel.m_iFrom = search.m_iCoins;
        search.m_iCoins = std::min(999, search.m_iCoins + RABBIT_COINS);
        search.m_CoinPanel.m_iTo = search.m_iCoins;
        search.m_CoinPanel.m_CountedAt = search.m_flClock;
        audio::PlaySound("GainCoins");
    }
    if (at(RABBIT_HIDE_AT)) {
        search.m_CoinPanel.m_HiddenAt = search.m_flClock;  // HideCoinPanel
        if (search.m_Rabbit.m_Note) {
            search.m_Belt = {.m_pszKey = "SYS_BAR_DISCOVERYUSAGI"};
            search.m_Notes.m_bPicturesWanted = true;  // the note's board, read under the belt
        }
    }
    if (!search.m_Rabbit.m_Note) {
        if (t >= RABBIT_HIDE_AT)
            Go(search, SearchState::EXPLORE);
        return;
    }
    if (at(RABBIT_MEMO_AT)) {
        audio::PlaySound("Memo_Open");
        search.m_Rabbit.m_NoteOpenedAt = search.m_flSeconds;
    }
    if (search.m_Rabbit.m_NoteClosingAt) {
        if (search.m_flSeconds - *search.m_Rabbit.m_NoteClosingAt >= NOTES_FADE) {
            // MarkRabbitMemoAcquired: the note is in the book pile's list from now on.
            search.m_aTipKnown[*search.m_Rabbit.m_Note] = true;
            search.m_Notes.m_bPicturesWanted = false;
            search.m_Rabbit.m_NoteOpenedAt.reset();
            search.m_Rabbit.m_NoteClosingAt.reset();
            Go(search, SearchState::EXPLORE);
        }
    } else if (search.m_Rabbit.m_NoteOpenedAt && search.m_flSeconds - *search.m_Rabbit.m_NoteOpenedAt >= NOTES_FADE && (presses.m_bA || presses.m_bB)) {
        audio::PlaySound(presses.m_bA ? "ClickButton" : "CancelSelected");
        search.m_Rabbit.m_NoteClosingAt = search.m_flSeconds;
    }
}

// The approach messages: the trigger the player stands in (a pawn's capsule overlapping the box), its text up while in.
void UpdateApproach(Search &search, const float flEye[3])
{
    std::optional<int> in;
    bool bWalking = search.m_State == SearchState::EXPLORE || search.m_State == SearchState::ARRIVING;
    for (int i = 0; bWalking && i < static_cast<int>(std::size(APPROACHES)); i++) {
        const Approach &a = APPROACHES[i];
        if (std::fabs(flEye[0] - a.m_aCentre[0]) < APPROACH_HALF + WALKER_RADIUS && std::fabs(flEye[2] - a.m_aCentre[1]) < APPROACH_HALF + WALKER_RADIUS)
            in = i;
    }
    if (in == search.m_Approach.m_StandingIn)
        return;
    if (search.m_Approach.m_StandingIn)
        search.m_Approach.m_flLeftAt = search.m_flClock;
    if (in) {
        search.m_Approach.m_flShownAt = search.m_flClock;
        search.m_Approach.m_Shown = in;
    }
    search.m_Approach.m_StandingIn = in;
}

// CS_Search_GetKey_Silver after the drink (see KEY_FADE_OUT's timeline), and WB_ItemGet; the table's key goes straight to the panel.
static void UpdateKey(Search &search, const Presses &presses, float flSeconds, float &flYaw, float &flPitch)
{
    float t = search.m_flSeconds;
    auto at = [&](float flWhen) { return t >= flWhen && t - flSeconds < flWhen; };
    if (search.m_Key.m_Step == KeyStep::VOMIT) {
        if (!search.m_Key.m_ViewBefore)
            search.m_Key.m_ViewBefore = {.m_flYaw = flYaw, .m_flPitch = flPitch};
        if (t >= KEY_FADE_OUT)
            flPitch = KEY_PITCH;  // the camera pitched down for the vomit
        if (at(KEY_PUKE_AT))
            audio::PlaySound("KeyPuke");
        if (at(KEY_REVEAL_AT))
            audio::PlaySound("KeyReveal");
        if (t >= KEY_REVEAL_AT + KEY_IMAGE_FADE && presses.m_bA) {  // @WaitNext
            search.m_Key.m_Step = KeyStep::TO_BLACK;
            search.m_Key.m_flStepAt = t;
        }
        return;
    }
    if (search.m_Key.m_Step == KeyStep::TO_BLACK) {
        float flT1 = t - search.m_Key.m_flStepAt;
        if (flT1 >= KEY_BLACK) {
            // The black done: the camera reset behind it, then after 0.6 s the jingle (me006) with the BGM at 0.3 and the item panel.
            flPitch = search.m_Key.m_ViewBefore->m_flPitch;
            flYaw = search.m_Key.m_ViewBefore->m_flYaw;
        } else {
            flPitch = KEY_PITCH;
        }
        if (flT1 >= KEY_BLACK + KEY_BLACK_HOLD) {
            audio::SetMusicVolume(0.3f, 0.3f);
            audio::PlaySound("me006");
            search.m_Key.m_Step = KeyStep::ITEM_PANEL;
            search.m_Key.m_flStepAt = t;
        }
        return;
    }
    if (presses.m_bA && t - search.m_Key.m_flStepAt > 0.3f) {
        audio::PlaySound("ClickButton");
        audio::SetMusicVolume(1.0f, 0.5f);
        if (search.m_Key.m_bFromTable) {
            Go(search, SearchState::EXPLORE);
        } else if (search.m_Key.m_bIsGold) {
            story::Begin(search, story::Scene::GOLD_KEY);  // @RunScript CS_EVENT_050_00
        } else {
            // @RunScript CS_EVENT_030_00.
            search.m_KeyTalk = {};
            Go(search, SearchState::KEY_TALK);
        }
    }
}

// CS_EVENT_030_00 (the fade, the stool, her lines, the two choices, her answer, the fade back), and the stool's challenge with the
// key (CS_EVENT_040_00: EVE_040_010, @FadeOut 1 with the BGM, @StartMainGame, which is level 2).
static void UpdateKeyTalk(Search &search, const Presses &presses, float flSeconds, bool &bStandUp)
{
    using Step = KeyTalk::Step;
    KeyTalk &talk = search.m_KeyTalk;
    float t = search.m_flSeconds, flBase = talk.m_bIsChallenge ? 0 : KEY_TALK_OUT;
    if (talk.m_Step == Step::LEAVING) {
        if (t >= talk.m_flLeavingAt + (talk.m_bIsChallenge ? ADVANCE_FADE : TALK_FADE_OUT)) {
            search.m_Spoken.m_pszKey = nullptr;
            if (talk.m_bIsChallenge) {
                story::StartLevel(search, 2);  // LevelAdvanced: CS_EVENT_040_01's lines, then the match
            } else {
                bStandUp = true;  // @FadeOut, back on the stool, standing
                search.m_Standing.m_flBlackSeconds = TALK_BLACK;
                search.m_Standing.m_flFadeSeconds = TALK_FADE_IN;
                Go(search, SearchState::STANDING);
            }
        }
        return;
    }
    if (talk.m_Step == Step::SITTING) {
        if (t >= flBase && t - flSeconds < flBase)
            audio::PlaySound("SitDown");
        if (t >= flBase + TALK_BLACK) {
            talk.m_Step = Step::LINES;
            SayEventLine(search, KEY_TALK_LINES[talk.m_iLine]);
        }
        return;
    }
    if (talk.m_Step == Step::CHOICE) {  // WB_ChoiseSimple: "Let's say cheers again!" / "I've had enough."
        if (presses.m_bUp || presses.m_bDown) {
            search.m_Stool.m_iFocused = 1 - search.m_Stool.m_iFocused;
            audio::PlaySound("FocusButton");
        }
        if (presses.m_bA) {
            audio::PlaySound("ClickButton");
            talk.m_Step = Step::ANSWER;
            SayEventLine(search, search.m_Stool.m_iFocused == 0 ? "EVE_030_050" : "EVE_030_060");
        }
        return;
    }
    int iLength = EventLineLength(search);
    search.m_Spoken.m_flTyped = std::min(static_cast<float>(iLength), search.m_Spoken.m_flTyped + flSeconds * settings::CharactersPerSecond());
    if (!presses.m_bA)
        return;
    if (search.m_Spoken.m_flTyped < static_cast<float>(iLength)) {
        search.m_Spoken.m_flTyped = static_cast<float>(iLength);
        return;
    }
    audio::PlaySound("ClickButton");
    if (talk.m_bIsChallenge || talk.m_Step == Step::ANSWER) {
        audio::StopSound(search.m_Spoken.m_pszKey);
        talk.m_Step = Step::LEAVING;
        talk.m_flLeavingAt = t;
        if (talk.m_bIsChallenge)
            audio::StopMusic(ADVANCE_FADE);
    } else if (talk.m_iLine + 1 == static_cast<int>(std::size(KEY_TALK_LINES))) {
        talk.m_Step = Step::CHOICE;
        search.m_Stool.m_iFocused = 0;
    } else {
        talk.m_iLine++;
        SayEventLine(search, KEY_TALK_LINES[talk.m_iLine]);
    }
}

bool UpdateSearch(Search &search, const Presses &presses, float flSeconds, Walker &walker, float flEye[3], float &flYaw, float &flPitch, bool &bStandUp)
{
    search.m_flFrameSeconds = flSeconds;
    search.m_flSeconds += flSeconds;
    search.m_flClock += flSeconds;
    search.m_Look.m_flPromptShown = search.m_Look.m_Spot && search.m_State == SearchState::EXPLORE ? std::min(1.0f, search.m_Look.m_flPromptShown + flSeconds / PROMPT_IN)
                                                                           : std::max(0.0f, search.m_Look.m_flPromptShown - flSeconds / PROMPT_OUT);
    if (search.m_Belt.m_pszKey != nullptr) {
        search.m_Belt.m_flSeconds += flSeconds;
        if (search.m_Belt.m_flSeconds >= BELT_SECONDS)
            search.m_Belt.m_pszKey = nullptr;
    }
    bStandUp = false;
#ifdef TITLE_TEST
    // Unattended: the first event's stool after 4 s of the arrival, and A every 2.5 s while seated.
    Presses test = presses;
    static float s_flTestPress = 0;
    s_flTestPress += flSeconds;
    if (search.m_FirstEvent.m_bRunning && ((search.m_State == SearchState::EXPLORE && search.m_flSeconds > 4) ||
                              (search.m_State == SearchState::EVENT_SEAT && s_flTestPress > 2.5f))) {
        s_flTestPress = 0;
        test.m_bA = true;
        if (search.m_State == SearchState::EXPLORE) {
            flEye[0] = 0;
            flEye[1] = 1.86f;
            flEye[2] = -0.6f;
            flYaw = 0;
            flPitch = -0.3f;
        }
    }
    if (search.m_bRestroom && search.m_State == SearchState::EXPLORE && search.m_flSeconds > 5) {
        // After a loss: turn to DoorToBar (its middle, from where the player stands), and use it.
#ifdef MIRROR_TEST
        // (the mirror's box: its soul is taken up instead)
        const Spot &m = SPOTS[MIRROR_SPOT];
        float flDx0 = (m.m_aLow[0] + m.m_aHigh[0]) / 2 - flEye[0], flDz0 = (m.m_aLow[2] + m.m_aHigh[2]) / 2 - flEye[2];
        flYaw = std::atan2(-flDx0, -flDz0);
        flPitch = std::atan2((m.m_aLow[1] + m.m_aHigh[1]) / 2 - flEye[1], std::sqrt(flDx0 * flDx0 + flDz0 * flDz0));
        if (search.m_flSeconds > 6.5f && search.m_State == SearchState::EXPLORE)
            test.m_bA = true;
#else
        float flDx0 = (lose::DOOR_LOW[0] + lose::DOOR_HIGH[0]) / 2 - flEye[0], flDz0 = (lose::DOOR_LOW[2] + lose::DOOR_HIGH[2]) / 2 - flEye[2];
        flYaw = std::atan2(-flDx0, -flDz0);
        flPitch = 0;
        if (search.m_flSeconds > 6.5f) {
            test.m_bA = true;
        }
#endif
    }
#ifdef HELL_TEST
    // At the stool each time: Change the Mood (Wild Vibe), then One Drink, One Chat, then 10 rounds ahead, then the next round each visit.
    static int s_iHellPick = 0;
    if (!search.m_bRestroom && search.m_State == SearchState::EXPLORE && search.m_flSeconds > 5 && s_flTestPress > 2.5f) {
        flEye[0] = 0, flEye[1] = 1.86f, flEye[2] = -0.6f, flYaw = 0, flPitch = -0.3f;
        if (search.m_flSeconds > 6) {
            s_flTestPress = 0;
            test.m_bA = true;
        }
    }
    if ((search.m_State == SearchState::LINE || search.m_State == SearchState::CHOICES) && s_flTestPress > 2.5f) {
        s_flTestPress = 0;
        test.m_bA = true;
        if (search.m_State == SearchState::CHOICES) {
            int iCount = ChoiceCount(search);
            search.m_Stool.m_iFocused = s_iHellPick == 0 ? iCount - 1 : s_iHellPick == 1 ? 3 : s_iHellPick == 2 ? iCount - 2 : s_iHellPick == 3 ? 2 : 0;
            s_iHellPick++;
        }
    }
#endif
    if (search.m_State == SearchState::BAR_TALK && s_flTestPress > 4.0f) {
        s_flTestPress = 0;
        test.m_bA = true;
    }
    const Presses &presses_ = test;
#define presses presses_
#endif
    if (search.m_FirstEvent.m_WaveSeconds) {
        *search.m_FirstEvent.m_WaveSeconds += flSeconds;
        if (*search.m_FirstEvent.m_WaveSeconds >= WAVE_SECONDS)
            search.m_FirstEvent.m_WaveSeconds.reset();  // InitialLifeSpan 2: gone after four waves
    }
    if (presses.m_bMoving)
        search.m_FirstEvent.m_bMoveGuide = false;
    // The arrival's line goes on typing while walking, and goes when its voice is done.
    if (search.m_Spoken.m_pszKey != nullptr && (search.m_State == SearchState::ARRIVING || search.m_State == SearchState::EXPLORE)) {
        search.m_Spoken.m_flTyped = std::min(static_cast<float>(EventLineLength(search)), search.m_Spoken.m_flTyped + flSeconds * settings::CharactersPerSecond());
        if (!search.m_Spoken.m_FadingFor && search.m_State == SearchState::EXPLORE && search.m_Spoken.m_flTyped >= static_cast<float>(EventLineLength(search)) &&
            !audio::SoundPlaying(search.m_Spoken.m_pszKey))
            search.m_Spoken.m_FadingFor = 0;
        if (search.m_Spoken.m_FadingFor) {
            *search.m_Spoken.m_FadingFor += flSeconds;
            if (*search.m_Spoken.m_FadingFor >= LINE_FADE)
                search.m_Spoken.m_pszKey = nullptr;
        }
    }
    switch (search.m_State) {
    case SearchState::ARRIVING:
        if (search.m_flSeconds >= WAVE_AT && search.m_flSeconds - flSeconds < WAVE_AT) {
            search.m_FirstEvent.m_WaveSeconds = 0;
            SayEventLine(search, "EVE_000_020");  // "This way." (Auto: walking starts a second in)
        }
        if (search.m_flSeconds >= WAVE_AT + WALK_AFTER) {
            // @Wait 1, @Dialogue "" (the line taken down), then @EnablePlayerControl ("walking from the middle of the
            // line": its Auto does not hold the script).
            if (search.m_Spoken.m_pszKey != nullptr)
                search.m_Spoken.m_FadingFor = 0;
            search.m_FirstEvent.m_bMoveGuide = true;
            Go(search, SearchState::EXPLORE);
        }
        break;
    case SearchState::EVENT_SEAT: {
        float t = search.m_flSeconds;
        if (search.m_FirstEvent.m_iSeatedLine == 0 && t >= EVENT_SIT_OUT && !search.m_Toast.m_bLoaded)
            search.m_Toast.m_bWanted = true;  // main reads them while it is black
        if (search.m_FirstEvent.m_iSeatedLine == 0 && t >= EVENT_SIT_OUT + EVENT_SIT_BLACK && t - flSeconds < EVENT_SIT_OUT + EVENT_SIT_BLACK) {
            audio::PlaySound("LightOn");  // after @Wait 0.3, as the fade in begins: the counter's light comes on
            audio::PlaySound("SitDown");
        }
        if (search.m_FirstEvent.m_iSeatedLine == 0 && search.m_Spoken.m_pszKey == nullptr && t >= EVENT_SIT_OUT + EVENT_SIT_BLACK + EVENT_SIT_IN)
            SayEventLine(search, EVENT_SEATED_LINES[0]);
        if (search.m_Spoken.m_pszKey == nullptr)
            break;
        int iLength = EventLineLength(search);
        search.m_Spoken.m_flTyped = std::min(static_cast<float>(iLength), search.m_Spoken.m_flTyped + flSeconds * settings::CharactersPerSecond());
        if (search.m_FirstEvent.m_iSeatedLine < 2) {
            if (presses.m_bA && search.m_Spoken.m_flTyped < static_cast<float>(iLength)) {
                search.m_Spoken.m_flTyped = static_cast<float>(iLength);
            } else if (presses.m_bA) {
                search.m_FirstEvent.m_iSeatedLine++;
                SayEventLine(search, EVENT_SEATED_LINES[search.m_FirstEvent.m_iSeatedLine]);
                if (search.m_FirstEvent.m_iSeatedLine == 2) {  // the toast (Auto): its timeline counts from here
                    search.m_flSeconds = 0;
                    search.m_Spoken.m_flStartedAt = 0;
                    search.m_FirstEvent.m_bToasting = true;
                }
            }
        } else {
            if (t >= TOAST_DRINK && t - flSeconds < TOAST_DRINK)
                audio::PlaySound("Drinking");
            if (t >= TOAST_MUSIC_DOWN && t - flSeconds < TOAST_MUSIC_DOWN)
                audio::SetMusicVolume(0.0f, 2.0f);  // the hell's drink does not work on her: silence from here
            if (t >= TOAST_FADE_AT + TOAST_FADE + TOAST_BLACK) {
                audio::StopSound(search.m_Spoken.m_pszKey);
                search.m_Spoken.m_pszKey = nullptr;
                Go(search, SearchState::TOAST_COMIC);
            }
        }
        break;
    }
    case SearchState::TOAST_COMIC:
        break;
    case SearchState::EXPLORE: {
        Target(search, walker, flEye, flYaw, flPitch, true);
        const SpotKind kind = KindLookedAt(search);
        if (search.m_Look.m_Spot == DOOR_SPOT && presses.m_bA) {
            // CS_Search_DoorToBar: @PlaySE OpenToiletDoor, @FadeOut 0.5, @SetBGMVolume 0 1.5 (main plays the movie after it).
            audio::PlaySound("OpenToiletDoor");
            audio::SetMusicVolume(0.0f, 1.5f);
            Go(search, SearchState::LOSE_DOOR);
        } else if (search.m_Look.m_Spot == RABBIT_SPOT && presses.m_bA) {
            // BP_InteractObject_Rabbit: CheckButton; CS_Search_Rabbit: TrickCardVanish, the rabbit gone in its puff of smoke.
            audio::PlaySound("CheckButton");
            audio::PlaySound("TrickCardVanish");
            search.m_Rabbit.m_bFound = true;
            search.m_Rabbit.m_flFoundAt = 0;
            search.m_Rabbit.m_NoteOpenedAt.reset();
            search.m_Rabbit.m_NoteClosingAt.reset();
            search.m_CoinPanel.m_CountedAt.reset();
            Go(search, SearchState::RABBIT);
        } else if (presses.m_bA && kind == SpotKind::BOOKS) {
            // CS_Search_Tips: @PlaySE Book_Open, @ShowTipsList.
            audio::PlaySound("Book_Open");
            search.m_Notes.m_Open.reset();
            search.m_Notes.m_ClosingAt.reset();
            search.m_Notes.m_bPicturesWanted = true;
            Go(search, SearchState::NOTES);
        } else if (presses.m_bA && (kind == SpotKind::PAINTING_TOILET || kind == SpotKind::PAINTING_BAR)) {
            // CS_Search_Painting_Toilet / _Bar (story.cpp).
            audio::PlaySound("CheckButton");
            story::Begin(search, story::Scene::PAINTING, kind == SpotKind::PAINTING_TOILET ? 1 : 2);
        } else if (presses.m_bA && IsSoulSpot(kind)) {
            // BP_InteractObjectReward's Interacted: CheckButton; the soul shown (ShowSoulWithFade) with Soul_Interact;
            // CS_Search_InteractSoul: its line (voice TextType_SOUL), the panel and the hands; SoulAura_Loop while choosing.
            audio::PlaySound("CheckButton");
            audio::PlaySound("Soul_Interact");
            audio::PlaySound("TextType_SOUL");
            // (SoulAura_Loop, 576 KB, is past the long sounds' 320 KB slots: not played.)
            search.m_Offer.m_Spot = search.m_Look.m_Spot;
            search.m_Offer.m_Step = OfferStep::OFFER;
            search.m_Offer.m_flStepAt = 0;
            search.m_Offer.m_flTyped = 0;
            search.m_Offer.m_iFocusedHand = SWALLOW;
            search.m_Offer.m_TakenHand.reset();
            search.m_Offer.m_ChoiceShownAt.reset();
            search.m_Offer.m_aRaised[0] = 0;
            search.m_Offer.m_aRaised[1] = 1;
            search.m_Offer.m_GhostGoneAt.reset();
            search.m_Offer.m_bPicturesWanted = true;
            Go(search, SearchState::SOUL);
        } else if (presses.m_bA && (kind == SpotKind::KEY_TABLE || kind == SpotKind::GOLD_TABLE)) {
            // CS_Search_KeyItem_Silver, _Gold: just ShowItemGet.
            search.m_Key.m_bIsGold = kind == SpotKind::GOLD_TABLE;
            search.m_Key.m_u8Item = search.m_Key.m_bIsGold ? GOLD_KEY : SILVER_KEY;
            audio::PlaySound("CheckButton");
            search.m_Key.m_bFromTable = true;
            search.m_Key.m_Step = KeyStep::ITEM_PANEL;
            Go(search, SearchState::KEY);
            search.m_Key.m_flStepAt = 0;
        } else if (presses.m_bA && kind == SpotKind::FRAGMENT_TABLE) {
            // CS_Search_KeyItem_GoddessFragment: just ShowItemGet.
            audio::PlaySound("CheckButton");
            search.m_Key.m_bFromTable = true;
            search.m_Key.m_Step = KeyStep::ITEM_PANEL;
            search.m_Key.m_u8Item = GODDESS_FRAGMENT;
            search.m_Key.m_bIsGold = false;
            Go(search, SearchState::KEY);
            search.m_Key.m_flStepAt = 0;
        } else if (presses.m_bA && kind == SpotKind::ROOM_DOOR) {
            audio::PlaySound("CheckButton");
            story::Begin(search, story::Scene::ROOM_EXIT);
        } else if (presses.m_bA && kind == SpotKind::PAINTING_ROOM) {
            audio::PlaySound("CheckButton");
            story::Begin(search, story::Scene::PAINTING, 0);
        } else if (presses.m_bA && kind == SpotKind::BACK_DOOR && search.m_bFamInRoom) {
            // CS_Search_FamRoomDoor with bFamInRoom: "Are you ready?" (the story's scene)
            audio::PlaySound("CheckButton");
            story::Begin(search, story::Scene::ROOM_DOOR);
        } else if (presses.m_bA && kind == SpotKind::BACK_DOOR) {
            // CS_Search_FamRoomDoor without it: DoorIsLocked and the belt "It's locked."
            audio::PlaySound("DoorIsLocked");
            search.m_Belt = {.m_pszKey = "SYS_BAR_FAMROOM_DOOR"};
        } else if (search.m_Look.m_bAtStool && presses.m_bA && search.m_FirstEvent.m_bRunning) {
            // @WaitEvent Event010.00: the stool reached; the first event's seated part.
            search.m_FirstEvent.m_bMoveGuide = false;
            search.m_FirstEvent.m_iSeatedLine = 0;
            search.m_FirstEvent.m_bToasting = false;
            Go(search, SearchState::EVENT_SEAT);
        } else if (search.m_Look.m_bAtStool && presses.m_bA && search.m_bFamInRoom) {
            audio::PlaySound("DoorIsLocked");  // CS_Search_BarStool with bFamInRoom: its belt.
            search.m_Belt = {.m_pszKey = "SYS_BAR_FAMROOM_STOOL"};
        } else if (search.m_Look.m_bAtStool && presses.m_bA) {
            audio::PlaySound("SitDown");
            // CS_Serach_ConfirmFinishSearch: with the first key item at level 1, CS_EVENT_040_00 (EVE_040_000) instead of her talk.
            // (with the second at level 2, CS_EVENT_070_00's EVE_060_000; at level 3 with both, CS_EVENT_120_00)
            if (search.m_iLevel == 3 && search.m_bHasKey && search.m_bHasGold) {
                story::Begin(search, story::Scene::TALK_120);
                break;
            }
            search.m_Stool.m_iLine = search.m_bHasKey && search.m_iLevel == 1 ? KEY_LINE : search.m_bHasGold && search.m_iLevel == 2 ? GOLD_LINE : static_cast<int>(SDL_GetTicks() % LINES);
            Go(search, SearchState::SITTING);
        }
        break;
    }
    case SearchState::NOTES: {
        // WB_TipsList: 3 columns, the d-pad moving the focus (FocusButton); A on a found note opens it (WB_TutorialDialog),
        // B (or A on its OK) closes it, B on the list closes the list.
        if (search.m_Notes.m_ClosingAt) {
            if (search.m_flSeconds - *search.m_Notes.m_ClosingAt >= NOTES_FADE) {
                search.m_Notes.m_bPicturesWanted = false;
                Go(search, SearchState::EXPLORE);
            }
            break;
        }
        if (search.m_Notes.m_Open) {
            if (presses.m_bA || presses.m_bB) {
                audio::PlaySound(presses.m_bA ? "ClickButton" : "CancelSelected");
                search.m_Notes.m_Open.reset();
            }
            break;
        }
        int iMoved = search.m_Notes.m_iFocused;
        if (presses.m_bLeft && search.m_Notes.m_iFocused % 3 > 0)
            iMoved--;
        if (presses.m_bRight && search.m_Notes.m_iFocused % 3 < 2 && search.m_Notes.m_iFocused + 1 < TIP_COUNT)
            iMoved++;
        if (presses.m_bUp && search.m_Notes.m_iFocused >= 3)
            iMoved -= 3;
        if (presses.m_bDown && search.m_Notes.m_iFocused + 3 < TIP_COUNT)
            iMoved += 3;
        if (iMoved != search.m_Notes.m_iFocused) {
            search.m_Notes.m_iFocused = iMoved;
            audio::PlaySound("FocusButton");
        }
        if (presses.m_bA && search.m_aTipKnown[search.m_Notes.m_iFocused]) {
            audio::PlaySound("Memo_Open");
            search.m_Notes.m_Open = search.m_Notes.m_iFocused;
            search.m_Notes.m_flOpenedAt = search.m_flSeconds;
        } else if (presses.m_bB) {
            audio::PlaySound("CancelSelected");
            search.m_Notes.m_ClosingAt = search.m_flSeconds;
        }
        break;
    }
    case SearchState::SOUL:
        UpdateSoul(search, presses, flSeconds);
        break;
    case SearchState::RABBIT:
        UpdateRabbit(search, presses);
        break;
    case SearchState::KEY:
        UpdateKey(search, presses, flSeconds, flYaw, flPitch);
        break;
    case SearchState::KEY_TALK:
        UpdateKeyTalk(search, presses, flSeconds, bStandUp);
        break;
    case SearchState::STORY:
        story::Update(search, presses, flSeconds, bStandUp);
        break;
    case SearchState::SITTING:
        if (search.m_flSeconds >= SIT_FADE_OUT && search.m_flSeconds - flSeconds < SIT_FADE_OUT)
            audio::PlayMusic(story::TalkMusic(search.m_iLevel), 0.0f, 1.0f);  // CS_Search_FamTalk_Normal's BGM, under the black
        if (search.m_flSeconds >= SIT_FADE_OUT + SIT_BLACK) {
            // @FadeIn 0.5 Wait=false, then @Dialogue: her voice with her text as the fade begins (input locked until the
            // fade is done).
            audio::PlaySound(LineKey(search.m_Stool.m_iLine).c_str());
            search.m_Stool.m_flTyped = 1;  // the first character at once
            search.m_Stool.m_bFadingIn = true;
            Go(search, SearchState::LINE);
        }
        break;
    case SearchState::LINE: {
        // The script's @Dialogue, then @WaitChoiceWithHelp: A shows the whole line, A again brings the choices up under it
        // (the line stays).
        int iLength = CountCharacters(LineText(search));
        search.m_Stool.m_flTyped = std::min(static_cast<float>(iLength), search.m_Stool.m_flTyped + flSeconds * settings::CharactersPerSecond());
        if (search.m_Stool.m_bFadingIn) {
            if (search.m_flSeconds < SIT_FADE_IN)
                break;
            search.m_Stool.m_bFadingIn = false;
        }
        if (presses.m_bA && search.m_Stool.m_flTyped < static_cast<float>(iLength)) {
            search.m_Stool.m_flTyped = static_cast<float>(iLength);
        } else if (presses.m_bA) {
            search.m_Stool.m_iFocused = 0;
            Go(search, SearchState::CHOICES);
        }
        break;
    }
    case SearchState::CHOICES:
        if (presses.m_bUp || presses.m_bDown) {
            search.m_Stool.m_iFocused = (search.m_Stool.m_iFocused + (presses.m_bDown ? 1 : ChoiceCount(search) - 1)) % ChoiceCount(search);
            audio::PlaySound("FocusButton");
        }
        if (presses.m_bA) {
            audio::PlaySound("ClickButton");
            audio::StopSound(LineKey(search.m_Stool.m_iLine).c_str());  // her line ends with the choice
            int aList[MAX_CHOICES];
            ListChoices(search, aList);
            search.m_Stool.m_iChosen = aList[search.m_Stool.m_iFocused];
            if (search.m_Stool.m_iChosen == CHANGE_MOOD) {
                search.m_Stool.m_iLine = MOOD_LINE;
                audio::PlaySound(LineKey(MOOD_LINE).c_str());
                search.m_Stool.m_flTyped = 1;
                search.m_Stool.m_bFadingIn = false;
                Go(search, SearchState::LINE);
                break;
            }
            if (search.m_Stool.m_iChosen >= MOOD_1) {  // @SetChallengeBGMLevel; then as on exploring
                search.m_iMood = story::g_iMood = search.m_Stool.m_iChosen - MOOD_1 + 1;
                search.m_Stool.m_iChosen = TO_EXPLORE;
            } else if (search.m_Stool.m_iChosen == SKIP_5 || search.m_Stool.m_iChosen == SKIP_10) {  // @AdvanceChallengeRounds
                const match::RoundSkip &skip = match::ROUND_SKIPS[search.m_Stool.m_iChosen - SKIP_5];
                search.m_iRound += skip.m_iRounds;
                search.m_CoinPanel.m_iFrom = search.m_iCoins;
                search.m_iCoins -= skip.m_iCoins;
                search.m_CoinPanel.m_iTo = search.m_iCoins;
                search.m_CoinPanel.m_CountedAt = search.m_flClock;
                audio::PlaySound("LoseCoins");
                search.m_Stool.m_iChosen = TO_MATCH;
            }
            if (search.m_Stool.m_iLine == KEY_LINE && search.m_Stool.m_iFocused == 0) {
                // CS_EVENT_040_00, "challenge": her answer (EVE_040_010), then @FadeOut 1 with the BGM out, @StartMainGame at level 2.
                search.m_KeyTalk = {.m_bIsChallenge = true, .m_Step = KeyTalk::Step::LINES};
                Go(search, SearchState::KEY_TALK);
                SayEventLine(search, "EVE_040_010");
                break;
            }
            if (search.m_Stool.m_iLine == GOLD_LINE && search.m_Stool.m_iFocused == 0) {
                // CS_EVENT_070_00, "fight": CS_EVENT_060_01, EVE_070_000, EVE_040_010, level 3.
                story::Begin(search, story::Scene::GOLD_STOOL);
                break;
            }
            Go(search, SearchState::LEAVING);
        }
        break;
    case SearchState::LEAVING: {
        float flFade = search.m_Stool.m_iChosen != TO_EXPLORE ? CHALLENGE_FADE : LEAVE_FADE;
        if (search.m_Stool.m_iChosen != TO_MATCH && search.m_flSeconds - flSeconds < PRESSED_SECONDS && search.m_flSeconds >= PRESSED_SECONDS)
            audio::PlayMusic(story::SearchMusic(search.m_iLevel), 1.0f, 1.0f);  // @StopBGM 1: the talk's song out, the search's back
        if (search.m_flSeconds >= PRESSED_SECONDS + flFade) {
            if (search.m_Stool.m_iChosen == TO_MATCH) {
                match::SetChallengeRound(search.m_iRound);
                audio::PlayMusic(story::BattleMusic(search.m_iLevel, 0), 0.0f, 1.0f);  // @StartMainGame: the level's first battle stem
                Go(search, SearchState::MATCH);
            } else if (search.m_Stool.m_iChosen == TO_DRINK) {
                Go(search, SearchState::BAR_DRINK);  // main runs it
            } else {
                bStandUp = true;  // on the stool, standing, facing her
                search.m_Standing.m_flBlackSeconds = STAND_BLACK;
                search.m_Standing.m_flFadeSeconds = STAND_FADE_IN;
                Go(search, SearchState::STANDING);
            }
        }
        break;
    }
    case SearchState::STANDING:
        if (search.m_flSeconds >= search.m_Standing.m_flBlackSeconds + search.m_Standing.m_flFadeSeconds)
            Go(search, SearchState::EXPLORE);
        break;
    case SearchState::MATCH:  // main runs the match
    case SearchState::BAR_DRINK:
    case SearchState::LOSE_DOOR:  // main goes on once the fade is done (search.seconds)
        break;
    case SearchState::BAR_TALK: {
        // CS_Search_BarDrinkTalk: @Wait 0.2, @FadeIn 0.5 Wait=false with her first line, A for each of the two; then
        // CS_Search_BarDrink's @FadeOut 0.3 and back to walking, standing at the stool facing her.
        if (search.m_Talk.m_LeavingAt) {
            if (search.m_flSeconds >= *search.m_Talk.m_LeavingAt + TALK_FADE_OUT && search.m_Talk.m_LivesLeft) {
                // CS_Search_DoorToBar's end: @FadeOut 0.3, @StartMainGame (the same round again), the level's first battle stem.
                search.m_Spoken.m_pszKey = nullptr;
                search.m_Talk.m_LivesLeft.reset();
                search.m_bRestroom = false;
                audio::PlayMusic(search.m_iLevel == 2 ? "bgm030-1" : "bgm020-1", 0.0f, 1.0f);
                Go(search, SearchState::MATCH);
            } else if (search.m_flSeconds >= *search.m_Talk.m_LeavingAt + TALK_FADE_OUT) {
                search.m_Spoken.m_pszKey = nullptr;
                bStandUp = true;
                search.m_Standing.m_flBlackSeconds = 0.2f;   // CS_Search_BarDrink: @Wait 0.2, @FadeIn 0.5
                search.m_Standing.m_flFadeSeconds = 0.5f;
                Go(search, SearchState::STANDING);
            }
            break;
        }
        static std::string s_Key;
        if (search.m_Spoken.m_pszKey == nullptr && search.m_flSeconds >= TALK_BLACK) {
            s_Key = TalkKey(search);
            SayEventLine(search, s_Key.c_str());
        }
        if (search.m_Spoken.m_pszKey == nullptr)
            break;
        int iLength = EventLineLength(search);
        search.m_Spoken.m_flTyped = std::min(static_cast<float>(iLength), search.m_Spoken.m_flTyped + flSeconds * settings::CharactersPerSecond());
        if (presses.m_bA && search.m_Spoken.m_flTyped < static_cast<float>(iLength)) {
            search.m_Spoken.m_flTyped = static_cast<float>(iLength);
        } else if (presses.m_bA) {
            audio::PlaySound("ClickButton");
            audio::StopSound(search.m_Spoken.m_pszKey);
            if (search.m_Talk.m_iLine + 1 < (search.m_Talk.m_LivesLeft ? ReturnLines(search) : 2)) {
                search.m_Talk.m_iLine++;
                s_Key = TalkKey(search);
                SayEventLine(search, s_Key.c_str());
            } else {
                search.m_Talk.m_LeavingAt = search.m_flSeconds;
            }
        }
        break;
    }
    }
#ifdef TITLE_TEST
#undef presses
#endif
    if (Seated(search)) {
        if (search.m_State == SearchState::EVENT_SEAT || search.m_State == SearchState::TOAST_COMIC) {
            float flBack = search.m_State == SearchState::TOAST_COMIC ? 1 : !search.m_FirstEvent.m_bToasting ? 0 : Smooth(search.m_flSeconds / TOAST_CAMERA_BACK);
            for (int i = 0; i < 3; i++)
                flEye[i] = EVENT_SEAT_EYE[i] + (STOOL_EYE[i] - EVENT_SEAT_EYE[i]) * flBack;
        } else {
            const float *pflSeat = search.m_Plot.m_Swallow.m_bShown ? SWALLOW_EYE : SEAT_EYE;
            if (search.m_State == SearchState::STORY && !search.m_Plot.m_Swallow.m_bShown)
                story::ViewEye(search.m_Plot, SEAT_EYE, flEye);
            else
                std::copy(pflSeat, pflSeat + 3, flEye);
        }
        flYaw = 0;
        flPitch = 0;
    }
    if (search.m_State != SearchState::EXPLORE)
        Target(search, walker, flEye, flYaw, flPitch, false);
    UpdateApproach(search, flEye);
    search.m_Key.m_bImageWanted = search.m_State == SearchState::KEY;
    search.m_Key.m_bVomitWanted = search.m_State == SearchState::KEY && !search.m_Key.m_bFromTable && search.m_Key.m_Step <= KeyStep::TO_BLACK;
    return search.m_State == SearchState::EXPLORE || search.m_State == SearchState::STANDING;
}

// The face her scene's script gives her for the line (@PlayFamAnim before the @Dialogue); a line of no script keeps the one she has.
void FaceFor(Search &search, const char *pszKey)
{
    auto found = pszKey == nullptr ? std::end(LINE_FACES)
                                : std::lower_bound(std::begin(LINE_FACES), std::end(LINE_FACES), pszKey,
                                                   [](const LineFace &line, const char *pszName) { return std::strcmp(line.line, pszName) < 0; });
    if (found != std::end(LINE_FACES) && std::strcmp(found->line, pszKey) == 0)
        search.m_Face.m_iWanted = found->face;
}

// One picture of Femme's clips on the plane her talk loop is on, where it lies in the clip's 2560 x 1440 frame.
static void DrawOnTalkPlane(const EventPicture &picture)
{
    float flLeft = TALK_CENTRE[0] - TALK_WIDTH / 2, flTop = TALK_CENTRE[1] + TALK_HEIGHT / 2;
    float flX0 = flLeft + static_cast<float>(picture.m_iX) / 2560 * TALK_WIDTH, flX1 = flLeft + static_cast<float>(picture.m_iX + picture.m_iW) / 2560 * TALK_WIDTH;
    float flY0 = flTop - static_cast<float>(picture.m_iY) / 1440 * TALK_HEIGHT, flY1 = flTop - static_cast<float>(picture.m_iY + picture.m_iH) / 1440 * TALK_HEIGHT;
    (void)BeginCutOut(picture);
    glEnable(GL_ALPHA_TEST);  // (what is cut away is not marked as hers)
    glAlphaFunc(GL_GREATER, 0.02f);
    glDepthMask(GL_FALSE);
    glBindTexture(GL_TEXTURE_2D, picture.m_Texture);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);
    glVertex3f(flX0, flY0, TALK_CENTRE[2]);
    glTexCoord2f(1, 0);
    glVertex3f(flX1, flY0, TALK_CENTRE[2]);
    glTexCoord2f(1, 1);
    glVertex3f(flX1, flY1, TALK_CENTRE[2]);
    glTexCoord2f(0, 1);
    glVertex3f(flX0, flY1, TALK_CENTRE[2]);
    glEnd();
    glDepthMask(GL_TRUE);
    EndCutOut();
    glDisable(GL_BLEND);
}

bool SearchFemmeInClip(const Search &search)
{
    return Seated(search);
}

void DrawSearchFemme(const Search &search, const Ui &ui, const float *pflViewProjection, const float flEye[3])
{
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(pflViewProjection);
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
    glEnable(GL_DEPTH_TEST);
    // Under the first event's light she is in the dark behind the counter, its spot cut to a fifth.
    float flShade = EventLighting(search) ? 0.5f : 1.0f;
    glColor4f(flShade, flShade, flShade, 1);

    if (Seated(search) && Toasting(search) && search.m_Toast.m_bLoaded && !search.m_Toast.m_FamCheer.empty() && !search.m_Toast.m_FamDrink.empty()) {
        // The toast: her cheers (T_FAM_CHEERS_A_TYPEA), then her drink (T_FAM_DRINK_A_TYPEA_01), on the movie plane
        // (their 2560 x 1440 frames), each drawing cut to what the clip covers.
        bool bDrinking = search.m_flSeconds >= TOAST_FAM_DRINK;
        const std::vector<EventPicture> &clip = bDrinking ? search.m_Toast.m_FamDrink : search.m_Toast.m_FamCheer;
        int iDrawing = bDrinking ? ClipDrawing(FAM_DRINK_CHANGES, search.m_flSeconds - TOAST_FAM_DRINK) : ClipDrawing(FAM_CHEER_CHANGES, search.m_flSeconds);
        const EventPicture &picture = clip[std::min<size_t>(static_cast<size_t>(iDrawing), clip.size() - 1)];
        DrawOnTalkPlane(picture);
    } else if (Seated(search) && search.m_Plot.m_Swallow.m_bShown) {
        // CS_EVENT_060_01's clip: one drawing at a time, as the toast's.
        float flSeconds = std::max(search.m_Plot.m_flClock - search.m_Plot.m_Swallow.m_flStartsAt, 0.0f);
        size_t nShown = static_cast<size_t>(KEY_CLIP_SHOWS[ClipDrawing(KEY_CLIP_CHANGES, flSeconds)]);
        if (nShown >= search.m_ScenePictures.m_Swallow.size())
            return;
        const EventPicture &picture = search.m_ScenePictures.m_Swallow[nShown];
        DrawOnTalkPlane(picture);
    } else if (Seated(search)) {
        // Her talk loop on the movie plane: a drawing every third of a second, its colour premultiplied by the key.
        if (ui.m_Talk.empty())
            return;
        int iDrawing = static_cast<int>(search.m_flSeconds / ui.m_flTalkSeconds) % static_cast<int>(ui.m_Talk.size());
        float flLeft = TALK_CENTRE[0] - TALK_WIDTH / 2, flTop = TALK_CENTRE[1] + TALK_HEIGHT / 2;
        float flX0 = flLeft + ui.m_aTalkCrop[0] * TALK_WIDTH, flX1 = flLeft + ui.m_aTalkCrop[2] * TALK_WIDTH;
        float flY0 = flTop - ui.m_aTalkCrop[1] * TALK_HEIGHT, flY1 = flTop - ui.m_aTalkCrop[3] * TALK_HEIGHT;
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.02f);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glBindTexture(GL_TEXTURE_2D, ui.m_Talk[iDrawing]);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 0);
        glVertex3f(flX0, flY0, TALK_CENTRE[2]);
        glTexCoord2f(ui.m_aTalkUv[0], 0);
        glVertex3f(flX1, flY0, TALK_CENTRE[2]);
        glTexCoord2f(ui.m_aTalkUv[0], ui.m_aTalkUv[1]);
        glVertex3f(flX1, flY1, TALK_CENTRE[2]);
        glTexCoord2f(0, ui.m_aTalkUv[1]);
        glVertex3f(flX0, flY1, TALK_CENTRE[2]);
        glEnd();
        glDisable(GL_BLEND);
        // Another face: its drawings differ from the talk loop's only here (tools/make_faces.py).
        const EventPicture &face = search.m_Face.m_Picture;
        bool bOther = search.m_Face.m_iWanted != USUAL_FACE && search.m_Face.m_iLoaded == search.m_Face.m_iWanted && face.m_Texture != 0;
        if (bOther) {
            constexpr float CELL_W = 256.0f / 512, CELL_H = 170.0f / 512, HALF = 0.5f / 512;
            float flFx0 = flLeft + static_cast<float>(face.m_iX) / 2560 * TALK_WIDTH, flFx1 = flLeft + static_cast<float>(face.m_iX + face.m_iW) / 2560 * TALK_WIDTH;
            float flFy0 = flTop - static_cast<float>(face.m_iY) / 1440 * TALK_HEIGHT, flFy1 = flTop - static_cast<float>(face.m_iY + face.m_iH) / 1440 * TALK_HEIGHT;
            float flU0 = static_cast<float>(iDrawing % 2) * CELL_W + HALF, flU1 = flU0 + CELL_W - 2 * HALF;
            float flV0 = static_cast<float>(iDrawing / 2 % 3) * CELL_H + HALF, flV1 = flV0 + CELL_H - 2 * HALF;
            glEnable(GL_POLYGON_OFFSET_FILL);  // in her picture's own plane
            glPolygonOffset(-1, -2);
            glBindTexture(GL_TEXTURE_2D, face.m_Texture);
            glBegin(GL_QUADS);
            glTexCoord2f(flU0, flV0);
            glVertex3f(flFx0, flFy0, TALK_CENTRE[2]);
            glTexCoord2f(flU1, flV0);
            glVertex3f(flFx1, flFy0, TALK_CENTRE[2]);
            glTexCoord2f(flU1, flV1);
            glVertex3f(flFx1, flFy1, TALK_CENTRE[2]);
            glTexCoord2f(flU0, flV1);
            glVertex3f(flFx0, flFy1, TALK_CENTRE[2]);
            glEnd();
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
        glDepthMask(GL_TRUE);
        char szMouths[12];
        std::snprintf(szMouths, sizeof szMouths, "fidle%d", bOther ? search.m_Face.m_iWanted : USUAL_FACE);
        mouth::Draw(pflViewProjection, szMouths, static_cast<int>(search.m_flSeconds * 24), flLeft, flTop, TALK_WIDTH, TALK_HEIGHT, TALK_CENTRE[2]);
    } else {
        // Standing: unlit and masked (the material's clip at a third), turned to face the camera.
        if (ui.m_Standing == 0 || search.m_bFamInRoom)
            return;
        float flDx = flEye[0] - STAND_CENTRE[0], flDz = flEye[2] - STAND_CENTRE[2];
        float flLength = std::sqrt(flDx * flDx + flDz * flDz);
        // The camera's right as it looks at her (its view direction is -d, its right -d x up = (dz, -dx)), so the picture's
        // left edge is on the screen's left.
        float aSide[2] = {flLength > 1e-4f ? flDz / flLength : 1.0f, flLength > 1e-4f ? -flDx / flLength : 0.0f};
        float flHw = STAND_WIDTH / 2, flBottom = STAND_CENTRE[1] - STAND_HEIGHT / 2, flTop = STAND_CENTRE[1] + STAND_HEIGHT / 2;
        float flLx = STAND_CENTRE[0] - aSide[0] * flHw, flLz = STAND_CENTRE[2] - aSide[1] * flHw;
        float flRx = STAND_CENTRE[0] + aSide[0] * flHw, flRz = STAND_CENTRE[2] + aSide[1] * flHw;
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GEQUAL, 0.3333f);
        glBindTexture(GL_TEXTURE_2D, ui.m_Standing);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 0);
        glVertex3f(flLx, flTop, flLz);
        glTexCoord2f(1, 0);
        glVertex3f(flRx, flTop, flRz);
        glTexCoord2f(1, 1);
        glVertex3f(flRx, flBottom, flRz);
        glTexCoord2f(0, 1);
        glVertex3f(flLx, flBottom, flLz);
        glEnd();
    }
    // BP_Event000_FamWave: her arm from behind the pillar, a 0.7 m two-sided plane facing the door (UE (100,-133,170),
    // yaw -90, roll 90), its 7 x 4 drawings over its two seconds, masked.
    if (search.m_FirstEvent.m_WaveSeconds && search.m_FirstEvent.m_pWave != nullptr && search.m_FirstEvent.m_pWave->m_Texture != 0) {
        const EventPicture &wave = *search.m_FirstEvent.m_pWave;
        int iCells = wave.m_iColumns * wave.m_iRows;
        int iCell = std::min(iCells - 1, static_cast<int>(*search.m_FirstEvent.m_WaveSeconds / WAVE_SECONDS * static_cast<float>(iCells)));
        float flU0 = static_cast<float>(iCell % wave.m_iColumns) / static_cast<float>(wave.m_iColumns), flU1 = flU0 + 1.0f / static_cast<float>(wave.m_iColumns);
        float flV0 = static_cast<float>(iCell / wave.m_iColumns) / static_cast<float>(wave.m_iRows), flV1 = flV0 + 1.0f / static_cast<float>(wave.m_iRows);
        constexpr float X = 1.0f, Y = 1.70f, Z = -1.33f, HALF = 0.35f;
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GEQUAL, 0.3333f);  // the masked material's clip
        glBindTexture(GL_TEXTURE_2D, wave.m_Texture);
        glBegin(GL_QUADS);
        glTexCoord2f(flU0, flV0);
        glVertex3f(X, Y + HALF, Z + HALF);
        glTexCoord2f(flU1, flV0);
        glVertex3f(X, Y + HALF, Z - HALF);
        glTexCoord2f(flU1, flV1);
        glVertex3f(X, Y - HALF, Z - HALF);
        glTexCoord2f(flU0, flV1);
        glVertex3f(X, Y - HALF, Z + HALF);
        glEnd();
    }
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    glColor4f(1, 1, 1, 1);
}

// A square at centre that faces the camera, up and down too: the PC's rabbit turns its sprites' normal to the camera every frame, the world's up as
// the second axis (UBCS_InteractObject_Rabbit's tick).
static void Billboard(GLuint texture, const float flCentre[3], float flSize, const float flEye[3])
{
    float flDx = flEye[0] - flCentre[0], flDy = flEye[1] - flCentre[1], flDz = flEye[2] - flCentre[2], flLevel = std::sqrt(flDx * flDx + flDz * flDz);
    if (texture == 0 || flLevel < 0.01f)
        return;
    const float flHalf = flSize / 2, flLength = std::sqrt(flLevel * flLevel + flDy * flDy);
    const float aSide[3] = {flDz / flLevel * flHalf, 0, -flDx / flLevel * flHalf};  // the picture's right, then its up
    const float aUp[3] = {-flDx * flDy / (flLevel * flLength) * flHalf, flLevel / flLength * flHalf, -flDz * flDy / (flLevel * flLength) * flHalf};
    auto corner = [&](float u, float v) {
        const float flAcross = 2 * u - 1, flAlong = 1 - 2 * v;
        glTexCoord2f(u, v);
        glVertex3f(flCentre[0] + flAcross * aSide[0] + flAlong * aUp[0], flCentre[1] + flAlong * aUp[1], flCentre[2] + flAcross * aSide[2] + flAlong * aUp[2]);
    };
    glBindTexture(GL_TEXTURE_2D, texture);
    glBegin(GL_QUADS);
    corner(0, 0);
    corner(1, 0);
    corner(1, 1);
    corner(0, 1);
    glEnd();
}

void DrawSearchRabbit(const Search &search, const float *pflViewProjection, const float flEye[3])
{
    // (The key items on their stands are drawn here too; the scripts hide them in some scenes: @SetKeyItemDisplayHidden.)
    bool bKey = !search.m_bRestroom && search.m_State != SearchState::STORY && (search.m_State != SearchState::KEY || search.m_Key.m_bFromTable) &&
               (OnStand(search, 0) || OnStand(search, 1) || OnStand(search, 2));
    bool bHaveRabbit = search.m_Rabbit.m_Spot && search.m_Rabbit.m_bPicturesLoaded;
    float t = search.m_State == SearchState::RABBIT ? search.m_flSeconds - search.m_Rabbit.m_flFoundAt : 99;
    bool bRabbit = bHaveRabbit && RabbitOut(search), bSmoke = bHaveRabbit && search.m_State == SearchState::RABBIT && t < 6 / SMOKE_FPS;
    if (!bRabbit && !bSmoke && !bKey)
        return;
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(pflViewProjection);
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
    glEnable(GL_DEPTH_TEST);
    if (bKey) {
        glColor4f(1, 1, 1, 1);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        for (int i = 0; i < 3; i++) {
            const float *pflFoot = STAND_FOOT[i];
            float flDx = flEye[0] - pflFoot[0], flDz = flEye[2] - pflFoot[2], flLen = std::sqrt(flDx * flDx + flDz * flDz);
            if (!OnStand(search, i) || search.m_aKeyStands[i].m_Texture == 0 || flLen < 0.01f)
                continue;
            const float flRightX = flDz / flLen, flRightZ = -flDx / flLen, c = std::cos(STAND_LEAN), s = std::sin(STAND_LEAN);  // the player's right
            glBindTexture(GL_TEXTURE_2D, search.m_aKeyStands[i].m_Texture);
            glBegin(GL_QUADS);
            for (const auto &corner : {std::pair{0, 0}, std::pair{1, 0}, std::pair{1, 1}, std::pair{0, 1}}) {
                float x = (static_cast<float>(corner.first) - 0.5f) * KEY_PLANE_W, y = corner.second == 0 ? KEY_PLANE_H : 0;
                float flAcross = x * c + y * s - STAND_LEFT[i];
                glTexCoord2f(static_cast<float>(corner.first), static_cast<float>(corner.second));
                glVertex3f(pflFoot[0] + flAcross * flRightX, pflFoot[1] + y * c - x * s, pflFoot[2] + flAcross * flRightZ);
            }
            glEnd();
        }
        glDisable(GL_ALPHA_TEST);
    }
    const RabbitSpot &spot = RABBITS[search.m_Rabbit.m_Spot.value_or(0)];
    if (bRabbit) {
        // MI_SpriteMaterialMask: unlit, cut out at half, times SpriteColor (sRGB, so squared for the linear tint).
        float k = spot.m_flTint * spot.m_flTint;
        glColor4f(k, k, k, 1);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        Billboard(search.m_Rabbit.m_Pictures.m_Rabbit.m_Texture, spot.m_aCentre, RABBIT_SIZE, flEye);
        glDisable(GL_ALPHA_TEST);
    }
    if (bSmoke) {
        int iFrame = std::clamp(static_cast<int>(t * SMOKE_FPS), 0, 5);
        // Its drawings are cut out (their alpha is all or nothing): tested, not blended, so no dark fringe.
        glColor4f(1, 1, 1, 1);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        Billboard(search.m_Rabbit.m_Pictures.m_aSmoke[iFrame].m_Texture, spot.m_aCentre, SMOKE_SIZE, flEye);
        glDisable(GL_ALPHA_TEST);
    }
    glColor4f(1, 1, 1, 1);
}

namespace {

// The overlay materials' heartbeat: up from low to peak over rise (a share of the period), then an exponential fall.
float Pulse(float t, float flPeriod, float flLow, float flPeak, float flRise, float flDecay)
{
    float u = std::fmod(std::max(t, 0.0f), flPeriod) / flPeriod;
    float flEnvelope = u < flRise ? u / flRise : std::exp(-flDecay * (u - flRise) / (1 - flRise));
    return flLow + (flPeak - flLow) * flEnvelope;
}

// An outline's light at a strength of its pulse.
OutlineLight OutlineAt(int iKind, float flPulse)
{
    const OutlineLook &look = OUTLINES[iKind];
    flPulse = std::clamp(flPulse, OUTLINE_PULSE[0], OUTLINE_PULSE[OUTLINE_PULSES - 1]);
    int iRow = 0;
    while (iRow < OUTLINE_PULSES - 2 && flPulse > OUTLINE_PULSE[iRow + 1])
        iRow++;
    const OutlineRow &a = look.rows[iRow], &b = look.rows[iRow + 1];
    float k = (flPulse - OUTLINE_PULSE[iRow]) / (OUTLINE_PULSE[iRow + 1] - OUTLINE_PULSE[iRow]);
    OutlineLight light;
    for (int c = 0; c < 3; c++) {
        light.m_aTint[c] = std::lerp(a.tint[c], b.tint[c], k) / 255;
        for (int i = 0; i < OUTLINE_RINGS; i++) {
            light.m_aInside[i].m_aColour[c] = std::lerp(a.inside[i][c], b.inside[i][c], k) / 255;
            light.m_aOutside[i].m_aColour[c] = std::lerp(a.outside[i][c], b.outside[i][c], k) / 255;
        }
    }
    for (int i = 0; i < OUTLINE_RINGS; i++) {
        light.m_aInside[i].m_flPixels = look.insidePixels[i];
        light.m_aOutside[i].m_flPixels = look.outsidePixels[i];
    }
    return light;
}

// Part of the way from one outline to another.
OutlineLight Mix(const OutlineLight &from, const OutlineLight &to, float k)
{
    OutlineLight light;
    for (int c = 0; c < 3; c++)
        light.m_aTint[c] = std::lerp(from.m_aTint[c], to.m_aTint[c], k);
    for (int i = 0; i < OUTLINE_RINGS; i++)
        for (auto ring : {&OutlineLight::m_aInside, &OutlineLight::m_aOutside}) {
            (light.*ring)[i].m_flPixels = std::lerp((from.*ring)[i].m_flPixels, (to.*ring)[i].m_flPixels, k);
            for (int c = 0; c < 3; c++)
                (light.*ring)[i].m_aColour[c] = std::lerp((from.*ring)[i].m_aColour[c], (to.*ring)[i].m_aColour[c], k);
        }
    return light;
}

constexpr float EXIT_LOW[3] = {-13.90f, -5.58f, -5.53f}, EXIT_HIGH[3] = {-13.23f, -3.43f, -4.56f};  // DoorToBar (SM_Door02, StaticMeshActor_0)
constexpr float FOCUS_EXIT = 0.3f, FOCUS_BURST = 0.6f;

}  // namespace

bool PaintingHidden(const Search &search, float flLow[3], float flHigh[3])
{
    for (int i = 0; i < SPOT_COUNT; i++) {
        if (SPOTS[i].m_Kind != (search.m_bRestroom ? SpotKind::PAINTING_TOILET : SpotKind::PAINTING_BAR))
            continue;
        for (int k = 0; k < 3; k++) {
            flLow[k] = SPOTS[i].m_aGlowLow[k] + 0.01f;
            flHigh[k] = SPOTS[i].m_aGlowHigh[k] - 0.01f;
        }
        return (search.m_u8Paintings & (search.m_bRestroom ? 1 : 2)) == 0;
    }
    return false;
}

void DrawSearchGlow(const Search &search, const Scene &scene, const float *pflViewProjection, const float flEye[3])
{
    if (search.m_State != SearchState::EXPLORE && search.m_State != SearchState::STANDING)
        return;
    float flAcross = IsWidescreen() ? 0.75f : 1.0f;
    for (int i = 0; i <= DOOR_SPOT; i++) {
        bool bDoor = i == DOOR_SPOT;  // DoorToBar, after a loss
        if (bDoor ? !search.m_bRestroom : i >= SPOT_COUNT || SPOTS[i].m_Tint == Tint::NONE || !IsHere(search, SPOTS[i].m_Kind))
            continue;
        const Tint tint = bDoor ? Tint::GRAY : SPOTS[i].m_Tint;
        const float *pflLow = bDoor ? EXIT_LOW : SPOTS[i].m_aGlowLow, *pflHigh = bDoor ? EXIT_HIGH : SPOTS[i].m_aGlowHigh;
        bool bFocused = i == search.m_Look.m_Spot && search.m_State == SearchState::EXPLORE && !search.m_FirstEvent.m_bRunning;
        float flSinceExit = search.m_flClock - search.m_Look.m_flLeftAt;
        bool bLeaving = !bFocused && i == search.m_Look.m_LastSpot && flSinceExit < FOCUS_EXIT && !search.m_FirstEvent.m_bRunning;
        // A soul spot shows its hint while a soul is in it; the book pile and DoorToBar always (bShowHintOutlineWithoutAura), in grey.
        bool bHint = !search.m_FirstEvent.m_bRunning && (bDoor || SPOTS[i].m_Kind == SpotKind::BOOKS || (IsSoulSpot(SPOTS[i].m_Kind) && SpotOpen(search, i)));
        const int iLook = tint == Tint::GRAY ? 1 : tint == Tint::MIRROR ? 2 : 0;  // (the kinds' order in OutlineKind)
        if (bFocused || bLeaving) {
            // Focus: the 0.9 s heartbeat (low 0.75, peak 1.6) and the burst at its start; leaving, 0.3 s to the hint's blue
            // (ExitColor), dimmed by 0.55, and gone where no hint stays.
            float t = search.m_flClock - search.m_Look.m_flFocusedAt;
            float b = Pulse(t, 0.9f, 0.75f, 1.6f, 0.15f, 4.0f) + std::max(0.0f, 1 - t / FOCUS_BURST) * 0.5f;
            float k = bLeaving ? flSinceExit / FOCUS_EXIT : 0;
            b *= (1 - 0.55f * k) * (bHint ? 1 : 1 - k);
#ifdef SPOT_SHORT
            b = 1.2f;  // the test build: no beat, so the pictures of two builds can be compared
#endif
            DrawSceneGlow(scene, pflViewProjection, flEye, pflLow, pflHigh, Mix(OutlineAt(OUTLINE_FOCUS + iLook, b), OutlineAt(OUTLINE_HINT + iLook, b), k), flAcross);
        } else if (bHint) {
            // The hint: a 2.8 s heartbeat (low 0.45, peak 1.7).
            DrawSceneGlow(scene, pflViewProjection, flEye, pflLow, pflHigh, OutlineAt(OUTLINE_HINT + iLook, Pulse(search.m_flClock, 2.8f, 0.45f, 1.7f, 0.12f, 5.0f)), flAcross);
        }
    }
}

void DrawSearchAura(const Search &search, const float *pflViewProjection, const float flEye[3], double dblSeconds)
{
    if (search.m_State != SearchState::EXPLORE && search.m_State != SearchState::STANDING)
        return;
#ifdef SPOT_SHORT
    return;  // (nor flames)
#endif
    for (int i = 0; i < SPOT_COUNT; i++) {
        const Spot &spot = SPOTS[i];
        if (!IsSoulSpot(spot.m_Kind) || !SpotOpen(search, i))
            continue;
        bool bGlow = spot.m_Tint != Tint::NONE;  // (the wallet has no prop: its interact box)
        soulresult::DrawAura(pflViewProjection, flEye, bGlow ? spot.m_aGlowLow : spot.m_aLow, bGlow ? spot.m_aGlowHigh : spot.m_aHigh, i, dblSeconds);
    }
}

namespace {

// DA_Tips' order and its entries' text keys.
const char *const TIP_KEYS[TIP_COUNT] = {"SYS_MEMO_000", "SYS_MEMO_090", "SYS_MEMO_120", "SYS_MEMO_020", "SYS_MEMO_070", "SYS_MEMO_140",
                                         "SYS_MEMO_040", "SYS_MEMO_080", "SYS_DIALOGUE_FEMMEART_01", "SYS_MEMO_050", "SYS_MEMO_030",
                                         "SYS_DIALOGUE_FEMMEART_02", "SYS_MEMO_010", "SYS_MEMO_100", "SYS_DIALOGUE_FEMMEART_03",
                                         "SYS_MEMO_060", "SYS_MEMO_110"};

std::string TipText(const Ui &ui, int iTip, const char *pszPart)
{
    return Text(ui, (std::string(TIP_KEYS[iTip]) + pszPart).c_str());
}

// Breaks text into lines no wider than width pixels, at spaces (and its own line breaks).
std::vector<std::string> Wrap(const UiFont &font, const std::string &text, float flWidth)
{
    std::vector<std::string> lines;
    for (const std::string &paragraph : SplitLines(text)) {
        std::string line;
        size_t nAt = 0;
        while (nAt <= paragraph.size()) {
            size_t nSpace = paragraph.find(' ', nAt);
            std::string word = paragraph.substr(nAt, nSpace == std::string::npos ? std::string::npos : nSpace - nAt);
            std::string tried = line.empty() ? word : line + " " + word;
            if (!line.empty() && MeasureText(font, tried) > flWidth) {
                lines.push_back(line);
                line = word;
            } else {
                line = tried;
            }
            if (nSpace == std::string::npos)
                break;
            nAt = nSpace + 1;
        }
        lines.push_back(line);
    }
    return lines;
}

void DrawMemo(const Search &search, const Ui &ui, int iTip, float d);

// WB_TipsList over the whole screen: the dim (0.5), the board (DialogueBox_sub) under WB_Common_Frame with its heading
// "Notes" (Font_Heading 38, #2CCD84), the entries 3 across from 87 under the content's top (the content 130 / 150 in
// from the frame), the Back button bottom right. The PC's 480-unit entries in a 1584-unit scroll box are narrowed to
// the 4:3 screen (372 x 62); the rows 96 apart as on the PC (the 80-unit entry with the grid's 8 above and below).
void DrawNotes(const Search &search, const Ui &ui)
{
    float v = Smooth(search.m_flSeconds / NOTES_FADE);
    if (search.m_Notes.m_ClosingAt)
        v = 1 - Smooth((search.m_flSeconds - *search.m_Notes.m_ClosingAt) / NOTES_FADE);
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.5f * v});
    if (!search.m_Notes.m_bPicturesLoaded)
        return;
    DrawEventPicture(search.m_Notes.m_Board, 0, 0, 1440, 1080, v);
    if (search.m_Notes.m_Frame.m_Texture != 0)
        DrawScreenFrame(search.m_Notes.m_Frame.m_Texture, v);
    DrawEventPicture(search.m_Notes.m_Heading, 720 - 883 / 2.0f, 0, 883, 226, v);
    if (const UiFont *pH38 = FindFont(ui, "heading38"))
        DrawText(*pH38, Text(ui, "SYS_BAR_TIPS"), U(720), U(28) + pH38->m_flAscent, Align::CENTRE, {0x2C / 255.0f, 0xCD / 255.0f, 0x84 / 255.0f, v});
    const UiFont *pEntryFont = FindFont(ui, "main24plain");
    constexpr float LEFT = 130, WIDTH = 1440 - 260, TOP = 150 + 87 + 16, W = 372, H = 62;
    for (int i = 0; i < TIP_COUNT; i++) {
        float flCx = LEFT + WIDTH / 6 * static_cast<float>(2 * (i % 3) + 1), flTop = TOP + 96 * static_cast<float>(i / 3) + (96 - H) / 2;
        bool bFocused = i == search.m_Notes.m_iFocused;
        DrawImage(ui, bFocused ? "Base_Button_Hovered_" : "Base_Button_Normal_", U(flCx - W / 2), U(flTop), U(W), U(H), {1, 1, 1, v});
        if (pEntryFont != nullptr) {
            std::string label = search.m_aTipKnown[i] ? TipText(ui, i, "_TITLE") : "?????";
            // TextDefaultColor 3F3F45, TextNavigatedColor white.
            Colour colour = bFocused ? Colour{1, 1, 1, v} : Colour{0x3F / 255.0f, 0x3F / 255.0f, 0x45 / 255.0f, v};
            DrawText(*pEntryFont, label, U(flCx), std::round(U(flTop + H / 2 - 2) + (pEntryFont->m_flAscent - pEntryFont->m_flDescent) / 2), Align::CENTRE,
                     colour);
        }
    }
    // BackButton (SYS_05BTN_MNU_014) at the content's bottom right, B's glyph before it.
    if (const UiFont *pBack = FindFont(ui, "main28")) {
        const std::string &text = Text(ui, "SYS_05BTN_MNU_014");
        float flRight = U(1440 - 130 - 12), flBaseline = U(1080 - 150 - 4 - 14);
        float w = MeasureText(*pBack, text);
        DrawText(*pBack, text, flRight, flBaseline, Align::RIGHT, {0.91f, 0.91f, 0.91f, v});
        const UiFont *pGlyphs = FindFont(ui, "glyph28");
        float g = pGlyphs != nullptr ? MeasureText(*pGlyphs, "\u21d2") : 0;
        DrawButtonGlyph(ui, "glyph28", SDL_GAMEPAD_BUTTON_EAST, flRight - w - U(10) - g, flBaseline, v);
    }

    if (search.m_Notes.m_Open)
        DrawMemo(search, ui, *search.m_Notes.m_Open, Smooth((search.m_flSeconds - search.m_Notes.m_flOpenedAt) / 0.2f) * v);
}

// WB_TutorialDialog (the notes' and the rabbit's @ShowRabbitMemo).
void DrawMemo(const Search &search, const Ui &ui, int iTip, float d)
{
    if (search.m_Notes.m_bPicturesLoaded && d > 0)
        help::DrawNote(ui, search.m_Notes.m_Board, {TipText(ui, iTip, "_TITLE"), TipText(ui, iTip, "_TEXT")}, d);
}

}  // namespace

bool OnBarDrinkChoice(const Search &search)
{
    int aList[MAX_CHOICES];
    return search.m_State == SearchState::CHOICES && search.m_Stool.m_iFocused < ListChoices(search, aList) && aList[search.m_Stool.m_iFocused] == TO_DRINK;
}

void DrawSoul(const Search &search, const Ui &ui)
{
    const SoulPictures &p = search.m_Offer.m_Pictures;
    float flNow = search.m_flSeconds, t = flNow - search.m_Offer.m_flStepAt;
    float flOfferT = search.m_Offer.m_Step != OfferStep::OFFER ? 99 : !search.m_Offer.m_ChoiceShownAt ? -1 : flNow - *search.m_Offer.m_ChoiceShownAt;
    // The soul (PF_GHOST_A, 24 fps, each drawing held 3 frames): UpdateSoulTransform(150, 15) puts it 150 cm before the
    // camera, 15 up, facing it, at 0.1 (1116 units: 1.116 m); on the 90-degree walking view that is 0.372 of the screen's
    // width, 0.1 of its width above the middle.
    float flGhost = std::min(1.0f, !search.m_Offer.m_GhostGoneAt ? flNow / GHOST_FADE : 1 - (flNow - *search.m_Offer.m_GhostGoneAt) / GHOST_FADE);
    if (flGhost > 0) {
        int iFrame = static_cast<int>(search.m_flClock * 24) % 24 / 3;
        const EventPicture &g = p.m_aGhost[p.m_aGhost[iFrame].m_Texture != 0 ? iFrame : 0];  // (they are read one a frame)
        float flAcross = 640 + 2 * g_flSideRoom, flSize = flAcross * 1.116f / 3.0f, flCy = 240 - flAcross * 0.15f / 3.0f;
        if (g.m_Texture != 0)
            DrawTexture(g.m_Texture, 320 - flSize / 2, flCy - flSize / 2, flSize, flSize, 1, 1, {1, 1, 1, flGhost});
    }
    const UiFont *pMain24 = FindFont(ui, "main24");
    // The soul's line at the top (WB_MainGame_DialogueText), typed.
    if (pMain24 != nullptr && search.m_Offer.m_Step <= OfferStep::LAST_LINE && !search.m_Offer.m_bPraying) {
        float flFade = search.m_Offer.m_Step == OfferStep::OFFER && search.m_Offer.m_TakenHand == DONT_SWALLOW && search.m_Offer.m_GhostGoneAt ? 1 - Smooth((flNow - *search.m_Offer.m_GhostGoneAt) / GHOST_FADE) : 1;
        std::vector<std::string> lines = SpokenLines(*pMain24, Text(ui, SoulKey(search, search.m_Offer.m_Step == OfferStep::OFFER ? "010" : "020").c_str()));
        DrawSpoken(*pMain24, lines, U(20 + 25), static_cast<int>(search.m_Offer.m_flTyped), flFade);
    }
    // The drinking hand: its first drawing held through the line, then the drink.
    if (search.m_Offer.m_Step >= OfferStep::LAST_LINE && !search.m_Offer.m_bPraying && !p.m_Drink.empty() && (search.m_Offer.m_Step == OfferStep::LAST_LINE || t < 36 / 24.0f)) {  // gone after its 35 frames
        static constexpr int DRINK[35] = {0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 6, 7, 7, 7, 8, 8, 8, 9, 9, 9, 10, 10, 11, 11, 11};
        int iFrame = search.m_Offer.m_Step == OfferStep::LAST_LINE ? 0 : std::clamp(static_cast<int>(t * 24) - 1, 0, 34);
        const EventPicture &d = p.m_Drink[std::min<size_t>(static_cast<size_t>(DRINK[iFrame]), p.m_Drink.size() - 1)];
        DrawClipPicture(d, 1080);
    }
    if (search.m_Offer.m_bPraying)
        skill::Draw(search.m_Offer.m_Prayer, search.m_flSeconds - search.m_Offer.m_flPrayerAt, PrayerOf(search).m_flSeconds);
    if (search.m_Offer.m_Step == OfferStep::LAST_LINE && KeyOffered(search)) {
        float flBlack = search.m_Offer.m_bPraying ? Smooth((search.m_flSeconds - search.m_Offer.m_flPrayerAt - PrayerOf(search).m_flBlackAt) / PRAYER_BLACK) : 1 - Smooth((t - PRAYER_BLACK_HOLD) / PRAYER_BLACK);
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, flBlack});
    }
    if (search.m_Offer.m_Step != OfferStep::OFFER)
        return;
    // WB_CommonDialogue_ForSearch: 850 x 234 hanging from 304 below the middle (its box 985 wide), the soul's name on the
    // strip (Font_Heading 22.5, black), its effect under it (Font_Main 18, #00EC8B, wrapped at 810), the line.
    float flOut = search.m_Offer.m_TakenHand ? 1 - Smooth((flNow - search.m_Offer.m_flTakenAt) / SOUL_HANDS_OUT) : 1;
    if (flOfferT < 0)
        return;  // the line alone until A
    float flPanel = Smooth(flOfferT / 0.2f) * flOut;
    // (Drawn over the hands' drawings, under their labels: on 4:3 the left hand would cover the effect's first words.)
    auto drawPanel = [&]() {
        if (flPanel > 0) {
            float flBottom = 540 + 304, flTop = flBottom - 234;
            if (p.m_Box.m_Texture != 0)
                DrawTexture(p.m_Box.m_Texture, U(720 - 492.5f), U(flTop - 2), U(985), U(234), 1, 1, {1, 1, 1, flPanel});
            float y = flBottom - 9.075f - 50;
            if (p.m_Line.m_Texture != 0)
                DrawTexture(p.m_Line.m_Texture, U(720 - 453), U(y - 4), U(906), U(4), 1, 1, {1, 1, 1, flPanel});
            y -= 4;
            const UiFont *pSmall = FindFont(ui, "small");
            if (pSmall != nullptr) {
                std::vector<std::string> lines;
                for (const std::string &part : SplitLines(Text(ui, SoulKey(search, "TEXT").c_str())))
                    for (const std::string &wrapped : Wrap(*pSmall, part, U(810)))
                        lines.push_back(wrapped);
                float h = static_cast<float>(lines.size()) * pSmall->m_flLineHeight;
                float flTy = U(y - 53) - h / 2;
                for (const std::string &line : lines) {
                    DrawText(*pSmall, line, U(720 - 425 + 20), std::round(flTy + pSmall->m_flAscent), Align::LEFT, {0, 0xEC / 255.0f, 0x8B / 255.0f, flPanel});
                    flTy += pSmall->m_flLineHeight;
                }
            }
            y -= 106 + 38;
            if (p.m_Obi.m_Texture != 0)
                DrawTexture(p.m_Obi.m_Texture, U(720 - 285), U(y), U(570), U(38), 1, 1, {1, 1, 1, flPanel});
            if (const UiFont *pHeading = FindFont(ui, "heading22"))
                DrawText(*pHeading, Text(ui, SoulKey(search, "NAME").c_str()), U(720), std::round(U(y + 19) + (pHeading->m_flAscent - pHeading->m_flDescent) / 2),
                         Align::CENTRE, {0, 0, 0, flPanel});
        }
    };
    // WB_Choise: the hands sliding up; "Don't swallow" on the left, "Swallow" with its cost on the right.
    if (p.m_Wait.empty()) {
        drawPanel();
        return;
    }
    float flSlide = 400 * (1 - Smooth(flOfferT / SOUL_HANDS_IN));
    float flSince = flNow - search.m_Offer.m_flTakenAt;
    float flDoneAt = search.m_Offer.m_TakenHand == DONT_SWALLOW ? SOUL_NO_DONE : SOUL_YES_DONE;
    float flHands = search.m_Offer.m_TakenHand ? 1 - std::clamp((flSince - flDoneAt) / SOUL_HANDS_OUT, 0.0f, 1.0f) : 1;
    if (flHands <= 0) {
        drawPanel();
        return;
    }
    // DisablePressRight (the coins or the place do not suffice): the right label and hand at 0.7.
    float flRightDim = CanSwallowSoul(search) ? 1.0f : 0.7f;
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    for (int iSide = 0; iSide < 2; iSide++) {
        bool bChosen = search.m_Offer.m_TakenHand == iSide;
        Pinned pinned(iSide == 0 ? Side::LEFT : Side::RIGHT);
        float y = flSlide - 60 * Smooth(search.m_Offer.m_aRaised[iSide]);
        const std::vector<EventPicture> &act = iSide == 0 ? p.m_No : p.m_Yes;
        const EventPicture *pPicture;
        if (bChosen && !act.empty()) {
            int iFrame = std::max(0, static_cast<int>(flSince * 24) - 1);
            int iSlice = iSide == 0 ? NO_SLICES[std::min(iFrame, 31)] : YES_SLICES[std::min(iFrame, 14)];
            pPicture = &act[std::min<size_t>(static_cast<size_t>(iSlice), act.size() - 1)];
        } else {
            int iFrame = static_cast<int>(flOfferT * 24) % 24;
            pPicture = &p.m_Wait[std::min<size_t>(static_cast<size_t>(WAIT_SLICES[iFrame]), p.m_Wait.size() - 1)];
        }
        if (iSide == 0)
            DrawHand(*pPicture, -810, 500 + y, 1974, 1060, !bChosen, flHands);
        else
            DrawHand(*pPicture, 1440 - 1120, 500 + y, 1884, 1056, false, flHands * flRightDim);
    }
    glDisable(GL_ALPHA_TEST);
    drawPanel();
    for (int iSide = 0; iSide < 2; iSide++) {
        bool bFocused = search.m_Offer.m_TakenHand ? search.m_Offer.m_TakenHand == iSide : search.m_Offer.m_iFocusedHand == iSide;
        Pinned pinned(iSide == 0 ? Side::LEFT : Side::RIGHT);
        float y = flSlide - 60 * Smooth(search.m_Offer.m_aRaised[iSide]);
        if (iSide == 0) {
            DrawHandLabel(ui, p.m_aLeft[bFocused ? 1 : 0], "SYS_05BTN_DRK_SOUL_010", 222, 875 + y, 496.5f, 113, 222, 4, flHands);
            continue;
        }
        // "Swallow" with its cost, dimmed when the coins do not cover it.
        DrawCostLabel(ui, &p.m_aRight[bFocused ? 1 : 0], &p.m_Coin, "SYS_05BTN_DRK_SOUL_000", SoulCost(search), 1310, 866 + y, 800, 1268, -4, bFocused,
                      CanSwallowSoul(search), flHands);
    }
}

// Text at a size of its own (as the battle's): the font's baked pixels scaled to size, on the baseline at (x, y).
static void ScaledText(const UiFont *pFont, const std::string &text, float x, float flBaseline, float flSize, Align align, Colour colour)
{
    float k = flSize / pFont->m_flPixels;
    glPushMatrix();
    glTranslatef(x, flBaseline, 0);
    glScalef(k, k, 1);
    DrawText(*pFont, text, 0, 0, align, colour);
    glPopMatrix();
}

// WB_Coin in WB_SearchMode (anchored at the left edge's middle, offset (-32, -275.5)): the strip with its emblem, the
// count (Amarante 40.5, centred) popping each step (Update: 1.2 times, back over 0.05 s), and "+50" over it
// (ShowChangeValue: up 30 units and in over 0.25 s, out over 0.85 to 1 s).
void DrawCoinPanel(const Search &search, const Ui &ui)
{
    const EventPicture &obi = search.m_Offer.m_bShowsCoins ? search.m_Offer.m_Pictures.m_MoneyObi : search.m_Rabbit.m_Pictures.m_MoneyObi;
    if (obi.m_Texture == 0 || !search.m_CoinPanel.m_ShownAt)
        return;
    float flIn = search.m_flClock - *search.m_CoinPanel.m_ShownAt;
    if (!search.m_CoinPanel.Open())
        flIn = std::min(flIn, COIN_IN - 2 * (search.m_flClock - *search.m_CoinPanel.m_HiddenAt));
    if (flIn <= 0.25f)
        return;
    float flSlide = std::clamp((flIn - 0.25f) / 0.3f, 0.0f, 1.0f), a = std::clamp((flIn - 0.25f) / 0.1f, 0.0f, 1.0f);
    Pinned pinned(Side::LEFT);
    float x = -32 - 500 * (1 - Smooth(flSlide)), flTop = 540 - 275.5f;
    DrawEventPicture(obi, x, flTop, 456, 107.5f, a);
    const UiFont *pScore = FindFont(ui, "score");
    if (pScore == nullptr)
        return;
    float flPop = 1;
    if (search.m_CoinPanel.m_CountedAt) {
        float flSince = search.m_flClock - *search.m_CoinPanel.m_CountedAt;
        int iChange = std::abs(search.m_CoinPanel.m_iTo - search.m_CoinPanel.m_iFrom), iStep = std::max(1, (iChange + 24) / 25);
        // Each step restarts Update (1.2 times, back to 1 over 0.05 s): from the last step's time.
        int iSteps = (iChange + iStep - 1) / iStep, iDone = std::min(iSteps, static_cast<int>(flSince / COIN_TICK));
        if (iDone >= 1)
            flPop = 1 + 0.2f * (1 - std::min(1.0f, (flSince - static_cast<float>(iDone) * COIN_TICK) / 0.05f));
        float c = std::clamp(flSince / 0.25f, 0.0f, 1.0f) * (1 - std::clamp((flSince - 0.85f) / 0.15f, 0.0f, 1.0f));
        if (c > 0) {
            char szText[16];
            std::snprintf(szText, sizeof szText, "%+d", search.m_CoinPanel.m_iTo - search.m_CoinPanel.m_iFrom);
            ScaledText(pScore, szText, U(x + 228 + 75), U(flTop + 78 - 50 + 30 * (1 - Smooth(std::min(1.0f, flSince / 0.25f)))), U(75),
                      Align::CENTRE, {1, 1, 1, a * c});
        }
    }
    ScaledText(pScore, std::to_string(CoinShown(search)), U(x + 228), U(flTop + 78), U(75 * flPop), Align::CENTRE, {1, 1, 1, a});
}

void DrawSaveToast(const Ui &ui, float flSeconds, bool bSaved)
{
    // The band 640 x 52 units, 200 of it off the left edge, 60 up from the bottom; its text centred from 216 to 600. In:
    // from 300 to the left in 0.15 s. Out: 400 to the left in 0.25 s, gone in 0.3. (The time between is not read: 2 s.)
    constexpr float IN = 0.15f, HOLD = 2.0f, OUT_MOVE = 0.25f, OUT_FADE = 0.3f;
    const UiFont *pHeading = FindFont(ui, "heading");
    float flOut = flSeconds - IN - HOLD;
    if (flSeconds < 0 || flOut >= OUT_FADE || pHeading == nullptr)
        return;
    float flShift = flOut < 0 ? -300 * (1 - Smooth(flSeconds / IN)) : -400 * Smooth(flOut / OUT_MOVE);
    float a = flOut < 0 ? Smooth(flSeconds / IN) : 1 - Smooth(flOut / OUT_FADE);
    float x = -200 + flShift, y = 1080 - 60 - 52;
    Begin2D();
    glTranslatef(-g_flSideRoom, 0, 0);
    DrawImage(ui, "DialogueBox_Obi_White", U(x), U(y), U(640), U(52), {1, 1, 1, a});
    DrawText(*pHeading, Text(ui, bSaved ? "SYS_AUTOSAVE_000" : "SAVE_FAILED"), std::round(U(x + (216 + 600) / 2.0f)),
             std::round(U(y + 26) + (pHeading->m_flAscent - pHeading->m_flDescent) / 2), Align::CENTRE, {0, 0, 0, a});
    End2D();
}

// WB_ItemGet's key and panel, and the sequence's key image and white out (CS_Search_GetKey_Silver).
static void DrawKey(const Search &search, const Ui &ui)
{
    float t = search.m_flSeconds;
    auto drawKey = [&](float flCx, float flCy, float flHeight, float flAlpha) {  // the item (900 x 1600) turned 45 degrees about its middle
        if (search.m_Key.m_Image.m_Texture == 0)
            return;
        float h = U(flHeight), w = h * 900.0f / 1600.0f;
        glPushMatrix();
        glTranslatef(U(flCx), U(flCy), 0);
        glRotatef(45, 0, 0, 1);
        DrawTexture(search.m_Key.m_Image.m_Texture, -w / 2, -h / 2, w, h, 1, 1, {1, 1, 1, flAlpha});
        glPopMatrix();
    };
    if (search.m_Key.m_Step <= KeyStep::TO_BLACK) {
        // The vomit clip over the screen, at 24 a second from its first frame, its last frame held; then the item's image.
        int iFrame = std::clamp(static_cast<int>((t - KEY_CLIP_AT) * 24), 0, VOMIT_FRAMES - 1);
        if (search.m_Key.m_Step == KeyStep::TO_BLACK || t >= KEY_CLIP_AT) {
            int iDrawing = -1;
            for (const auto &change : VOMIT_CHANGES)
                if (search.m_Key.m_Step == KeyStep::TO_BLACK || iFrame >= change[0])
                    iDrawing = change[1];
            if (iDrawing == -2) {
                DrawRectangle(0, 0, 640, 480, {0, 0, 0, 1});
            } else if (iDrawing >= 0 && static_cast<size_t>(iDrawing) < search.m_Key.m_Vomit.size()) {
                DrawClipPicture(search.m_Key.m_Vomit[static_cast<size_t>(iDrawing)], CLIP_HEIGHT);
            }
        }
    }
    if (search.m_Key.m_Step == KeyStep::VOMIT && t >= KEY_REVEAL_AT) {
        // T_KEY_I_00_SilverKey at (57.8%, 44.4%), 93.4% of the screen's height, 45 degrees, fading in over 0.7 s.
        drawKey(1440 * 0.578f, 1080 * 0.444f, 1080 * 0.934f, Smooth((t - KEY_REVEAL_AT) / KEY_IMAGE_FADE));
    } else if (search.m_Key.m_Step == KeyStep::TO_BLACK) {
        drawKey(1440 * 0.578f, 1080 * 0.444f, 1080 * 0.934f, 1);
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, Smooth((t - search.m_Key.m_flStepAt) / KEY_BLACK)});  // @WhiteOut 0.35 with Color black
    } else if (search.m_Key.m_Step == KeyStep::ITEM_PANEL) {
        // WB_ItemGet: the 0.5 black, the item (600 units square in a scale box at 720, 340) turned 45 degrees, the panel
        // (WB_CommonDialogue_ForSearch: 850 x 234 hanging from 304 below the middle) with the item's name on its strip and its
        // text, and OK (380 x 56, 384 below the middle). It comes up out of the white.
        float flIn = Smooth((t - search.m_Key.m_flStepAt) / ITEM_BLACK_OUT);
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.5f});
        drawKey(720, 340, 600, 1);
        float flBottom = 540 + 304, flTop = flBottom - 234;
        DrawImage(ui, "daialgue_0316", U(720 - 492.5f), U(flTop - 2), U(985), U(234));
        if (const UiFont *pSmall = FindFont(ui, "small")) {
            std::vector<std::string> lines;
            for (const std::string &part : SplitLines(Text(ui, search.m_Key.m_bFromTable && search.m_Key.m_u8Item == GODDESS_FRAGMENT ? "SYS_00KEY_03_01" : search.m_Key.m_bIsGold ? "SYS_00KEY_02_01" : "SYS_00KEY_01_01")))
                for (const std::string &wrapped : Wrap(*pSmall, part, U(810)))
                    lines.push_back(wrapped);
            float flTy = U(flBottom - 9.075f - 54) - static_cast<float>(lines.size()) * pSmall->m_flLineHeight / 2;
            for (const std::string &line : lines) {
                DrawText(*pSmall, line, U(720), std::round(flTy + pSmall->m_flAscent), Align::CENTRE, {1, 1, 1, 1});
                flTy += pSmall->m_flLineHeight;
            }
        }
        float y = flBottom - 9.075f - 50 - 4 - 106 - 38;
        DrawImage(ui, "DialogueBox_Obi_White", U(720 - 285), U(y), U(570), U(38));
        if (const UiFont *pHeading = FindFont(ui, "heading22"))
            DrawText(*pHeading, Text(ui, search.m_Key.m_bFromTable && search.m_Key.m_u8Item == GODDESS_FRAGMENT ? "SYS_00KEY_03_00" : search.m_Key.m_bIsGold ? "SYS_00KEY_02_00" : "SYS_00KEY_01_00"), U(720), std::round(U(y + 19) + (pHeading->m_flAscent - pHeading->m_flDescent) / 2), Align::CENTRE,
                     {0, 0, 0, 1});
        float flOkTop = 540 + 384 - 28;
        DrawImage(ui, "Base_Button_Hovered_", U(720 - 190), U(flOkTop), U(380), U(56));
        if (const UiFont *pOk = FindFont(ui, "main24plain"))
            DrawText(*pOk, Text(ui, "SYS_05BTN_MNU_060"), U(720), std::round(U(flOkTop + 28 - 2) + (pOk->m_flAscent - pOk->m_flDescent) / 2), Align::CENTRE, {1, 1, 1, 1});
        if (flIn < 1 && !search.m_Key.m_bFromTable)
            DrawRectangle(0, 0, 640, 480, {0, 0, 0, 1 - flIn});  // @HideWhiteOut 0.3
    }
}

void DrawSearchUi(const Search &search, const Ui &ui)
{
    Begin2D();
    // The player's hand (WB_PlayerAnimation over the whole screen): the glass up (MaxFrame=1 before the line, then 24
    // frames 0.1 s in), and the drink at 1.9 s (35 frames; its last slices are empty: the hand gone). The cheers hand is
    // at the right edge, kept on the 4:3 screen; the drink is in the middle.
    if (Toasting(search) && search.m_Toast.m_bLoaded && !search.m_Toast.m_PlayerCheer.empty() && !search.m_Toast.m_PlayerDrink.empty()) {
        float t = search.m_flSeconds;
        if (t < TOAST_PLAYER_DRINK) {
            int iFrame = std::clamp(static_cast<int>((t - TOAST_PLAYER_CHEER) * 24) - 1, 0, 23);
            DrawClipPicture(search.m_Toast.m_PlayerCheer[std::min<size_t>(static_cast<size_t>(PLAYER_CHEER_SLICES[iFrame]), search.m_Toast.m_PlayerCheer.size() - 1)],
                            1080, 1, ClipSide::RIGHT);
        } else {
            int iFrame = std::clamp(static_cast<int>((t - TOAST_PLAYER_DRINK) * 24) - 1, 0, 34);
            DrawClipPicture(search.m_Toast.m_PlayerDrink[std::min<size_t>(static_cast<size_t>(PLAYER_DRINK_SLICES[iFrame]), search.m_Toast.m_PlayerDrink.size() - 1)], 1080);
        }
    }
    const UiFont *pMain24 = FindFont(ui, "main24");
    const UiFont *pPlain24 = FindFont(ui, "main24plain");
    const UiFont *pMain28 = FindFont(ui, "main28");
    const UiFont *pMain36 = FindFont(ui, "main36");
    const UiFont *pHeading = FindFont(ui, "heading");

    if (search.m_State == SearchState::EXPLORE || search.m_State == SearchState::STANDING || search.m_State == SearchState::RABBIT) {
        // WB_SearchLevelRoundBanner: the white band 500 x 34.5 units, its right edge 50 in from the screen's, 207 down;
        // "Level 1" and "Round 1" on it in Font_Heading, black, 20 units apart.
        float flRight = U(1440 - 50) + g_flSideRoom, flTop = U(207), w = U(500), h = U(34.5f);
        DrawImage(ui, "DialogueBox_Obi_White", flRight - w, flTop, w, h);
        if (pHeading != nullptr) {
            // Word and number drawn apart: the font's own space is 2 pixels at this size, and the number runs into
            // the word on a TV (the PC draws it at 21 pixels, where the space shows).
            float flSpace = std::round(pHeading->m_flPixels * 0.45f);
            auto width = [&](const char *pszWord, int iNumber) {
                return MeasureText(*pHeading, pszWord) + flSpace + MeasureText(*pHeading, std::to_string(iNumber));
            };
            auto draw = [&](const char *pszWord, int iNumber, float x, float flBaseline) {
                DrawText(*pHeading, pszWord, x, flBaseline, Align::LEFT, {0, 0, 0, 1});
                DrawText(*pHeading, std::to_string(iNumber), x + MeasureText(*pHeading, pszWord) + flSpace, flBaseline, Align::LEFT, {0, 0, 0, 1});
            };
            float flTotal = width("Level", search.m_iLevel) + U(20) + width("Round", search.m_iRound);
            float x = flRight - w / 2 - flTotal / 2, flBaseline = flTop + h / 2 + (pHeading->m_flAscent - pHeading->m_flDescent) / 2;
            draw("Level", search.m_iLevel, x, flBaseline);
            draw("Round", search.m_iRound, x + width("Level", search.m_iLevel) + U(20), flBaseline);
        }
        DrawMenuButton(ui);

        // WB_InteractInputButton: the box 492 x 58.5 units, 200 up from the bottom, the A glyph and "Talk".
        if (search.m_Look.m_flPromptShown > 0 && search.m_Look.m_pszPromptKey != nullptr && pPlain24 != nullptr) {
            float a = Smooth(search.m_Look.m_flPromptShown);
            float flW2 = U(492), flH2 = U(58.5f), x = U(720) - flW2 / 2, y = U(1080 - 200) - flH2 / 2;
            DrawImage(ui, "daialgue_0316", x, y, flW2, flH2, {1, 1, 1, a});
            const std::string &talk = Text(ui, search.m_Look.m_pszPromptKey);
            const UiFont *pGlyphs = FindFont(ui, "glyph30");
            float flGlyphWidth = pGlyphs != nullptr ? MeasureText(*pGlyphs, "⇓") : 0;
            float flTotal = flGlyphWidth + U(12) + MeasureText(*pPlain24, talk);
            float flLeft = U(720) - flTotal / 2, flBaseline = std::round(y + flH2 / 2 + (pPlain24->m_flAscent - pPlain24->m_flDescent) / 2);
            DrawButtonGlyph(ui, "glyph30", SDL_GAMEPAD_BUTTON_SOUTH, flLeft, flBaseline + 1, a);
            DrawText(*pPlain24, talk, flLeft + flGlyphWidth + U(12), flBaseline + U(5) - 2, Align::LEFT, {1, 1, 1, a});
        }
    }

    // Her line (WB_MainGame_DialogueText at the top: Font_Main 24 with its glow, centred, fading in), with the wait
    // arrow bobbing under it once it is all there.
    bool bLineShown = search.m_State == SearchState::LINE || search.m_State == SearchState::CHOICES ||
                     (search.m_State == SearchState::LEAVING && search.m_flSeconds < PRESSED_SECONDS);
    if (bLineShown && pMain24 != nullptr) {
        float flOpacity = search.m_State == SearchState::LINE ? Smooth(search.m_flSeconds / LINE_FADE) : 1;
        std::vector<std::string> lines = SpokenLines(*pMain24, Text(ui, LineKey(search.m_Stool.m_iLine).c_str()));
        float y = U(20 + 25);
        int iLength = CountCharacters(LineText(search));
        if (search.m_State == SearchState::LINE && search.m_Stool.m_flTyped >= static_cast<float>(iLength))
            DrawWaitArrow(ui, lines, y,
                          std::max(0.0f, search.m_flSeconds - static_cast<float>(std::max(0, iLength - 1)) / settings::CharactersPerSecond()), flOpacity);
        DrawSpoken(*pMain24, lines, y, search.m_State == SearchState::LEAVING ? -1 : static_cast<int>(search.m_Stool.m_flTyped), flOpacity);
    }

    // WB_ChoiseSimple: the buttons (469.5 x 81.5 units) in a column in the middle of the screen; grey with dark text,
    // the focused one red with white text, pressed darker.
    bool bKeyChoice = search.m_State == SearchState::KEY_TALK && search.m_KeyTalk.m_Step == KeyTalk::Step::CHOICE;  // CS_EVENT_030_00's two
    if ((search.m_State == SearchState::CHOICES || bKeyChoice || (search.m_State == SearchState::LEAVING && search.m_flSeconds < PRESSED_SECONDS)) &&
        pMain28 != nullptr) {
        float w = U(469.5f), h = U(81.5f), flGap = U(12);
        int aList[MAX_CHOICES] = {};
        int iCount = bKeyChoice ? 2 : ListChoices(search, aList);
        float flTop = 240 - (static_cast<float>(iCount) * h + static_cast<float>(iCount - 1) * flGap) / 2;
        for (int i = 0; i < iCount; i++) {
            float x = 320 - w / 2, y = flTop + static_cast<float>(i) * (h + flGap);
            bool bFocused = i == search.m_Stool.m_iFocused;
            const char *pszImage = !bFocused ? "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Normal"
                                : search.m_State == SearchState::LEAVING ? "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Pressed"
                                                                       : "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Hovered";
            DrawImage(ui, pszImage, x, y, w, h);
            Colour text = bFocused ? Colour{1, 1, 1, 1} : Colour{0x4B / 255.0f, 0x50 / 255.0f, 0x5A / 255.0f, 1};
            DrawFittedText(*pMain28, Text(ui, bKeyChoice ? KEY_CHOICE_KEYS[i] : ChoiceKey(search, aList[i])), 320, y + h / 2, w - U(40), text);
            if (!bKeyChoice && aList[i] == TO_DRINK)
                help::DrawMark(ui, 720 + 469.5f / 2 + 30, (y + h / 2) / U(1), 102, bFocused, 1);
        }
    }

    // The first event's lines, at the top as hers in the bar.
    if (search.m_Spoken.m_pszKey != nullptr && pMain24 != nullptr) {
        float flOpacity = Smooth((search.m_flSeconds - search.m_Spoken.m_flStartedAt) / LINE_FADE);
        if (search.m_Spoken.m_FadingFor)
            flOpacity = 1 - Smooth(*search.m_Spoken.m_FadingFor / LINE_FADE);
        if (Toasting(search))
            flOpacity = std::min(1.0f, 1 - FadeAmount(search));
        std::vector<std::string> lines = SpokenLines(*pMain24, Text(ui, search.m_Spoken.m_pszKey));
        float y = U(20 + 25);
#ifdef TITLE_TEST
        if (search.m_Toast.m_bLoaded && pMain24 != nullptr)
            DrawText(*pMain24, "toast read in " + std::to_string(search.m_Toast.m_flLoadSeconds) + " s", 20, 460, Align::LEFT, {1, 1, 0, 1});
#endif
        // The seated lines before the toast wait for A (the arrival's and the toast's are Auto: no arrow).
        int iLength = EventLineLength(search);
        if (((search.m_State == SearchState::EVENT_SEAT && search.m_FirstEvent.m_iSeatedLine < 2) || search.m_State == SearchState::BAR_TALK ||
             (search.m_State == SearchState::KEY_TALK && search.m_KeyTalk.m_Step != KeyTalk::Step::CHOICE && search.m_KeyTalk.m_Step != KeyTalk::Step::LEAVING) ||
             (search.m_State == SearchState::STORY && search.m_Plot.m_bLineWaits)) &&
            search.m_Spoken.m_flTyped >= static_cast<float>(iLength))
            DrawWaitArrow(ui, lines, y,
                          std::max(0.0f, search.m_flSeconds - search.m_Spoken.m_flStartedAt - static_cast<float>(std::max(0, iLength - 1)) / settings::CharactersPerSecond()),
                          flOpacity);
        DrawSpoken(*pMain24, lines, y, static_cast<int>(search.m_Spoken.m_flTyped), flOpacity);
    }

    // The move guide (@ShowInputGuide Move, gone once walking): the left stick's glyph (the PC shows WASD) and "Move" in
    // the interact prompt's box.
    if (search.m_FirstEvent.m_bMoveGuide && search.m_State == SearchState::EXPLORE && pPlain24 != nullptr) {
        float flW2 = U(492), flH2 = U(58.5f), x = U(720) - flW2 / 2, y = U(1080 - 200) - flH2 / 2;
        DrawImage(ui, "daialgue_0316", x, y, flW2, flH2);
        const std::string &move = Text(ui, "SYS_05BTN_MOV_000");
        const UiFont *pGlyphs = FindFont(ui, "glyph30");
        float flGlyphWidth = pGlyphs != nullptr ? MeasureText(*pGlyphs, "\u21f1") : 0;
        float flTotal = flGlyphWidth + U(12) + MeasureText(*pPlain24, move);
        float flLeft = U(720) - flTotal / 2, flBaseline = std::round(y + flH2 / 2 + (pPlain24->m_flAscent - pPlain24->m_flDescent) / 2);
        DrawButtonGlyph(ui, "glyph30", SDL_GAMEPAD_BUTTON_LEFT_STICK, flLeft, flBaseline + 1, 1);
        DrawText(*pPlain24, move, flLeft + flGlyphWidth + U(12), flBaseline + U(5) - 2, Align::LEFT, {1, 1, 1, 1});
    }

    if (search.m_State == SearchState::NOTES)
        DrawNotes(search, ui);
    if (search.m_State == SearchState::SOUL && search.m_Offer.m_bPicturesLoaded)
        DrawSoul(search, ui);
    if (search.m_State == SearchState::SOUL && search.m_Offer.m_Step == OfferStep::RESULT)
        soulresult::Draw(ui);

    DrawCoinPanel(search, ui);

    // The approach message (WB_ApproachMessage: Font_Main with its glow outline, centred), in while standing in its trigger.
    if (search.m_Approach.m_Shown && pMain28 != nullptr) {
        float a = Smooth((search.m_flClock - search.m_Approach.m_flShownAt) / APPROACH_FADE);
        if (search.m_Approach.m_StandingIn != search.m_Approach.m_Shown)
            a = std::min(a, 1 - Smooth((search.m_flClock - search.m_Approach.m_flLeftAt) / APPROACH_FADE));
        if (a > 0)
            DrawText(*pMain28, Text(ui, APPROACHES[*search.m_Approach.m_Shown].m_pszKey), 320, U(1080 - 290), Align::CENTRE, {1, 1, 1, a},
                     {0, 0, 0, 0.8f * a});
    }

    // The black belt (WB_MessageBlackBelt) across the middle, fading in and out.
    if (search.m_Belt.m_pszKey != nullptr && pMain36 != nullptr) {
        float t = search.m_Belt.m_flSeconds;
        float a = std::min(Smooth(t / BELT_FADE), 1 - Smooth((t - (BELT_SECONDS - BELT_FADE)) / BELT_FADE));
        float h = U(243 * 0.75f);
        DrawImage(ui, "Bacchus_GUI_28_MessageObi", 0, 240 - h / 2, 640, h, {1, 1, 1, a});
        DrawText(*pMain36, Text(ui, search.m_Belt.m_pszKey), 320, 240 + (pMain36->m_flAscent - pMain36->m_flDescent) / 2, Align::CENTRE, {1, 1, 1, a},
                 {0, 0, 0, 0.8f * a});
    }

    // The rabbit's note over the belt as it goes.
    if (search.m_State == SearchState::RABBIT && search.m_Rabbit.m_Note && search.m_Rabbit.m_NoteOpenedAt) {
        float d = Smooth((search.m_flSeconds - *search.m_Rabbit.m_NoteOpenedAt) / NOTES_FADE);
        if (search.m_Rabbit.m_NoteClosingAt)
            d = 1 - Smooth((search.m_flSeconds - *search.m_Rabbit.m_NoteClosingAt) / NOTES_FADE);
        DrawMemo(search, ui, *search.m_Rabbit.m_Note, d);
    }
    float flFade = FadeAmount(search);
    if (flFade > 0)
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, flFade});
    if (search.m_State == SearchState::KEY)
        DrawKey(search, ui);  // over the 3D's fade: the clip and the item's image are not dimmed by it
    if (search.m_State == SearchState::STORY)
        story::DrawOverlay(search, ui);  // over the fade: a scene's panel, its lines on black and its choices
    End2D();
}
