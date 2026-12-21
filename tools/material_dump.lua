-- SPDX-License-Identifier: MIT
-- SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

-- Dumps every material the visible static mesh components use, as the running game has them (runtime-made dynamic
-- instances and textures it swapped in included): each one's parent chain, its base material's shading model and blend
-- mode, and its parameters with the nearest instance's value winning, plus each mesh's own material slots (to match the
-- exported glTF's sections to the components' materials). JSON to DUMP_PATH.

local function valid(o) local ok, v = pcall(function() return o and o:IsValid() end); return ok and v end
local function escape(text)
    return '"' .. tostring(text):gsub('[%c"\\]', function(c)
        if c == '"' then return '\\"' elseif c == '\\' then return '\\\\' end
        return string.format('\\u%04x', c:byte()) end) .. '"'
end
local function encode(v)
    local t = type(v)
    if v == nil then return "null" elseif t == "boolean" then return tostring(v)
    elseif t == "number" then return (v ~= v) and "null" or string.format("%.9g", v)
    elseif t == "string" then return escape(v) end
    local parts = {}
    if #v > 0 then for i = 1, #v do parts[i] = encode(v[i]) end; return "[" .. table.concat(parts, ",") .. "]" end
    for k, x in pairs(v) do parts[#parts + 1] = escape(k) .. ":" .. encode(x) end
    return "{" .. table.concat(parts, ",") .. "}"
end

local materials, meshes = {}, {}
local function read_material(m)
    local key = m:GetFullName()
    if materials[key] then return end
    local entry = { chain = {}, scalars = {}, vectors = {}, textures = {}, switches = {} }
    materials[key] = entry
    local node = m
    while valid(node) and #entry.chain < 10 do
        entry.chain[#entry.chain + 1] = node:GetFullName()
        pcall(function() node.ScalarParameterValues:ForEach(function(_, e) local p = e:get(); local n = p.ParameterInfo.Name:ToString()
            if entry.scalars[n] == nil then entry.scalars[n] = p.ParameterValue end end) end)
        pcall(function() node.VectorParameterValues:ForEach(function(_, e) local p = e:get(); local n = p.ParameterInfo.Name:ToString()
            if entry.vectors[n] == nil then local c = p.ParameterValue; entry.vectors[n] = { c.R, c.G, c.B, c.A } end end) end)
        pcall(function() node.TextureParameterValues:ForEach(function(_, e) local p = e:get(); local n = p.ParameterInfo.Name:ToString()
            if entry.textures[n] == nil and valid(p.ParameterValue) then entry.textures[n] = p.ParameterValue:GetFullName() end end) end)
        pcall(function() node.StaticParametersRuntime.StaticSwitchParameters:ForEach(function(_, e) local p = e:get(); local n = p.ParameterInfo.Name:ToString()
            if entry.switches[n] == nil then entry.switches[n] = p.Value end end) end)
        local ok, parent = pcall(function() return node.Parent end)
        if not ok or not valid(parent) then break end
        node = parent
    end
    pcall(function() entry.shading_model = node.ShadingModel end)
    pcall(function() entry.blend_mode = node.BlendMode end)
    pcall(function() entry.two_sided = node.TwoSided end)
    pcall(function() entry.opacity_mask_clip = node.OpacityMaskClipValue end)
end

for _, c in ipairs(FindAllOf("StaticMeshComponent") or {}) do
    if valid(c) then
        local n = c:GetNumMaterials()
        for i = 0, n - 1 do local m = c:GetMaterial(i); if valid(m) then read_material(m) end end
        local ok, o = pcall(function() return c.OverlayMaterial end)
        if ok and valid(o) then read_material(o) end
        local mesh = c.StaticMesh
        if valid(mesh) and not meshes[mesh:GetFullName()] then
            local slots = {}
            pcall(function() mesh.StaticMaterials:ForEach(function(_, e) local s = e:get()
                slots[#slots + 1] = { slot = s.MaterialSlotName:ToString(), material = valid(s.MaterialInterface) and s.MaterialInterface:GetFullName() or "" } end) end)
            meshes[mesh:GetFullName()] = slots
        end
    end
end
-- The post process materials the volumes blend in.
for _, v in ipairs(FindAllOf("PostProcessVolume") or {}) do
    pcall(function() v.Settings.WeightedBlendables.Array:ForEach(function(_, e) local b = e:get(); if valid(b.Object) then read_material(b.Object) end end) end)
end

local file = io.open(DUMP_PATH, "w")
file:write(encode({ materials = materials, mesh_slots = meshes }))
file:close()
local count = 0; for _ in pairs(materials) do count = count + 1 end
local mesh_count = 0; for _ in pairs(meshes) do mesh_count = mesh_count + 1 end
out(string.format("%d materials, %d meshes' slots -> %s", count, mesh_count, DUMP_PATH))

-- Drop every engine object this run touched before returning (a later Lua collection reaching freed objects is the
-- likeliest cause of a crash of UE4SS).
meshes, lights, skies, fogs, volumes, levels, materials = nil, nil, nil, nil, nil, nil, nil
collectgarbage()
collectgarbage()
