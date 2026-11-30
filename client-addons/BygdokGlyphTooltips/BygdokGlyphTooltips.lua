local seals = {
    [20154] = 900005,
    [21084] = 900005,
    [20165] = 900001,
}

local descriptions = {
    [900005] = "Armor and threat generated are increased by 100%, damage taken is reduced by 20%, and non-player-controlled enemies cannot critically hit you. Direct melee damage adds 50% of damage dealt to a 10-second absorption shield, capped at 20% of maximum health; new hits top it up and refresh its duration. Auto-attacks and single-target direct melee abilities also cleave up to 2 other enemies already fighting your party within 8 yards of the primary target for 30% base physical damage each, excluding crowd-controlled enemies. Cleave cannot trigger another cleave. Divine Storm additionally heals you for 25% of your maximum health once per cast.",
    [20165] = "All damage dealt is reduced by 50% and all healing done is increased by 50%. Direct melee damage additionally heals the living other party or raid member with the lowest health percentage within 40 yards on the same map and phase for 50% of damage dealt, also benefiting from the healing increase. You cannot receive this heal. This replaces the Seal's normal healing proc. Offensive Paladin spells cost no mana.",
}
local artOfWarDescription = " Art of War holds up to 3 charges. Successful Crusader Strikes grant one charge and generation refreshes the duration. One charge expires every 15 seconds. Flash of Light or Exorcism consumes one charge."
descriptions[20165] = descriptions[20165] .. artOfWarDescription

local function HasGlyph(spellID)
    for socket = 1, 6 do
        local enabled, _, _, glyphSpell = GetGlyphSocketInfo(socket)
        if enabled and glyphSpell == spellID then
            return true
        end
    end
    for index = 1, 40 do
        local name, _, _, _, _, _, _, _, _, _, auraSpell = UnitAura("player", index, "HELPFUL")
        if not name then
            break
        end
        if auraSpell == spellID then
            return true
        end
    end
    return false
end

local function ManaPattern()
    local pattern = MANA_COST:gsub("([%^%$%(%)%%%.%[%]%*%+%-%?])", "%%%1")
    pattern = pattern:gsub("%%%%d", "%%d+"):gsub("%%%%s", ".+")
    return "^" .. pattern .. "$"
end

local manaPattern = ManaPattern()
local states = {}
local shieldAmount
local shieldReceived
local lastShieldRequest = -1
local shieldRequestTime
local shieldPrefix = "BYGDOK_GLYPH"

local function RequestShield()
    local now = GetTime()
    if now - lastShieldRequest >= 0.25 then
        lastShieldRequest = now
        shieldRequestTime = now
        SendAddonMessage(shieldPrefix, "SHIELD", "WHISPER", UnitName("player"))
    end
end

local function Update(tooltip)
    local state = states[tooltip]
    if not state then
        return
    end
    if state.spellID == 900007 then
        local line = _G[tooltip:GetName() .. "TextLeft2"]
        if line then
            if shieldReceived and GetTime() - shieldReceived <= 1 then
                line:SetText(string.format("Absorbs %d damage.", shieldAmount))
            else
                line:SetText("Remaining absorb unavailable (requires the updated realm).")
            end
        end
        tooltip:Show()
        return
    end
    local active = HasGlyph(seals[state.spellID])
    local prefix = tooltip:GetName()
    for index, original in pairs(state.lines) do
        local line = _G[prefix .. "TextLeft" .. index]
        line:SetText(original.text)
        line:SetTextColor(original.r, original.g, original.b)
    end
    if active then
        for index, original in pairs(state.lines) do
            local line = _G[prefix .. "TextLeft" .. index]
            if original.cost then
                line:SetText(string.format(MANA_COST, 0))
            elseif original.description then
                line:SetText(descriptions[state.spellID] or descriptions[900005])
            end
        end
    end
    tooltip:Show()
end

local function Capture(tooltip, spellID, buff)
    states[tooltip] = nil
    if spellID == 900007 and buff then
        states[tooltip] = { spellID = spellID }
        RequestShield()
        Update(tooltip)
        return
    end
    if not seals[spellID] then
        return
    end
    local state = { spellID = spellID, lines = {} }
    local prefix = tooltip:GetName()
    for index = 2, tooltip:NumLines() do
        local line = _G[prefix .. "TextLeft" .. index]
        local text = line and line:GetText()
        if text then
            local r, g, b = line:GetTextColor()
            local cost = not buff and text:match(manaPattern) ~= nil
            local description = buff and index == 2 or
                (not buff and g > 0.8 and r < 0.3 and b < 0.3)
            if cost or description then
                state.lines[index] = {
                    text = text, r = r, g = g, b = b,
                    cost = cost, description = description,
                }
            end
        end
    end
    states[tooltip] = state
    Update(tooltip)
end

for _, tooltip in ipairs({ GameTooltip, ItemRefTooltip }) do
    tooltip:HookScript("OnTooltipCleared", function(self)
        states[self] = nil
    end)
    tooltip:HookScript("OnTooltipSetSpell", function(self)
        local _, spellID = self:GetSpell()
        Capture(self, spellID, false)
    end)
    hooksecurefunc(tooltip, "SetUnitBuff", function(self, unit, index, filter)
        if UnitIsUnit(unit, "player") then
            local _, _, _, _, _, _, _, _, _, _, spellID = UnitBuff(unit, index, filter)
            Capture(self, spellID, true)
        end
    end)
    hooksecurefunc(tooltip, "SetUnitAura", function(self, unit, index, filter)
        if UnitIsUnit(unit, "player") then
            local _, _, _, _, _, _, _, _, _, _, spellID = UnitAura(unit, index, filter)
            Capture(self, spellID, true)
        end
    end)
end

local frame = CreateFrame("Frame")
for _, event in ipairs({ "UNIT_AURA", "GLYPH_ADDED", "GLYPH_REMOVED", "GLYPH_UPDATED",
                        "ACTIVE_TALENT_GROUP_CHANGED", "PLAYER_ENTERING_WORLD",
                        "CHAT_MSG_ADDON" }) do
    frame:RegisterEvent(event)
end
frame:SetScript("OnEvent", function(_, event, unit, message, channel, sender)
    if event == "CHAT_MSG_ADDON" then
        if unit ~= shieldPrefix or channel ~= "WHISPER" or sender ~= UnitName("player") or
                not shieldRequestTime or GetTime() - shieldRequestTime > 1 then
            return
        end
        local amount = message:match("^SHIELD:(%d+)$")
        amount = tonumber(amount)
        if not amount or amount > 2147483647 then
            return
        end
        shieldAmount = amount
        shieldReceived = GetTime()
        shieldRequestTime = nil
    elseif event == "PLAYER_ENTERING_WORLD" then
        shieldAmount = nil
        shieldReceived = nil
        shieldRequestTime = nil
        lastShieldRequest = -1
    end
    if event == "UNIT_AURA" and unit ~= "player" then
        return
    end
    for tooltip in pairs(states) do
        if tooltip:IsShown() then
            Update(tooltip)
        end
    end
end)

local elapsed = 0
frame:SetScript("OnUpdate", function(_, delta)
    elapsed = elapsed + delta
    if elapsed < 0.25 then
        return
    end
    elapsed = 0
    for tooltip, state in pairs(states) do
        if state.spellID == 900007 and tooltip:IsShown() then
            RequestShield()
            Update(tooltip)
        end
    end
end)
