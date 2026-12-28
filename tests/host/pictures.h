// Not a test: the wiki's pictures (--pictures <file>, scripts\take-pictures.ps1). The file says step by step what to press and
// when to take a picture, a line for each step; a picture is the window and nothing beside it. Every step is a check, so that a
// run in which something was not there does not pass for one that took the pictures.
//
//   press <what>              what the plugin's log calls it, as in "ui: tab 'Log'"; with "+ 0, 35" behind it that many pixels off it
//   point <what>              the same without a press, and long enough for what comes up at the pointer
//   away                      the pointer goes off the window
//   type <text>               into the box that was pressed last, in place of what is in it
//   wheel <notches>           over the place where the pointer is; down is below 0
//   key <number>              a key by its number, for F9 on the Map (test_map_route)
//   wait <words>              until the log has them
//   picture <name>            the whole window, as <name>.png
//   picture <name> x y w h    that part of it: w or h 0 is as far as it goes
//
// Included by host.cpp inside its unnamed namespace, after the other checks.
#pragma once

// The part of a picture; what lies beyond its edges is left out.
Image PartOf(const Image& image, const RECT& box)
{
    Image part;
    part.width = std::min<int>(box.right, image.width) - box.left;
    part.height = std::min<int>(box.bottom, image.height) - box.top;
    for (int y = 0; y < part.height; ++y)
        for (int x = 0; x < part.width; ++x)
            part.pixels.push_back(image.At(box.left + x, box.top + y));
    return part;
}

bool TakeStep(const std::string& verb, const std::string& what, const RECT& window)
{
    if (verb == "press" || verb == "point") {
        std::string name = what;
        float x = 0, y = 0, offX = 0, offY = 0;
        const size_t plus = name.rfind(" + ");
        if (plus != std::string::npos && sscanf(name.c_str() + plus, " + %f, %f", &offX, &offY) == 2)
            name.resize(plus);
        if (!LogLastPoint((name + " centre at ").c_str(), &x, &y))
            return false;
        MovePointerTo(x + offX, y + offY);
        if (verb == "press") {
            ClickPolled();
            RenderFrames(8);  // a page says where things are on its third frame
            if (name.rfind("ui: tab '", 0) == 0)
                return LogLastLine("ui: showing tab ").rfind(name.substr(8), 0) == 0;
        } else {
            RenderFor(900);
        }
        return true;
    }
    if (verb == "away") {
        MovePointerTo(static_cast<float>(g_width) - 8.0f, static_cast<float>(g_height) - 8.0f);
        RenderFor(300);
        return true;
    }
    if (verb == "type") {
        PostKey(VK_END);
        for (int i = 0; i < 24; ++i)
            PostKey(VK_BACK);
        RenderFrames(60);
        std::string keys = what;
        for (char& c : keys)
            c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        TypeText(keys.c_str());
        RenderFrames(60);
        return true;
    }
    if (verb == "wheel") {
        const int notches = atoi(what.c_str());
        for (int i = 0; i < std::abs(notches); ++i) {
            g_script.dz = notches < 0 ? -120 : 120;
            RenderFrame();
            g_script.dz = 0;
            RenderFrames(4);
        }
        RenderFrames(20);
        return notches != 0;
    }
    if (verb == "key") {
        PostKey(static_cast<UINT>(atoi(what.c_str())));
        RenderFrames(12);
        return true;
    }
    if (verb == "wait")
        return WaitForLogSeconds(what.c_str(), 30);
    if (verb == "picture") {
        char name[64] = "";
        int x = 0, y = 0, width = 0, height = 0;
        if (sscanf(what.c_str(), "%63s %d %d %d %d", name, &x, &y, &width, &height) < 1)
            return false;
        RECT box = {window.left + x, window.top + y, window.right, window.bottom};
        if (width > 0)
            box.right = std::min<LONG>(box.right, box.left + width);
        if (height > 0)
            box.bottom = std::min<LONG>(box.bottom, box.top + height);
        RenderFrames(3);
        Image shot;
        return Capture(&shot) && SavePng(PartOf(shot, box), (std::wstring(name, name + strlen(name)) + L".png").c_str());
    }
    return false;
}

int TakePictures(const Run& run)
{
    g_background = 0xFF080C14;  // a little of what is behind the window shines through it: space, and no triangle
    g_bareScene = true;
    Image closed, open;
    RenderFrames(3);
    Capture(&closed);
    Check(WaitForLogSeconds("data: index ready", 60) && WaitForLogSeconds("data: patrols: ", 60), "pictures: the data is there, patrols and all");
    Check(OpenOverlay(1), "pictures: the window opens");
    Capture(&open);
    const RECT window = WhereDifferent(open, closed, 2);
    Check(window.right - window.left == 1140 && window.bottom - window.top == 660, "pictures: the window is 1140 by 660 (from %ld, %ld to %ld, %ld)", window.left, window.top, window.right, window.bottom);
    Check(!LogHas("ui: tab 'Diagnostics'"), "pictures: the Diagnostics tab is off, as for the players");

    FILE* file = _wfopen(run.pictures.c_str(), L"r");
    if (Check(file != nullptr, "pictures: the list of steps can be read")) {
        char line[400];
        while (fgets(line, sizeof(line), file) != nullptr) {
            std::string step(line);
            step.erase(step.find_last_not_of("\r\n ") + 1);
            if (step.empty() || step[0] == '#')
                continue;
            const size_t space = step.find(' ');
            Check(TakeStep(step.substr(0, space), space == std::string::npos ? std::string() : step.substr(space + 1), window), "%s", step.c_str());
        }
        fclose(file);
    }
    Check(!LogHas("fault 0x") && !LogHas("imgui assertion failed") && !LogHas("stays off"), "log: no fault, no assertion, nothing switched off");
    Check(CloseOverlayWithEscape(1), "pictures: Esc closes the window");
    return g_failures;
}
