// The goods' pictures as textures: the game's item icons, read by the data thread
// (data::GetIcons) and packed here onto two textures, one at the size of a list row and one at
// the size the icons come in. Everything in here runs on the drawing thread.
#pragma once

#include "imgui.h"

namespace tv::icons {

struct Picture {
    ImTextureID texture = 0;
    ImVec2 uv0, uv1;
};

// The side of a list row's picture for text of that line height, in whole pixels. 0 when there
// are no pictures to show (none could be read, or the textures could not be made).
float RowSize(float lineHeight);

// Once a frame, before the tabs are drawn: makes the textures when the pictures have been read,
// and again when another row size is asked for.
void Prepare(float rowSize);

// A good's picture, for a list row or large. False if it has none, or none yet.
bool Find(int good, bool large, Picture* out);

// The picture behind the game's universe map, as a texture of its own. 0 until it has been read,
// and for good if the game has none that can be read or the texture cannot be made. Makes the
// texture the first time it is asked for.
ImTextureID MapPicture();
// The textures went with the device objects; the next Prepare starts over.
void Forget();

}  // namespace tv::icons
