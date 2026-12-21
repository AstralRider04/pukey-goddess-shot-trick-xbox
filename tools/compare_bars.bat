@echo off
rem SPDX-License-Identifier: MIT
rem SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

rem The bar, the part of it a match shows, and that part without the faces marked by hand. Opens the comparison in the browser.
cd /d "%~dp0.."
tools\.venv\Scripts\python.exe tools\compare_maps.py assets\compare\bars "Bar=title\data\bar.pkl" "Match bar=assets\matchbar\matchbar_auto.pkl" "Your match bar=title\data\matchbar.pkl" %*
pause
