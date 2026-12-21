# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes the story's voice lines and sounds the way make_music.py makes the rest: adds story_lists.py's
names to its whitelists and runs it. Take everything the story lists name with --story, or give names as make_music does:

    python tools/make_story_audio.py --story --jobs 6 --game GAME --oodle OO2CORE --vgmstream VGM --encoder assets/bin/xbadpcm
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_music  # noqa: E402
import story_lists  # noqa: E402

make_music.VOICE_NAMES.extend(story_lists.VOICES)
make_music.SE_NAMES.extend(story_lists.SOUNDS)

if __name__ == "__main__":
    if "--story" in sys.argv:
        sys.argv.remove("--story")
        sys.argv += story_lists.VOICES + story_lists.SOUNDS
    make_music.main()
