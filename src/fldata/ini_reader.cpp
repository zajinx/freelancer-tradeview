#include "ini_reader.h"

#include <cerrno>
#include <cstdlib>
#include <fstream>

#include "bini_reader.h"

namespace fl {
namespace {

char LowerAscii(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
}

bool IsSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

std::string_view Trim(std::string_view text)
{
    while (!text.empty() && IsSpace(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && IsSpace(text.back()))
        text.remove_suffix(1);
    return text;
}

bool ParseInt(std::string_view text, long long* out)
{
    if (text.empty())
        return false;
    const std::string copy(text);
    char* end = nullptr;
    errno = 0;
    const long long value = std::strtoll(copy.c_str(), &end, 10);
    if (end == copy.c_str() || errno == ERANGE)
        return false;
    *out = value;
    return true;
}

bool ParseNum(std::string_view text, double* out)
{
    if (text.empty())
        return false;
    const std::string copy(text);
    char* end = nullptr;
    const double value = std::strtod(copy.c_str(), &end);
    if (end == copy.c_str())
        return false;
    *out = value;
    return true;
}

}  // namespace

// --- IniEntry ---------------------------------------------------------------------------------
std::string_view IniEntry::Str(size_t index, std::string_view fallback) const
{
    return index < values.size() ? std::string_view(values[index]) : fallback;
}

long long IniEntry::Int(size_t index, long long fallback) const
{
    long long value = 0;
    return index < values.size() && ParseInt(values[index], &value) ? value : fallback;
}

double IniEntry::Num(size_t index, double fallback) const
{
    double value = 0.0;
    return index < values.size() && ParseNum(values[index], &value) ? value : fallback;
}

// --- IniSection -------------------------------------------------------------------------------
bool IniSection::Is(std::string_view sectionName) const
{
    return EqualsNoCase(name, sectionName);
}

const IniEntry* IniSection::Find(std::string_view key) const
{
    for (const IniEntry& entry : entries)
        if (EqualsNoCase(entry.key, key))
            return &entry;
    return nullptr;
}

std::vector<const IniEntry*> IniSection::All(std::string_view key) const
{
    std::vector<const IniEntry*> found;
    for (const IniEntry& entry : entries)
        if (EqualsNoCase(entry.key, key))
            found.push_back(&entry);
    return found;
}

std::string_view IniSection::Str(std::string_view key, std::string_view fallback) const
{
    const IniEntry* entry = Find(key);
    return entry != nullptr ? entry->Str(0, fallback) : fallback;
}

long long IniSection::Int(std::string_view key, long long fallback) const
{
    const IniEntry* entry = Find(key);
    return entry != nullptr ? entry->Int(0, fallback) : fallback;
}

double IniSection::Num(std::string_view key, double fallback) const
{
    const IniEntry* entry = Find(key);
    return entry != nullptr ? entry->Num(0, fallback) : fallback;
}

// --- helpers ----------------------------------------------------------------------------------
bool LessNoCase(std::string_view a, std::string_view b)
{
    const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
    const size_t shared = a.size() < b.size() ? a.size() : b.size();
    for (size_t i = 0; i < shared; ++i) {
        const unsigned char x = static_cast<unsigned char>(lower(a[i])), y = static_cast<unsigned char>(lower(b[i]));
        if (x != y)
            return x < y;
    }
    if (a.size() != b.size())
        return a.size() < b.size();
    return a < b;  // the same but for case: byte order, so there is still exactly one order
}

bool EqualsNoCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (LowerAscii(a[i]) != LowerAscii(b[i]))
            return false;
    return true;
}

std::string ToLower(std::string_view text)
{
    std::string out(text);
    for (char& c : out)
        c = LowerAscii(c);
    return out;
}

// --- text form --------------------------------------------------------------------------------
void ParseIniText(std::string_view text, IniFile* out)
{
    out->sections.clear();
    if (text.size() >= 3 && text.substr(0, 3) == "\xEF\xBB\xBF")
        text.remove_prefix(3);

    int lineNumber = 0;
    while (!text.empty()) {
        const size_t lineEnd = text.find('\n');
        std::string_view line = text.substr(0, lineEnd);
        text.remove_prefix(lineEnd == std::string_view::npos ? text.size() : lineEnd + 1);
        ++lineNumber;

        const size_t comment = line.find(';');
        if (comment != std::string_view::npos)
            line = line.substr(0, comment);
        line = Trim(line);
        if (line.empty())
            continue;

        if (line.front() == '[') {
            const size_t close = line.find(']');
            IniSection section;
            section.name = std::string(Trim(line.substr(1, close == std::string_view::npos ? std::string_view::npos : close - 1)));
            section.line = lineNumber;
            out->sections.push_back(std::move(section));
            continue;
        }
        if (out->sections.empty())
            continue;  // nothing belongs to a line that comes before the first section

        IniEntry entry;
        entry.line = lineNumber;
        const size_t equals = line.find('=');
        entry.key = std::string(Trim(line.substr(0, equals)));
        if (equals != std::string_view::npos) {
            std::string_view rest = Trim(line.substr(equals + 1));
            while (!rest.empty()) {
                const size_t comma = rest.find(',');
                entry.values.emplace_back(Trim(rest.substr(0, comma)));
                if (comma == std::string_view::npos)
                    break;
                rest.remove_prefix(comma + 1);
                if (rest.empty())
                    entry.values.emplace_back();  // "a, b," ends with an empty value
            }
        }
        out->sections.back().entries.push_back(std::move(entry));
    }
}

// --- files ------------------------------------------------------------------------------------
bool LoadIni(const std::filesystem::path& path, IniFile* out, std::string* error)
{
    out->sections.clear();
    if (error != nullptr)
        error->clear();

    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        if (error != nullptr)
            *error = "cannot open " + path.u8string();
        return false;
    }
    // Its size first: a read that fails on the way must not pass for the end of a shorter file.
    stream.seekg(0, std::ios::end);
    const std::streamoff size = stream.tellg();
    stream.seekg(0, std::ios::beg);
    std::string bytes(size > 0 ? static_cast<size_t>(size) : 0, '\0');
    if (size < 0 || !stream.read(bytes.data(), static_cast<std::streamsize>(size))) {
        if (error != nullptr)
            *error = "cannot read " + path.u8string();
        return false;
    }

    if (IsBini(bytes.data(), bytes.size())) {
        std::string reason;
        if (!ParseBini(bytes.data(), bytes.size(), out, &reason)) {
            if (error != nullptr)
                *error = path.u8string() + ": " + reason;
            return false;
        }
        return true;
    }
    ParseIniText(bytes, out);
    return true;
}

}  // namespace fl
