-- SPDX-License-Identifier: MIT
-- SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

-- dumps every material the visible static mesh components use, as the running game has them (runtime-made dynamic
-- instances and textures it swapped in included): each one's parent chain, its base material's shading model and blend
-- mode, and its parameters with the nearest instance's value winning, plus each mesh's own material slots (to match the
-- exported glTF's sections to the components' materials)
-- JSON to DUMP_PATH

local materials, meshes = {}, {}

local function isValid(o)
	local ok, v = pcall(function()
		return o and o:IsValid()
	end)

	return ok and v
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

local function encode(v)
	local t = type(v)

	if v == nil then
		return "null"
	elseif t == "boolean" then
		return tostring(v)
	elseif t == "number" then
		return ((v ~= v) and "null") or ("%.9g"):format(v)
	elseif t == "string" then
		return escape(v)
	end

	local parts = {}

	if #v > 0 then
		for i = 1, #v do
			parts[i] = encode(v[i])
		end

		return "[" .. table.concat(parts, ",") .. "]"
	end

	for k, x in pairs(v) do
		table.insert(parts, escape(k) .. ":" .. encode(x))
	end

	return "{" .. table.concat(parts, ",") .. "}"
end

local function readMaterial(m)
	local key = m:GetFullName()

	if materials[key] then
		return
	end

	local entry = {
		chain = {},
		scalars = {},
		vectors = {},
		textures = {},
		switches = {}
	}
	materials[key] = entry

	local node = m

	while isValid(node) and #entry.chain < 10 do
		table.insert(entry.chain, node:GetFullName())

		pcall(function()
			node.ScalarParameterValues:ForEach(function(_, e)
				local p = e:get()
				local n = p.ParameterInfo.Name:ToString()

				if not entry.scalars[n] then
					entry.scalars[n] = p.ParameterValue
				end
			end)
		end)

		pcall(function()
			node.VectorParameterValues:ForEach(function(_, e)
				local p = e:get()
				local n = p.ParameterInfo.Name:ToString()

				if not entry.vectors[n] then
					local c = p.ParameterValue
					entry.vectors[n] = {c.R, c.G, c.B, c.A}
				end
			end)
		end)

		pcall(function()
			node.TextureParameterValues:ForEach(function(_, e)
				local p = e:get()
				local n = p.ParameterInfo.Name:ToString()

				if not entry.textures[n] and isValid(p.ParameterValue) then
					entry.textures[n] = p.ParameterValue:GetFullName()
				end
			end)
		end)

		pcall(function()
			node.StaticParametersRuntime.StaticSwitchParameters:ForEach(function(_, e)
				local p = e:get()
				local n = p.ParameterInfo.Name:ToString()

				-- has to be == nil, a switch set to false still counts
				if entry.switches[n] == nil then
					entry.switches[n] = p.Value
				end
			end)
		end)

		local ok, parent = pcall(function()
			return node.Parent
		end)

		if not ok or not isValid(parent) then
			break
		end

		node = parent
	end

	pcall(function()
		entry.shading_model = node.ShadingModel
	end)
	pcall(function()
		entry.blend_mode = node.BlendMode
	end)
	pcall(function()
		entry.two_sided = node.TwoSided
	end)
	pcall(function()
		entry.opacity_mask_clip = node.OpacityMaskClipValue
	end)
end

for _, c in pairs(FindAllOf("StaticMeshComponent") or {}) do
	if isValid(c) then
		local n = c:GetNumMaterials()

		for i = 0, n - 1 do
			local m = c:GetMaterial(i)

			if isValid(m) then
				readMaterial(m)
			end
		end

		local ok, o = pcall(function()
			return c.OverlayMaterial
		end)

		if ok and isValid(o) then
			readMaterial(o)
		end

		local mesh = c.StaticMesh

		if isValid(mesh) and not meshes[mesh:GetFullName()] then
			local slots = {}

			pcall(function()
				mesh.StaticMaterials:ForEach(function(_, e)
					local s = e:get()

					table.insert(slots, {
						slot = s.MaterialSlotName:ToString(),
						material = (isValid(s.MaterialInterface) and s.MaterialInterface:GetFullName()) or ""
					})
				end)
			end)

			meshes[mesh:GetFullName()] = slots
		end
	end
end

-- the post process materials the volumes blend in
for _, v in pairs(FindAllOf("PostProcessVolume") or {}) do
	pcall(function()
		v.Settings.WeightedBlendables.Array:ForEach(function(_, e)
			local b = e:get()

			if isValid(b.Object) then
				readMaterial(b.Object)
			end
		end)
	end)
end

local file = io.open(DUMP_PATH, "w")
file:write(encode({materials = materials, mesh_slots = meshes}))
file:close()

local count = 0

for _ in pairs(materials) do
	count = count + 1
end

local meshCount = 0

for _ in pairs(meshes) do
	meshCount = meshCount + 1
end

out(("%d materials, %d meshes' slots -> %s"):format(count, meshCount, DUMP_PATH))

-- drop every engine object this run touched before returning (a later lua collection reaching freed objects is the
-- likeliest cause of a crash of UE4SS)
meshes, lights, skies, fogs, volumes, levels, materials = nil, nil, nil, nil, nil, nil, nil
collectgarbage()
collectgarbage()
