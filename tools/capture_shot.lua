-- SPDX-License-Identifier: MIT
-- SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

-- Step 2 of a capture: reads the camera the frame was drawn with (location, rotation, FOV, aspect) and asks the engine
-- for a screenshot of the scene alone (HighResShot: the 3D view without the HUD) at SIZE, named SHOT. Prints the camera
-- for the projection.
local pc = FindFirstOf("PlayerController")
local p = pc.PlayerCameraManager.CameraCachePrivate.POV
out(string.format("camera %s %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f", SHOT, p.Location.X, p.Location.Y, p.Location.Z,
    p.Rotation.Pitch, p.Rotation.Yaw, p.Rotation.Roll, p.FOV, p.AspectRatio))
local library = StaticFindObject("/Script/Engine.Default__KismetSystemLibrary")
library:ExecuteConsoleCommand(pc, "HighResShot " .. SIZE .. " filename=" .. SHOT, pc)
library = nil
pc, p = nil, nil
collectgarbage()
