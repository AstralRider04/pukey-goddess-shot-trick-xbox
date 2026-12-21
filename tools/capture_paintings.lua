-- SPDX-License-Identifier: MIT
-- SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

-- hangs femme's three paintings (SHOW = true) and puts back what was there (SHOW = false)
-- once a painting's story was seen the game leaves a blank canvas in its frame, so without this the rooms would depend
-- on how far the player's save is
-- what was there waits in _G.CAPTURE_PAINTINGS between runs

local PAINTINGS = {
	StaticMeshActor_38 = "/Game/Bacchus/Art/Enviroment/Prop/Material/MI_Picture02",
	StaticMeshActor_13 = "/Game/Bacchus/Art/Enviroment/Prop/Material/MI_SPECIALART_020",
	StaticMeshActor_15 = "/Game/Bacchus/Art/Enviroment/Prop/Material/MI_SPECIALART_010"
}

local function isValid(o)
	local ok, v = pcall(function()
		return o and o:IsValid()
	end)

	return ok and v
end

if SHOW then
	if _G.CAPTURE_PAINTINGS then
		out("already hung")
		return
	end

	local saved = {}
	_G.CAPTURE_PAINTINGS = saved

	for _, c in pairs(FindAllOf("StaticMeshComponent") or {}) do
		local owner = isValid(c) and c:GetOwner()
		local path = isValid(owner) and PAINTINGS[owner:GetFName():ToString()]
		local there = path and c:GetMaterial(0)

		-- another level may have an actor of the same name
		if path and isValid(there) and there:GetFName():ToString():find("SPECIALART_Blank") then
			local name = path:match("[^/]+$")

			LoadAsset(path)
			local material = StaticFindObject(path .. "." .. name)

			if isValid(material) then
				table.insert(saved, {c:GetFullName():match("^%S+ (.*)$"), there:GetFullName():match("^%S+ (.*)$")})
				c:SetMaterial(0, material)
				out("hung", name)
			else
				out("not found", name)
			end
		end
	end

	out("paintings hung:", #saved)
else
	for _, pair in pairs(_G.CAPTURE_PAINTINGS or {}) do
		local c, material = StaticFindObject(pair[1]), StaticFindObject(pair[2])

		if isValid(c) and isValid(material) then
			c:SetMaterial(0, material)
			out("back to", pair[2]:match("[^%.]+$"))
		end
	end

	_G.CAPTURE_PAINTINGS = nil
end

collectgarbage()
