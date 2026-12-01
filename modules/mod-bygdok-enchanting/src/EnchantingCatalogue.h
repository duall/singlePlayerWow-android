#ifndef BYGDOK_ENCHANTING_CATALOGUE_H
#define BYGDOK_ENCHANTING_CATALOGUE_H

#include <cstdint>
#include <map>
#include <vector>

class SpellInfo;
struct SpellItemEnchantmentEntry;

namespace BygdokEnchanting
{
struct Recipe
{
    SpellInfo const* spell;
    SpellItemEnchantmentEntry const* enchantment;
    std::map<std::uint32_t, std::uint32_t> reagents;
    std::uint8_t stage;
    std::uint32_t acquisitionCost;
};

std::vector<Recipe> const& Catalogue();
}
#endif
