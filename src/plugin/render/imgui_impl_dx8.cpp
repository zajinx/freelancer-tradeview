// Dear ImGui renderer for Direct3D 8. It follows Dear ImGui's own imgui_impl_dx9.cpp (MIT), with what Direct3D 8
// does differently. See imgui_impl_dx8.h.

#include "imgui_impl_dx8.h"

#include <d3d8.hpp>

#include <cstdint>
#include <cstring>

namespace {

struct Vertex {
    float    pos[3];
    D3DCOLOR col;
    float    uv[2];
};
const DWORD kVertexFormat = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

// Dear ImGui packs colours as ABGR, Direct3D wants ARGB.
inline D3DCOLOR ToArgb(ImU32 c)
{
    return (c & 0xFF00FF00) | ((c & 0x00FF0000) >> 16) | ((c & 0x000000FF) << 16);
}

// Everything the draw below changes. The state block covers render and texture-stage states.
// The rest is saved and put back through the Direct3D 8 calls themselves, because a wrapper such
// as d3d8to9 keeps its own copy of some of it (base vertex index, shader handles, clip planes)
// that a state block underneath it knows nothing about.
struct SavedState {
    DWORD                   stateBlock = 0;
    D3DMATRIX               world, view, projection;
    bool                    haveWorld = false, haveView = false, haveProjection = false;
    D3DVIEWPORT8            viewport;
    bool                    haveViewport = false;
    DWORD                   vertexShader = 0, pixelShader = 0;
    bool                    haveVertexShader = false, havePixelShader = false;
    IDirect3DVertexBuffer8* stream = nullptr;
    UINT                    stride = 0;
    bool                    haveStream = false;
    IDirect3DIndexBuffer8*  indices = nullptr;
    UINT                    baseVertex = 0;
    bool                    haveIndices = false;
    IDirect3DBaseTexture8*  texture = nullptr;
    bool                    haveTexture = false;
    DWORD                   clipPlanes = 0;
    bool                    haveClipPlanes = false;
    IDirect3DSurface8*      renderTarget = nullptr;
    IDirect3DSurface8*      depthStencil = nullptr;
    bool                    switchedTarget = false;
};

constexpr int kExtraTextures = 8;

struct BackendData {
    IDirect3DDevice8*        device = nullptr;
    IDirect3DVertexBuffer8*  vertexBuffer = nullptr;
    IDirect3DIndexBuffer8*   indexBuffer = nullptr;
    IDirect3DTexture8*       fontTexture = nullptr;
    IDirect3DTexture8*       extraTextures[kExtraTextures] = {};  // made through CreateTexture
    int                      vertexCapacity = 0;
    int                      indexCapacity = 0;
    long                     refsHeld = 0;
    ImGui_ImplDX8_Stats      stats;
    SavedState               saved;                   // the application's state while we draw
    bool                     restorePending = false;  // true between capturing it and putting it back
};

BackendData* GetBackendData()
{
    return ImGui::GetCurrentContext() ? static_cast<BackendData*>(ImGui::GetIO().BackendRendererUserData) : nullptr;
}

// AddRef's answer is used rather than Release's: d3d8to9 leaves the references its own shaders
// and state blocks hold out of the former but not the latter.
unsigned long DeviceRefCount(BackendData* bd)
{
    const unsigned long afterAddRef = bd->device->AddRef();
    bd->device->Release();
    return afterAddRef - 1;
}

// Wrappers disagree on whether a texture or buffer holds a reference on its device, and the
// caller needs the true number to recognise the game's final Release. So measure it.
struct RefTracker {
    BackendData*  bd;
    unsigned long before;
    explicit RefTracker(BackendData* data) : bd(data), before(DeviceRefCount(data)) {}
    ~RefTracker() { bd->refsHeld += static_cast<long>(DeviceRefCount(bd)) - static_cast<long>(before); }
};

template <typename T>
void SafeRelease(T*& object)
{
    if (object != nullptr) {
        object->Release();
        object = nullptr;
    }
}

void CaptureState(BackendData* bd, SavedState& s)
{
    IDirect3DDevice8* dev = bd->device;
    if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &s.stateBlock))) {
        s.stateBlock = 0;
        ++bd->stats.stateBlockFailures;
    }
    s.haveWorld = SUCCEEDED(dev->GetTransform(D3DTS_WORLD, &s.world));
    s.haveView = SUCCEEDED(dev->GetTransform(D3DTS_VIEW, &s.view));
    s.haveProjection = SUCCEEDED(dev->GetTransform(D3DTS_PROJECTION, &s.projection));
    s.haveViewport = SUCCEEDED(dev->GetViewport(&s.viewport));
    s.haveVertexShader = SUCCEEDED(dev->GetVertexShader(&s.vertexShader));
    s.havePixelShader = SUCCEEDED(dev->GetPixelShader(&s.pixelShader));
    s.haveStream = SUCCEEDED(dev->GetStreamSource(0, &s.stream, &s.stride));
    s.haveIndices = SUCCEEDED(dev->GetIndices(&s.indices, &s.baseVertex));
    s.haveTexture = SUCCEEDED(dev->GetTexture(0, &s.texture));
    s.haveClipPlanes = SUCCEEDED(dev->GetRenderState(D3DRS_CLIPPLANEENABLE, &s.clipPlanes));
}

void RestoreState(BackendData* bd, SavedState& s)
{
    bd->restorePending = false;  // first: if this faults it is not attempted a second time
    IDirect3DDevice8* dev = bd->device;
    if (s.stateBlock != 0) {
        dev->ApplyStateBlock(s.stateBlock);
        dev->DeleteStateBlock(s.stateBlock);
    }
    if (s.switchedTarget)
        dev->SetRenderTarget(s.renderTarget, s.depthStencil);  // also resets the viewport, so do it first
    if (s.haveViewport)
        dev->SetViewport(&s.viewport);
    if (s.haveWorld)
        dev->SetTransform(D3DTS_WORLD, &s.world);
    if (s.haveView)
        dev->SetTransform(D3DTS_VIEW, &s.view);
    if (s.haveProjection)
        dev->SetTransform(D3DTS_PROJECTION, &s.projection);
    if (s.haveVertexShader)
        dev->SetVertexShader(s.vertexShader);
    if (s.havePixelShader)
        dev->SetPixelShader(s.pixelShader);
    if (s.haveStream)
        dev->SetStreamSource(0, s.stream, s.stride);
    if (s.haveIndices)
        dev->SetIndices(s.indices, s.baseVertex);
    if (s.haveTexture)
        dev->SetTexture(0, s.texture);
    if (s.haveClipPlanes)
        dev->SetRenderState(D3DRS_CLIPPLANEENABLE, s.clipPlanes);

    SafeRelease(s.stream);
    SafeRelease(s.indices);
    SafeRelease(s.texture);
    SafeRelease(s.renderTarget);
    SafeRelease(s.depthStencil);
}

void SetupRenderState(BackendData* bd)
{
    IDirect3DDevice8* dev = bd->device;

    dev->SetPixelShader(0);
    dev->SetVertexShader(kVertexFormat);
    dev->SetStreamSource(0, bd->vertexBuffer, sizeof(Vertex));

    dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    dev->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_ZENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
    dev->SetRenderState(D3DRS_RANGEFOGENABLE, FALSE);
    dev->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    dev->SetRenderState(D3DRS_CLIPPING, TRUE);  // the viewport is what clips each draw command
    dev->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev->SetRenderState(D3DRS_VERTEXBLEND, D3DVBF_DISABLE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE,
                        D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE | D3DCOLORWRITEENABLE_ALPHA);

    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    // In Direct3D 8 the sampler settings are texture-stage states.
    dev->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(D3DTSS_MINFILTER), D3DTEXF_LINEAR);
    dev->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(D3DTSS_MAGFILTER), D3DTEXF_LINEAR);
    dev->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(D3DTSS_MIPFILTER), D3DTEXF_NONE);
    dev->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(D3DTSS_ADDRESSU), D3DTADDRESS_CLAMP);
    dev->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(D3DTSS_ADDRESSV), D3DTADDRESS_CLAMP);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

    const D3DMATRIX identity = {{{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}}};
    dev->SetTransform(D3DTS_WORLD, &identity);
    dev->SetTransform(D3DTS_VIEW, &identity);
}

// Stands in for a scissor rectangle: the viewport becomes the clip rectangle, and the projection
// maps exactly that rectangle onto it, so everything outside is clipped away.
bool SetClipRect(IDirect3DDevice8* dev, const ImDrawData* drawData, const ImVec4& clip, float targetWidth, float targetHeight)
{
    float x1 = clip.x - drawData->DisplayPos.x;
    float y1 = clip.y - drawData->DisplayPos.y;
    float x2 = clip.z - drawData->DisplayPos.x;
    float y2 = clip.w - drawData->DisplayPos.y;
    if (x1 < 0.0f) x1 = 0.0f;
    if (y1 < 0.0f) y1 = 0.0f;
    if (x2 > targetWidth) x2 = targetWidth;
    if (y2 > targetHeight) y2 = targetHeight;

    const long left = static_cast<long>(x1), top = static_cast<long>(y1);
    const long right = static_cast<long>(x2), bottom = static_cast<long>(y2);
    if (right <= left || bottom <= top)
        return false;

    D3DVIEWPORT8 viewport;
    viewport.X = static_cast<DWORD>(left);
    viewport.Y = static_cast<DWORD>(top);
    viewport.Width = static_cast<DWORD>(right - left);
    viewport.Height = static_cast<DWORD>(bottom - top);
    viewport.MinZ = 0.0f;
    viewport.MaxZ = 1.0f;
    if (FAILED(dev->SetViewport(&viewport)))
        return false;

    // The half pixel lines Dear ImGui's pixel corners up with Direct3D 8/9 pixel centres.
    const float L = drawData->DisplayPos.x + static_cast<float>(left) + 0.5f;
    const float R = drawData->DisplayPos.x + static_cast<float>(right) + 0.5f;
    const float T = drawData->DisplayPos.y + static_cast<float>(top) + 0.5f;
    const float B = drawData->DisplayPos.y + static_cast<float>(bottom) + 0.5f;
    const D3DMATRIX projection = {{{
        2.0f / (R - L),    0.0f,              0.0f, 0.0f,
        0.0f,              2.0f / (T - B),    0.0f, 0.0f,
        0.0f,              0.0f,              0.5f, 0.0f,
        (L + R) / (L - R), (T + B) / (B - T), 0.5f, 1.0f,
    }}};
    dev->SetTransform(D3DTS_PROJECTION, &projection);
    return true;
}

bool CreateFontTexture(BackendData* bd)
{
    ImGuiIO& io = ImGui::GetIO();
    unsigned char* pixels = nullptr;
    int width = 0, height = 0, bytesPerPixel = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height, &bytesPerPixel);
    if (pixels == nullptr || width <= 0 || height <= 0 || bytesPerPixel != 4)
        return false;

    RefTracker tracker(bd);
    // Managed pool: survives a device Reset, so only the buffers need rebuilding afterwards.
    if (FAILED(bd->device->CreateTexture(static_cast<UINT>(width), static_cast<UINT>(height), 1, 0,
                                         D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &bd->fontTexture))) {
        bd->fontTexture = nullptr;
        return false;
    }

    D3DLOCKED_RECT locked;
    if (FAILED(bd->fontTexture->LockRect(0, &locked, nullptr, 0))) {
        SafeRelease(bd->fontTexture);
        return false;
    }
    for (int y = 0; y < height; ++y) {
        const ImU32* src = reinterpret_cast<const ImU32*>(pixels + static_cast<size_t>(width) * 4 * y);
        ImU32* dst = reinterpret_cast<ImU32*>(static_cast<unsigned char*>(locked.pBits) + static_cast<size_t>(locked.Pitch) * y);
        for (int x = 0; x < width; ++x)
            dst[x] = ToArgb(src[x]);
    }
    bd->fontTexture->UnlockRect(0);

    io.Fonts->SetTexID(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(bd->fontTexture)));
    return true;
}

bool EnsureBuffers(BackendData* bd, int vertexCount, int indexCount)
{
    if (bd->vertexBuffer == nullptr || bd->vertexCapacity < vertexCount) {
        RefTracker tracker(bd);
        SafeRelease(bd->vertexBuffer);
        bd->vertexCapacity = vertexCount + 5000;
        if (FAILED(bd->device->CreateVertexBuffer(static_cast<UINT>(bd->vertexCapacity) * sizeof(Vertex),
                                                  D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, kVertexFormat,
                                                  D3DPOOL_DEFAULT, &bd->vertexBuffer))) {
            bd->vertexBuffer = nullptr;
            bd->vertexCapacity = 0;
            return false;
        }
    }
    if (bd->indexBuffer == nullptr || bd->indexCapacity < indexCount) {
        RefTracker tracker(bd);
        SafeRelease(bd->indexBuffer);
        bd->indexCapacity = indexCount + 10000;
        if (FAILED(bd->device->CreateIndexBuffer(static_cast<UINT>(bd->indexCapacity) * sizeof(ImDrawIdx),
                                                 D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY,
                                                 sizeof(ImDrawIdx) == 2 ? D3DFMT_INDEX16 : D3DFMT_INDEX32,
                                                 D3DPOOL_DEFAULT, &bd->indexBuffer))) {
            bd->indexBuffer = nullptr;
            bd->indexCapacity = 0;
            return false;
        }
    }
    return true;
}

}  // namespace

bool ImGui_ImplDX8_Init(IDirect3DDevice8* device)
{
    ImGuiIO& io = ImGui::GetIO();
    if (io.BackendRendererUserData != nullptr || device == nullptr)
        return false;

    BackendData* bd = IM_NEW(BackendData)();
    bd->device = device;
    {
        // Our own hold on the device: it must outlive the texture and buffers made on it.
        RefTracker tracker(bd);
        device->AddRef();
    }
    io.BackendRendererUserData = bd;
    io.BackendRendererName = "imgui_impl_dx8";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;  // SetIndices() takes the base vertex
    return true;
}

void ImGui_ImplDX8_Shutdown()
{
    BackendData* bd = GetBackendData();
    if (bd == nullptr)
        return;

    ImGui_ImplDX8_InvalidateDeviceObjects();
    {
        RefTracker tracker(bd);
        SafeRelease(bd->fontTexture);
        for (IDirect3DTexture8*& texture : bd->extraTextures)
            SafeRelease(texture);
    }

    // Last of all, and not measured: this may be the reference that lets the device go, after
    // which it must not be touched again.
    bd->device->Release();
    bd->device = nullptr;

    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->SetTexID(0);
    io.BackendRendererName = nullptr;
    io.BackendRendererUserData = nullptr;
    io.BackendFlags &= ~ImGuiBackendFlags_RendererHasVtxOffset;
    IM_DELETE(bd);
}

ImTextureID ImGui_ImplDX8_CreateTexture(const unsigned char* rgba, int width, int height)
{
    BackendData* bd = GetBackendData();
    if (bd == nullptr || bd->device == nullptr || rgba == nullptr || width <= 0 || height <= 0)
        return 0;
    IDirect3DTexture8** slot = nullptr;
    for (IDirect3DTexture8*& texture : bd->extraTextures) {
        if (texture == nullptr) {
            slot = &texture;
            break;
        }
    }
    if (slot == nullptr)
        return 0;

    RefTracker tracker(bd);
    IDirect3DTexture8* texture = nullptr;
    if (FAILED(bd->device->CreateTexture(static_cast<UINT>(width), static_cast<UINT>(height), 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture)) ||
        texture == nullptr)
        return 0;
    D3DLOCKED_RECT locked;
    if (FAILED(texture->LockRect(0, &locked, nullptr, 0))) {
        texture->Release();
        return 0;
    }
    for (int y = 0; y < height; ++y) {
        const unsigned char* src = rgba + static_cast<size_t>(width) * 4 * static_cast<size_t>(y);
        ImU32* dst = reinterpret_cast<ImU32*>(static_cast<unsigned char*>(locked.pBits) + static_cast<size_t>(locked.Pitch) * static_cast<size_t>(y));
        for (int x = 0; x < width; ++x, src += 4)
            dst[x] = (static_cast<ImU32>(src[3]) << 24) | (static_cast<ImU32>(src[0]) << 16) | (static_cast<ImU32>(src[1]) << 8) | src[2];
    }
    texture->UnlockRect(0);
    *slot = texture;
    return static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(texture));
}

void ImGui_ImplDX8_DestroyTexture(ImTextureID id)
{
    BackendData* bd = GetBackendData();
    if (bd == nullptr || bd->device == nullptr || id == 0)
        return;
    for (IDirect3DTexture8*& texture : bd->extraTextures) {
        if (texture != nullptr && static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(texture)) == id) {
            RefTracker tracker(bd);
            SafeRelease(texture);
            return;
        }
    }
}

void ImGui_ImplDX8_InvalidateDeviceObjects()
{
    BackendData* bd = GetBackendData();
    if (bd == nullptr || bd->device == nullptr)
        return;
    if (bd->vertexBuffer == nullptr && bd->indexBuffer == nullptr)
        return;

    RefTracker tracker(bd);
    SafeRelease(bd->vertexBuffer);
    SafeRelease(bd->indexBuffer);
    bd->vertexCapacity = 0;
    bd->indexCapacity = 0;
}

bool ImGui_ImplDX8_NewFrame()
{
    BackendData* bd = GetBackendData();
    if (bd == nullptr)
        return false;
    if (bd->fontTexture == nullptr && !CreateFontTexture(bd))
        return false;
    return true;
}

void ImGui_ImplDX8_AbortFrame()
{
    BackendData* bd = GetBackendData();
    if (bd == nullptr || !bd->restorePending)
        return;
    // A buffer may have been left locked. Unlocking one that is not locked is refused, harmlessly.
    if (bd->vertexBuffer != nullptr)
        bd->vertexBuffer->Unlock();
    if (bd->indexBuffer != nullptr)
        bd->indexBuffer->Unlock();
    RestoreState(bd, bd->saved);
}

long ImGui_ImplDX8_DeviceRefsHeld()
{
    BackendData* bd = GetBackendData();
    return bd != nullptr ? bd->refsHeld : 0;
}

const ImGui_ImplDX8_Stats& ImGui_ImplDX8_GetStats()
{
    static const ImGui_ImplDX8_Stats empty;
    BackendData* bd = GetBackendData();
    return bd != nullptr ? bd->stats : empty;
}

void ImGui_ImplDX8_RenderDrawData(ImDrawData* drawData)
{
    BackendData* bd = GetBackendData();
    if (bd == nullptr || drawData == nullptr)
        return;
    if (drawData->DisplaySize.x <= 0.0f || drawData->DisplaySize.y <= 0.0f || drawData->CmdListsCount == 0)
        return;
    if (drawData->TotalVtxCount <= 0 || drawData->TotalIdxCount <= 0)
        return;
    if (!EnsureBuffers(bd, drawData->TotalVtxCount, drawData->TotalIdxCount))
        return;

    IDirect3DDevice8* dev = bd->device;
    bd->stats.drawCalls = 0;

    SavedState& saved = bd->saved;
    saved = SavedState();
    CaptureState(bd, saved);
    bd->restorePending = true;

    // Draw into the back buffer even if the game left another render target selected.
    float targetWidth = drawData->DisplaySize.x * drawData->FramebufferScale.x;
    float targetHeight = drawData->DisplaySize.y * drawData->FramebufferScale.y;
    {
        IDirect3DSurface8* backBuffer = nullptr;
        dev->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &backBuffer);
        dev->GetRenderTarget(&saved.renderTarget);
        if (backBuffer != nullptr && saved.renderTarget != nullptr && backBuffer != saved.renderTarget) {
            dev->GetDepthStencilSurface(&saved.depthStencil);
            if (SUCCEEDED(dev->SetRenderTarget(backBuffer, nullptr))) {
                saved.switchedTarget = true;
                ++bd->stats.targetSwitches;
            }
        }
        IDirect3DSurface8* target = saved.switchedTarget ? backBuffer : saved.renderTarget;
        D3DSURFACE_DESC8 desc;
        if (target != nullptr && SUCCEEDED(target->GetDesc(&desc))) {
            if (targetWidth > static_cast<float>(desc.Width)) targetWidth = static_cast<float>(desc.Width);
            if (targetHeight > static_cast<float>(desc.Height)) targetHeight = static_cast<float>(desc.Height);
        }
        SafeRelease(backBuffer);
    }

    // Copy every command list into the two dynamic buffers.
    Vertex* vertexDst = nullptr;
    ImDrawIdx* indexDst = nullptr;
    if (FAILED(bd->vertexBuffer->Lock(0, static_cast<UINT>(drawData->TotalVtxCount) * sizeof(Vertex),
                                      reinterpret_cast<BYTE**>(&vertexDst), D3DLOCK_DISCARD))) {
        RestoreState(bd, saved);
        return;
    }
    if (FAILED(bd->indexBuffer->Lock(0, static_cast<UINT>(drawData->TotalIdxCount) * sizeof(ImDrawIdx),
                                     reinterpret_cast<BYTE**>(&indexDst), D3DLOCK_DISCARD))) {
        bd->vertexBuffer->Unlock();
        RestoreState(bd, saved);
        return;
    }
    for (int n = 0; n < drawData->CmdListsCount; ++n) {
        const ImDrawList* list = drawData->CmdLists[n];
        const ImDrawVert* src = list->VtxBuffer.Data;
        for (int i = 0; i < list->VtxBuffer.Size; ++i, ++src, ++vertexDst) {
            vertexDst->pos[0] = src->pos.x;
            vertexDst->pos[1] = src->pos.y;
            vertexDst->pos[2] = 0.0f;
            vertexDst->col = ToArgb(src->col);
            vertexDst->uv[0] = src->uv.x;
            vertexDst->uv[1] = src->uv.y;
        }
        memcpy(indexDst, list->IdxBuffer.Data, static_cast<size_t>(list->IdxBuffer.Size) * sizeof(ImDrawIdx));
        indexDst += list->IdxBuffer.Size;
    }
    bd->vertexBuffer->Unlock();
    bd->indexBuffer->Unlock();

    SetupRenderState(bd);

    int vertexOffset = 0;
    int indexOffset = 0;
    for (int n = 0; n < drawData->CmdListsCount; ++n) {
        const ImDrawList* list = drawData->CmdLists[n];
        for (int i = 0; i < list->CmdBuffer.Size; ++i) {
            const ImDrawCmd* cmd = &list->CmdBuffer[i];
            if (cmd->UserCallback != nullptr) {
                if (cmd->UserCallback == ImDrawCallback_ResetRenderState)
                    SetupRenderState(bd);
                else
                    cmd->UserCallback(list, cmd);
                continue;
            }
            if (cmd->ElemCount == 0)
                continue;
            if (!SetClipRect(dev, drawData, cmd->ClipRect, targetWidth, targetHeight)) {
                if (cmd->ClipRect.z > cmd->ClipRect.x && cmd->ClipRect.w > cmd->ClipRect.y)
                    ++bd->stats.clipFailures;  // a real rectangle that the device refused (off-screen ones are normal)
                continue;
            }

            dev->SetTexture(0, reinterpret_cast<IDirect3DBaseTexture8*>(static_cast<uintptr_t>(cmd->GetTexID())));
            // Direct3D 8 takes the base vertex index here rather than in the draw call.
            dev->SetIndices(bd->indexBuffer, static_cast<UINT>(cmd->VtxOffset) + static_cast<UINT>(vertexOffset));
            dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, static_cast<UINT>(list->VtxBuffer.Size),
                                      cmd->IdxOffset + static_cast<UINT>(indexOffset), cmd->ElemCount / 3);
            ++bd->stats.drawCalls;
        }
        vertexOffset += list->VtxBuffer.Size;
        indexOffset += list->IdxBuffer.Size;
    }

    RestoreState(bd, saved);
}
