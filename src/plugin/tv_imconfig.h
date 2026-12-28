// Dear ImGui compile-time settings for TradeView (pulled in through IMGUI_USER_CONFIG).
#pragma once

// A failed assertion must never raise a dialog or abort inside the game: log it and carry on.
#ifdef __cplusplus
extern "C"
#endif
void TvImGuiAssertFail(const char* expression, const char* file, int line);
#define IM_ASSERT(_EXPR) do { if (!(_EXPR)) TvImGuiAssertFail(#_EXPR, __FILE__, __LINE__); } while (0)

#define IMGUI_DISABLE_OBSOLETE_FUNCTIONS
#define IMGUI_DISABLE_DEMO_WINDOWS
#define IMGUI_DISABLE_DEBUG_TOOLS

// Keep the import table small and stay away from things the game or its other plugins own.
#define IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS       // no ShellExecute
#define IMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS   // no imm32 calls on the game's window
#define IMGUI_IMPL_WIN32_DISABLE_GAMEPAD            // no XInput
