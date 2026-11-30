#pragma once

#include "Log.h"
#include "StallDiagnostics.h"

#include <chrono>

namespace BygdokGlyphs
{
class DiagnosticSampler
{
public:
    bool Permit()
    {
        if (!BygdokDiagnostics::Enabled())
            return false;
        auto now = std::chrono::steady_clock::now();
        if (sampled && now - last < std::chrono::seconds(1))
            return false;
        sampled = true;
        last = now;
        return true;
    }

private:
    bool sampled = false;
    std::chrono::steady_clock::time_point last;
};
}
