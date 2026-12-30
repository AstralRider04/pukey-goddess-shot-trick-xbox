# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

# The bar in 3D: walk around the scene cooked by tools/cook.py (data/bar.pkl, made from the player's copy of the game;
# not in the repository). make iso in WSL with LLVM 21; XODK_SDK names the SDK's folder (the one with xodk.mk).
XODK_TITLE := PUKEY Bar 3D
XODK_TITLE_ID := 1A57CA11
# For a console with 128 MB (xemu: [sys] mem_limit = '128'): the heap above 64 MB, the first 64 MB for the GPU.
XODK_MEMORY_128MB := yes
# By folder of src/: what the console does, what is drawn, the game itself, and its screens.
XODK_SOURCES := src/main.cpp \
    src/system/audio.cpp src/system/movie.cpp src/system/save.cpp src/system/memwatch.cpp src/system/speed_test.cpp \
    src/graphics/scene.cpp src/graphics/ui.cpp src/graphics/res.cpp src/graphics/flames.cpp src/graphics/post.cpp src/graphics/look.cpp src/graphics/drunk.cpp \
    src/game/walker.cpp src/game/search.cpp src/game/event.cpp src/game/match.cpp src/game/souls.cpp src/game/rules.cpp src/game/battle.cpp src/game/lose.cpp src/game/story.cpp src/game/skill_movie.cpp src/game/tutorial.cpp src/game/mouth.cpp \
    src/menus/intro.cpp src/menus/title.cpp src/menus/growth.cpp src/menus/debug_menu.cpp src/menus/soul_result.cpp src/menus/settings.cpp src/menus/difficulty.cpp src/menus/help.cpp src/menus/menu.cpp
XODK_CXXFLAGS_EXTRA += -I$(CURDIR)/src -Wno-c23-extensions
# The screens' layouts (docs/res.md) are built into the program; a debug build has them beside it as well, to read them again.
XODK_DISC_FILES := data
# make BAR_TOUR=yes: the camera tours fixed views by itself, then walks a path (main.cpp).
ifeq ($(BAR_TOUR),yes)
XODK_CXXFLAGS_EXTRA += -DBAR_TOUR
XODK_BUILD_DIR := build/tour
endif
# make BAR_TOUR=yes CAPTURE_TEST=yes: the cameras of PC captures instead (tools/capture_views.py), to score the picture against the PC's.
ifeq ($(CAPTURE_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DCAPTURE_TEST
XODK_BUILD_DIR := build/capture_test
endif
# make TITLE_TEST=yes: the intro skips itself and the title picks New Game by itself (to watch what follows unattended).
ifeq ($(TITLE_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DINTRO_TEST -DTITLE_TEST
XODK_BUILD_DIR := build/title_test
endif
# make TITLE_TEST=yes WIN_TEST=yes: the same, but the first match goes straight to the first win (Femme's puke, its motes).
ifeq ($(WIN_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DWIN_TEST
XODK_BUILD_DIR := build/win_test
endif
# make TITLE_TEST=yes WIN_TEST=yes LATER_WIN=yes: a later win's script (CS_Battle_Win) instead.
ifeq ($(LATER_WIN),yes)
XODK_CXXFLAGS_EXTRA += -DLATER_WIN
XODK_BUILD_DIR := build/later_win
endif
# make TITLE_TEST=yes TRICK_TEST=yes: the same, the match begun with all three trick cards and 3 drunk.
ifeq ($(TRICK_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DTRICK_TEST
XODK_BUILD_DIR := build/trick_test
endif
# make TITLE_TEST=yes MATCH_TEST=yes: straight to a second-round match, no opening (the scoreboard then fits xemu's 64 MB).
ifeq ($(MATCH_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DMATCH_TEST
XODK_BUILD_DIR := build/match_test
endif
# make TITLE_TEST=yes MATCH_TEST=yes CARD_TEST=4 [CARD_RANK=0..3]: the match begun with every special drink unlocked, the cards at that
# rank (souls.cpp UnlockAll), card 4 (Demon's Blessing; 1 to 10: DA_SkillItemV2's id) twice in hand and a Check, and as drunk as it asks for.
ifneq ($(CARD_TEST),)
# ... CARD_DRUNK=n: the player's intoxication (the card has the rank it is enough for).
XODK_CXXFLAGS_EXTRA += $(if $(CARD_DRUNK),-DCARD_DRUNK=$(CARD_DRUNK)) -DCARD_TEST=$(CARD_TEST) -DCARD_RANK_VALUE=$(if $(CARD_RANK),$(CARD_RANK),0)
XODK_BUILD_DIR := build/card_test_$(CARD_TEST)_$(if $(CARD_RANK),$(CARD_RANK),0)
endif
# ... VIEW_TEST=yes (with a CARD_TEST): the "?" notes, View Hand and View Status pressed by a script on the first turn.
ifeq ($(VIEW_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DVIEW_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_view
endif
# make TITLE_TEST=yes MATCH_TEST=yes PULSE_TEST=yes: the NegaPulse every 3 seconds (to see it on screenshots).
ifeq ($(PULSE_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DPULSE_TEST
endif
# make TITLE_TEST=yes MATCH_TEST=yes LIVES_TEST=yes: LEVEL 3 (one life), the first match lost at once: LS_PukePlayer, the growth screen, the way back
# and the match again (lost the same way: now with no life left, CS_EVENT_020_00).
ifeq ($(LIVES_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DLIVES_TEST
XODK_BUILD_DIR := build/lives_test
ifneq ($(LIVES_LEVEL),)
XODK_CXXFLAGS_EXTRA += -DLIVES_LEVEL=$(LIVES_LEVEL)
XODK_BUILD_DIR := build/lives_test_$(LIVES_LEVEL)
endif
# ... DEATH_LEVEL=2 (the story level, 1 to 4): no life to begin with: CS_EVENT_020_00, the growth screen, its Continue, and the bar again.
ifneq ($(DEATH_LEVEL),)
XODK_CXXFLAGS_EXTRA += -DDEATH_LEVEL=$(DEATH_LEVEL)
XODK_BUILD_DIR := build/death_test_$(DEATH_LEVEL)
endif
endif
# make TITLE_TEST=yes BAR_DRINK_TEST=yes: the same, but One Drink, One Chat after the opening toast instead of the match.
ifeq ($(BAR_DRINK_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DBAR_DRINK_TEST
XODK_BUILD_DIR := build/bar_test
endif
# make TITLE_TEST=yes COMIC_TEST=yes: CS_EVENT_020_00's comic (the longest lines) in the place of the door's.
ifeq ($(COMIC_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DCOMIC_TEST
XODK_BUILD_DIR := build/comic_test
endif
# make TITLE_TEST=yes MATCH_TEST=yes SETTINGS_TEST=yes: the title first opens Settings, changes some, confirms, and opens it again from the disk.
ifeq ($(SETTINGS_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DSETTINGS_TEST
XODK_BUILD_DIR := build/settings_test
endif
# make TITLE_TEST=yes WIN_TEST=yes SAVE_TEST=yes: the first match won at once, then the title again and Continue, then the
# save damaged and Continue (the one before it), then the title's overwrite question refused.
ifeq ($(SAVE_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DSAVE_TEST
XODK_BUILD_DIR := build/save_test
endif
# make MOVE_TEST=yes: a save under the title's first ID is made and brought over at the start; only if all of it came does the title show.
ifeq ($(MOVE_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DMOVE_TEST -DINTRO_TEST
XODK_BUILD_DIR := build/move_test
endif
# make TITLE_TEST=yes SEEN_TEST=yes: the notes seen and the save written over and over at the start; only if nothing is lost does the title show.
ifeq ($(SEEN_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DSEEN_TEST
XODK_BUILD_DIR := build/seen_test
endif
# make TITLE_TEST=yes MATCH_TEST=yes RULE_TEST=n [RULE_LEVEL=2]: the match begun with Femme's gauge full, so she suggests at once (n 0: a rule
# at random; n the rule's id, e.g. 1 Double, 3 Water Chaser, 4 Hellspirytus, 8 Sudden Death; n >= 100 two rules at once, 819 = Sudden
# Death and Trick Tax; RULE_LEVEL 2: the story level 2's pool; add TRICK_TEST=yes for the cards in hand; RULE_GAUGE=2 starts with 2 of her 3 glasses, so the suggestion
# comes after the first turn, through the draw). Levels 1 to 5 (RULE_LEVEL); 2 Triple, 6 Astaquila, 11 Armageddon, 12 Limit, 13 Demon's Decree,
# 14 Last Call, 15 Hangover, 17 Femme's Blessing (e.g. RULE_TEST=1711 for the pair Blessing + Armageddon). RULE_FEMME=n: she starts with n
# intoxication (Astaquila needs her at half her maximum; Last Call and Decree show best near it).
ifneq ($(RULE_TEST),)
XODK_CXXFLAGS_EXTRA += -DRULE_TEST=$(RULE_TEST) -DRULE_LEVEL=$(or $(RULE_LEVEL),1) -DRULE_GAUGE=$(or $(RULE_GAUGE),3) -DRULE_FEMME=$(or $(RULE_FEMME),0)
XODK_BUILD_DIR := build/rule_test_$(RULE_TEST)_$(or $(RULE_LEVEL),1)_g$(or $(RULE_GAUGE),3)_f$(or $(RULE_FEMME),0)$(if $(TRICK_TEST),_trick)
endif

# make TITLE_TEST=yes MATCH_TEST=yes DRUNK_TEST=n: the drunk effect (drunk.cpp) forced to level n (0 to 4); 5: a level every 4 s from the match's start;
# 9: no effect at all (the baseline: the scene is drawn straight to the screen as before). The overlay's line then shows cpu and gpu milliseconds.
ifneq ($(DRUNK_TEST),)
XODK_CXXFLAGS_EXTRA += -DDRUNK_TEST=$(DRUNK_TEST)
XODK_BUILD_DIR := build/drunk_test_$(DRUNK_TEST)
endif

# make TITLE_TEST=yes MATCH_TEST=yes FEMME_TEST=<her intoxication> [RULE_LEVEL=1 to 5] [FEMME_LAST=yes] [OPEN_TEST=yes: the level's opening scene first] [WIDE_TEST=yes]: the match begun with her that
# drunk at that story level, to see her drawings there (FEMME_LAST: the win is level 4's last, so the toast that busts her is the sealed one).
# ... MASK_TEST=yes: level 4's mosaic at its full everywhere, to see what it is kept from.
ifeq ($(MASK_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DMASK_TEST
endif
ifneq ($(FEMME_TEST),)
XODK_CXXFLAGS_EXTRA += -DFEMME_TEST=$(FEMME_TEST) -DRULE_LEVEL=$(or $(RULE_LEVEL),1)$(if $(FEMME_LAST), -DFEMME_LAST)$(if $(OPEN_TEST), -DOPEN_TEST)
XODK_BUILD_DIR := build/femme_test_$(or $(RULE_LEVEL),1)_$(FEMME_TEST)$(if $(FEMME_LAST),_last)$(if $(OPEN_TEST),_open)
endif

# make TITLE_TEST=yes MEM_PROBE=yes: the test overlay's memory line also says what the kernel, the NV2A and the allocators reach.
ifeq ($(MEM_PROBE),yes)
XODK_CXXFLAGS_EXTRA += -DMEM_PROBE
XODK_BUILD_DIR := build/mem_probe
endif
# make TITLE_TEST=yes MEM_PUSH=yes: a line at the bottom says what the push buffer holds a frame and how often the CPU waited for room.
ifeq ($(MEM_PUSH),yes)
XODK_CXXFLAGS_EXTRA += -DMEM_PUSH
XODK_BUILD_DIR := build/mem_push
endif
# make CRASH_GUARD=yes (with any test build; =test crashes on purpose after 900 frames): an exception on the main thread is drawn as hex digits on the screen (crashguard.hpp).
ifneq ($(filter yes test,$(CRASH_GUARD)),)
XODK_CXXFLAGS_EXTRA += -DCRASH_GUARD
endif
ifeq ($(CRASH_GUARD),test)
XODK_CXXFLAGS_EXTRA += -DCRASH_GUARD_TEST
endif
# make HD=yes: the picture in 1280 x 720. Experimental: for 128 MB, and levels 2 to 4 run at 18 to 20 frames a second (docs/hd.md). Give it a folder of its own.
ifeq ($(HD),yes)
XODK_CXXFLAGS_EXTRA += -DHD
endif
# make SKIP_TITLE=yes: straight to the bar, no intro or title.
ifeq ($(SKIP_TITLE),yes)
XODK_CXXFLAGS_EXTRA += -DSKIP_TITLE
XODK_BUILD_DIR := build/skip_title
endif
# make SKIP_TITLE=yes SPEED_TEST=yes DEBUG=yes: the program measures itself and goes to the dashboard (system/speed_test.hpp).
# SPEED_FROM=n begins at a later step. Give it a folder of its own (XODK_BUILD_DIR=build/speed_test).
ifeq ($(SPEED_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DSPEED_TEST $(if $(SPEED_FROM),-DSPEED_FROM=$(SPEED_FROM))
endif
# make SKIP_TITLE=yes HELP_TEST=yes: the growth screen first, then the stool's choices, Y pressed on the "?" of each; HELP_TEST=bar: only the stool's.
ifneq ($(HELP_TEST),)
XODK_CXXFLAGS_EXTRA += -DHELP_TEST$(if $(filter bar,$(HELP_TEST)), -DHELP_TEST_BAR)
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_help_$(HELP_TEST)
endif
# make SKIP_TITLE=yes SPOT_TEST=yes: the same, the camera before each interactable in turn (their glow and prompt).
ifeq ($(SPOT_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DSPOT_TEST
XODK_BUILD_DIR := build/spot_test
endif
# make SKIP_TITLE=yes SPOT_TEST=yes SPOT_SHORT=yes: only the bar's spots, from the start, no button pressed.
ifeq ($(SPOT_SHORT),yes)
XODK_CXXFLAGS_EXTRA += -DSPOT_SHORT
XODK_BUILD_DIR := build/spot_short
endif
# make SKIP_TITLE=yes SPOT_TEST=yes SOUL_TEST=<n>: the same, with the unique and "more likely" souls in the spots (n shifts which).
ifneq ($(SOUL_TEST),)
XODK_CXXFLAGS_EXTRA += -DSOUL_TEST=$(SOUL_TEST)
XODK_BUILD_DIR := build/soul_test_$(SOUL_TEST)
endif
# ... and SOUL_KIND=<id>: the soul that spot 6 holds and the script swallows (souls.hpp's ids; default 33), with the
# souls before it in its series owned, and the result screen's buttons pressed at the end.
ifneq ($(SOUL_KIND),)
XODK_CXXFLAGS_EXTRA += -DSOUL_KIND=$(SOUL_KIND)
XODK_BUILD_DIR := build/soul_test_$(SOUL_TEST)_k$(SOUL_KIND)
endif
# ... and SOUL_COINS=<n>: the coins the player has (the price is 50).
ifneq ($(SOUL_COINS),)
XODK_CXXFLAGS_EXTRA += -DSOUL_COINS=$(SOUL_COINS)
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_c$(SOUL_COINS)
endif
# make SKIP_TITLE=yes RABBIT_TEST=yes: the same, the first rabbit found and its note read, a coin rabbit, the door
# messages, then each rabbit spot in turn.
ifeq ($(RABBIT_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DRABBIT_TEST
XODK_BUILD_DIR := build/rabbit_test
endif
# make SKIP_TITLE=yes KEY_TEST=yes: the same, the third win at once: CS_Search_GetKey_Silver and the talks after it,
# up to level 2's match (A every 1.6 s).
ifeq ($(KEY_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DKEY_TEST
XODK_BUILD_DIR := build/key_test
endif
# make SKIP_TITLE=yes STORY_TEST=n [STORY_PICKS=digits]: straight to a scene of the story (A every 1.8 s;
# the digits pick each choice in turn). 1 (with KEY_TEST=yes): CS_Search_GetKey_Gold up to level 3's match; 2: CS_EVENT_070_01;
# 3: CS_EVENT_120_00; 4: the same with the third key item; 5: the same without it and with END02 reached before; 9: the same with the three DA_Soul_Unique_Ice;
# 6: CS_EVENT_230_00; 7: CS_EVENT_110_00; 8: CS_EVENT_060_01; 10 to 20: the ending screen of ending n - 9;
# 30: CS_EVENT_END05_00; 31: CS_EVENT_END06_00; 33: CS_Search_FamRoomDoor; 34 and 35: CS_Search_Painting_Toilet and _Bar;
# 37: what follows END_100; 38: CS_EVENT_CHALLENGE_100_00; 39: CS_EVENT_100_00; 40: the back room; 41: standing in the bar at level 4.
# The script's choices are in story.cpp. RETRY_TEST=yes: the growth
# screen after an ending takes its Continue after a second. TRIP_TEST=yes: CS_EVENT_END05_00 after every loss by overkill.
ifneq ($(STORY_TEST),)
XODK_CXXFLAGS_EXTRA += -DSTORY_TEST=$(STORY_TEST) $(if $(STORY_PICKS),-DSTORY_PICKS=\"$(STORY_PICKS)\")
XODK_BUILD_DIR := build/story_test_$(STORY_TEST)
endif
# SKIP_TEST=yes: each scene that can be skipped is, by the question's YES, four seconds in.
ifeq ($(SKIP_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DSKIP_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_skip
endif
ifeq ($(RETRY_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DRETRY_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_retry
endif
# make TITLE_TEST=yes MATCH_TEST=yes LIVES_TEST=yes MIRROR_TEST=yes: the search after the first loss, the player at its mirror.
ifeq ($(MIRROR_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DMIRROR_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_mirror
endif
ifeq ($(TRIP_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DTRIP_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_trip
endif
# make DEBUG=yes (or the SDK's XODK_DEBUG=yes): _DEBUG, the debug menu on BACK (debug_menu.hpp). Not in the release build.
# With TITLE_TEST=yes MATCH_TEST=yes DEBUG_MENU_TEST=yes it works by itself in the first match; with SKIP_TITLE=yes DEBUG_MENU_TEST=yes in the bar.
ifeq ($(DEBUG),yes)
XODK_CXXFLAGS_EXTRA += -D_DEBUG
XODK_BUILD_DIR := build/debug_buttons
XODK_DISC_FILES += resource
ifeq ($(DEBUG_MENU_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DDEBUG_MENU_TEST
XODK_BUILD_DIR := build/debug_menu_test
endif
else ifeq ($(XODK_DEBUG),yes)
XODK_CXXFLAGS_EXTRA += -D_DEBUG
XODK_DISC_FILES += resource
endif
# make SKIP_TITLE=yes SPOT_TEST=yes GLOW_TEST=yes: what the outline takes as the prop, in green, in the place of the line.
ifeq ($(GLOW_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DGLOW_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_glow
endif
# make TITLE_TEST=yes MATCH_TEST=yes OVERKILL_TEST=yes RULE_LEVEL=3: the match won at once by an overkill (her retreat from level 3 on).
ifeq ($(OVERKILL_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DOVERKILL_TEST $(if $(RULE_LEVEL),-DRULE_LEVEL=$(RULE_LEVEL))
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_overkill$(RULE_LEVEL)
endif
# ... KISS_WIN_TEST=yes: ... by the Pukey Kiss, with CS_EVENT_GoddessFragment_00.
ifeq ($(KISS_WIN_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DKISS_WIN_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_kiss
endif
# make TITLE_TEST=yes WIN_TEST=yes LATER_WIN=yes HELL_TEST=<round>: 99 Showdowns in Hell from the title, at that round with 999 coins.
ifneq ($(HELL_TEST),)
XODK_CXXFLAGS_EXTRA += -DHELL_TEST=$(HELL_TEST)
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_hell$(HELL_TEST)
endif

# ... RULE_LEVEL=4 LAST_TEST=yes: level 4's third win in its place, without an overkill (CS_EVENT_230_00 and what follows it).
ifeq ($(LAST_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DLAST_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_last
endif
# make ... MOUTH_TEST=yes: Femme's mouth closed, small and large by turns, a second each, whatever sounds.
ifeq ($(MOUTH_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DMOUTH_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_mouth
endif
# make DIFFICULTY_TEST=yes (with TITLE_TEST): the difficulty screen is left up, and [Strong] is picked.
ifeq ($(DIFFICULTY_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DDIFFICULTY_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_difficulty
endif
# make TITLE_TEST=yes ... TUTORIAL_TEST=yes: New Game's question about the tutorial stays 3 s and is answered Yes (else No); with MATCH_TEST the tips are on.
ifeq ($(TUTORIAL_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DTUTORIAL_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_tips
endif
# ... SEEN_TEST=yes (with TITLE_TEST, MATCH_TEST and TUTORIAL_TEST): the first match left after three tips, then Continue: they must not come again.
ifeq ($(SEEN_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DSEEN_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_seen
endif
# make ... CLEAR_TEST=yes: without the memory lines over the top of the picture, in its own folder.
ifeq ($(CLEAR_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DCLEAR_TEST
XODK_BUILD_DIR := $(XODK_BUILD_DIR)_clear
endif
# make SKIP_TITLE=yes MENU_TEST=yes (in the bar) or TITLE_TEST=yes MATCH_TEST=yes MENU_TEST=yes (in the match): the in-game menu by itself.
# QUIT_TEST=yes with them: straight to Quit Game, with the longest goodbye.
ifeq ($(MENU_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DMENU_TEST $(if $(QUIT_TEST),-DQUIT_TEST)
XODK_BUILD_DIR := build/menu_test_$(if $(filter yes,$(SKIP_TITLE)),bar,match)
endif
# make ... WIDE_TEST=yes: the 16:9 layout whatever the console's setting, in its own folder beside the other test's.
ifeq ($(WIDE_TEST),yes)
XODK_CXXFLAGS_EXTRA += -DWIDE_TEST
XODK_BUILD_DIR := $(if $(XODK_BUILD_DIR),$(XODK_BUILD_DIR),build/plain)_wide
endif
XODK_SDK ?= /mnt/d/xodk_sdk/xodk_v0.1.14_linux_x86_64/xodk
include $(XODK_SDK)/xodk.mk
