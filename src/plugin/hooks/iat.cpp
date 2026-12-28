#include "iat.h"

#include <cstring>

namespace tv {

void** FindImportSlot(HMODULE module, const char* dllName, const char* functionName)
{
    if (module == nullptr)
        return nullptr;

    BYTE* base = reinterpret_cast<BYTE*>(module);
    const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return nullptr;
    const IMAGE_NT_HEADERS32* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
        return nullptr;

    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0 || dir.Size == 0)
        return nullptr;

    // Used when a module keeps no name table (bound imports): match on the resolved address instead.
    void* resolved = nullptr;
    if (HMODULE target = GetModuleHandleA(dllName))
        resolved = reinterpret_cast<void*>(GetProcAddress(target, functionName));

    const IMAGE_IMPORT_DESCRIPTOR* desc = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
    for (; desc->Name != 0; ++desc) {
        if (_stricmp(reinterpret_cast<const char*>(base + desc->Name), dllName) != 0)
            continue;

        IMAGE_THUNK_DATA32* slots = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + desc->FirstThunk);
        const IMAGE_THUNK_DATA32* names = desc->OriginalFirstThunk != 0
            ? reinterpret_cast<const IMAGE_THUNK_DATA32*>(base + desc->OriginalFirstThunk)
            : nullptr;

        for (size_t i = 0; slots[i].u1.Function != 0; ++i) {
            if (names != nullptr) {
                if (names[i].u1.AddressOfData == 0)
                    break;
                if (IMAGE_SNAP_BY_ORDINAL32(names[i].u1.Ordinal))
                    continue;
                const IMAGE_IMPORT_BY_NAME* byName =
                    reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData);
                if (strcmp(byName->Name, functionName) == 0)
                    return reinterpret_cast<void**>(&slots[i].u1.Function);
            } else if (resolved != nullptr && reinterpret_cast<void*>(static_cast<UINT_PTR>(slots[i].u1.Function)) == resolved) {
                return reinterpret_cast<void**>(&slots[i].u1.Function);
            }
        }
    }
    return nullptr;
}

bool WritePointer(void** where, void* value, void** previous)
{
    if (where == nullptr)
        return false;

    DWORD oldProtect = 0;
    if (!VirtualProtect(where, sizeof(void*), PAGE_READWRITE, &oldProtect))
        return false;

    // The caller's "previous" must be usable the instant the new value becomes visible, so it is
    // filled in first and then corrected with what the exchange actually replaced.
    if (previous != nullptr)
        *previous = *where;
    void* replaced = InterlockedExchangePointer(where, value);
    if (previous != nullptr)
        *previous = replaced;

    DWORD ignored = 0;
    VirtualProtect(where, sizeof(void*), oldProtect, &ignored);
    return true;
}

}  // namespace tv
