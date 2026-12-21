-- SPDX-License-Identifier: MIT
-- SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

-- Dumps the scene as the running game has it loaded: every static mesh component (mesh, materials, world transform,
-- instances, visibility), every light, the sky light, the height fog and the post process volumes, as JSON to the file
-- named by DUMP_PATH (set before this runs). Run on the game thread through UE4SS (a dev console mod's run.lua).
-- Values the game does not have on a class come out as null.

local function get(object, key)
    local ok, value = pcall(function() return object[key] end)
    if ok then return value end
    return nil
end

local function call(object, name, ...)
    local args = { ... }
    local ok, value = pcall(function() return object[name](object, table.unpack(args)) end)
    if ok then return value end
    return nil
end

local function name_of(object)
    if object == nil then return nil end
    local ok, valid = pcall(function() return object:IsValid() end)
    if not ok or not valid then return nil end
    return object:GetFullName()
end

local function escape(text)
    return '"' .. tostring(text):gsub('[%c"\\]', function(c)
        if c == '"' then return '\\"' elseif c == '\\' then return '\\\\' end
        return string.format('\\u%04x', c:byte())
    end) .. '"'
end

local encode
local function encode_value(value)
    local kind = type(value)
    if value == nil then return "null"
    elseif kind == "boolean" then return value and "true" or "false"
    elseif kind == "number" then
        if value ~= value or value == math.huge or value == -math.huge then return "null" end
        return string.format("%.9g", value)
    elseif kind == "string" then return escape(value)
    elseif kind == "table" then return encode(value)
    end
    return escape(tostring(value))
end
encode = function(t)
    local parts = {}
    if t[1] ~= nil or next(t) == nil and getmetatable(t) == "array" then
        for i = 1, #t do parts[#parts + 1] = encode_value(t[i]) end
        return "[" .. table.concat(parts, ",") .. "]"
    end
    local keys = {}
    for k in pairs(t) do keys[#keys + 1] = k end
    table.sort(keys)
    for _, k in ipairs(keys) do parts[#parts + 1] = escape(k) .. ":" .. encode_value(t[k]) end
    return "{" .. table.concat(parts, ",") .. "}"
end

local function vector(v)
    if v == nil then return nil end
    return { get(v, "X"), get(v, "Y"), get(v, "Z") }
end
local function rotator(r)
    if r == nil then return nil end
    return { get(r, "Pitch"), get(r, "Yaw"), get(r, "Roll") }
end
local function colour(c)  -- FColor (0-255) or FLinearColor
    if c == nil then return nil end
    return { get(c, "R"), get(c, "G"), get(c, "B"), get(c, "A") }
end

-- UE4SS hands back zeroes for structs a function returns (K2_GetComponentLocation and the rest, UE 5.8), but reads
-- properties, so each component's transform is its chain of relative transforms up its attach parents, root first
-- last; tools/scene.py composes them (with the bAbsolute flags) into the world transform.
local function transform_of(component)
    local chain = {}
    local node = component
    while node ~= nil and #chain < 32 do
        local ok, valid = pcall(function() return node:IsValid() end)
        if not ok or not valid then break end
        chain[#chain + 1] = {
            name = name_of(node),
            location = vector(get(node, "RelativeLocation")),
            rotation = rotator(get(node, "RelativeRotation")),
            scale = vector(get(node, "RelativeScale3D")),
            absolute = { get(node, "bAbsoluteLocation"), get(node, "bAbsoluteRotation"), get(node, "bAbsoluteScale") },
        }
        node = get(node, "AttachParent")
    end
    return chain
end

local function common(component)
    local owner = call(component, "GetOwner")
    return {
        name = name_of(component),
        class = call(component:GetClass(), "GetFName") and component:GetClass():GetFName():ToString() or nil,
        owner = name_of(owner),
        owner_hidden = owner and get(owner, "bHidden") or nil,
        visible = call(component, "IsVisible"),
        hidden_in_game = get(component, "bHiddenInGame"),
        mobility = get(component, "Mobility"),
        transform = transform_of(component),
    }
end

local meshes = {}
for _, component in ipairs(FindAllOf("StaticMeshComponent") or {}) do
    if component:IsValid() then
        local entry = common(component)
        entry.mesh = name_of(get(component, "StaticMesh"))
        entry.cast_shadow = get(component, "CastShadow")
        entry.render_in_main_pass = get(component, "bRenderInMainPass")
        entry.render_custom_depth = get(component, "bRenderCustomDepth")
        entry.custom_depth_stencil = get(component, "CustomDepthStencilValue")
        entry.visible_in_scene_capture_only = get(component, "bVisibleInSceneCaptureOnly")
        local materials = {}
        local count = call(component, "GetNumMaterials") or 0
        for i = 0, count - 1 do materials[#materials + 1] = name_of(call(component, "GetMaterial", i)) or "" end
        entry.materials = materials
        local data = get(component, "PerInstanceSMData")
        if data ~= nil and type(data) == "userdata" then
            local list = {}
            pcall(function()
                data:ForEach(function(_, element)
                    local m = element:get().Transform
                    list[#list + 1] = {
                        { m.XPlane.X, m.XPlane.Y, m.XPlane.Z, m.XPlane.W }, { m.YPlane.X, m.YPlane.Y, m.YPlane.Z, m.YPlane.W },
                        { m.ZPlane.X, m.ZPlane.Y, m.ZPlane.Z, m.ZPlane.W }, { m.WPlane.X, m.WPlane.Y, m.WPlane.Z, m.WPlane.W },
                    }
                end)
            end)
            entry.instance_count = #list
            entry.instances = list  -- local-space matrices, rows as UE stores them (row vectors: p' = p * M)
        end
        meshes[#meshes + 1] = entry
    end
end

local LIGHT_FIELDS = { "Intensity", "IntensityUnits", "Temperature", "bUseTemperature", "AttenuationRadius",
    "SourceRadius", "SoftSourceRadius", "SourceLength", "InnerConeAngle", "OuterConeAngle", "bUseInverseSquaredFalloff",
    "LightFalloffExponent", "CastShadows", "bAffectsWorld", "IndirectLightingIntensity", "VolumetricScatteringIntensity",
    "SpecularScale", "DiffuseScale", "SourceWidth", "SourceHeight", "BarnDoorAngle", "BarnDoorLength",
    "LightSourceAngle", "bAtmosphereSunLight", "ShadowBias", "MaxDrawDistance" }
local lights = {}
for _, component in ipairs(FindAllOf("LightComponent") or {}) do
    if component:IsValid() then
        local entry = common(component)
        for _, field in ipairs(LIGHT_FIELDS) do entry[field] = get(component, field) end
        entry.LightColor = colour(get(component, "LightColor"))
        entry.IESTexture = name_of(get(component, "IESTexture"))
        entry.LightFunctionMaterial = name_of(get(component, "LightFunctionMaterial"))
        lights[#lights + 1] = entry
    end
end

local skies = {}
for _, component in ipairs(FindAllOf("SkyLightComponent") or {}) do
    if component:IsValid() then
        local entry = common(component)
        for _, field in ipairs({ "Intensity", "SourceType", "SkyDistanceThreshold", "bLowerHemisphereIsBlack",
            "IndirectLightingIntensity", "SourceCubemapAngle", "bRealTimeCapture" }) do entry[field] = get(component, field) end
        entry.LightColor = colour(get(component, "LightColor"))
        entry.LowerHemisphereColor = colour(get(component, "LowerHemisphereColor"))
        entry.Cubemap = name_of(get(component, "Cubemap"))
        skies[#skies + 1] = entry
    end
end

local fogs = {}
for _, component in ipairs(FindAllOf("ExponentialHeightFogComponent") or {}) do
    if component:IsValid() then
        local entry = common(component)
        for _, field in ipairs({ "FogDensity", "FogHeightFalloff", "FogMaxOpacity", "StartDistance", "EndDistance",
            "FogCutoffDistance", "DirectionalInscatteringExponent", "DirectionalInscatteringStartDistance",
            "bEnableVolumetricFog", "VolumetricFogScatteringDistribution", "VolumetricFogExtinctionScale",
            "VolumetricFogDistance" }) do entry[field] = get(component, field) end
        entry.FogInscatteringLuminance = colour(get(component, "FogInscatteringLuminance"))
        entry.FogInscatteringColor = colour(get(component, "FogInscatteringColor"))
        entry.DirectionalInscatteringLuminance = colour(get(component, "DirectionalInscatteringLuminance"))
        entry.VolumetricFogAlbedo = colour(get(component, "VolumetricFogAlbedo"))
        entry.VolumetricFogEmissive = colour(get(component, "VolumetricFogEmissive"))
        fogs[#fogs + 1] = entry
    end
end

local volumes = {}
for _, volume in ipairs(FindAllOf("PostProcessVolume") or {}) do
    if volume:IsValid() then
        local s = get(volume, "Settings")
        local entry = { name = name_of(volume), enabled = get(volume, "bEnabled"), unbound = get(volume, "bUnbound"),
            priority = get(volume, "Priority"), blend_weight = get(volume, "BlendWeight"),
            transform = transform_of(get(volume, "BrushComponent")) }
        if s ~= nil then
            for _, field in ipairs({ "AutoExposureMethod", "AutoExposureBias", "AutoExposureMinBrightness",
                "AutoExposureMaxBrightness", "bOverride_AutoExposureBias", "bOverride_AutoExposureMethod",
                "bOverride_AutoExposureMinBrightness", "bOverride_AutoExposureMaxBrightness", "AutoExposureApplyPhysicalCameraExposure",
                "BloomIntensity", "VignetteIntensity", "WhiteTemp", "ColorSaturation", "ColorContrast", "ColorGamma", "ColorGain" }) do
                local value = get(s, field)
                if type(value) == "userdata" then value = { get(value, "X"), get(value, "Y"), get(value, "Z"), get(value, "W") } end
                entry[field] = value
            end
        end
        volumes[#volumes + 1] = entry
    end
end

local levels = {}
for _, level in ipairs(FindAllOf("Level") or {}) do levels[#levels + 1] = name_of(level) end

local file = io.open(DUMP_PATH, "w")
file:write(encode({ levels = levels, meshes = meshes, lights = lights, sky_lights = skies, fogs = fogs,
    post_process_volumes = volumes }))
file:close()
out(string.format("%d levels, %d mesh components, %d lights, %d sky lights, %d fogs, %d post process volumes -> %s",
    #levels, #meshes, #lights, #skies, #fogs, #volumes, DUMP_PATH))

-- Drop every engine object this run touched before returning (a later Lua collection reaching freed objects is the
-- likeliest cause of a crash of UE4SS).
meshes, lights, skies, fogs, volumes, levels, materials = nil, nil, nil, nil, nil, nil, nil
collectgarbage()
collectgarbage()
