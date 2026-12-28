// When a save was made, as the window says it.
#pragma once

#include <windows.h>

#include <cstdio>
#include <string>

namespace tv::data {

// "17:26" if that was today, else "14 Dec 17:26"; both are local time. The month is a short English word, as the rest of the window is English.
inline std::string SavedAtText(const SYSTEMTIME& saved, const SYSTEMTIME& now)
{
    static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    if (saved.wMonth < 1 || saved.wMonth > 12)
        return "?";
    char text[40];
    if (saved.wYear == now.wYear && saved.wMonth == now.wMonth && saved.wDay == now.wDay)
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%02u:%02u", saved.wHour, saved.wMinute);
    else
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%u %s %02u:%02u", saved.wDay, kMonths[saved.wMonth - 1], saved.wHour, saved.wMinute);
    return text;
}

}  // namespace tv::data
