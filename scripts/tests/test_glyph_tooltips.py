from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2]


class GlyphTooltipTest(unittest.TestCase):
    def test_conditional_tooltips(self):
        try:
            from lupa.lua51 import LuaRuntime
        except ImportError:
            self.skipTest("install lupa to execute Lua 5.1 addon tests")
        lua = LuaRuntime()
        lua.execute(r'''
MANA_COST = "%d Mana"
glyph = nil
buffSpell = 20165
function GetGlyphSocketInfo(i) return true, 0, i == 1 and glyph or nil, "Interface\\Spellbook\\UI-Glyph-Rune-4" end
function UnitAura(unit, i) if i == 1 then return "Seal",nil,nil,nil,nil,nil,nil,nil,nil,nil,buffSpell end end
UnitBuff = UnitAura
function UnitIsUnit(a,b) return a == b end
now = 0
requests = 0
function GetTime() return now end
function UnitName() return "Tester" end
function SendAddonMessage(prefix, message, channel, target)
    assert(prefix=="BYGDOK_GLYPH" and message=="SHIELD" and channel=="WHISPER" and target=="Tester")
    requests=requests+1
end
function CreateFrame()
    frame = { RegisterEvent=function() end, SetScript=function(self,event,fn)
        if event=="OnEvent" then self.event=fn else self.update=fn end end }
    return frame
end
function hooksecurefunc(obj, name, fn) obj.hooks[name] = fn end
function line(text,r,g,b)
    return { text=text, r=r,g=g,b=b, GetText=function(self) return self.text end,
        SetText=function(self,t) self.text=t end,
        GetTextColor=function(self) return self.r,self.g,self.b end,
        SetTextColor=function(self,r,g,b) self.r=r;self.g=g;self.b=b end }
end
function tooltip(name)
    return { scripts={},hooks={},shown=true, GetName=function() return name end,
        HookScript=function(self,event,fn) self.scripts[event]=fn end,
        GetSpell=function(self) return "Seal",self.spell end,
        NumLines=function(self) return self.count end,
        Show=function() end, IsShown=function(self) return self.shown end }
end
GameTooltip=tooltip("GameTooltip")
ItemRefTooltip=tooltip("ItemRefTooltip")
function spell(id)
    GameTooltip.scripts.OnTooltipCleared(GameTooltip)
    GameTooltip.spell=id;GameTooltip.count=4
    GameTooltipTextLeft2=line("140 Mana",1,1,1)
    GameTooltipTextLeft3=line("Instant cast",1,1,1)
    GameTooltipTextLeft4=line("Original effect",0,1,0)
    GameTooltip.scripts.OnTooltipSetSpell(GameTooltip)
end
''')
        lua.execute((ROOT / "client-addons" / "BygdokGlyphTooltips" /
                     "BygdokGlyphTooltips.lua").read_text())
        lua.execute(r'''
spell(20165)
assert(GameTooltipTextLeft2.text=="140 Mana")
glyph=900001
frame.event(frame,"GLYPH_UPDATED")
assert(GameTooltipTextLeft2.text=="0 Mana")
assert(string.find(GameTooltipTextLeft4.text,"lowest health percentage",1,true))
assert(string.find(GameTooltipTextLeft4.text,"damage dealt is reduced by 50%",1,true))
assert(string.find(GameTooltipTextLeft4.text,"healing done is increased by 50%",1,true))
assert(string.find(GameTooltipTextLeft4.text,"3 charges",1,true))
assert(GameTooltipTextLeft3.text=="Instant cast")
glyph=nil
frame.event(frame,"GLYPH_REMOVED")
assert(GameTooltipTextLeft2.text=="140 Mana")
assert(GameTooltipTextLeft4.text=="Original effect")
glyph=900005
spell(21084)
assert(GameTooltipTextLeft2.text=="0 Mana")
assert(string.find(GameTooltipTextLeft4.text,"cleave",1,true))
assert(string.find(GameTooltipTextLeft4.text,"25%",1,true))
assert(string.find(GameTooltipTextLeft4.text,"damage taken is reduced by 20%",1,true))
spell(20154)
assert(GameTooltipTextLeft2.text=="0 Mana")
assert(string.find(GameTooltipTextLeft4.text,"damage taken is reduced by 20%",1,true))
spell(20184)
assert(GameTooltipTextLeft2.text=="140 Mana")
spell(20166)
assert(GameTooltipTextLeft2.text=="140 Mana")
glyph=900001
spell(20166)
assert(GameTooltipTextLeft2.text=="140 Mana")
assert(GameTooltipTextLeft4.text=="Original effect")
GameTooltip.scripts.OnTooltipCleared(GameTooltip)
GameTooltip.count=3
GameTooltipTextLeft2=line("Original buff",1,1,1)
GameTooltipTextLeft3=line("20 minutes remaining",1,1,1)
buffSpell=20165
GameTooltip.hooks.SetUnitBuff(GameTooltip,"player",1)
assert(string.find(GameTooltipTextLeft2.text,"cannot receive",1,true))
assert(GameTooltipTextLeft3.text=="20 minutes remaining")
glyph=nil
frame.event(frame,"ACTIVE_TALENT_GROUP_CHANGED")
assert(GameTooltipTextLeft2.text=="Original buff")
GameTooltip.scripts.OnTooltipCleared(GameTooltip)
GameTooltip.hooks.SetUnitBuff(GameTooltip,"target",1)
assert(GameTooltipTextLeft2.text=="Original buff")
buffSpell=900007
GameTooltip.hooks.SetUnitBuff(GameTooltip,"player",1)
assert(requests==1)
assert(string.find(GameTooltipTextLeft2.text,"unavailable",1,true))
frame.event(frame,"CHAT_MSG_ADDON","BYGDOK_GLYPH","SHIELD:150","WHISPER","Other")
assert(string.find(GameTooltipTextLeft2.text,"unavailable",1,true))
frame.event(frame,"CHAT_MSG_ADDON","BYGDOK_GLYPH","SHIELD:150","PARTY","Tester")
frame.event(frame,"CHAT_MSG_ADDON","OTHER","SHIELD:150","WHISPER","Tester")
assert(string.find(GameTooltipTextLeft2.text,"unavailable",1,true))
frame.event(frame,"CHAT_MSG_ADDON","BYGDOK_GLYPH","SHIELD:150","WHISPER","Tester")
assert(GameTooltipTextLeft2.text=="Absorbs 150 damage.")
assert(GameTooltipTextLeft3.text=="20 minutes remaining")
now=0.1
frame.update(frame,0.25)
assert(requests==1)
now=0.3
frame.update(frame,0.25)
assert(requests==2)
frame.event(frame,"CHAT_MSG_ADDON","BYGDOK_GLYPH","SHIELD:70","WHISPER","Tester")
assert(GameTooltipTextLeft2.text=="Absorbs 70 damage.")
now=0.6
frame.update(frame,0.25)
frame.event(frame,"CHAT_MSG_ADDON","BYGDOK_GLYPH","SHIELD:200","WHISPER","Tester")
assert(GameTooltipTextLeft2.text=="Absorbs 200 damage.")
now=0.9
frame.update(frame,0.25)
frame.event(frame,"CHAT_MSG_ADDON","BYGDOK_GLYPH","SHIELD:no","WHISPER","Tester")
frame.event(frame,"CHAT_MSG_ADDON","BYGDOK_GLYPH","SHIELD:9999999999","WHISPER","Tester")
assert(GameTooltipTextLeft2.text=="Absorbs 200 damage.")
frame.event(frame,"CHAT_MSG_ADDON","BYGDOK_GLYPH","SHIELD:0","WHISPER","Tester")
assert(GameTooltipTextLeft2.text=="Absorbs 0 damage.")
now=2.1
frame.update(frame,0.25)
assert(string.find(GameTooltipTextLeft2.text,"unavailable",1,true))
GameTooltip.shown=false
local hiddenRequests=requests
now=2.5
frame.update(frame,0.25)
assert(requests==hiddenRequests)
GameTooltip.shown=true
frame.event(frame,"PLAYER_ENTERING_WORLD")
assert(string.find(GameTooltipTextLeft2.text,"unavailable",1,true))
GameTooltip.scripts.OnTooltipCleared(GameTooltip)
local before=requests
now=3
frame.update(frame,0.25)
assert(requests==before)
''')
