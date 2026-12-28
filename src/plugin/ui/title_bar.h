// What stands in the window's title bar besides its title: which version this is, and how to close the window.
#pragma once

namespace tv::ui {

// Both small and dim: the version beside the title, `closeHint` at the right-hand end before the close button. Call right
// after Begin, with the title's font still selected. Where the bar is too short for all of it the version is said in fewer
// letters, then the hint is left out. Neither is ever cut. `log`: writes where they are to the log.
void DrawTitleBar(const char* title, const char* closeHint, bool log);

}  // namespace tv::ui
