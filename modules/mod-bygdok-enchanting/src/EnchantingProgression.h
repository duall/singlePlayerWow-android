#ifndef BYGDOK_ENCHANTING_PROGRESSION_H
#define BYGDOK_ENCHANTING_PROGRESSION_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace BygdokEnchanting
{
struct Mapping
{
    std::uint32_t spell;
    std::uint8_t stage;
};

// See README.md for the historical evidence.
constexpr std::array<Mapping, 17> Mappings{{
    {7418, 0},
    {7420, 0},
    {7454, 0},
    {7457, 0},
    {7745, 0},
    {7748, 0},
    {7779, 0},
    {7861, 0},
    {7863, 0},
    {27975, 8},
    {27981, 8},
    {27982, 8},
    {27984, 8},
    {34010, 8},
    {42974, 11},
    {64441, 14},
    {64579, 14},
}};

constexpr bool ValidMappings()
{
    for (std::size_t i = 0; i < Mappings.size(); ++i)
    {
        if (!Mappings[i].spell || Mappings[i].stage > 18)
            return false;
        for (std::size_t j = 0; j < i; ++j)
            if (Mappings[i].spell == Mappings[j].spell)
                return false;
    }
    return true;
}

static_assert(ValidMappings(), "Enchanting progression mappings must be unique and use valid stages");

constexpr std::optional<std::uint8_t> ProgressionStage(std::uint32_t spell)
{
    for (Mapping const& mapping : Mappings)
        if (mapping.spell == spell)
            return mapping.stage;
    return std::nullopt;
}
}

#endif
