#include "plugin_stand_ins.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "plugin/data/game_data.h"
#include "plugin/log.h"

namespace {
const fl::Index* g_index = nullptr;
const fl::Lore* g_lore = nullptr;
thread_local bool t_noMemory = false;
}  // namespace

// The whole test program's, for stand_ins::NoMemory. All other forms of `new` come here in the end, and `delete` gives back to free().
void* operator new(size_t size)
{
    void* const room = t_noMemory ? nullptr : std::malloc(size != 0 ? size : 1);
    if (room == nullptr)
        throw std::bad_alloc();
    return room;
}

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

std::shared_ptr<const tv::data::KeptPick>& KeptPick()
{
    static std::shared_ptr<const tv::data::KeptPick> pick;
    return pick;
}

std::vector<tv::data::KeptPick>& PicksStored()
{
    static std::vector<tv::data::KeptPick> picks;
    return picks;
}

bool LoggedLine(const char* beginning)
{
    for (const std::string& line : Logged())
        if (line.compare(0, std::strlen(beginning), beginning) == 0)
            return true;
    return false;
}

NoMemory::NoMemory() { t_noMemory = true; }
NoMemory::~NoMemory() { t_noMemory = false; }

}  // namespace stand_ins

namespace tv {

void Log(const char* format, ...)
{
    char text[1000];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    const bool noMemory = t_noMemory;
    t_noMemory = false;
    stand_ins::Logged().push_back(text);
    t_noMemory = noMemory;
}

const char* DescribeAddress(const void*, char* buffer, size_t size)
{
    std::snprintf(buffer, size, "somewhere");
    return buffer;
}

const fl::Index* data::GetIndex() { return g_index; }
const fl::Lore* data::GetLore() { return g_lore; }
std::shared_ptr<const data::KeptPick> data::GetKeptPick() { return stand_ins::KeptPick(); }
void data::StoreKeptPick(const KeptPick& pick) { stand_ins::PicksStored().push_back(pick); }

}  // namespace tv
