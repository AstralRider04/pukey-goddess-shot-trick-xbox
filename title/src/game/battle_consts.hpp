// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// battle.cpp's places and times, from the PC game's actors, widgets and scripts (docs/battle/).
#pragma once

#include "graphics/ui.hpp"

namespace battle_consts {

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
constexpr float RESHOW = 0.5f;              // a Change: the shelf up, new bottles down 0.5 s later
constexpr float GLASSES_AT = 0.4f, LOCK_END = 0.4f + 0.61f;
constexpr float SHUFFLE_LENGTH = 1.1667f, PICK_OPENS = 0.8f;
constexpr float PICK_FLIPBOOK = 0.375f, PICK_WAIT = 0.5f, FEMME_PICKS = 0.5f, FEMME_WAIT = 0.5f, BOTH_WAIT = 0.2f;
constexpr float CHEERS_AT = 0.4167f, DRINK_AT = 2.375f, DRINK_SE = 0.22f;
constexpr float RESULT_DELAY = 2 / 24.0f, DRINK_HOLD = 0.75f + 8 / 24.0f, APPLY_DELAY = 0.033f, JUDGE_HOLD = 1.0f, JUDGE_OUT = 0.25f;
constexpr float CENTRE_MOVE = 0.3f, DRAW_CARD = 0.5f;

}  // namespace battle_consts
