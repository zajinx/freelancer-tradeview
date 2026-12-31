#include "text_keys.h"

namespace tv::input {

void TextKeys::Forget()
{
    for (Key& key : m_keys)
        key = Key();
}

bool TextKeys::Leave(unsigned key)
{
    if (key >= kKeys)
        return false;
    const bool held = m_keys[key].is == Is::DownBySight;
    m_keys[key] = Key();
    return held;
}

bool TextKeys::WentDown(unsigned key, bool repeat)
{
    if (key >= kKeys)
        return true;
    Key& k = m_keys[key];
    if (k.is == Is::DownBySight)
        return repeat;
    k.told = true;
    if (k.is == Is::DownBefore && repeat)
        return true;
    if (k.is != Is::Down)
        k.seenDown = false;
    k.is = Is::Down;
    k.missed = false;
    return true;
}

void TextKeys::LetGo(unsigned key)
{
    if (key >= kKeys)
        return;
    Key& k = m_keys[key];
    k.missed = k.missed || k.is == Is::Up;
    if (k.is != Is::NotKnown)
        k.is = Is::Up;
}

bool TextKeys::Typed(unsigned key)
{
    if (key >= kKeys || m_keys[key].is != Is::Up || m_keys[key].missed || m_keys[key].told)
        return false;
    m_keys[key].missed = true;
    return true;
}

TextKeys::Tell TextKeys::Look(unsigned key, bool down)
{
    if (key >= kKeys)
        return Tell::Nothing;
    Key& k = m_keys[key];
    k.told = false;
    if (k.missed && !down) {
        k.missed = false;
        k.is = Is::Up;
        return Tell::Tap;
    }
    switch (k.is) {
    case Is::NotKnown:
        k.is = down ? Is::DownBefore : Is::Up;
        return Tell::Nothing;
    case Is::DownBefore:
        if (!down)
            k.is = Is::Up;
        return Tell::Nothing;
    case Is::Up:
        if (!down)
            return Tell::Nothing;
        k.missed = false;
        k.is = Is::DownBySight;
        return Tell::Press;
    case Is::Down:
        // Whoever posts key messages to the window leaves the table as it was: only messages end such a press.
        if (!down && !k.seenDown)
            return Tell::Nothing;
        k.seenDown = true;
        break;
    case Is::DownBySight:
        break;
    }
    if (down)
        return Tell::Nothing;
    k.is = Is::Up;
    return Tell::Release;
}

}  // namespace tv::input
