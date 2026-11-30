#pragma once
#include "Stub.h"
struct SpellMgr
{
    SpellInfo heal;
    SpellInfo protectorHeal, art, lesserArt;
    bool available = true;
    SpellMgr() { heal.Id = 900008; protectorHeal.Id = 900009; art.Id = 59578; lesserArt.Id = 53489; }
    SpellInfo const* GetSpellInfo(uint32 id) const
    {
        if (!available) return nullptr;
        if (id == 900008) return &heal;
        if (id == 900009) return &protectorHeal;
        if (id == 59578) return &art;
        if (id == 53489) return &lesserArt;
        return nullptr;
    }
};
inline SpellMgr glyphSpellMgr;
inline SpellMgr* sSpellMgr = &glyphSpellMgr;
inline bool AuraScript::ValidateSpellInfo(std::initializer_list<uint32> ids) const
{
    for (uint32 id : ids)
        if (!sSpellMgr->GetSpellInfo(id))
            return false;
    return true;
}
