#ifndef BYGDOK_GLYPH_VENDOR_CATALOG_H
#define BYGDOK_GLYPH_VENDOR_CATALOG_H

#include <cstdint>

namespace BygdokGlyphVendor
{
constexpr std::uint32_t VendorBase = 9000100;
constexpr std::uint32_t MinorVendorBase = 9000200;
constexpr std::uint32_t MajorPrice = 2500;
constexpr std::uint32_t MinorPrice = 1000;

enum class Type { Major, Minor };

struct GlyphDisplays
{
    std::uint32_t major;
    std::uint32_t minor;
};

inline GlyphDisplays DisplaysForClass(std::uint32_t playerClass)
{
    switch (playerClass)
    {
        case 1: return {58842, 58843};
        case 2: return {58832, 58833};
        case 3: return {58829, 59343};
        case 4: return {58836, 58837};
        case 5: return {58834, 58835};
        case 6: return {58825, 58826};
        case 7: return {58839, 58838};
        case 8: return {58830, 58831};
        case 9: return {58841, 58840};
        case 11: return {58828, 58827};
        default: return {0, 0};
    }
}

inline bool IsCatalogItem(std::uint32_t playerClass, std::uint32_t itemId,
    std::uint32_t itemClass, std::uint32_t subclass, std::uint32_t display,
    bool playerCast)
{
    GlyphDisplays const displays = DisplaysForClass(playerClass);
    if (!displays.major || itemClass != 16 || subclass != playerClass || !playerCast)
        return false;
    if (itemId == 900001 || itemId == 900005)
        return playerClass == 2 && display == displays.major;
    return itemId <= 50125 && itemId != 45908 &&
        (display == displays.major || display == displays.minor);
}

inline std::uint32_t VendorEntry(std::uint32_t playerClass, Type type)
{
    return (type == Type::Major ? VendorBase : MinorVendorBase) + playerClass;
}

inline bool IsType(std::uint32_t playerClass, std::uint32_t display, Type type)
{
    GlyphDisplays const displays = DisplaysForClass(playerClass);
    std::uint32_t const expected = type == Type::Major ? displays.major : displays.minor;
    return expected && display == expected;
}

inline std::uint32_t Price(std::uint32_t playerClass, std::uint32_t display)
{
    GlyphDisplays const displays = DisplaysForClass(playerClass);
    return displays.minor && display == displays.minor ? MinorPrice : MajorPrice;
}
}

#endif
