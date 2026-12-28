// Dear ImGui renderer for Direct3D 8 (fixed-function pipeline).
//
// Written for TradeView, modelled on Dear ImGui's own imgui_impl_dx9.cpp (MIT).
// Direct3D 8 has no scissor test, so each draw command's clip rectangle is applied by setting the
// viewport to that rectangle and using a projection that maps the same rectangle onto it.
//
// Between Init and Shutdown the backend holds one reference on the device, so the device cannot
// disappear underneath its texture and buffers. The caller must therefore call
// ImGui_ImplDX8_Shutdown() when the application lets go of the device (see DeviceRefsHeld), and
// ImGui_ImplDX8_InvalidateDeviceObjects() before every Reset.
#pragma once

#include "imgui.h"

struct IDirect3DDevice8;

struct ImGui_ImplDX8_Stats {
    unsigned drawCalls = 0;           // last frame
    unsigned clipFailures = 0;        // SetViewport refused a clip rectangle (running total)
    unsigned targetSwitches = 0;      // frames where the back buffer was not the current render target
    unsigned stateBlockFailures = 0;  // CreateStateBlock failed (running total)
};

bool ImGui_ImplDX8_Init(IDirect3DDevice8* device);
void ImGui_ImplDX8_Shutdown();
bool ImGui_ImplDX8_NewFrame();                              // false if the font texture could not be created
void ImGui_ImplDX8_RenderDrawData(ImDrawData* drawData);
void ImGui_ImplDX8_InvalidateDeviceObjects();               // releases what a Reset cannot survive

// A texture of the backend's own, filled from width x height pixels of four bytes each (red,
// green, blue, alpha). 0 if it cannot be made. Like the font texture it survives a Reset and is
// released by Shutdown at the latest; its device reference is counted in DeviceRefsHeld.
ImTextureID ImGui_ImplDX8_CreateTexture(const unsigned char* rgba, int width, int height);
void ImGui_ImplDX8_DestroyTexture(ImTextureID texture);

// For the caller's fault handler: if RenderDrawData was cut short, puts the application's device
// state back the way RenderDrawData found it. Does nothing otherwise.
void ImGui_ImplDX8_AbortFrame();

// Device references held because of this backend: its own one, plus one for each texture or
// buffer if the Direct3D 8 implementation counts those (measured, since implementations differ).
long ImGui_ImplDX8_DeviceRefsHeld();
const ImGui_ImplDX8_Stats& ImGui_ImplDX8_GetStats();
