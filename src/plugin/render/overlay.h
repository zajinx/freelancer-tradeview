#pragma once

#include <windows.h>

struct IDirect3DDevice8;
struct D3DPRESENT_PARAMETERS8;

namespace tv::overlay {

// --- called by the Direct3D hooks -------------------------------------------------------------
void OnDeviceCreated(IDirect3DDevice8* device, HWND window, const D3DPRESENT_PARAMETERS8* pp);
void OnPresent(IDirect3DDevice8* device);  // once per frame, just before the real Present
void OnBeforeReset();
void OnAfterReset(IDirect3DDevice8* device, HRESULT result, const D3DPRESENT_PARAMETERS8* pp);
void ReleaseDeviceObjects();                  // drop everything we created on the device; remade on the next frame
void OnDeviceGone(IDirect3DDevice8* device);  // the device no longer exists
void OnCrash(unsigned long exceptionCode);    // our own code faulted: switch the overlay off for good...
void OnCaught(unsigned long exceptionCode);   // ...in the filter or, if the stack ran out, in the __except block: the
                                              // filter has no room for it then
void RecoverAfterCrash();                     // then, once the faulting code has been left: hand the device
                                              // back to the game the way it was, as far as that is possible

bool HoldsDeviceObjects();
long DeviceRefsHeld();

// --- called by the input hooks ----------------------------------------------------------------
bool IsOpen();
bool IsDisabled();
bool IsReady();  // Dear ImGui exists (from the first rendered frame on)
void Toggle();
void SetOpen(bool open);

// Dear ImGui is not thread-safe; the window procedure and the frame share this lock.
void LockUi();
void UnlockUi();

}  // namespace tv::overlay
