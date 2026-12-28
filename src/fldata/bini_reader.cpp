#include "bini_reader.h"

#include <charconv>
#include <cstdint>
#include <cstring>

namespace fl {
namespace {

const size_t kHeaderSize = 12;

// Reads forward through the section part of the file; every read is checked against its end.
class Reader {
public:
    Reader(const unsigned char* data, size_t begin, size_t end) : data_(data), pos_(begin), end_(end) {}

    bool AtEnd() const { return pos_ >= end_; }
    bool U8(uint32_t* out) { return Read(1, out); }
    bool U16(uint32_t* out) { return Read(2, out); }
    bool U32(uint32_t* out) { return Read(4, out); }

private:
    bool Read(size_t bytes, uint32_t* out)
    {
        if (end_ - pos_ < bytes)
            return false;
        uint32_t value = 0;
        for (size_t i = 0; i < bytes; ++i)
            value |= static_cast<uint32_t>(data_[pos_ + i]) << (8 * i);
        pos_ += bytes;
        *out = value;
        return true;
    }

    const unsigned char* data_;
    size_t pos_;
    size_t end_;
};

struct StringTable {
    const char* data;
    size_t size;

    // A string must start inside the table and end (with its NUL) inside it too.
    bool Get(uint32_t offset, std::string* out) const
    {
        if (offset >= size)
            return false;
        const void* nul = std::memchr(data + offset, 0, size - offset);
        if (nul == nullptr)
            return false;
        out->assign(data + offset, static_cast<const char*>(nul));
        return true;
    }
};

std::string FormatFloat(float value)
{
    // The shortest text that reads back as the same float: 1.08, not 1.08000004.
    char buffer[32];
    const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    return std::string(buffer, result.ptr);
}

bool Refuse(std::string* error, const char* reason)
{
    if (error != nullptr)
        *error = reason;
    return false;
}

}  // namespace

bool IsBini(const void* data, size_t size)
{
    return data != nullptr && size >= 4 && std::memcmp(data, "BINI", 4) == 0;
}

bool ParseBini(const void* data, size_t size, IniFile* out, std::string* error)
{
    out->sections.clear();
    if (error != nullptr)
        error->clear();

    if (!IsBini(data, size))
        return Refuse(error, "not a BINI file");
    if (size < kHeaderSize)
        return Refuse(error, "BINI header is cut short");

    const unsigned char* bytes = static_cast<const unsigned char*>(data);
    Reader header(bytes, 4, kHeaderSize);
    uint32_t version = 0, stringsAt = 0;
    header.U32(&version);
    header.U32(&stringsAt);
    if (version != 1)
        return Refuse(error, "unknown BINI version");
    if (stringsAt < kHeaderSize || stringsAt > size)
        return Refuse(error, "BINI string table lies outside the file");

    const StringTable strings{static_cast<const char*>(data) + stringsAt, size - stringsAt};
    Reader reader(bytes, kHeaderSize, stringsAt);

    IniFile file;
    while (!reader.AtEnd()) {
        uint32_t nameAt = 0, entryCount = 0;
        if (!reader.U16(&nameAt) || !reader.U16(&entryCount))
            return Refuse(error, "BINI section is cut short");
        IniSection section;
        if (!strings.Get(nameAt, &section.name))
            return Refuse(error, "BINI section name lies outside the string table");

        section.entries.reserve(entryCount);
        for (uint32_t e = 0; e < entryCount; ++e) {
            uint32_t keyAt = 0, valueCount = 0;
            if (!reader.U16(&keyAt) || !reader.U8(&valueCount))
                return Refuse(error, "BINI entry is cut short");
            IniEntry entry;
            if (!strings.Get(keyAt, &entry.key))
                return Refuse(error, "BINI key lies outside the string table");

            entry.values.reserve(valueCount);
            for (uint32_t v = 0; v < valueCount; ++v) {
                uint32_t type = 0, raw = 0;
                if (!reader.U8(&type) || !reader.U32(&raw))
                    return Refuse(error, "BINI value is cut short");
                switch (type) {
                case 1:
                    entry.values.push_back(std::to_string(static_cast<int32_t>(raw)));
                    break;
                case 2: {
                    float number;
                    std::memcpy(&number, &raw, sizeof(number));
                    entry.values.push_back(FormatFloat(number));
                    break;
                }
                case 3: {
                    std::string text;
                    if (!strings.Get(raw, &text))
                        return Refuse(error, "BINI string value lies outside the string table");
                    entry.values.push_back(std::move(text));
                    break;
                }
                default:
                    return Refuse(error, "unknown BINI value type");
                }
            }
            section.entries.push_back(std::move(entry));
        }
        file.sections.push_back(std::move(section));
    }

    *out = std::move(file);
    return true;
}

}  // namespace fl
