#include "../src/GlyphOfWisdom.cpp"
#include <cassert>

int main()
{
    Unit paladin, target;
    DamageInfo damage{1001};
    ProcEventInfo event{&paladin, &target, &damage};
    spell_glyph_of_wisdom glyph;
    spell_seal_of_wisdom_glyph seal;
    assert(!glyph.CheckProc(event));
    assert(seal.CheckProc(event));
    paladin.auras.insert(SealOfWisdom);
    paladin.auras.insert(GlyphOfWisdom);
    assert(!glyph.CheckProc(event));
    assert(seal.CheckProc(event));
    glyph.HandleProc(nullptr, event);
    assert(paladin.mana == 0 && paladin.spell == 0);
    paladin.auras.erase(SealOfWisdom);
    paladin.auras.insert(SealOfLight);
    assert(glyph.CheckProc(event));
    glyph.HandleProc(nullptr, event);
    assert(paladin.mana == 0);
    damage.damage = 0;
    assert(!glyph.CheckProc(event));
    damage.damage = 100;
    event.target = &paladin;
    assert(!glyph.CheckProc(event));
    event.target = &target;
    paladin.alive = false;
    assert(!glyph.CheckProc(event));
    paladin.alive = true;
    paladin.player = false;
    assert(!glyph.CheckProc(event));
    paladin.player = true;
    event.damage = nullptr;
    assert(!glyph.CheckProc(event));
    event.actor = nullptr;
    assert(!glyph.CheckProc(event));
}
