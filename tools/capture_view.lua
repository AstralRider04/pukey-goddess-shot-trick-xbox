-- SPDX-License-Identifier: MIT
-- SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

-- A free camera for captures: borrows the level's BP_WarpPoint_C_0 camera, puts it at VIEW (UE cm and degrees:
-- {x, y, z, pitch, yaw, horizontal fov}) and views through it; RESTORE = true puts the camera back as it was and the view
-- back on the player. The camera is switched to absolute location and rotation, so its relative transform is the world
-- one; its rotation is written as a property (UE4SS drops rotator arguments to the setters here) and applied by the
-- location update. Its own settings wait in _G.CAPTURE_VIEW until restored.
local pc = FindFirstOf("PlayerController")
local actor
for _, a in ipairs(FindAllOf("BP_WarpPoint_C") or {}) do if a:IsValid() and a:GetFName():ToString() == "BP_WarpPoint_C_0" then actor = a end end
local camera = actor.Camera
if RESTORE then
    local saved = _G.CAPTURE_VIEW
    if saved then
        camera.bAbsoluteLocation, camera.bAbsoluteRotation = saved.abs_location, saved.abs_rotation
        camera.RelativeRotation.Pitch, camera.RelativeRotation.Yaw, camera.RelativeRotation.Roll = saved.rotation[1], saved.rotation[2], saved.rotation[3]
        camera:K2_SetRelativeLocation({ X = saved.location[1], Y = saved.location[2], Z = saved.location[3] + 1 }, false, {}, true)
        camera:K2_SetRelativeLocation({ X = saved.location[1], Y = saved.location[2], Z = saved.location[3] }, false, {}, true)
        camera.FieldOfView = saved.fov
        _G.CAPTURE_VIEW = nil
    end
    pc:SetViewTargetWithBlend(pc.Pawn, 0, 0, 0, false)
    out("view back on the player")
else
    if not _G.CAPTURE_VIEW then
        local l, r = camera.RelativeLocation, camera.RelativeRotation
        _G.CAPTURE_VIEW = { location = { l.X, l.Y, l.Z }, rotation = { r.Pitch, r.Yaw, r.Roll }, fov = camera.FieldOfView,
                            abs_location = camera.bAbsoluteLocation, abs_rotation = camera.bAbsoluteRotation }
    end
    camera.bAbsoluteLocation, camera.bAbsoluteRotation = true, true
    camera.RelativeRotation.Pitch, camera.RelativeRotation.Yaw, camera.RelativeRotation.Roll = VIEW[4], VIEW[5], 0
    -- A location update that changes nothing is skipped, and the new rotation with it: step aside first.
    camera:K2_SetRelativeLocation({ X = VIEW[1], Y = VIEW[2], Z = VIEW[3] + 1 }, false, {}, true)
    camera:K2_SetRelativeLocation({ X = VIEW[1], Y = VIEW[2], Z = VIEW[3] }, false, {}, true)
    camera.FieldOfView = VIEW[6]
    pc:SetViewTargetWithBlend(actor, 0, 0, 0, false)
    out("viewing from", actor:GetFName():ToString())
end
pc, actor, camera = nil, nil, nil
collectgarbage()
