// WB_DifficultySelect's left panel: the coins, the LEVEL's gauge, the player's four numbers.
"Resource/UI/difficulty_preview.res"
{
	"xpos"				"-100"	[$WIDE]
	"xpos"				"150"	[!$WIDE]
	"ypos"				"187"	[$WIDE]
	"ypos"				"267"	[!$WIDE]
	"scale"				"0.72"	[!$WIDE]

	"CoinStrip"
	{
		"ControlName"	"Image"
		"image"			"$coin"
		"xpos"			"-42"
		"ypos"			"15.375"
		"size"			"410.4 96.75"
	}
	"Coins"
	{
		"ControlName"	"Label"
		"xpos"			"-42"
		"wide"			"410.4"
		"baseline"		"85.575"
		"font"			"score"
		"scale"			"0.54"
		"labelText"		"%coins%"
	}
	"LevelGauge"
	{
		"ControlName"	"Custom"
		"xpos"			"3"
		"ypos"			"132.5"
		"scale"			"0.96"
	}
	"Status"	// once for each number, "step" under the one before
	{
		"ControlName"	"List"
		"ypos"			"328.5"
		"step"			"64"

		"Name"
		{
			"ControlName"	"Label"
			"xpos"			"68"
			"size"			"592 54"
			"font"			"main28"
			"textAlignment"	"west"
			"labelText"		"#%name%"
		}
		"Number"
		{
			"ControlName"	"Label"
			"xpos"			"68"
			"size"			"592 54"
			"font"			"main28"
			"textAlignment"	"east"
			"labelText"		"%number%"
		}
		"Line"
		{
			"ControlName"	"Image"
			"image"			"$line"
			"xpos"			"68"
			"ypos"			"54"
			"size"			"592 4"
		}
	}
}
