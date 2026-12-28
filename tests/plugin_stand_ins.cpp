#include "plugin_stand_ins.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "plugin/data/game_data.h"
#include "plugin/log.h"

namespace {
const fl::Index* g_index = nullptr;
const fl::Lore* g_lore = nullptr;
}  // namespace

namespace stand_ins {

std::vector<std::string>& Logged()
{
    static std::vector<std::string> lines;
    return lines;
}

void SetData(const fl::Index* index, const fl::Lore* lore)
{
    g_index = index;
    g_lore = lore;
}

bool LoggedLine(const char* beginning)
{
    for (const std::string& line : Logged())
        if (line.compare(0, std::strlen(beginning), beginning) == 0)
            return true;
    return false;
}

}  // namespace stand_ins

namespace tv {

void Log(const char* format, ...)
{
    char text[1000];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    stand_ins::Logged().push_back(text);
}

const fl::Index* data::GetIndex() { return g_index; }
const fl::Lore* data::GetLore() { return g_lore; }

}  // namespace tv
