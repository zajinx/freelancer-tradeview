#include "resources.h"

#include <windows.h>

namespace fl {
namespace {

const wchar_t* const kHtmlResource = MAKEINTRESOURCEW(23);   // RT_HTML
const wchar_t* const kStringResource = MAKEINTRESOURCEW(6);  // RT_STRING

std::string ToUtf8(std::wstring_view text)
{
    if (text.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(size > 0 ? size : 0), '\0');
    if (size > 0)
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

// The bytes of one resource, or nothing.
bool FindBytes(HMODULE module, const wchar_t* type, unsigned entry, const unsigned char** data, size_t* size)
{
    const HRSRC found = FindResourceW(module, MAKEINTRESOURCEW(entry), type);
    if (found == nullptr)
        return false;
    const HGLOBAL loaded = LoadResource(module, found);
    if (loaded == nullptr)
        return false;
    *data = static_cast<const unsigned char*>(LockResource(loaded));
    *size = SizeofResource(module, found);
    return *data != nullptr && *size != 0;
}

bool DecodeEntity(std::wstring_view name, wchar_t* out)
{
    if (name == L"amp") { *out = L'&'; return true; }
    if (name == L"lt") { *out = L'<'; return true; }
    if (name == L"gt") { *out = L'>'; return true; }
    if (name == L"quot") { *out = L'"'; return true; }
    if (name == L"apos") { *out = L'\''; return true; }
    if (name.size() >= 2 && name[0] == L'#') {
        const bool hex = name[1] == L'x' || name[1] == L'X';
        unsigned value = 0;
        for (size_t i = hex ? 2 : 1; i < name.size(); ++i) {
            const wchar_t c = name[i];
            unsigned digit;
            if (c >= L'0' && c <= L'9') digit = static_cast<unsigned>(c - L'0');
            else if (hex && c >= L'a' && c <= L'f') digit = static_cast<unsigned>(c - L'a' + 10);
            else if (hex && c >= L'A' && c <= L'F') digit = static_cast<unsigned>(c - L'A' + 10);
            else return false;
            value = value * (hex ? 16u : 10u) + digit;
            if (value > 0xFFFF)
                return false;
        }
        if (value == 0 || name.size() == (hex ? 2u : 1u))
            return false;
        *out = static_cast<wchar_t>(value);
        return true;
    }
    return false;
}

}  // namespace

Resources::Resources() = default;

Resources::~Resources()
{
    for (void* module : modules_)
        if (module != nullptr)
            FreeLibrary(static_cast<HMODULE>(module));
}

void Resources::Load(const std::vector<std::filesystem::path>& dlls, std::vector<std::string>* warnings)
{
    for (void* module : modules_)
        if (module != nullptr)
            FreeLibrary(static_cast<HMODULE>(module));
    modules_.clear();

    for (const std::filesystem::path& path : dlls) {
        // Mapped as data: nothing in the file is executed.
        const HMODULE module = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        if (module == nullptr && warnings != nullptr)
            warnings->push_back("cannot open resource DLL " + path.u8string() + " (error " + std::to_string(GetLastError()) + ")");
        modules_.push_back(module);
    }
}

std::string Resources::Name(uint32_t id) const
{
    const size_t dll = id >> 16;
    const unsigned entry = id & 0xFFFF;
    if (dll >= modules_.size() || modules_[dll] == nullptr)
        return {};

    // Strings are stored sixteen to a block; each is a length followed by that many UTF-16 units.
    const unsigned char* data = nullptr;
    size_t size = 0;
    if (!FindBytes(static_cast<HMODULE>(modules_[dll]), kStringResource, entry / 16 + 1, &data, &size))
        return {};
    size_t at = 0;
    for (unsigned i = 0; i <= entry % 16; ++i) {
        if (at + 2 > size)
            return {};
        const size_t length = static_cast<size_t>(data[at]) | (static_cast<size_t>(data[at + 1]) << 8);
        at += 2;
        if (at + length * 2 > size)
            return {};
        if (i == entry % 16)
            return ToUtf8(std::wstring_view(reinterpret_cast<const wchar_t*>(data + at), length));
        at += length * 2;
    }
    return {};
}

std::string Resources::Infocard(uint32_t id) const
{
    const size_t dll = id >> 16;
    const unsigned entry = id & 0xFFFF;
    if (dll >= modules_.size() || modules_[dll] == nullptr || entry == 0)
        return {};

    const unsigned char* data = nullptr;
    size_t size = 0;
    if (!FindBytes(static_cast<HMODULE>(modules_[dll]), kHtmlResource, entry, &data, &size))
        return {};

    std::wstring xml;
    const bool hasMark = size >= 2 && data[0] == 0xFF && data[1] == 0xFE;
    if (hasMark || (size >= 2 && data[1] == 0)) {
        // UTF-16, little-endian, which is what the game's infocards are.
        const size_t start = hasMark ? 2 : 0;
        xml.assign(reinterpret_cast<const wchar_t*>(data + start), (size - start) / 2);
    } else {
        for (size_t i = 0; i < size; ++i)
            xml.push_back(static_cast<wchar_t>(data[i]));
    }
    return InfocardXmlToText(xml);
}

std::string InfocardXmlToText(std::wstring_view xml)
{
    std::wstring text;
    for (size_t i = 0; i < xml.size();) {
        const wchar_t c = xml[i];
        if (c == L'<') {
            const size_t close = xml.find(L'>', i);
            if (close == std::wstring_view::npos)
                break;
            std::wstring_view tag = xml.substr(i + 1, close - i - 1);
            if (tag.size() >= 4 && (tag[0] == L'P' || tag[0] == L'p') && (tag[1] == L'A' || tag[1] == L'a') &&
                (tag[2] == L'R' || tag[2] == L'r') && (tag[3] == L'A' || tag[3] == L'a') &&
                (tag.size() == 4 || tag[4] == L'/' || tag[4] == L' '))
                text.push_back(L'\n');
            i = close + 1;
        } else if (c == L'&') {
            const size_t end = xml.find(L';', i);
            wchar_t decoded = 0;
            if (end != std::wstring_view::npos && end - i <= 10 && DecodeEntity(xml.substr(i + 1, end - i - 1), &decoded)) {
                text.push_back(decoded);
                i = end + 1;
            } else {
                text.push_back(c);
                ++i;
            }
        } else {
            if (c != L'\r' && c != L'\n' && c != 0)
                text.push_back(c);
            ++i;
        }
    }

    // Tidy the lines: nothing blank at either end, never more than one blank line in a row.
    std::wstring tidy;
    size_t newlines = 0;
    for (const wchar_t c : text) {
        if (c == L'\n') {
            ++newlines;
            continue;
        }
        if (newlines != 0 && !tidy.empty())
            tidy.append(newlines > 2 ? 2 : newlines, L'\n');
        newlines = 0;
        tidy.push_back(c);
    }
    return ToUtf8(tidy);
}

}  // namespace fl
