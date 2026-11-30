#pragma once
#include <sstream>
#include <string>
#include <vector>
inline std::vector<std::string> glyphLogs;
template<class... Args>
void GlyphLog(char const*, char const* format, Args const&... args)
{
    std::ostringstream out;
    out << format;
    ((out << "|" << args), ...);
    glyphLogs.push_back(out.str());
}
#define LOG_INFO(...) GlyphLog(__VA_ARGS__)
