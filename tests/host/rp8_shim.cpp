// Stand-in for Freelancer's RP8.dll, the module that imports d3d8.dll!Direct3DCreate8.
//
// TradeView finds Direct3D by redirecting that one import in a module called rp8.dll, so the test
// host needs a module with that name and that import. It does nothing else.

#include <d3d8.hpp>

extern "C" IDirect3D8* WINAPI Direct3DCreate8(UINT sdkVersion);

extern "C" __declspec(dllexport) IDirect3D8* WINAPI Rp8Direct3DCreate8(UINT sdkVersion)
{
    return Direct3DCreate8(sdkVersion);
}
