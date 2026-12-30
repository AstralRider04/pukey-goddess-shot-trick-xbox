// WB_TutorialDialog: a note's title and text on a board that grows round them, OK under it.
"Resource/UI/note.res"
{
	"center"			"720 540"	// all of it together; the tutorial's pages say another height

	"Board"
	{
		"ControlName"	"Image"
		"image"			"$board"
		"wrap"			"Title Text Press"
		"mintall"		"150"
		"padding"		"90 44 90 56"	// left, top, right, bottom
	}
	"Title"
	{
		"ControlName"	"Label"
		"image"			"DialogueBox_Obi_White"
		"size"			"436 35"
		"font"			"main22"
		"textcolor"		"38 38 38"
		"labelText"		"%title%"
	}
	"Text"
	{
		"ControlName"	"Label"
		"below"			"Title"
		"gap"			"18"
		"wide"			"836"	// the PC's 760 for its font of 20, for ours of 22
		"wordwrap"		"1"
		"linespacing"	"1.5"
		"font"			"main22"
		"textAlignment"	"west"
		"labelText"		"%text%"
	}
	"Press"	// the buttons to press, in the tutorial
	{
		"ControlName"	"Custom"
		"below"			"Text"
		"gap"			"0.3 lines"
		"wide"			"836"
		"linespacing"	"1.5"
		"font"			"main22"
	}
	"OK"
	{
		"ControlName"	"Button"
		"below"			"Board"
		"gap"			"24"
		"size"			"320 56"
		"labelText"		"#%button%"
	}
}
