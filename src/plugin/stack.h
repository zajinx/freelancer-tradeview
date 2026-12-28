#pragma once

#include <malloc.h>  // _resetstkoflw, _alloca

#include <windows.h>

#include "log.h"

namespace tv {

// The first thing in each of our __except blocks. The page at the end of a stack that tells of the stack running out
// works once: without this the next time ends the game there and then, whoever would have caught it. Never for a
// filter or a __finally: the stack is still as full there as it was.
inline void TidyStack(DWORD fault)
{
    if (fault == EXCEPTION_STACK_OVERFLOW)
        _resetstkoflw();
}

// Once on each thread that runs our code: keeps 32 KB of its stack (the game's thread has 1 MB) for the moment it runs out.
// With HD Edition's graphics files in the process, what Windows leaves by itself is not enough to get as far as our
// __except blocks, and the game ends there.
inline void KeepRoomForTheEnd()
{
    ULONG room = 32 * 1024;
    SetThreadStackGuarantee(&room);
}

// Self-test only (test_fault_stack): goes deeper until there is no more stack. The second of the two takes nearly a page
// at once and starts low in one, so the end is met low in a page as well: with as little left as can be for what a
// filter does while the stack is still full.
int UseUpTheStack(const volatile int* forEver);

inline int TakeAPage(const volatile int* forEver)
{
    volatile char some[3700];
    some[0] = static_cast<char>(*forEver);
    return *forEver != 0 ? UseUpTheStack(forEver) + some[0] : 0;
}

inline int UseUpTheStack(const volatile int* forEver)
{
    char here = 0;
    const size_t above = reinterpret_cast<size_t>(&here) % 4096;
    volatile char* const some = static_cast<volatile char*>(_alloca(above > 400 ? above - 300 : 16));
    some[0] = static_cast<char>(*forEver);
    return *forEver != 0 ? TakeAPage(forEver) + some[0] : 0;
}

inline void RunOutOfStack(const char* where)
{
    static const volatile int forEver = 1;
    Log("self-test: running out of stack on purpose, in %s", where);
    UseUpTheStack(&forEver);
}

}  // namespace tv
