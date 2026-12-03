local prefix = "BYGDOK_MOGTIP"
local refreshInterval = 3
local timeout = 5
local states = {}
local pending = {}
local lastRequest = {}
local confirmed = {}
local requestId = 0

local function SetStatus(tooltip, state, status)
    local text
    if status == 1 then
        text = "|cfff194f7New Appearance|r"
    elseif status == "unavailable" then
        text = "|cffffb040Appearance status unavailable|r"
    end

    if text and not state.line then
        tooltip:AddLine(text)
        state.line = _G[tooltip:GetName() .. "TextLeft" .. tooltip:NumLines()]
    elseif state.line then
        state.line:SetText(text or "")
    end
    if state.line and tooltip:IsShown() then
        tooltip:Show()
    end
end

local function Request(itemId)
    if pending[itemId] or (lastRequest[itemId] and GetTime() - lastRequest[itemId] < refreshInterval) then
        return
    end
    requestId = requestId % 2147483647 + 1
    local now = GetTime()
    pending[itemId] = { id = requestId, time = now }
    lastRequest[itemId] = now
    SendAddonMessage(prefix, "Q:" .. itemId .. ":" .. requestId, "WHISPER", UnitName("player"))
end

local function UpdateItem(itemId, status)
    for tooltip, state in pairs(states) do
        if state.itemId == itemId and tooltip:IsShown() then
            SetStatus(tooltip, state, status)
        end
    end
end

local function OnItem(tooltip)
    local _, link = tooltip:GetItem()
    local itemId = link and tonumber(link:match("item:(%d+)"))
    local old = states[tooltip]
    if old and old.line then
        old.line:SetText("")
    end
    states[tooltip] = nil
    if not itemId or itemId == 0 then
        return
    end
    states[tooltip] = { itemId = itemId }
    local cached = confirmed[itemId]
    if cached and GetTime() - cached.time < refreshInterval + timeout then
        SetStatus(tooltip, states[tooltip], cached.status)
    end
    if tooltip:IsShown() then
        Request(itemId)
    end
end

for _, name in ipairs({
    "GameTooltip", "ItemRefTooltip",
    "ShoppingTooltip1", "ShoppingTooltip2", "ShoppingTooltip3",
    "ItemRefShoppingTooltip1", "ItemRefShoppingTooltip2", "ItemRefShoppingTooltip3",
}) do
    local tooltip = _G[name]
    if tooltip then
        tooltip:HookScript("OnTooltipCleared", function(self)
            states[self] = nil
        end)
        tooltip:HookScript("OnTooltipSetItem", OnItem)
        tooltip:HookScript("OnShow", function(self)
            local state = states[self]
            if state then
                Request(state.itemId)
            end
        end)
    end
end

local frame = CreateFrame("Frame")
frame:RegisterEvent("CHAT_MSG_ADDON")
frame:RegisterEvent("PLAYER_ENTERING_WORLD")
frame:SetScript("OnEvent", function(_, event, messagePrefix, message, channel, sender)
    if event == "PLAYER_ENTERING_WORLD" then
        for tooltip, state in pairs(states) do
            if state.line then
                state.line:SetText("")
            end
            states[tooltip] = nil
        end
        pending = {}
        lastRequest = {}
        confirmed = {}
        return
    end
    if messagePrefix ~= prefix or channel ~= "WHISPER" or sender ~= UnitName("player") then
        return
    end

    local item, request, status = message:match("^S:(%d+):(%d+):([012])$")
    local failed = false
    if not item then
        item, request = message:match("^E:(%d+):(%d+)$")
        failed = item ~= nil
    end
    if item then
        item = tonumber(item)
        request = tonumber(request)
        if pending[item] and pending[item].id == request then
            pending[item] = nil
            local value = failed and "unavailable" or tonumber(status)
            confirmed[item] = { status = value, time = GetTime() }
            UpdateItem(item, value)
        end
        return
    end

    item = message:match("^U:(%d+)$")
    if item then
        item = tonumber(item)
        pending[item] = nil
        lastRequest[item] = GetTime()
        confirmed[item] = { status = 2, time = GetTime() }
        UpdateItem(item, 2)
    end
end)

local elapsed = 0
frame:SetScript("OnUpdate", function(_, delta)
    elapsed = elapsed + delta
    if elapsed < 0.25 then
        return
    end
    elapsed = 0
    local now = GetTime()
    for itemId, request in pairs(pending) do
        if now - request.time >= timeout then
            pending[itemId] = nil
            lastRequest[itemId] = now
            confirmed[itemId] = { status = "unavailable", time = now }
            UpdateItem(itemId, "unavailable")
        end
    end
    for tooltip, state in pairs(states) do
        if tooltip:IsShown() and not pending[state.itemId] and
                (not lastRequest[state.itemId] or now - lastRequest[state.itemId] >= refreshInterval) then
            Request(state.itemId)
        end
    end
end)
