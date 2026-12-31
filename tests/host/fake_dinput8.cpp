// Another program's dinput8.dll, as it lies beside the game where a mod has itself loaded that way: it has the one function
// games look for, and hands everything on to Windows' own dinput8.dll. For the run -Mouse loader (check_mouse.h).
#include <windows.h>
#include <unknwn.h>

extern "C" HRESULT WINAPI DirectInput8Create(HINSTANCE instance, DWORD version, REFIID iid, LPVOID* object, LPUNKNOWN outer)
{
    using Create = HRESULT (WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    static Create create = nullptr;
    if (create == nullptr) {
        wchar_t path[MAX_PATH] = L"";
        GetSystemDirectoryW(path, MAX_PATH - 20);
        wcscat_s(path, L"\\dinput8.dll");
        const HMODULE real = LoadLibraryW(path);
        create = real != nullptr ? reinterpret_cast<Create>(GetProcAddress(real, "DirectInput8Create")) : nullptr;
    }
    return create != nullptr ? create(instance, version, iid, object, outer) : E_FAIL;
}
