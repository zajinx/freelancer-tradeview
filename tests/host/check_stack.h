// Overlay test: the plugin runs out of stack (run-host-test.ps1 -Fault -OutOfStack ...), on the game's own thread in one
// of five places, and twice on the thread that plays the sounds. Included by host.cpp inside its unnamed namespace,
// after the helpers; RunFaultTest calls it, and checks everything else that must hold after any fault.
//
// The page at the end of a stack that tells of its running out works once. Whoever catches that has to put it back
// (_resetstkoflw); if not, the next time ends the process there and then, whoever would have caught it. Both threads
// have only the stack a game's have: nothing sets room aside for what is done about the fault.

// The overlay opens on this, which plays the first sound.
void ExpectToRunOutOfStack()
{
    Check(WaitForLogSeconds("data: sounds: 5 of 5 read", 20), "stack: the sounds were read, so opening the overlay plays one");
    g_expectOverflows = 3;
}

// Gives the plugin the occasion, some frames after the overlay has opened.
void MakeItRunOut(int where, int frame)
{
    g_script.dz = 0;
    if (frame != 5)
        return;
    if (where == 2)
        PostKey('V');
    if (where == 3)
        g_script.dz = 120;
    if (where == 4) {
        DIDEVICEOBJECTDATA turned = {};
        turned.dwOfs = DIMOFS_Z;
        turned.dwData = 120;
        g_script.buffered.push_back(turned);
    }
    if (where == 5) {
        WaitForLogSeconds("data: index ready", 20);
        Check(BringUp("Items") && WaitForLogSeconds("hook: what is typed into a text box is kept from the game", 5), "stack: Items comes up, and its box has the keyboard");
        PostKey('V');
    }
}

// Whether this thread would be told of its stack running out: is the page there that tells?
bool StackEndIsGuarded()
{
    MEMORY_BASIC_INFORMATION part = {};
    if (VirtualQuery(&part, &part, sizeof(part)) == 0)
        return false;
    const BYTE* const bottom = static_cast<const BYTE*>(part.AllocationBase);
    for (const BYTE* at = bottom; at < reinterpret_cast<const BYTE*>(&part); at += part.RegionSize) {
        if (VirtualQuery(at, &part, sizeof(part)) == 0)
            return false;
        if (part.State == MEM_COMMIT && (part.Protect & PAGE_GUARD) != 0)
            return true;
    }
    return false;
}

int GoDeeper(const volatile int* forEver)
{
    volatile char some[1000];
    some[0] = static_cast<char>(*forEver);
    return *forEver != 0 ? GoDeeper(forEver) + some[0] : 0;
}

// As a program would that means to survive it.
bool CatchesItsOwn()
{
    static const volatile int forEver = 1;
    bool caught = false;
    InterlockedIncrement(&g_expectOverflows);
    __try {
        GoDeeper(&forEver);
    } __except (GetExceptionCode() == EXCEPTION_STACK_OVERFLOW ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        caught = _resetstkoflw() != 0;
    }
    return caught;
}

void CheckTheStack(int where)
{
    static const char* const kWhere[] = {"", "the drawing", "a message to the game's window", "the game's look at its mouse", "the game's reading of its mouse", "a key typed into a text box"};
    Check(LogCount("self-test: running out of stack on purpose, in ") == 3 && LogHas((std::string("self-test: running out of stack on purpose, in ") + kWhere[where]).c_str()),
          "stack: the plugin ran out of stack in %s", kWhere[where]);
    Check(LogCount("sound: fault while playing") == 2, "stack: and twice on the thread that plays the sounds, which was caught both times (%d)", LogCount("sound: fault while playing"));
    if (where == 5)
        Check(LogHas("hook: the one for keys typed into a text box is taken out"), "stack: the hook it happened in is taken out");
    if (where == 2 || where == 5)
        Check(g_keyDowns['V'] == 1 && g_keyUps['V'] == 1, "stack: the key it happened at is the game's (down %d, up %d)", g_keyDowns['V'], g_keyUps['V']);
    // Without that page the next line would be the last: so it is asked for first.
    if (Check(StackEndIsGuarded(), "stack: the game's thread would be told of its stack running out again"))
        Check(CatchesItsOwn() && StackEndIsGuarded(), "stack: the game runs out of stack itself, catches that, and goes on");
    g_expectOverflows = 0;
}
