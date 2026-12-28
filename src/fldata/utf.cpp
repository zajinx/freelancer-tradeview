#include "utf.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "ini_reader.h"

namespace fl {
namespace {

// The layout, as found in the game's own files: a 56-byte header, then a block of 44-byte
// entries, a block of names (each ended by a zero byte) and a block of data.
//   header: "UTF ", version, entries offset, entries size, unused, entry size (44), names offset,
//           names size as allocated, names size as used, data offset, ...
//   entry:  next sibling (offset into the entries, 0 for none), name (offset into the names),
//           flags (0x10 folder, 0x80 leaf), unused, first child (folder: offset into the
//           entries; leaf: offset into the data), size as allocated, size, size again, three times.
constexpr size_t kHeaderSize = 56;
constexpr size_t kEntrySize = 44;
constexpr uint32_t kLeaf = 0x80;
constexpr int kMaxDepth = 64;
constexpr size_t kMaxFileSize = 256u * 1024 * 1024;

uint32_t U32(const std::string& bytes, size_t at)
{
    uint32_t value;
    std::memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}

struct Walker {
    const std::string& bytes;
    size_t entries = 0, entriesSize = 0, names = 0, namesSize = 0, data = 0;
    std::vector<char> seen;  // one per entry: each is visited once, so a tree that loops is caught
    std::vector<UtfFile::Leaf>* leaves = nullptr;
    const char* problem = nullptr;

    bool Fail(const char* why)
    {
        problem = why;
        return false;
    }

    bool Name(uint32_t at, std::string* out)
    {
        if (at >= namesSize)
            return Fail("an entry's name lies outside the names");
        const char* start = bytes.data() + names + at;
        const void* end = std::memchr(start, '\0', namesSize - at);
        if (end == nullptr)
            return Fail("an entry's name has no end");
        out->assign(start, static_cast<const char*>(end));
        return true;
    }

    // One entry and the siblings after it, with everything below them.
    bool Walk(uint32_t at, const std::string& folder, int depth)
    {
        if (depth > kMaxDepth)
            return Fail("the tree is deeper than any real one");
        for (;;) {
            if (at % kEntrySize != 0 || at > entriesSize || entriesSize - at < kEntrySize)
                return Fail("an entry lies outside the tree");
            if (seen[at / kEntrySize])
                return Fail("the tree loops back on itself");
            seen[at / kEntrySize] = 1;

            const size_t entry = entries + at;
            const uint32_t next = U32(bytes, entry), name = U32(bytes, entry + 4), flags = U32(bytes, entry + 8);
            const uint32_t child = U32(bytes, entry + 16), size = U32(bytes, entry + 24);
            std::string path;
            if (!Name(name, &path))
                return false;
            if (!folder.empty())
                path = folder + "/" + path;

            if (flags & kLeaf) {
                const size_t room = bytes.size() - data;
                if (child > room || size > room - child)
                    return Fail("a leaf's bytes lie outside the file");
                UtfFile::Leaf leaf;
                leaf.path = std::move(path);
                leaf.offset = data + child;
                leaf.size = size;
                leaves->push_back(std::move(leaf));
            } else if (child != 0) {
                if (!Walk(child, path, depth + 1))
                    return false;
            }
            if (next == 0)
                return true;
            at = next;
        }
    }
};

bool Refuse(UtfFile* out, std::string* error, const std::string& why)
{
    *out = UtfFile();
    if (error != nullptr)
        *error = why;
    return false;
}

}  // namespace

const UtfFile::Leaf* UtfFile::Find(std::string_view path) const
{
    for (const Leaf& leaf : leaves)
        if (EqualsNoCase(leaf.path, path))
            return &leaf;
    return nullptr;
}

bool ParseUtf(std::string bytes, UtfFile* out, std::string* error)
{
    *out = UtfFile();
    if (error != nullptr)
        error->clear();
    if (bytes.size() < kHeaderSize || std::memcmp(bytes.data(), "UTF ", 4) != 0)
        return Refuse(out, error, "not a UTF file");

    out->bytes = std::move(bytes);
    const std::string& all = out->bytes;
    Walker walker{all};
    walker.entries = U32(all, 8);
    walker.entriesSize = U32(all, 12);
    walker.names = U32(all, 24);
    walker.namesSize = U32(all, 28);
    walker.data = U32(all, 36);
    walker.leaves = &out->leaves;

    if (U32(all, 20) != kEntrySize)
        return Refuse(out, error, "a UTF file of a layout that is not read (its entries are not 44 bytes)");
    if (walker.entries > all.size() || walker.entriesSize > all.size() - walker.entries || walker.entriesSize < kEntrySize)
        return Refuse(out, error, "the tree lies outside the file");
    if (walker.names > all.size() || walker.namesSize > all.size() - walker.names)
        return Refuse(out, error, "the names lie outside the file");
    if (walker.data > all.size())
        return Refuse(out, error, "the data lies outside the file");
    walker.seen.assign(walker.entriesSize / kEntrySize, 0);

    // The first entry is the root; what the file holds hangs below it.
    walker.seen[0] = 1;
    const uint32_t first = U32(all, walker.entries + 16);
    const bool rootIsLeaf = (U32(all, walker.entries + 8) & kLeaf) != 0;
    if (!rootIsLeaf && first != 0 && !walker.Walk(first, std::string(), 1))
        return Refuse(out, error, walker.problem);
    return true;
}

bool LoadUtf(const std::filesystem::path& path, UtfFile* out, std::string* error)
{
    *out = UtfFile();
    FILE* file = _wfopen(path.c_str(), L"rb");
    if (file == nullptr)
        return Refuse(out, error, "cannot open " + path.u8string());
    std::string bytes;
    char chunk[16384];
    bool tooLarge = false;
    for (size_t got; (got = std::fread(chunk, 1, sizeof(chunk), file)) > 0;) {
        bytes.append(chunk, got);
        if (bytes.size() > kMaxFileSize) {
            tooLarge = true;
            break;
        }
    }
    std::fclose(file);
    if (tooLarge)
        return Refuse(out, error, path.u8string() + " is too large to be read");
    std::string reason;
    if (!ParseUtf(std::move(bytes), out, &reason))
        return Refuse(out, error, path.filename().u8string() + ": " + reason);
    if (error != nullptr)
        error->clear();
    return true;
}

}  // namespace fl
