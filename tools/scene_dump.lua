-- SPDX-License-Identifier: MIT
-- SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

-- dumps the scene as the running game has it loaded: every static mesh component (mesh, materials, world transform,
-- instances, visibility), every light, the sky light, the height fog and the post process volumes, as JSON to the file
-- named by DUMP_PATH (set before this runs)
-- run on the game thread through UE4SS (a dev console mod's run.lua)
-- values the game does not have on a class come out as null

local LIGHT_FIELDS = {
	"Intensity",
	"IntensityUnits",
	"Temperature",
	"bUseTemperature",
	"AttenuationRadius",
	"SourceRadius",
	"SoftSourceRadius",
	"SourceLength",
	"InnerConeAngle",
	"OuterConeAngle",
	"bUseInverseSquaredFalloff",
	"LightFalloffExponent",
	"CastShadows",
	"bAffectsWorld",
	"IndirectLightingIntensity",
	"VolumetricScatteringIntensity",
	"SpecularScale",
	"DiffuseScale",
	"SourceWidth",
	"SourceHeight",
	"BarnDoorAngle",
	"BarnDoorLength",
	"LightSourceAngle",
	"bAtmosphereSunLight",
	"ShadowBias",
	"MaxDrawDistance"
}

local function get(object, key)
	local ok, value = pcall(function()
		return object[key]
	end)

	if ok then
		return value
	end

	return nil
end

local function call(object, name, ...)
	local args = {...}

	local ok, value = pcall(function()
		return object[name](object, table.unpack(args))
	end)

	if ok then
		return value
	end

	return nil
end

local function nameOf(object)
	if not object then
		return nil
	end

	local ok, isValid = pcall(function()
		return object:IsValid()
	end)

	if not ok or not isValid then
		return nil
	end

	return object:GetFullName()
end

local function escape(text)
	return '"' .. tostring(text):gsub('[%c"\\]', function(c)
		if c == '"' then
			return '\\"'
		elseif c == "\\" then
			return "\\\\"
		end

		return ("\\u%04x"):format(c:byte())
	end) .. '"'
end

local encode

local function encodeValue(value)
	local kind = type(value)

	if value == nil then
		return "null"
	elseif kind == "boolean" then
		return (value and "true") or "false"
	elseif kind == "number" then
		if (value ~= value) or (value == math.huge) or (value == -math.huge) then
			return "null"
		end

		return ("%.9g"):format(value)
	elseif kind == "string" then
		return escape(value)
	elseif kind == "table" then
		return encode(value)
	end

	return escape(tostring(value))
end

encode = function(t)
	local parts = {}

	-- the first entry can be false, so it has to be ~= nil
	if (t[1] ~= nil) or (next(t) == nil and getmetatable(t) == "array") then
		for i = 1, #t do
			table.insert(parts, encodeValue(t[i]))
		end

		return "[" .. table.concat(parts, ",") .. "]"
	end

	local keys = {}

	for k in pairs(t) do
		table.insert(keys, k)
	end

	table.sort(keys)

	for i = 1, #keys do
		local k = keys[i]
		table.insert(parts, escape(k) .. ":" .. encodeValue(t[k]))
	end

	return "{" .. table.concat(parts, ",") .. "}"
end

local function vector(v)
	if not v then
		return nil
	end

	return {get(v, "X"), get(v, "Y"), get(v, "Z")}
end

local function rotator(r)
	if not r then
		return nil
	end

	return {get(r, "Pitch"), get(r, "Yaw"), get(r, "Roll")}
end

-- takes FColor (0-255) or FLinearColor
local function colour(c)
	if not c then
		return nil
	end

	return {get(c, "R"), get(c, "G"), get(c, "B"), get(c, "A")}
end

-- UE4SS hands back zeroes for structs a function returns (K2_GetComponentLocation and the rest, UE 5.8), but reads
-- properties, so each component's transform is its chain of relative transforms up its attach parents, root first
-- last; tools/scene.py composes them (with the bAbsolute flags) into the world transform
local function transformOf(component)
	local chain = {}
	local node = component

	while node and #chain < 32 do
		local ok, isValid = pcall(function()
			return node:IsValid()
		end)

		if not ok or not isValid then
			break
		end

		table.insert(chain, {
			name = nameOf(node),
			location = vector(get(node, "RelativeLocation")),
			rotation = rotator(get(node, "RelativeRotation")),
			scale = vector(get(node, "RelativeScale3D")),
			absolute = {get(node, "bAbsoluteLocation"), get(node, "bAbsoluteRotation"), get(node, "bAbsoluteScale")}
		})

		node = get(node, "AttachParent")
	end

	return chain
end

local function common(component)
	local owner = call(component, "GetOwner")

	return {
		name = nameOf(component),
		class = (call(component:GetClass(), "GetFName") and component:GetClass():GetFName():ToString()) or nil,
		owner = nameOf(owner),
		owner_hidden = (owner and get(owner, "bHidden")) or nil,
		visible = call(component, "IsVisible"),
		hidden_in_game = get(component, "bHiddenInGame"),
		mobility = get(component, "Mobility"),
		transform = transformOf(component)
	}
end

local meshes = {}

for _, component in pairs(FindAllOf("StaticMeshComponent") or {}) do
	if component:IsValid() then
		local entry = common(component)
		entry.mesh = nameOf(get(component, "StaticMesh"))
		entry.cast_shadow = get(component, "CastShadow")
		entry.render_in_main_pass = get(component, "bRenderInMainPass")
		entry.render_custom_depth = get(component, "bRenderCustomDepth")
		entry.custom_depth_stencil = get(component, "CustomDepthStencilValue")
		entry.visible_in_scene_capture_only = get(component, "bVisibleInSceneCaptureOnly")

		local materials = {}
		local count = call(component, "GetNumMaterials") or 0

		for i = 0, count - 1 do
			table.insert(materials, nameOf(call(component, "GetMaterial", i)) or "")
		end

		entry.materials = materials

		local data = get(component, "PerInstanceSMData")

		if data and type(data) == "userdata" then
			local list = {}

			pcall(function()
				data:ForEach(function(_, element)
					local m = element:get().Transform

					table.insert(list, {
						{m.XPlane.X, m.XPlane.Y, m.XPlane.Z, m.XPlane.W},
						{m.YPlane.X, m.YPlane.Y, m.YPlane.Z, m.YPlane.W},
						{m.ZPlane.X, m.ZPlane.Y, m.ZPlane.Z, m.ZPlane.W},
						{m.WPlane.X, m.WPlane.Y, m.WPlane.Z, m.WPlane.W}
					})
				end)
			end)

			entry.instance_count = #list
			entry.instances = list -- local-space matrices, rows as UE stores them (row vectors: p' = p * M)
		end

		table.insert(meshes, entry)
	end
end

local lights = {}

for _, component in pairs(FindAllOf("LightComponent") or {}) do
	if component:IsValid() then
		local entry = common(component)

		for _, field in pairs(LIGHT_FIELDS) do
			entry[field] = get(component, field)
		end

		entry.LightColor = colour(get(component, "LightColor"))
		entry.IESTexture = nameOf(get(component, "IESTexture"))
		entry.LightFunctionMaterial = nameOf(get(component, "LightFunctionMaterial"))

		table.insert(lights, entry)
	end
end

local skies = {}

for _, component in pairs(FindAllOf("SkyLightComponent") or {}) do
	if component:IsValid() then
		local entry = common(component)
		local fields = {
			"Intensity",
			"SourceType",
			"SkyDistanceThreshold",
			"bLowerHemisphereIsBlack",
			"IndirectLightingIntensity",
			"SourceCubemapAngle",
			"bRealTimeCapture"
		}

		for _, field in pairs(fields) do
			entry[field] = get(component, field)
		end

		entry.LightColor = colour(get(component, "LightColor"))
		entry.LowerHemisphereColor = colour(get(component, "LowerHemisphereColor"))
		entry.Cubemap = nameOf(get(component, "Cubemap"))

		table.insert(skies, entry)
	end
end

local fogs = {}

for _, component in pairs(FindAllOf("ExponentialHeightFogComponent") or {}) do
	if component:IsValid() then
		local entry = common(component)
		local fields = {
			"FogDensity",
			"FogHeightFalloff",
			"FogMaxOpacity",
			"StartDistance",
			"EndDistance",
			"FogCutoffDistance",
			"DirectionalInscatteringExponent",
			"DirectionalInscatteringStartDistance",
			"bEnableVolumetricFog",
			"VolumetricFogScatteringDistribution",
			"VolumetricFogExtinctionScale",
			"VolumetricFogDistance"
		}

		for _, field in pairs(fields) do
			entry[field] = get(component, field)
		end

		entry.FogInscatteringLuminance = colour(get(component, "FogInscatteringLuminance"))
		entry.FogInscatteringColor = colour(get(component, "FogInscatteringColor"))
		entry.DirectionalInscatteringLuminance = colour(get(component, "DirectionalInscatteringLuminance"))
		entry.VolumetricFogAlbedo = colour(get(component, "VolumetricFogAlbedo"))
		entry.VolumetricFogEmissive = colour(get(component, "VolumetricFogEmissive"))

		table.insert(fogs, entry)
	end
end

local volumes = {}

for _, volume in pairs(FindAllOf("PostProcessVolume") or {}) do
	if volume:IsValid() then
		local s = get(volume, "Settings")

		local entry = {
			name = nameOf(volume),
			enabled = get(volume, "bEnabled"),
			unbound = get(volume, "bUnbound"),
			priority = get(volume, "Priority"),
			blend_weight = get(volume, "BlendWeight"),
			transform = transformOf(get(volume, "BrushComponent"))
		}

		if s then
			local fields = {
				"AutoExposureMethod",
				"AutoExposureBias",
				"AutoExposureMinBrightness",
				"AutoExposureMaxBrightness",
				"bOverride_AutoExposureBias",
				"bOverride_AutoExposureMethod",
				"bOverride_AutoExposureMinBrightness",
				"bOverride_AutoExposureMaxBrightness",
				"AutoExposureApplyPhysicalCameraExposure",
				"BloomIntensity",
				"VignetteIntensity",
				"WhiteTemp",
				"ColorSaturation",
				"ColorContrast",
				"ColorGamma",
				"ColorGain"
			}

			for _, field in pairs(fields) do
				local value = get(s, field)

				if type(value) == "userdata" then
					value = {get(value, "X"), get(value, "Y"), get(value, "Z"), get(value, "W")}
				end

				entry[field] = value
			end
		end

		table.insert(volumes, entry)
	end
end

local levels = {}

for _, level in pairs(FindAllOf("Level") or {}) do
	table.insert(levels, nameOf(level))
end

local file = io.open(DUMP_PATH, "w")
file:write(encode({
	levels = levels,
	meshes = meshes,
	lights = lights,
	sky_lights = skies,
	fogs = fogs,
	post_process_volumes = volumes
}))
file:close()

out(("%d levels, %d mesh components, %d lights, %d sky lights, %d fogs, %d post process volumes -> %s"):format(
	#levels, #meshes, #lights, #skies, #fogs, #volumes, DUMP_PATH))

-- drop every engine object this run touched before returning (a later lua collection reaching freed objects is the
-- likeliest cause of a crash of UE4SS)
meshes, lights, skies, fogs, volumes, levels, materials = nil, nil, nil, nil, nil, nil, nil
collectgarbage()
collectgarbage()
