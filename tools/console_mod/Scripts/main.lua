-- SPDX-License-Identifier: MIT
-- SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

-- A UE4SS mod tools/convert.py puts into the game for as long as it needs it: it runs the Lua file it finds in its folder (run.lua) on
-- the game's thread and writes what that says to out.txt (tools/running_game.py is the other end).
local folder = debug.getinfo(1, "S").source:match("@?(.*)[/\\]Scripts[/\\]")
LoopAsync(100, function()
    local file = io.open(folder .. "\\run.lua", "r")
    if not file then return false end
    local source = file:read("a")
    file:close()
    os.remove(folder .. "\\run.lua")
    ExecuteInGameThread(function()
        local answer = io.open(folder .. "\\out.txt", "w")
        local names = { out = function(...)
            local words = {}
            for i = 1, select("#", ...) do words[i] = tostring(select(i, ...)) end
            answer:write(table.concat(words, "\t"), "\n")
            answer:flush()
        end }
        local run, wrong = load(source, "run", "t", setmetatable(names, { __index = _G }))
        if run then
            local ok, message = pcall(run)
            if not ok then answer:write("ERROR " .. tostring(message) .. "\n") end
        else
            answer:write("ERROR " .. wrong .. "\n")
        end
        answer:write("<<END>>\n")
        answer:close()
    end)
    return false
end)
