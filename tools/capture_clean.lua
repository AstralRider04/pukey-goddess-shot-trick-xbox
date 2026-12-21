-- SPDX-License-Identifier: MIT
-- SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

-- Sets the scene up for captures and back, so the bake gets the bar alone in the game's own look.
-- CLEAN = true: hides what is drawn apart on the console (her camera-facing plane, her movie planes, the sprites, widgets
-- and effects), turns the blendables named in OFF to weight 0 and the vignette off, and swaps each blendable whose
-- material is named in THIN for a runtime copy with its Thickness at 0 (the cel pass's ink lines, the cel shading kept).
-- The post process components whose names hold a string in PPC_OFF are disabled (the level look: her smoke and purple
-- veil, drawn on the console as a screen overlay; the fog: hardware fog there), and meshes whose material holds a
-- string in HIDE_MATERIALS hidden (the candle flames, animated sprites on the console).
-- Overlay materials (the soul glow the game puts on things the player can use) are taken off.
-- CLEAN = false puts it all back. The state lives in _G.CAPTURE_SAVED between runs.
local function valid(o) local ok, v = pcall(function() return o and o:IsValid() end); return ok and v end
local function hide(c, saved)
    if valid(c) and c:IsVisible() then c:SetVisibility(false, false); saved[#saved + 1] = c:GetFullName() end
end
if CLEAN then
    if _G.CAPTURE_SAVED then out("already clean"); return end
    local saved = { hidden = {}, weights = {}, vignettes = {}, objects = {}, components = {}, overlays = {} }
    _G.CAPTURE_SAVED = saved
    for _, c in ipairs(FindAllOf("StaticMeshComponent") or {}) do
        if valid(c) and c:IsVisible() then
            local owner = c:GetOwner()
            local billboard = valid(owner) and owner:GetFullName():find("LookPlayerCamera")
            local movie = false
            for i = 0, c:GetNumMaterials() - 1 do
                local m = c:GetMaterial(i)
                local name = valid(m) and m:GetFullName() or ""
                if name:find("Fam_Movie") or name:find("ChromaKey") then movie = true end
                for _, h in ipairs(HIDE_MATERIALS or {}) do if name:find(h) then movie = true end end
            end
            if billboard or movie then hide(c, saved.hidden) end
        end
    end
    for _, c in ipairs(FindAllOf("MeshComponent") or {}) do
        local ok, overlay = pcall(function() return c.OverlayMaterial end)
        if ok and valid(overlay) and c:IsVisible() then
            saved.overlays[#saved.overlays + 1] = { c:GetFullName(), overlay:GetFullName():match("^%S+ (.*)$") }
            -- Drawn out to 1 cm only: the setter updates what is drawn, as writing the property does not.
            saved.overlays[#saved.overlays][3] = c.OverlayMaterialMaxDrawDistance
            c:SetOverlayMaterialMaxDrawDistance(1.0)
            out("overlay off", c:GetFullName():match("[^%.]+%.[^%.]+$"))
        end
    end
    for _, class in ipairs({ "PaperSpriteComponent", "WidgetComponent", "NiagaraComponent" }) do
        for _, c in ipairs(FindAllOf(class) or {}) do hide(c, saved.hidden) end
    end
    local pc = FindFirstOf("PlayerController")
    local library = StaticFindObject("/Script/Engine.Default__KismetMaterialLibrary")
    for _, v in ipairs(FindAllOf("PostProcessVolume") or {}) do
        local key = v:GetFullName()
        saved.vignettes[key] = { v.Settings.bOverride_VignetteIntensity, v.Settings.VignetteIntensity }
        v.Settings.bOverride_VignetteIntensity = true
        v.Settings.VignetteIntensity = 0
        v.Settings.WeightedBlendables.Array:ForEach(function(i, e)
            local b = e:get()
            local name = valid(b.Object) and b.Object:GetFName():ToString() or ""
            for _, off in ipairs(OFF or {}) do
                if name:find(off) then saved.weights[key .. "#" .. i] = b.Weight; b.Weight = 0; out("off", name) end
            end
            for _, thin in ipairs(THIN or {}) do
                if name:find(thin) then
                    local copy = library:CreateDynamicMaterialInstance(pc, b.Object, FName("CaptureCel"), 0)
                    if valid(copy) then
                        copy:SetScalarParameterValue(FName("Thickness"), 0.0)
                        saved.objects[key .. "#" .. i] = b.Object:GetFullName()
                        b.Object = copy
                        out("thin", name)
                    end
                end
            end
        end)
    end
    for _, c in ipairs(FindAllOf("PostProcessComponent") or {}) do
        local names = valid(c) and c:GetFullName() or ""
        pcall(function() c.Settings.WeightedBlendables.Array:ForEach(function(_, e)
            local b = e:get(); if valid(b.Object) then names = names .. " " .. b.Object:GetFName():ToString() end end) end)
        for _, off in ipairs(PPC_OFF or {}) do
            if valid(c) and c.bEnabled and names:find(off) then
                c.bEnabled = false
                saved.components[#saved.components + 1] = c:GetFullName()
                out("component off", c:GetFullName():match("[^%.]+%.[^%.]+$"))
            end
        end
    end
    out("hidden", #saved.hidden)
else
    local saved = _G.CAPTURE_SAVED
    if not saved then out("nothing to restore"); return end
    for _, name in ipairs(saved.hidden) do
        local c = StaticFindObject(name)
        if valid(c) then c:SetVisibility(true, false) end
    end
    for _, v in ipairs(FindAllOf("PostProcessVolume") or {}) do
        local key = v:GetFullName()
        local vignette = saved.vignettes[key]
        if vignette then v.Settings.bOverride_VignetteIntensity = vignette[1]; v.Settings.VignetteIntensity = vignette[2] end
        v.Settings.WeightedBlendables.Array:ForEach(function(i, e)
            local b = e:get()
            local w = saved.weights[key .. "#" .. i]
            if w ~= nil then b.Weight = w end
            local original = saved.objects[key .. "#" .. i]
            if original then b.Object = StaticFindObject(original) end
        end)
    end
    for _, pair in ipairs(saved.overlays) do
        local c, overlay = StaticFindObject(pair[1]), StaticFindObject(pair[2])
        if valid(c) then c:SetOverlayMaterialMaxDrawDistance(pair[3] or 0.0) end
    end
    for _, name in ipairs(saved.components) do
        local c = StaticFindObject(name)
        if valid(c) then c.bEnabled = true end
    end
    _G.CAPTURE_SAVED = nil
    out("restored", #saved.hidden, #saved.components)
end
collectgarbage()
