# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""What the story from level 2 on needs from the game: the text keys (make_story_ui.py), the voice lines
and sounds (make_story_audio.py). Read off the scripts of the chain (chobi_src: CS_EVENT_040_01 to _240, END02 to END10,
CHALLENGE, CS_Search_GetKey_Gold)."""

EVENT = (["EVE_040_020", "EVE_040_030", "EVE_050_000", "EVE_050_010", "EVE_050_013", "EVE_050_015", "EVE_050_020", "EVE_050_030",
          "EVE_060_000", "EVE_060_010", "EVE_060_020", "EVE_060_050", "EVE_070_000", "EVE_070_010", "EVE_080_000"] +
         [f"EVE_110_{n:03d}" for n in (0, 10, 20, 30, 40)] +
         [f"EVE_120_{n:03d}" for n in (0, 10, 20, 30, 40, 50, 60)] +
         ["EVE_120_CHOICE_CLOSE", "EVE_120_CHOICE_CONTINUE", "EVE_120_CHOICE_DOOR"] +
         [f"EVE_200_{n:03d}" for n in (0, 10, 20, 30, 40, 50, 60, 80, 90, 100, 110)] +
         ["EVE_220_000", "EVE_220_000_00", "EVE_220_000_01", "EVE_220_000_02", "EVE_220_010", "EVE_220_020", "EVE_220_025",
          "EVE_220_030", "EVE_220_035", "EVE_220_040", "EVE_220_050", "EVE_220_060", "EVE_220_070", "EVE_220_080",
          "EVE_220_CHOICE_CONTINUE", "EVE_220_CHOICE_END08"] +
         ["EVE_230_000", "EVE_230_030", "EVE_230_040", "EVE_230_050"] + [f"EVE_240_{n:03d}" for n in range(0, 90, 10)] +
         ["EVE_240_CHOICE_CLOSE", "EVE_240_CHOICE_CONTINUE", "EVE_240_CHOICE_NO", "EVE_240_CHOICE_YES",
          "EVE_CHALLENGE_000_000", "EVE_CHALLENGE_000_010", "EVE_CHALLENGE_100_000", "EVE_CHALLENGE_100_010", "EVE_CHALLENGE_100_020"] +
         [f"EVE_END02_{n:03d}" for n in (0, 10, 20, 30, 40, 45, 50, 60, 70)] +
         [f"EVE_END03_{n:03d}" for n in (0, 10, 20, 30, 40, 50, 60)] + ["EVE_END04_010", "EVE_END04_020"] +
         [f"EVE_END08_{n:03d}" for n in (0, 10, 20, 30, 40, 50)] + ["EVE_END09_000", "EVE_END09_010"] +
         ["EVE_END10_000", "EVE_END10_001", "EVE_END10_002", "EVE_END10_003", "EVE_END10_004", "EVE_END10_010"] +
         # END05, END06, END07, CS_EVENT_GoddessFragment_00 (EVE_110_010) and
         # the back room's door (EVE_080_000 is above).
         ["EVE_END05_000", "EVE_END05_010", "EVE_END06_000", "EVE_END06_010", "EVE_END07_000", "EVE_END07_010", "EVE_END07_020", "EVE_110_010"] +
         # CS_EVENT_090_00 and _01, _100_00
         [f"EVE_090_{n:03d}" for n in (0, 10, 20, 33, 35, 36, 40, 50, 60)] + [f"EVE_100_{n:03d}" for n in (0, 10, 20, 30)])
# The endings' names, words and headings (END_000 is in make_ui already).
ENDINGS = [f"END_{n:03d}" for n in range(10, 101, 10)] + [f"END_{n:03d}_VOICE" for n in range(10, 101, 10)] + \
          ["END_HEADING_TRUE", "END_HEADING_TRUE_Q", "END_HEADING_HAPPY"]
SYSTEM = ["EPILOGUE_000_000", "EPILOGUE_000_010", "EPILOGUE_000_020", "EPILOGUE_010_000", "EPILOGUE_010_010"]
UI = ["SYS_05BTN_CHO_020", "SYS_05BTN_END_000", "SYS_05BTN_END_020", "SYS_DIALOGUE_99inHELL_TEXT", "SYS_DIALOGUE_99inHELL_TITLE",
      "SYS_DIALOGUE_99inHELL_CHOICE01", "SYS_DIALOGUE_99inHELL_CHOICE02", "SYS_DIALOGUE_99inHELL_CHOICE03"] + \
     [f"SYS_DIALOGUE_FEMMEART_0{n}_{part}" for n in (1, 2, 3) for part in ("TITLE", "TEXT")]
ITEM = ["SYS_00KEY_02_00", "SYS_00KEY_02_01", "SYS_00KEY_03_00", "SYS_00KEY_03_01", "SYS_MEMO_100_TITLE", "SYS_MEMO_100_TEXT", "SYS_MEMO_130_TITLE", "SYS_MEMO_130_TEXT",
        "SYS_MEMO_150_TITLE", "SYS_MEMO_150_TEXT"]
BAR_SOULS = [f"SOULS_SPECIAL_GOLD01_{n}" for n in ("010", "020")] + \
            [f"SOULS_UNIQUE_ICE0{k}_{n}" for k in (1, 2, 3) for n in ("000", "010", "020")]
SOULS_SKILL = [f"SOULS_SPECIAL_GOLD01_{n}" for n in ("NAME", "TEXT")] + [f"SOULS_UNIQUE_ICE0{k}_{n}" for k in (1, 2, 3) for n in ("NAME", "TEXT")]
BAR_FEMME = [f"BAR_F_NEXTBATTLE_PHASE000_{n:03d}" for n in range(0, 100, 10)] + \
            [f"BAR_F_NEXTBATTLE_PHASE000_{n:03d}" for n in (110, 115, 120, 125, 130, 135)]
# The three paintings' lines (CS_Search_Painting_*: PAST_000, 010, 020): texts only, the PC
# plays them without their voice (@DialogueNoVoice).
PAST = [f"PAST_000_{n:03d}" for n in range(0, 90, 10)] + [f"PAST_010_{n:03d}" for n in range(0, 100, 10)] + \
       [f"PAST_020_{n:03d}" for n in range(0, 70, 10)]

# CS_Search_FamRoomDoor and CS_EVENT_090: whole names (the PC's sounds EVE_090_*_SE_* of the pictures left out are not taken).
NIGHT_VOICES = [f"BAR_F_NEXTBATTLE_PHASE000_{n}" for n in (110, 120, 130)] + [f"EVE_090_{n:03d}" for n in (0, 10, 20, 35, 40, 50, 60)] + \
               [f"EVE_100_{n:03d}" for n in (0, 10, 20, 30)]
# Voice lines: name prefixes (make_music's way). EVE_ lines of the chain, the endings' words.
VOICES = ["EVE_040_020", "EVE_040_030", "EVE_050_", "EVE_060_", "EVE_070_", "EVE_080_", "EVE_110_", "EVE_120_", "EVE_200_", "EVE_220_",
          "EVE_230_", "EVE_240_", "EVE_CHALLENGE_", "EVE_END02_", "EVE_END03_", "EVE_END04_", "EVE_END08_", "EVE_END09_", "EVE_END10_", "EVE_END05_", "EVE_END06_", "EVE_END07_", "EVE_110_010"] + \
         [f"END_{n:03d}_VOICE" for n in range(10, 101, 10)] + ["BAR_F_NEXTBATTLE_PHASE000_0"] + NIGHT_VOICES + SYSTEM  # (voiced too)
# Sounds: CS_Search_GetKey_Gold (its film is PUNISHMENT where the first one's is CRIME), the glass breaking and
# keys' glow in the ends.
SOUNDS = ["T_PRERENDER_PUNISHMENT", "T_PRERENDER_PUKEY", "T_PRERENDER_PAINFUL", "Trick_Breakthrough_Shatter", "SealFemme", "UnlockBarDoor", "OpenBarDoor_Entrance", "Footstep_Outside",
          "YourMemoOpen", "SC_MainGame_Board_Count_Up", "EVE_240_SE_KEYGLOW", "EVE_END09_SE_", "OpenFamDoor", "CloseFamDoor", "Kiss"]
