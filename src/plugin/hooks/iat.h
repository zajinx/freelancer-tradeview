#pragma once

#include <windows.h>

namespace tv {

// Finds the import-table slot through which `module` calls `dllName!functionName`.
// Returns nullptr if the module has no such import.
void** FindImportSlot(HMODULE module, const char* dllName, const char* functionName);

// Replaces one pointer-sized value, lifting and restoring page protection around the write.
// `previous` receives the old value before the new one becomes visible.
bool WritePointer(void** where, void* value, void** previous);

}  // namespace tv
