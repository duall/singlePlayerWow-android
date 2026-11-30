#include "../src/GlyphVendorCatalog.h"

#include <cassert>
#include <cstdint>
#include <iostream>

int main()
{
    using namespace BygdokGlyphVendor;
    for (std::uint32_t playerClass : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 11u})
    {
        GlyphDisplays displays = DisplaysForClass(playerClass);
        assert(displays.major && displays.minor && displays.major != displays.minor);
        assert(Price(playerClass, displays.major) == 2500);
        assert(Price(playerClass, displays.minor) == 1000);
        assert(VendorEntry(playerClass, Type::Major) != VendorEntry(playerClass, Type::Minor));
        assert(IsType(playerClass, displays.major, Type::Major));
        assert(!IsType(playerClass, displays.major, Type::Minor));
        assert(IsType(playerClass, displays.minor, Type::Minor));
        assert(!IsType(playerClass, displays.minor, Type::Major));
        assert(IsCatalogItem(playerClass, 40000, 16, playerClass, displays.major, true));
        assert(IsCatalogItem(playerClass, 40001, 16, playerClass, displays.minor, true));
        assert(!IsCatalogItem(playerClass, 40001, 16, playerClass, displays.minor, false));
        assert(!IsCatalogItem(playerClass, 40001, 15, playerClass, displays.minor, true));
        assert(!IsCatalogItem(playerClass, 40001, 16, playerClass + 1, displays.minor, true));
    }
    assert(!DisplaysForClass(10).major);
    assert(IsCatalogItem(2, 900001, 16, 2, 58832, true));
    assert(IsCatalogItem(2, 900005, 16, 2, 58832, true));
    assert(!IsCatalogItem(2, 900003, 16, 2, 58832, true));
    assert(!IsCatalogItem(4, 45908, 16, 4, 58836, true));
    assert(!IsCatalogItem(8, 43362, 16, 8, 57365, true));
    assert(!IsCatalogItem(6, 44432, 16, 6, 56592, true));

    std::uint32_t id, itemClass, subclass, display, flags;
    while (std::cin >> id >> itemClass >> subclass >> display >> flags)
        if (IsCatalogItem(subclass, id, itemClass, subclass, display, (flags & 64) != 0))
            std::cout << subclass << ' ' << id << ' ' << Price(subclass, display) << ' '
                << IsType(subclass, display, Type::Major) << ' ' << IsType(subclass, display, Type::Minor) << '\n';
}
