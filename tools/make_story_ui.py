# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""The same as make_ui.py, which adds the story's texts itself now."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_ui  # noqa: E402

if __name__ == "__main__":
    make_ui.main()
