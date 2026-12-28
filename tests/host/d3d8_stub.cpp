// Import-library stub for d3d8.dll.
//
// The Windows SDK stopped shipping d3d8.lib, so there is nothing to link Direct3DCreate8 against.
// This file is built into a throwaway d3d8.dll purely so the linker emits d3d8.lib; the test host
// never loads that DLL (it is kept out of the host's folder), and at run time the import resolves
// to whichever d3d8.dll Windows finds: the system one, or a wrapper placed next to the host.

extern "C" void* __stdcall Direct3DCreate8(unsigned int /*sdkVersion*/)
{
    return nullptr;
}
