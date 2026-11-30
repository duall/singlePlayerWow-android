#include "../src/DivineProtectorShield.h"

#include <cassert>
#include <cstdint>
#include <limits>

int main()
{
    using BygdokGlyphs::CalculateDivineProtectorShield;
    assert(CalculateDivineProtectorShield(0, 100, 1000) == 50);
    assert(CalculateDivineProtectorShield(50, 100, 1000) == 100);
    assert(CalculateDivineProtectorShield(180, 100, 1000) == 200);
    assert(CalculateDivineProtectorShield(300, 0, 1000) == 200);
    assert(CalculateDivineProtectorShield(0, 1, 1000) == 0);
    assert(CalculateDivineProtectorShield(0, 3, 1000) == 1);
    assert(CalculateDivineProtectorShield(0, 10, 4) == 0);
    std::uint32_t max = std::numeric_limits<std::uint32_t>::max();
    assert(CalculateDivineProtectorShield(max, max, max) == 858993459);
}
