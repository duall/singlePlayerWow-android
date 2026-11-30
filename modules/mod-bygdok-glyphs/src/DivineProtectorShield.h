#pragma once

#include <algorithm>
#include <cstdint>

namespace BygdokGlyphs
{
constexpr std::uint32_t CalculateDivineProtectorShield(std::uint32_t current,
                                                       std::uint32_t damage,
                                                       std::uint32_t maxHealth)
{
    std::uint64_t cap = std::uint64_t(maxHealth) * 20 / 100;
    std::uint64_t added = std::uint64_t(damage) * 50 / 100;
    return static_cast<std::uint32_t>(std::min<std::uint64_t>(cap, std::uint64_t(current) + added));
}
}
