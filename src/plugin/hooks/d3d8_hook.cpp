#include "d3d8_hook.h"

#include <d3d8.hpp>

#include <new>

#include "config.h"
#include "iat.h"
#include "log.h"
#include "render/overlay.h"
#include "stack.h"

namespace tv::d3d {
namespace {

using Direct3DCreate8_t = IDirect3D8* (WINAPI*)(UINT);

const unsigned kD3D8Methods = 16;    // IUnknown (3) + IDirect3D8 (13)
const unsigned kDeviceMethods = 97;  // IUnknown (3) + IDirect3DDevice8 (94)

class Direct3D8Proxy;
class DeviceProxy;

Direct3DCreate8_t g_originalCreate8 = nullptr;
Direct3D8Proxy* g_d3dProxy = nullptr;   // the most recent IDirect3D8 handed to the game
DeviceProxy* g_deviceProxy = nullptr;   // the device the overlay draws on
bool g_loggedFirstPresent = false;
unsigned g_beginScenes = 0;
unsigned g_endScenes = 0;
SceneStats g_stats;

void LogPresentParameters(const char* what, const D3DPRESENT_PARAMETERS8* pp)
{
    if (pp == nullptr)
        return;
    Log("%s: back buffer %ux%u format %d count %u, multisample %d, swap effect %d, %s, window %p",
        what, pp->BackBufferWidth, pp->BackBufferHeight, static_cast<int>(pp->BackBufferFormat), pp->BackBufferCount,
        static_cast<int>(pp->MultiSampleType), static_cast<int>(pp->SwapEffect),
        pp->Windowed ? "windowed" : "fullscreen", static_cast<void*>(pp->hDeviceWindow));
}

// ---------------------------------------------------------------------------------------------
// A fault in our own drawing must not take the game down. The filter runs on the faulting thread
// before anything is unwound; the overlay switches itself off there and the game carries on. (If the
// stack ran out, only once it is caught: overlay::OnCaught.)
// ---------------------------------------------------------------------------------------------
int OverlayCrashFilter(unsigned long code)
{
    overlay::OnCrash(code);
    return EXCEPTION_EXECUTE_HANDLER;
}

// Runs after the fault has been caught. Guarded as well: it works on a device that our own code
// has just failed on.
void RecoverAfterCrash()
{
    __try {
        overlay::RecoverAfterCrash();
    } __except (OverlayCrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
    }
}

void GuardedPresent(IDirect3DDevice8* device)
{
    __try {
        overlay::OnPresent(device);
    } __except (OverlayCrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
        RecoverAfterCrash();
    }
}

void GuardedBeforeReset()
{
    __try {
        overlay::OnBeforeReset();
    } __except (OverlayCrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
        RecoverAfterCrash();
    }
}

void GuardedAfterReset(IDirect3DDevice8* device, HRESULT result, const D3DPRESENT_PARAMETERS8* pp)
{
    __try {
        overlay::OnAfterReset(device, result, pp);
    } __except (OverlayCrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
        RecoverAfterCrash();
    }
}

void GuardedDeviceCreated(IDirect3DDevice8* device, HWND window, const D3DPRESENT_PARAMETERS8* pp)
{
    __try {
        overlay::OnDeviceCreated(device, window, pp);
    } __except (OverlayCrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
        RecoverAfterCrash();
    }
}

long GuardedDeviceRefsHeld()
{
    __try {
        return overlay::DeviceRefsHeld();
    } __except (OverlayCrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
        RecoverAfterCrash();
        return 0;
    }
}

void GuardedReleaseDeviceObjects()
{
    __try {
        overlay::ReleaseDeviceObjects();
    } __except (OverlayCrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
        RecoverAfterCrash();
    }
}

void GuardedDeviceGone(IDirect3DDevice8* device)
{
    __try {
        overlay::OnDeviceGone(device);
    } __except (OverlayCrashFilter(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        overlay::OnCaught(GetExceptionCode());
    }
}

// ---------------------------------------------------------------------------------------------
// IDirect3DDevice8 pass-through
//
// Reference counting is passed straight through, so the game sees the numbers it would see
// without TradeView; this object goes away when the real device does.
// ---------------------------------------------------------------------------------------------
class DeviceProxy final : public IDirect3DDevice8 {
public:
    explicit DeviceProxy(IDirect3DDevice8* inner) : inner_(inner) {}
    IDirect3DDevice8* Inner() const { return inner_; }

    // --- IUnknown ---
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override
    {
        if (object == nullptr)
            return E_POINTER;
        if (riid == __uuidof(IDirect3DDevice8) || riid == __uuidof(IUnknown)) {
            AddRef();
            *object = static_cast<IDirect3DDevice8*>(this);
            return S_OK;
        }
        return inner_->QueryInterface(riid, object);
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return inner_->AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override;

    // --- where the overlay takes its turn ---
    HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS8* pp) override;
    HRESULT STDMETHODCALLTYPE Present(const RECT* source, const RECT* dest, HWND window, const RGNDATA* dirty) override;
    HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D8** d3d) override;
    HRESULT STDMETHODCALLTYPE BeginScene() override
    {
        if (this == g_deviceProxy)
            ++g_beginScenes;
        return inner_->BeginScene();
    }
    HRESULT STDMETHODCALLTYPE EndScene() override
    {
        if (this == g_deviceProxy)
            ++g_endScenes;
        return inner_->EndScene();
    }

    // --- everything else: forwarded unchanged ---
    HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override { return inner_->TestCooperativeLevel(); }
    UINT STDMETHODCALLTYPE GetAvailableTextureMem() override { return inner_->GetAvailableTextureMem(); }
    HRESULT STDMETHODCALLTYPE ResourceManagerDiscardBytes(DWORD bytes) override { return inner_->ResourceManagerDiscardBytes(bytes); }
    HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS8* caps) override { return inner_->GetDeviceCaps(caps); }
    HRESULT STDMETHODCALLTYPE GetDisplayMode(D3DDISPLAYMODE* mode) override { return inner_->GetDisplayMode(mode); }
    HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* p) override { return inner_->GetCreationParameters(p); }
    HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT x, UINT y, IDirect3DSurface8* bitmap) override { return inner_->SetCursorProperties(x, y, bitmap); }
    void STDMETHODCALLTYPE SetCursorPosition(UINT x, UINT y, DWORD flags) override { inner_->SetCursorPosition(x, y, flags); }
    BOOL STDMETHODCALLTYPE ShowCursor(BOOL show) override { return inner_->ShowCursor(show); }
    HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS8* pp, IDirect3DSwapChain8** chain) override { return inner_->CreateAdditionalSwapChain(pp, chain); }
    HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface8** surface) override { return inner_->GetBackBuffer(index, type, surface); }
    HRESULT STDMETHODCALLTYPE GetRasterStatus(D3DRASTER_STATUS* status) override { return inner_->GetRasterStatus(status); }
    void STDMETHODCALLTYPE SetGammaRamp(DWORD flags, const D3DGAMMARAMP* ramp) override { inner_->SetGammaRamp(flags, ramp); }
    void STDMETHODCALLTYPE GetGammaRamp(D3DGAMMARAMP* ramp) override { inner_->GetGammaRamp(ramp); }
    HRESULT STDMETHODCALLTYPE CreateTexture(UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DTexture8** out) override { return inner_->CreateTexture(w, h, levels, usage, format, pool, out); }
    HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT w, UINT h, UINT d, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DVolumeTexture8** out) override { return inner_->CreateVolumeTexture(w, h, d, levels, usage, format, pool, out); }
    HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DCubeTexture8** out) override { return inner_->CreateCubeTexture(edge, levels, usage, format, pool, out); }
    HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer8** out) override { return inner_->CreateVertexBuffer(length, usage, fvf, pool, out); }
    HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer8** out) override { return inner_->CreateIndexBuffer(length, usage, format, pool, out); }
    HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT w, UINT h, D3DFORMAT format, D3DMULTISAMPLE_TYPE ms, BOOL lockable, IDirect3DSurface8** out) override { return inner_->CreateRenderTarget(w, h, format, ms, lockable, out); }
    HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT w, UINT h, D3DFORMAT format, D3DMULTISAMPLE_TYPE ms, IDirect3DSurface8** out) override { return inner_->CreateDepthStencilSurface(w, h, format, ms, out); }
    HRESULT STDMETHODCALLTYPE CreateImageSurface(UINT w, UINT h, D3DFORMAT format, IDirect3DSurface8** out) override { return inner_->CreateImageSurface(w, h, format, out); }
    HRESULT STDMETHODCALLTYPE CopyRects(IDirect3DSurface8* src, const RECT* rects, UINT count, IDirect3DSurface8* dst, const POINT* points) override { return inner_->CopyRects(src, rects, count, dst, points); }
    HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture8* src, IDirect3DBaseTexture8* dst) override { return inner_->UpdateTexture(src, dst); }
    HRESULT STDMETHODCALLTYPE GetFrontBuffer(IDirect3DSurface8* dst) override { return inner_->GetFrontBuffer(dst); }
    HRESULT STDMETHODCALLTYPE SetRenderTarget(IDirect3DSurface8* target, IDirect3DSurface8* depth) override { return inner_->SetRenderTarget(target, depth); }
    HRESULT STDMETHODCALLTYPE GetRenderTarget(IDirect3DSurface8** target) override { return inner_->GetRenderTarget(target); }
    HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface8** depth) override { return inner_->GetDepthStencilSurface(depth); }
    HRESULT STDMETHODCALLTYPE Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR colour, float z, DWORD stencil) override { return inner_->Clear(count, rects, flags, colour, z, stencil); }
    HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m) override { return inner_->SetTransform(state, m); }
    HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* m) override { return inner_->GetTransform(state, m); }
    HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m) override { return inner_->MultiplyTransform(state, m); }
    HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT8* viewport) override { return inner_->SetViewport(viewport); }
    HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT8* viewport) override { return inner_->GetViewport(viewport); }
    HRESULT STDMETHODCALLTYPE SetMaterial(const D3DMATERIAL8* material) override { return inner_->SetMaterial(material); }
    HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL8* material) override { return inner_->GetMaterial(material); }
    HRESULT STDMETHODCALLTYPE SetLight(DWORD index, const D3DLIGHT8* light) override { return inner_->SetLight(index, light); }
    HRESULT STDMETHODCALLTYPE GetLight(DWORD index, D3DLIGHT8* light) override { return inner_->GetLight(index, light); }
    HRESULT STDMETHODCALLTYPE LightEnable(DWORD index, BOOL enable) override { return inner_->LightEnable(index, enable); }
    HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD index, BOOL* enable) override { return inner_->GetLightEnable(index, enable); }
    HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD index, const float* plane) override { return inner_->SetClipPlane(index, plane); }
    HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD index, float* plane) override { return inner_->GetClipPlane(index, plane); }
    HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE state, DWORD value) override { return inner_->SetRenderState(state, value); }
    HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE state, DWORD* value) override { return inner_->GetRenderState(state, value); }
    HRESULT STDMETHODCALLTYPE BeginStateBlock() override { return inner_->BeginStateBlock(); }
    HRESULT STDMETHODCALLTYPE EndStateBlock(DWORD* token) override { return inner_->EndStateBlock(token); }
    HRESULT STDMETHODCALLTYPE ApplyStateBlock(DWORD token) override { return inner_->ApplyStateBlock(token); }
    HRESULT STDMETHODCALLTYPE CaptureStateBlock(DWORD token) override { return inner_->CaptureStateBlock(token); }
    HRESULT STDMETHODCALLTYPE DeleteStateBlock(DWORD token) override { return inner_->DeleteStateBlock(token); }
    HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE type, DWORD* token) override { return inner_->CreateStateBlock(type, token); }
    HRESULT STDMETHODCALLTYPE SetClipStatus(const D3DCLIPSTATUS8* status) override { return inner_->SetClipStatus(status); }
    HRESULT STDMETHODCALLTYPE GetClipStatus(D3DCLIPSTATUS8* status) override { return inner_->GetClipStatus(status); }
    HRESULT STDMETHODCALLTYPE GetTexture(DWORD stage, IDirect3DBaseTexture8** texture) override { return inner_->GetTexture(stage, texture); }
    HRESULT STDMETHODCALLTYPE SetTexture(DWORD stage, IDirect3DBaseTexture8* texture) override { return inner_->SetTexture(stage, texture); }
    HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value) override { return inner_->GetTextureStageState(stage, type, value); }
    HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value) override { return inner_->SetTextureStageState(stage, type, value); }
    HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD* passes) override { return inner_->ValidateDevice(passes); }
    HRESULT STDMETHODCALLTYPE GetInfo(DWORD id, void* data, DWORD size) override { return inner_->GetInfo(id, data, size); }
    HRESULT STDMETHODCALLTYPE SetPaletteEntries(UINT palette, const PALETTEENTRY* entries) override { return inner_->SetPaletteEntries(palette, entries); }
    HRESULT STDMETHODCALLTYPE GetPaletteEntries(UINT palette, PALETTEENTRY* entries) override { return inner_->GetPaletteEntries(palette, entries); }
    HRESULT STDMETHODCALLTYPE SetCurrentTexturePalette(UINT palette) override { return inner_->SetCurrentTexturePalette(palette); }
    HRESULT STDMETHODCALLTYPE GetCurrentTexturePalette(UINT* palette) override { return inner_->GetCurrentTexturePalette(palette); }
    HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT count) override { return inner_->DrawPrimitive(type, start, count); }
    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertices, UINT start, UINT count) override { return inner_->DrawIndexedPrimitive(type, minIndex, vertices, start, count); }
    HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT count, const void* data, UINT stride) override { return inner_->DrawPrimitiveUP(type, count, data, stride); }
    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertices, UINT count, const void* indexData, D3DFORMAT indexFormat, const void* data, UINT stride) override { return inner_->DrawIndexedPrimitiveUP(type, minIndex, vertices, count, indexData, indexFormat, data, stride); }
    HRESULT STDMETHODCALLTYPE ProcessVertices(UINT src, UINT dst, UINT count, IDirect3DVertexBuffer8* buffer, DWORD flags) override { return inner_->ProcessVertices(src, dst, count, buffer, flags); }
    HRESULT STDMETHODCALLTYPE CreateVertexShader(const DWORD* declaration, const DWORD* function, DWORD* handle, DWORD usage) override { return inner_->CreateVertexShader(declaration, function, handle, usage); }
    HRESULT STDMETHODCALLTYPE SetVertexShader(DWORD handle) override { return inner_->SetVertexShader(handle); }
    HRESULT STDMETHODCALLTYPE GetVertexShader(DWORD* handle) override { return inner_->GetVertexShader(handle); }
    HRESULT STDMETHODCALLTYPE DeleteVertexShader(DWORD handle) override { return inner_->DeleteVertexShader(handle); }
    HRESULT STDMETHODCALLTYPE SetVertexShaderConstant(DWORD reg, const void* data, DWORD count) override { return inner_->SetVertexShaderConstant(reg, data, count); }
    HRESULT STDMETHODCALLTYPE GetVertexShaderConstant(DWORD reg, void* data, DWORD count) override { return inner_->GetVertexShaderConstant(reg, data, count); }
    HRESULT STDMETHODCALLTYPE GetVertexShaderDeclaration(DWORD handle, void* data, DWORD* size) override { return inner_->GetVertexShaderDeclaration(handle, data, size); }
    HRESULT STDMETHODCALLTYPE GetVertexShaderFunction(DWORD handle, void* data, DWORD* size) override { return inner_->GetVertexShaderFunction(handle, data, size); }
    HRESULT STDMETHODCALLTYPE SetStreamSource(UINT stream, IDirect3DVertexBuffer8* buffer, UINT stride) override { return inner_->SetStreamSource(stream, buffer, stride); }
    HRESULT STDMETHODCALLTYPE GetStreamSource(UINT stream, IDirect3DVertexBuffer8** buffer, UINT* stride) override { return inner_->GetStreamSource(stream, buffer, stride); }
    HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer8* buffer, UINT baseVertex) override { return inner_->SetIndices(buffer, baseVertex); }
    HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer8** buffer, UINT* baseVertex) override { return inner_->GetIndices(buffer, baseVertex); }
    HRESULT STDMETHODCALLTYPE CreatePixelShader(const DWORD* function, DWORD* handle) override { return inner_->CreatePixelShader(function, handle); }
    HRESULT STDMETHODCALLTYPE SetPixelShader(DWORD handle) override { return inner_->SetPixelShader(handle); }
    HRESULT STDMETHODCALLTYPE GetPixelShader(DWORD* handle) override { return inner_->GetPixelShader(handle); }
    HRESULT STDMETHODCALLTYPE DeletePixelShader(DWORD handle) override { return inner_->DeletePixelShader(handle); }
    HRESULT STDMETHODCALLTYPE SetPixelShaderConstant(DWORD reg, const void* data, DWORD count) override { return inner_->SetPixelShaderConstant(reg, data, count); }
    HRESULT STDMETHODCALLTYPE GetPixelShaderConstant(DWORD reg, void* data, DWORD count) override { return inner_->GetPixelShaderConstant(reg, data, count); }
    HRESULT STDMETHODCALLTYPE GetPixelShaderFunction(DWORD handle, void* data, DWORD* size) override { return inner_->GetPixelShaderFunction(handle, data, size); }
    HRESULT STDMETHODCALLTYPE DrawRectPatch(UINT handle, const float* segments, const D3DRECTPATCH_INFO* info) override { return inner_->DrawRectPatch(handle, segments, info); }
    HRESULT STDMETHODCALLTYPE DrawTriPatch(UINT handle, const float* segments, const D3DTRIPATCH_INFO* info) override { return inner_->DrawTriPatch(handle, segments, info); }
    HRESULT STDMETHODCALLTYPE DeletePatch(UINT handle) override { return inner_->DeletePatch(handle); }

private:
    ~DeviceProxy() = default;  // only Release() ends this object's life
    IDirect3DDevice8* inner_;
};

// ---------------------------------------------------------------------------------------------
// IDirect3D8 pass-through
// ---------------------------------------------------------------------------------------------
class Direct3D8Proxy final : public IDirect3D8 {
public:
    explicit Direct3D8Proxy(IDirect3D8* inner) : inner_(inner) {}
    IDirect3D8* Inner() const { return inner_; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override
    {
        if (object == nullptr)
            return E_POINTER;
        if (riid == __uuidof(IDirect3D8) || riid == __uuidof(IUnknown)) {
            AddRef();
            *object = static_cast<IDirect3D8*>(this);
            return S_OK;
        }
        return inner_->QueryInterface(riid, object);
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return inner_->AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG left = inner_->Release();
        if (left == 0) {
            if (g_d3dProxy == this)
                g_d3dProxy = nullptr;
            delete this;
        }
        return left;
    }

    HRESULT STDMETHODCALLTYPE CreateDevice(UINT adapter, D3DDEVTYPE type, HWND focusWindow, DWORD flags,
                                           D3DPRESENT_PARAMETERS8* pp, IDirect3DDevice8** device) override;

    HRESULT STDMETHODCALLTYPE RegisterSoftwareDevice(void* function) override { return inner_->RegisterSoftwareDevice(function); }
    UINT STDMETHODCALLTYPE GetAdapterCount() override { return inner_->GetAdapterCount(); }
    HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER8* id) override { return inner_->GetAdapterIdentifier(adapter, flags, id); }
    UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT adapter) override { return inner_->GetAdapterModeCount(adapter); }
    HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT adapter, UINT index, D3DDISPLAYMODE* mode) override { return inner_->EnumAdapterModes(adapter, index, mode); }
    HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* mode) override { return inner_->GetAdapterDisplayMode(adapter, mode); }
    HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT adapter, D3DDEVTYPE type, D3DFORMAT display, D3DFORMAT backBuffer, BOOL windowed) override { return inner_->CheckDeviceType(adapter, type, display, backBuffer, windowed); }
    HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat, DWORD usage, D3DRESOURCETYPE resource, D3DFORMAT format) override { return inner_->CheckDeviceFormat(adapter, type, adapterFormat, usage, resource, format); }
    HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT adapter, D3DDEVTYPE type, D3DFORMAT format, BOOL windowed, D3DMULTISAMPLE_TYPE ms) override { return inner_->CheckDeviceMultiSampleType(adapter, type, format, windowed, ms); }
    HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat, D3DFORMAT target, D3DFORMAT depth) override { return inner_->CheckDepthStencilMatch(adapter, type, adapterFormat, target, depth); }
    HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT adapter, D3DDEVTYPE type, D3DCAPS8* caps) override { return inner_->GetDeviceCaps(adapter, type, caps); }
    HMONITOR STDMETHODCALLTYPE GetAdapterMonitor(UINT adapter) override { return inner_->GetAdapterMonitor(adapter); }

private:
    ~Direct3D8Proxy() = default;
    IDirect3D8* inner_;
};

// ---------------------------------------------------------------------------------------------
// The four places that matter
// ---------------------------------------------------------------------------------------------
ULONG STDMETHODCALLTYPE DeviceProxy::Release()
{
    // The overlay's font texture, buffers and its own hold on the device all count as references.
    // If this Release would leave only those, they have to go first: otherwise the device never
    // reaches zero and the game cannot create its next one. (Under DxWrapper it matters twice
    // over: its device deletes every remaining object when it dies, ours included.) Whatever is
    // dropped here is simply made again on the next frame, should the device live on after all.
    if (this == g_deviceProxy && overlay::HoldsDeviceObjects()) {
        const ULONG before = inner_->AddRef() - 1;  // AddRef's answer, because DxWrapper leaves its own extras out of it
        inner_->Release();
        const long ours = GuardedDeviceRefsHeld();
        if (static_cast<long>(before) <= 1 + ours) {
            Log("device %p: the game is releasing its last reference (count %lu, of which the overlay holds %ld)",
                static_cast<void*>(inner_), before, ours);
            GuardedReleaseDeviceObjects();
        }
    }

    IDirect3DDevice8* const inner = inner_;
    const ULONG left = inner->Release();
    if (left == 0) {
        if (g_deviceProxy == this) {
            g_deviceProxy = nullptr;
            GuardedDeviceGone(inner);  // only forgets the pointer; nothing of ours is left on the device
            Log("device %p destroyed", static_cast<void*>(inner));
        }
        delete this;
    }
    return left;
}

HRESULT STDMETHODCALLTYPE DeviceProxy::Reset(D3DPRESENT_PARAMETERS8* pp)
{
    if (this != g_deviceProxy)
        return inner_->Reset(pp);

    // Reset fails while any default-pool object is alive, so ours are released first.
    GuardedBeforeReset();
    const HRESULT hr = inner_->Reset(pp);
    ++g_stats.resets;
    Log("Reset -> 0x%08lX", static_cast<unsigned long>(hr));
    LogPresentParameters("Reset", pp);
    GuardedAfterReset(inner_, hr, pp);
    return hr;
}

HRESULT STDMETHODCALLTYPE DeviceProxy::Present(const RECT* source, const RECT* dest, HWND window, const RGNDATA* dirty)
{
    if (this == g_deviceProxy) {
        if (!g_loggedFirstPresent) {
            g_loggedFirstPresent = true;
            Log("first Present on thread %lu", GetCurrentThreadId());
        }
        g_stats.beginScenePerFrame = g_beginScenes;
        g_stats.endScenePerFrame = g_endScenes;
        if (g_beginScenes > g_stats.maxScenesPerFrame)
            g_stats.maxScenesPerFrame = g_beginScenes;
        g_beginScenes = 0;
        g_endScenes = 0;

        GuardedPresent(inner_);  // the overlay draws straight on the real device, into the back buffer
    }
    return inner_->Present(source, dest, window, dirty);
}

HRESULT STDMETHODCALLTYPE DeviceProxy::GetDirect3D(IDirect3D8** d3d)
{
    const HRESULT hr = inner_->GetDirect3D(d3d);
    // Hand back the same object the game created the device from, not the one underneath it.
    // The reference the real call took is the one our object would have taken.
    if (SUCCEEDED(hr) && d3d != nullptr && g_d3dProxy != nullptr && *d3d == g_d3dProxy->Inner())
        *d3d = g_d3dProxy;
    return hr;
}

HRESULT STDMETHODCALLTYPE Direct3D8Proxy::CreateDevice(UINT adapter, D3DDEVTYPE type, HWND focusWindow, DWORD flags,
                                                       D3DPRESENT_PARAMETERS8* pp, IDirect3DDevice8** device)
{
    // Nothing of ours may keep an earlier device alive while the game asks for a new one. (A
    // game can let go of its device before the textures it made on it; the device then lives
    // until those are gone, and we would be the last ones holding it.)
    if (g_deviceProxy != nullptr && overlay::HoldsDeviceObjects()) {
        Log("CreateDevice while the overlay still holds objects on device %p: releasing them first",
            static_cast<void*>(g_deviceProxy->Inner()));
        GuardedReleaseDeviceObjects();
    }

    const HRESULT hr = inner_->CreateDevice(adapter, type, focusWindow, flags, pp, device);
    Log("IDirect3D8::CreateDevice(adapter %u, type %d, focus window %p, behaviour 0x%lX) -> 0x%08lX",
        adapter, static_cast<int>(type), static_cast<void*>(focusWindow), flags, static_cast<unsigned long>(hr));
    LogPresentParameters("CreateDevice", pp);
    if (FAILED(hr) || device == nullptr || *device == nullptr)
        return hr;

    IDirect3DDevice8* const real = *device;
    LogObjectLayout("IDirect3DDevice8", real, kDeviceMethods);

    DeviceProxy* proxy = new (std::nothrow) DeviceProxy(real);
    if (proxy == nullptr) {
        Log("hook: out of memory wrapping the device; overlay stays off");
        return hr;  // the game gets the real device and carries on without us
    }
    *device = proxy;

    if (g_deviceProxy != nullptr)
        GuardedDeviceGone(g_deviceProxy->Inner());  // a second device while the first still lives: move to the new one
    g_deviceProxy = proxy;
    ++g_stats.devicesCreated;
    Log("hook: the device's Release, Reset and Present now go through TradeView");

    const HWND window = (pp != nullptr && pp->hDeviceWindow != nullptr) ? pp->hDeviceWindow : focusWindow;
    GuardedDeviceCreated(real, window, pp);
    return hr;
}

IDirect3D8* WINAPI Hook_Direct3DCreate8(UINT sdkVersion)
{
    IDirect3D8* const real = g_originalCreate8(sdkVersion);
    if (real == nullptr) {
        Log("Direct3DCreate8(%u) returned null", sdkVersion);
        return nullptr;
    }
    Log("Direct3DCreate8(%u) -> %p", sdkVersion, static_cast<void*>(real));
    LogObjectLayout("IDirect3D8", real, kD3D8Methods);

    Direct3D8Proxy* proxy = new (std::nothrow) Direct3D8Proxy(real);
    if (proxy == nullptr) {
        Log("hook: out of memory wrapping IDirect3D8; overlay stays off");
        return real;
    }
    g_d3dProxy = proxy;
    Log("hook: IDirect3D8::CreateDevice now goes through TradeView");
    return proxy;
}

}  // namespace

bool InstallCreateHook()
{
    HMODULE rp8 = GetModuleHandleA("rp8.dll");
    if (rp8 == nullptr) {
        Log("hook: rp8.dll is not loaded yet; overlay stays off");
        return false;
    }

    void** slot = FindImportSlot(rp8, "d3d8.dll", "Direct3DCreate8");
    if (slot == nullptr) {
        Log("hook: rp8.dll does not import d3d8.dll!Direct3DCreate8; overlay stays off");
        return false;
    }

    if (!WritePointer(slot, reinterpret_cast<void*>(&Hook_Direct3DCreate8), reinterpret_cast<void**>(&g_originalCreate8))) {
        Log("hook: could not write rp8.dll's import slot (error %lu); overlay stays off", GetLastError());
        return false;
    }

    char where[96];
    Log("hook: rp8.dll's import of d3d8.dll!Direct3DCreate8 now goes through TradeView (it pointed at %s)",
        DescribeAddress(reinterpret_cast<void*>(g_originalCreate8), where, sizeof(where)));
    return true;
}

const SceneStats& GetSceneStats()
{
    return g_stats;
}

}  // namespace tv::d3d
