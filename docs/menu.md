# The in-game menu (title/src/menus/menu.cpp)

START opens it; B, START or Back closes it. Everything else stands still while it is open. From `WB_GameMenu`, `WB_TrickList`, `WB_TrickList_Card`,
`WB_TrickList_RankPanel` and the script `CS_Menu_Exit`.

Opening it plays `OpenMenu` and one of her five lines at random (`CS_Battle_Pose`, from `WB_GameMenu`'s Construct: `SYS_POSE_000` to `_040`). Only the
voice is made. Where the PC puts the words, over or under the menu, is unknown.

## When it can open

The PC's block reasons (`EBCS_GameMenuBlockReason`): Blocked, Dialog, NonMenuActiveUi, EventScene, Movie, FamOneShot, NotInGame, DrinkSetup,
NotGlassSelect. So: while walking (the bar, the restroom) with nothing else open, and in a match with a glass to pick. The check
(`CanOpenGameMenu`, 0x144dbe630) lets two screens past the last two reasons: the two hands (`BCS_HandChoiceWidget`, in the states PlayDrinkToBoard and
SuggestChangeRules) and the cards (`BCS_HandCardsWidget`, in SelectTrickCard, not while discarding). Not with View Hand or View Status open.

The button at the top left (`WB_GameMenu_OpenButton`, its tick at 0x144e5e090) shows while the check passes and has for 0.3 s, and not at all otherwise:
`DrawMenuButton`, while walking and in a match.

## The souls' row

`RecentAcquiredSoulIDs`: `AcquireSoul` (native, 0x144e293e0) adds every soul swallowed to the end and keeps the last **5**, the same soul twice if it was
swallowed twice. The menu (0x144e5f6f7) shows the list in that order. The save keeps it (`RecentSouls`), as the PC's does.

## The cards

- "NEW" stands by a card that was won, or rose, since it was last opened in the list (`SeenSkillRanks`; our save: `CardsSeen`).
- Assumed, not confirmed: opening the card is what clears it; a rank not reached shows "???"; a card not won cannot be opened.
- An older save has neither key: its row is filled with the owned souls of the highest ids, and every card counts as seen.

## Leaving

- Title Screen asks (`SYS_05BTN_MNU_040`), then the title; a match going on is not saved.
- Quit Game asks (`SYS_05BTN_MNU_041`), then `CS_Menu_Exit`: the song to 0 in 0.3 s, `me007`, 3 s to black, one of `SYS_EXIT_000`, `_010`, `_020` by
  itself until it is typed out and spoken (`Auto=true`), 1.25 s, the dashboard. The title's Quit does the same.

## Differences from the PC

- On 4:3 the content panel's left part and its buttons are moved together (the panel is 1660 units wide, the screen 1440).
- The blur behind the panel (`BackgroundBlur`, strength 3) is a half-size picture of what is behind it, taken once when the menu has faded in
  (`post::BeginStill`); the PC blurs every frame.
