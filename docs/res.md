# Screen layouts (.res)

Some screens are laid out by text files in `title/resource/ui`, in the manner of the Source engine's `.res` files. The file says where things go. The code says what they are, and when they are drawn.

| File | Screen | Drawn by |
|---|---|---|
| `note.res` | The notes: title, text, the tutorial's buttons, OK | `help::DrawNote` |
| `difficulty_preview.res` | The left panel of the difficulty screen | `DrawPreview` in `menus/difficulty.cpp` |

The files are built into the program, so the release needs nothing beside `default.xbe`. A debug build also has them in its `resource\ui` folder: change one there, then choose "Read the .res files again" in the debug menu (BACK). The menu shows how many were read, or the first mistake with its file and line. A file with a mistake keeps the layout it had.

## The format

```
"Resource/UI/example.res"
{
	"xpos"	"-100"	[$WIDE]
	"xpos"	"150"	[!$WIDE]

	"Title"
	{
		"ControlName"	"Label"
		"size"			"436 35"
		"font"			"main22"
		"labelText"		"#SYS_05BTN_MNU_060"
	}
}
```

Names and values go in quotes, and `//` starts a comment. `[$WIDE]` keeps a key or a block for a 16:9 screen, `[!$WIDE]` for a 4:3 one; a key without either is for both. Sizes are the PC game's units: 1440 x 1080 on a 4:3 screen.

These are mistakes: an unknown key or condition, a key that is there twice for one screen shape, a wrong count of numbers, and a control placed by one that is not beside it.

## The whole file

| Key | Meaning |
|---|---|
| `xpos`, `ypos`, `scale` | Moves and scales everything in it |
| `center` | `x y`: everything together has its middle there |

## Controls

`ControlName` is one of these. Controls are drawn in the order of the file.

| Control | What it draws |
|---|---|
| `Image` | A picture |
| `Label` | A line of text or a wrapped text, over an `image` if it has one |
| `Button` | The game's button with the focus, its text a `#KEY` |
| `Custom` | What the code draws under that name; no room is kept for it when the code gives nothing |
| `List` | The controls inside it, once for each of the code's rows, `step` further down each time |

Where they go:

| Key | Meaning |
|---|---|
| `xpos`, `ypos` | The top left corner |
| `size`, or `wide` and `tall` | A text's height comes from its lines when it is left out |
| `below` | Under that control, their middles in line |
| `gap` | The room between them, in units, or in lines of the control's text: `"0.3 lines"` |
| `wrap` | Round those controls, `padding` (left, top, right, bottom) wider; they need `mintall` of height at least |

Texts:

| Key | Meaning |
|---|---|
| `font` | One of the fonts in `ui.pkl` |
| `labelText` | `%name%` is filled in by the code; `#KEY` is the game's text of that name |
| `textAlignment` | `west`, `center` (without the key) or `east` |
| `textcolor` | Red, green, blue, 0 to 255 |
| `wordwrap` | `1`: broken into lines at `wide` |
| `linespacing`, `scale` | Times the font's own |
| `baseline` | Where the letters stand, in place of the middle of `ypos` and `tall` |

An `image` is a name in `ui.pkl`, or `$name` for one the code hands over.
