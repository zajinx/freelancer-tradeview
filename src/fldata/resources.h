#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fl {

// The game's text lives in resource-only DLLs. A resource id names both the DLL and the entry:
// the DLL is id >> 16 (0 is resources.dll, the rest follow [Resources] in freelancer.ini) and
// the entry is id & 0xFFFF. Names are string-table entries; infocards are HTML resources that
// hold a small XML document in UTF-16.
//
// The DLLs are mapped as data only: none of their code runs.
class Resources {
public:
    Resources();
    ~Resources();
    Resources(const Resources&) = delete;
    Resources& operator=(const Resources&) = delete;

    // dlls[0] is resources.dll. A file that cannot be opened is skipped (its ids then resolve
    // to nothing) and named in *warnings.
    void Load(const std::vector<std::filesystem::path>& dlls, std::vector<std::string>* warnings);

    std::string Name(uint32_t id) const;      // UTF-8; empty if there is no such string
    std::string Infocard(uint32_t id) const;  // UTF-8 plain text, one line per paragraph; empty if none

private:
    std::vector<void*> modules_;  // HMODULE, or null where a DLL could not be opened
};

// Turns an infocard's XML into plain text: tags go, <PARA/> ends a line, entities are decoded.
std::string InfocardXmlToText(std::wstring_view xml);

}  // namespace fl
