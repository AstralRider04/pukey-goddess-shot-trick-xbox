-- SPDX-License-Identifier: MIT
-- SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

-- Step 1 of a capture: puts the player where POSE says (UE cm and degrees: {x, y, z, pitch, yaw}), with the look-around
-- player pawn moved and the controller turned. Run through the dev console mod; step 2 (capture_shot.lua) runs a
-- moment later, once a frame has drawn there. Keeps no engine objects past its end.
local pc = FindFirstOf("PlayerController")
local pawn = pc and pc.Pawn
if not (pc and pc:IsValid() and pawn and pawn:IsValid()) then out("no player"); return end
if SAVE_START then
    local p = pc.PlayerCameraManager.CameraCachePrivate.POV
    out(string.format("start %.3f %.3f %.3f %.3f %.3f", p.Location.X, p.Location.Y, p.Location.Z, p.Rotation.Pitch, p.Rotation.Yaw))
end
local ok, err = pcall(function()
    pawn:K2_SetActorLocation({ X = POSE[1], Y = POSE[2], Z = POSE[3] }, false, {}, true)
    pc:SetControlRotation({ Pitch = POSE[4], Yaw = POSE[5], Roll = 0 })
end)
out(ok and "posed" or ("pose failed: " .. tostring(err)), pawn:GetFullName())
pc, pawn = nil, nil
collectgarbage()
