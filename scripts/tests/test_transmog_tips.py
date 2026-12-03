from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2]


class TransmogTipsTest(unittest.TestCase):
    def test_collection_tooltips(self):
        try:
            from lupa.lua51 import LuaRuntime
        except ImportError:
            self.skipTest("install lupa to execute Lua 5.1 addon tests")
        lua = LuaRuntime()
        lua.execute(r'''
now = 0
requests = {}
function GetTime() return now end
function UnitName() return "Tester" end
function SendAddonMessage(prefix, message, channel, target)
    assert(prefix == "BYGDOK_MOGTIP" and channel == "WHISPER" and target == "Tester")
    table.insert(requests, message)
end
function CreateFrame()
    frame = {
        RegisterEvent = function() end,
        SetScript = function(self, event, fn) self[event] = fn end,
    }
    return frame
end
function tooltip(name)
    local t = {name = name, scripts = {}, lines = {}, shown = true}
    function t:GetName() return self.name end
    function t:HookScript(event, fn) self.scripts[event] = fn end
    function t:GetItem() return "Item", self.link end
    function t:IsShown() return self.shown end
    function t:Show()
        if not self.shown then
            self.shown = true
            if self.scripts.OnShow then self.scripts.OnShow(self) end
        end
    end
    function t:NumLines() return #self.lines end
    function t:AddLine(text)
        local line = {text = text}
        function line:SetText(value) self.text = value end
        table.insert(self.lines, line)
        _G[self.name .. "TextLeft" .. #self.lines] = line
    end
    function t:open(id)
        self.scripts.OnTooltipCleared(self)
        self.lines = {}
        self.link = "|cffffffff|Hitem:" .. id .. ":0:0:0:0:0:0:0|h[Item]|h|r"
        self.shown = true
        self.scripts.OnTooltipSetItem(self)
    end
    function t:text()
        return self.lines[#self.lines] and self.lines[#self.lines].text or ""
    end
    return t
end
GameTooltip = tooltip("GameTooltip")
ItemRefTooltip = tooltip("ItemRefTooltip")
function reply(payload, sender, channel, prefix)
    frame.OnEvent(frame, "CHAT_MSG_ADDON", prefix or "BYGDOK_MOGTIP", payload,
        channel or "WHISPER", sender or "Tester")
end
function request()
    local item, id = requests[#requests]:match("^Q:(%d+):(%d+)$")
    assert(item and id)
    return item, id
end
function tick(seconds)
    now = now + seconds
    frame.OnUpdate(frame, seconds)
end
''')
        lua.execute((ROOT / "client-addons" / "BygdokTransmogTips" /
                     "BygdokTransmogTips.lua").read_text())
        lua.execute(r'''
-- Each tooltip queries the realm rather than trusting a saved equipment list.
GameTooltip.shown = false
GameTooltip.link = "|cffffffff|Hitem:500:0:0:0:0:0:0:0|h[Item]|h|r"
GameTooltip.scripts.OnTooltipSetItem(GameTooltip)
assert(#requests == 0)
GameTooltip.shown = true
GameTooltip.scripts.OnShow(GameTooltip)
assert(#requests == 1)
local _, hiddenRequest = request()
reply("S:500:" .. hiddenRequest .. ":0")
GameTooltip:open(123)
local item, id = request()
assert(item == "123" and GameTooltip:text() == "")
reply("S:123:" .. id .. ":1", "Other")
reply("S:123:" .. id .. ":1", "Tester", "PARTY")
reply("S:123:" .. id .. ":1", "Tester", "WHISPER", "OTHER")
assert(GameTooltip:text() == "")
reply("S:123:" .. id .. ":1")
assert(GameTooltip:text():find("New Appearance", 1, true))
-- Rebuilding a tooltip preserves the confirmed label without flooding queries.
local rebuildCount = #requests
for i = 1, 10 do
    GameTooltip:open(123)
    assert(GameTooltip:text():find("New Appearance", 1, true))
end
assert(#requests == rebuildCount)
tick(3)
item, id = request()
assert(item == "123")
GameTooltip:open(123)
assert(GameTooltip:text():find("New Appearance", 1, true))
reply("S:123:" .. id .. ":1")
assert(GameTooltip:text():find("New Appearance", 1, true))
-- Collection notification clears an already visible label without equipping.
reply("U:123")
assert(GameTooltip:text() == "")
GameTooltip:open(123)
assert(GameTooltip:text() == "")
-- Ineligible items do not display the label.
GameTooltip:open(456)
item, id = request()
reply("S:456:" .. id .. ":0")
assert(GameTooltip:text() == "")
-- Different open tooltips for one item share an in-flight request.
GameTooltip:open(789)
item, id = request()
local count = #requests
ItemRefTooltip:open(789)
assert(#requests == count)
reply("S:789:" .. id .. ":1")
assert(GameTooltip:text():find("New Appearance", 1, true))
assert(ItemRefTooltip:text():find("New Appearance", 1, true))
-- A newer acquisition wins over an older in-flight response.
tick(3)
item, id = request()
reply("U:789")
reply("S:789:" .. id .. ":1")
assert(GameTooltip:text() == "" and ItemRefTooltip:text() == "")
-- Ignore an answer for a tooltip that now shows a different item.
GameTooltip:open(100)
local _, old = request()
GameTooltip:open(101)
local _, current = request()
reply("S:100:" .. old .. ":1")
assert(GameTooltip:text() == "")
reply("S:101:" .. current .. ":1")
assert(GameTooltip:text():find("New Appearance", 1, true))
-- Repeated refresh replies do not remove the uncollected label between answers.
for i = 1, 5 do
    ItemRefTooltip.shown = false
    tick(3)
    item, id = request()
    assert(item == "101")
    GameTooltip:open(101)
    assert(GameTooltip:text():find("New Appearance", 1, true))
    reply("S:101:" .. id .. ":1")
    assert(GameTooltip:text():find("New Appearance", 1, true))
end
-- Open tooltips are periodically rechecked for collection on another client.
ItemRefTooltip.shown = false
tick(3)
item, id = request()
assert(item == "101")
reply("S:101:" .. id .. ":2")
assert(GameTooltip:text() == "")
GameTooltip:open(101)
assert(GameTooltip:text() == "")
-- No server, an explicit server error, and invalid responses never guess.
GameTooltip:open(102)
item, id = request()
reply("S:102:" .. id .. ":3")
tick(5)
assert(GameTooltip:text():find("Appearance status unavailable", 1, true))
GameTooltip:open(102)
assert(GameTooltip:text():find("Appearance status unavailable", 1, true))
tick(3)
item, id = request()
reply("E:102:" .. id)
assert(GameTooltip:text():find("Appearance status unavailable", 1, true))
tick(3)
item, id = request()
reply("S:102:" .. id .. ":1")
assert(GameTooltip:text():find("New Appearance", 1, true))
-- Rechecking a previously uncollected item still times out explicitly.
tick(3)
GameTooltip:open(102)
assert(GameTooltip:text():find("New Appearance", 1, true))
tick(5)
assert(GameTooltip:text():find("Appearance status unavailable", 1, true))
-- A world transition invalidates in-flight replies from the previous session.
GameTooltip:open(103)
item, id = request()
frame.OnEvent(frame, "PLAYER_ENTERING_WORLD")
reply("S:103:" .. id .. ":1")
assert(GameTooltip:text() == "")
GameTooltip:open(103)
assert(GameTooltip:text() == "")
-- Old cached statuses are not reused after their refresh/timeout window.
local _, fresh = request()
reply("S:103:" .. fresh .. ":1")
GameTooltip.shown = false
tick(9)
GameTooltip:open(103)
assert(GameTooltip:text() == "")
local _, expiredRequest = request()
reply("S:103:" .. expiredRequest .. ":2")
assert(GameTooltip:text() == "")
''')


if __name__ == "__main__":
    unittest.main()
