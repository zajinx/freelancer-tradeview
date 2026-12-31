cmake_minimum_required(VERSION 3.21)
project(TradeView VERSION 0.6.3 LANGUAGES CXX RC)

# Freelancer is a 32-bit game, so the plugin can only ever be a 32-bit DLL.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "TradeView builds for Win32 (x86) only. Use the 'x86' preset, or pass -A Win32.")
endif()
if(NOT MSVC)
    message(FATAL_ERROR "TradeView is built with MSVC (v143).")
endif()

option(TRADEVIEW_BUILD_TESTS "Build the test host that stands in for Freelancer.exe" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT (/MT): one self-contained DLL, no VC redistributable needed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_options(/utf-8 /permissive-)
file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}" TV_HERE)
add_compile_options("/d1trimfile:${TV_HERE}")  # __FILE__ is then the path within the project, not the one on this computer
add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)

set(TV_BIN "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")

# ---------------------------------------------------------------------------------------------
# Dear ImGui (third_party/imgui, fetched by scripts/fetch-third-party.ps1)
# ---------------------------------------------------------------------------------------------
set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/third_party/imgui")
if(NOT EXISTS "${IMGUI_DIR}/imgui.cpp")
    message(FATAL_ERROR "third_party/imgui is missing. Run scripts/fetch-third-party.ps1 first.")
endif()

add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends ${CMAKE_SOURCE_DIR}/src/plugin)
target_compile_definitions(imgui PUBLIC IMGUI_USER_CONFIG="tv_imconfig.h")

# ---------------------------------------------------------------------------------------------
# TradeView.dll
# ---------------------------------------------------------------------------------------------
add_library(TradeView SHARED
    src/plugin/dllmain.cpp
    src/plugin/config.cpp
    src/plugin/log.cpp
    src/plugin/sound.cpp
    src/plugin/hooks/iat.cpp
    src/plugin/hooks/d3d8_hook.cpp
    src/plugin/hooks/input_hook.cpp
    src/plugin/hooks/text_keys.cpp
    src/plugin/hooks/watched_buttons.h
    src/plugin/render/imgui_impl_dx8.cpp
    src/plugin/render/overlay.cpp
    src/plugin/render/icons.cpp
    src/plugin/render/style.cpp
    src/plugin/data/game_data.cpp
    src/plugin/data/page_data.cpp
    src/plugin/data/kept_pick.cpp
    src/plugin/data/memory.cpp
    src/plugin/data/economy.cpp
    src/plugin/data/prices_in_force.cpp
    src/plugin/ui/ui_common.cpp
    src/plugin/ui/tab_icons.cpp
    src/plugin/ui/tabs.cpp
    src/plugin/ui/locked_page.cpp
    src/plugin/ui/fit.cpp
    src/plugin/ui/head_line.cpp
    src/plugin/ui/title_bar.cpp
    src/plugin/ui/trade_routes_tab.cpp
    src/plugin/ui/kept_route.cpp
    src/plugin/ui/station_browser_tab.cpp
    src/plugin/ui/item_search_tab.cpp
    src/plugin/ui/map_tab.cpp
    src/plugin/ui/reputation_tab.cpp
    src/plugin/ui/reputation_view.cpp
    src/plugin/ui/black_market_tab.cpp
    src/plugin/ui/black_market_model.cpp
    src/plugin/ui/log_tab.cpp
    src/plugin/ui/market_tab.cpp
    src/plugin/TradeView.rc
)
target_include_directories(TradeView PRIVATE src/plugin third_party/d3d8)
target_compile_options(TradeView PRIVATE /W4)
target_link_libraries(TradeView PRIVATE imgui fldata dxguid shell32 winmm)
set_target_properties(TradeView PROPERTIES
    PREFIX ""
    OUTPUT_NAME "TradeView"
    RUNTIME_OUTPUT_DIRECTORY "${TV_BIN}"
    PDB_OUTPUT_DIRECTORY "${TV_BIN}"
)

# A Release build also lands in dist\, next to TradeView.ini, ready to copy into the game's EXE folder.
add_custom_command(TARGET TradeView POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E $<IF:$<CONFIG:Release>,copy_if_different,true>
            $<TARGET_FILE:TradeView> ${CMAKE_SOURCE_DIR}/dist/
    VERBATIM
)

# ---------------------------------------------------------------------------------------------
# fldata: reads the game's data files. No graphics and no game process, so it is tested on its own.
# ---------------------------------------------------------------------------------------------
add_library(fldata STATIC
    src/fldata/flhash.cpp
    src/fldata/ini_reader.cpp
    src/fldata/bini_reader.cpp
    src/fldata/universe.cpp
    src/fldata/factions.cpp
    src/fldata/resources.cpp
    src/fldata/goods.cpp
    src/fldata/market.cpp
    src/fldata/landing.cpp
    src/fldata/index.cpp
    src/fldata/routes.cpp
    src/fldata/risk.cpp
    src/fldata/search.cpp
    src/fldata/savegame.cpp
    src/fldata/pilot.cpp
    src/fldata/access.cpp
    src/fldata/utf.cpp
    src/fldata/image.cpp
    src/fldata/sound.cpp
    src/fldata/format.cpp
    src/fldata/lore.cpp
    src/fldata/basepage.cpp
    src/fldata/starmap.cpp
    src/fldata/reprules.cpp
    src/fldata/repplan.cpp
    src/fldata/contraband.cpp
    src/fldata/exposure.cpp
    src/fldata/smuggle.cpp
    src/fldata/snapshot.cpp
    src/fldata/lineage.cpp
    src/fldata/events.cpp
    src/fldata/ledger.cpp
    src/fldata/economy.cpp
    src/fldata/eventwords.cpp
    src/fldata/modules.cpp
    src/fldata/waypoints.cpp
    src/fldata/holdsales.cpp
)
target_include_directories(fldata PUBLIC src)
target_compile_options(fldata PRIVATE /W4)
target_link_libraries(fldata PUBLIC msacm32)  # Windows' audio decoders: most of the game's sounds are MP3

# ---------------------------------------------------------------------------------------------
# tvstore: the plugin's own memory, one SQLite database in one file. No graphics, no game process
# and no fldata, so it is tested on its own.
# SQLite is C and is not edited; every option is explained in third_party/sqlite/README.txt.
# ---------------------------------------------------------------------------------------------
enable_language(C)
add_library(sqlite3 STATIC third_party/sqlite/sqlite3.c third_party/sqlite/sqlite3.h)
target_include_directories(sqlite3 PUBLIC third_party/sqlite)
target_compile_definitions(sqlite3 PRIVATE
    SQLITE_THREADSAFE=2
    SQLITE_DQS=0
    SQLITE_TRUSTED_SCHEMA=0
    SQLITE_TEMP_STORE=3
    SQLITE_MAX_MMAP_SIZE=0
    SQLITE_DEFAULT_MEMSTATUS=0
    SQLITE_OMIT_LOAD_EXTENSION
    SQLITE_OMIT_DEPRECATED
    SQLITE_OMIT_SHARED_CACHE
    SQLITE_OMIT_PROGRESS_CALLBACK
    SQLITE_OMIT_DECLTYPE
)
target_compile_options(sqlite3 PRIVATE /W3)

add_library(tvstore STATIC src/store/db.cpp src/store/db.h)
target_include_directories(tvstore PUBLIC src)
target_compile_options(tvstore PRIVATE /W4)
target_link_libraries(tvstore PRIVATE sqlite3)

# The saves the plugin remembers, kept in such a file (computer.db beside its log): see remembered.h.
target_sources(TradeView PRIVATE src/plugin/data/remembered.cpp src/plugin/data/snapshot_code.cpp)
target_link_libraries(TradeView PRIVATE tvstore)

# Prints what fldata reads out of an install: routes, a station, an item. Read-only.
# Off by default: on the development machine the antivirus removed fldata_dump.exe within a
# minute of it being linked (2026-12-26), so it has been built but never run. Turn it on with
# scripts\build.ps1 -Tools once that is sorted out with whoever looks after the antivirus.
option(TRADEVIEW_BUILD_TOOLS "Build the fldata_dump command-line tool" OFF)
if(TRADEVIEW_BUILD_TOOLS)
    add_executable(fldata_dump src/tools/fldata_dump/main.cpp)
    target_compile_options(fldata_dump PRIVATE /W4)
    target_link_libraries(fldata_dump PRIVATE fldata)
    set_target_properties(fldata_dump PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TV_BIN}")
endif()

if(TRADEVIEW_BUILD_TESTS)
    add_executable(fldata_tests
        tests/test_main.cpp
        tests/test_flhash.cpp
        tests/test_ini.cpp
        tests/test_bini.cpp
        tests/test_universe.cpp
        tests/test_factions.cpp
        tests/test_resources.cpp
        tests/test_market.cpp
        tests/test_landing.cpp
        tests/test_routes.cpp
        tests/test_holdsales.cpp
        tests/test_search.cpp
        tests/test_savegame.cpp
        tests/test_pilot.cpp
        tests/test_access.cpp
        tests/test_icons.cpp
        tests/test_sound.cpp
        tests/test_format.cpp
        tests/test_lore.cpp
        tests/test_basepage.cpp
        tests/test_starmap.cpp
        tests/test_reprules.cpp
        tests/test_repplan.cpp
        tests/test_contraband.cpp
        tests/test_exposure.cpp
        tests/test_smuggle.cpp
        tests/test_review_smuggle_rep.cpp
        tests/test_snapshot.cpp
        tests/test_lineage.cpp
        tests/test_events.cpp
        tests/test_ledger.cpp
        tests/test_economy.cpp
        tests/test_economy_loops.cpp
        tests/test_eventwords.cpp
        tests/test_fulldata_history.cpp
        tests/test_fulldata.cpp
        tests/test_fulldata_pilot.cpp
        tests/test_fulldata_factions.cpp
        tests/test_fulldata_sound.cpp
        tests/test_fulldata_lore.cpp
        tests/test_fulldata_rep.cpp
        tests/test_store.cpp
        tests/test_store_crash.cpp
        tests/test_fulldata_smuggle.cpp
        tests/test_fulldata_landing.cpp
    )
    target_compile_options(fldata_tests PRIVATE /W4)
    target_link_libraries(fldata_tests PRIVATE fldata)
    # The plugin's own data readers, on their own: plugin_stand_ins has what they use of the rest of it.
    target_sources(fldata_tests PRIVATE
        tests/plugin_stand_ins.cpp
        tests/test_page_data.cpp
        tests/test_memory.cpp
        tests/test_black_market.cpp
        src/plugin/data/page_data.cpp
        src/plugin/data/memory.cpp
        src/plugin/ui/black_market_model.cpp
        src/plugin/data/snapshot_code.cpp
        src/plugin/data/remembered.cpp
        tests/told.cpp
        tests/made_up_career.cpp
        tests/test_snapshot_code.cpp
        tests/test_remembered.cpp
        tests/test_config.cpp
        tests/test_r3a-fable_config.cpp
        tests/test_c3h-fable_config.cpp
        src/plugin/config.cpp
        tests/test_review_history_opus.cpp
        tests/test_review_history_fable.cpp
        tests/test_c1_opus_history.cpp
        tests/test_c1_opus_base7_lineage.cpp
        tests/test_c1_fable_history.cpp
        tests/test_c3y-opus_trader.cpp
        tests/test_c3y-opus_memory.cpp
        tests/test_c3y-opus_history.cpp
        tests/test_c3y_fable_dump.cpp
        tests/test_c3y_fable_memory.cpp
        tests/test_c3y_fable_saves.cpp
        tests/test_c3y_fable_trader.cpp
    )
    # The living market: handed out by the data side, and its page.
    target_sources(fldata_tests PRIVATE tests/test_economy_data.cpp src/plugin/data/economy.cpp)
    target_sources(fldata_tests PRIVATE tests/test_pages_economy.cpp src/plugin/ui/market_tab.cpp)
    # What the Reputation page says, without the page.
    target_sources(fldata_tests PRIVATE tests/test_reputation_view.cpp src/plugin/ui/reputation_view.cpp)
    # What the window leaves out where there is not room for everything, and the words of its first line.
    target_sources(fldata_tests PRIVATE tests/test_fit.cpp src/plugin/ui/fit.cpp src/plugin/ui/head_line.cpp)
    # Which presses of a key a text box is told of although no window message was.
    target_sources(fldata_tests PRIVATE tests/test_text_keys.cpp src/plugin/hooks/text_keys.cpp)
    # Which presses of the mouse's buttons are clicks in the window, where Windows is asked for them.
    target_sources(fldata_tests PRIVATE tests/test_watched_buttons.cpp)
    # The time in the first line of the log, against the DLL as it was linked: the test loads it.
    target_sources(fldata_tests PRIVATE tests/test_built.cpp)
    add_dependencies(fldata_tests TradeView)
    # The library on a thread that Direct3D 8 has set to single precision.
    target_sources(fldata_tests PRIVATE tests/test_precision.cpp)
    # The review of 0.5.0, part 2 (standing and smuggling).
    target_sources(fldata_tests PRIVATE tests/test_review_r2.cpp tests/test_fulldata_ways.cpp)
    # What the checkers of those fixes and the reviewers of the pages found.
    target_sources(fldata_tests PRIVATE tests/test_c2opus_ways.cpp tests/test_c2opus_rep.cpp tests/test_r3b_pages.cpp
        tests/test_c2_fable_ways.cpp tests/test_c2_fable_edges.cpp tests/test_c2_fable_rep.cpp
        tests/test_c3s_opus_model.cpp
        tests/test_c3s_fable_smuggle.cpp tests/test_c3s_fable_rep.cpp tests/test_c3s_fable_dump.cpp
        tests/test_c3p-opus_sentences.cpp)
    target_include_directories(fldata_tests PRIVATE src/plugin)
    target_link_libraries(fldata_tests PRIVATE tvstore sqlite3)  # sqlite3: to look into the files, and to make writes fail
    set_target_properties(fldata_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${TV_BIN}")

    # Tests that hold for one player's own saves only. The folder is not in the public tree: taken in where it is there.
    file(GLOB TV_PRIVATE_TESTS "${CMAKE_SOURCE_DIR}/tests/private/*.cpp")
    if(TV_PRIVATE_TESTS)
        target_sources(fldata_tests PRIVATE ${TV_PRIVATE_TESTS})
    endif()

    # The mini install: tests/fixtures/mini copied into the build folder, with three resource-only
    # DLLs built from tests/fixtures/res next to its freelancer.ini.
    set(TV_MINI "${CMAKE_BINARY_DIR}/mini-install/$<CONFIG>")
    target_compile_definitions(fldata_tests PRIVATE
        TV_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures"
        TV_MINI_INSTALL="${TV_MINI}"
    )
    add_custom_target(fixture_mini_install ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/tests/fixtures/mini ${TV_MINI}
        COMMENT "Copying the mini install fixture"
        VERBATIM
    )
    add_dependencies(fldata_tests fixture_mini_install)
    # The pack with the computer's modules (pack/make_pack.py), laid over copies under the build folder.
    target_sources(fldata_tests PRIVATE tests/test_pack.cpp)
    target_compile_definitions(fldata_tests PRIVATE
        TV_PACK_DIR="${CMAKE_SOURCE_DIR}/pack/TradeView-modules"
        TV_PACK_SCRATCH="${CMAKE_BINARY_DIR}/test-results/pack"
    )
    foreach(res resources:resources names:Names cards:Cards)
        string(REPLACE ":" ";" pair ${res})
        list(GET pair 0 source)
        list(GET pair 1 output)
        add_library(fixture_${source} MODULE tests/fixtures/res/${source}.rc)
        target_include_directories(fixture_${source} PRIVATE tests/fixtures/res)
        set_target_properties(fixture_${source} PROPERTIES
            PREFIX "" OUTPUT_NAME "${output}"
            LINKER_LANGUAGE CXX
            LINK_FLAGS "/NOENTRY"
            LIBRARY_OUTPUT_DIRECTORY "${TV_MINI}/EXE"
            RUNTIME_OUTPUT_DIRECTORY "${TV_MINI}/EXE"
        )
        add_dependencies(fixture_${source} fixture_mini_install)
        add_dependencies(fldata_tests fixture_${source})
    endforeach()

    # The computer's modules: which are aboard, the setting, the bar's table and the page of a tab that is locked.
    target_sources(fldata_tests PRIVATE tests/test_modules.cpp tests/test_modules_saves.cpp tests/test_pages_modules.cpp src/plugin/ui/tabs.cpp src/plugin/ui/locked_page.cpp)

    # What is aboard on the pages, and what is picked from one start of the game to the next.
    target_sources(fldata_tests PRIVATE tests/test_pages_hold.cpp tests/test_kept_pick.cpp src/plugin/data/kept_pick.cpp src/plugin/ui/kept_route.cpp)
    # The tabs' icons, drawn through Dear ImGui without a graphics device; gdiplus writes the sheets.
    target_sources(fldata_tests PRIVATE tests/test_tab_icons.cpp src/plugin/ui/tab_icons.cpp)
    target_link_libraries(fldata_tests PRIVATE imgui gdiplus ole32)
    target_compile_definitions(fldata_tests PRIVATE TV_TAB_ICON_SHEETS="${CMAKE_BINARY_DIR}/test-results/tab-icons")
    # A faction the game has no name for, in the index and on every page.
    target_sources(fldata_tests PRIVATE tests/test_nameless.cpp)
    # The Map's names against the picked route, point by point.
    target_sources(fldata_tests PRIVATE tests/test_map_names.cpp)
    # Pages themselves, drawn the same way: what they say, and in which colour.
    target_sources(fldata_tests PRIVATE tests/test_c3q-opus_pages.cpp tests/test_c3q-opus_words.cpp tests/test_c3q-opus_wide.cpp tests/test_c3q-fable_log_clock.cpp tests/test_c3q-fable_routes_pick.cpp tests/test_pages.cpp tests/test_pages_log.cpp tests/test_pages_world.cpp tests/test_pages_market.cpp tests/test_pages_landing.cpp
        tests/test_pages_narrow.cpp tests/test_pages_title.cpp tests/test_c3p-opus_pages.cpp tests/test_c3p-fable_pages.cpp
        src/plugin/ui/black_market_tab.cpp src/plugin/ui/log_tab.cpp src/plugin/ui/map_tab.cpp src/plugin/ui/reputation_tab.cpp src/plugin/ui/trade_routes_tab.cpp
        src/plugin/ui/ui_common.cpp src/plugin/ui/title_bar.cpp src/plugin/ui/item_search_tab.cpp src/plugin/ui/station_browser_tab.cpp)
endif()

# ---------------------------------------------------------------------------------------------
# Test host: a small program named Freelancer.exe that loads the plugin the way the game does
# (a module called rp8.dll imports Direct3DCreate8, the exe owns a DirectInput mouse), renders a
# known scene and checks what the overlay does to it. See tests/host/host.cpp.
# ---------------------------------------------------------------------------------------------
if(TRADEVIEW_BUILD_TESTS)
    set(TV_HOST "${CMAKE_BINARY_DIR}/host/$<CONFIG>")
    set(TV_STUB "${CMAKE_BINARY_DIR}/stub/$<CONFIG>")

    # The Windows SDK no longer ships d3d8.lib. This stub exists only to produce an import library;
    # it is kept out of the host folder so the real d3d8.dll is what loads at run time.
    add_library(d3d8_importstub SHARED tests/host/d3d8_stub.cpp tests/host/d3d8_stub.def)
    set_target_properties(d3d8_importstub PROPERTIES
        PREFIX "" OUTPUT_NAME "d3d8"
        RUNTIME_OUTPUT_DIRECTORY "${TV_STUB}"
        ARCHIVE_OUTPUT_DIRECTORY "${TV_STUB}"
    )

    add_library(rp8_shim SHARED tests/host/rp8_shim.cpp)
    target_include_directories(rp8_shim PRIVATE third_party/d3d8)
    target_link_libraries(rp8_shim PRIVATE d3d8_importstub)
    set_target_properties(rp8_shim PROPERTIES
        PREFIX "" OUTPUT_NAME "rp8"
        RUNTIME_OUTPUT_DIRECTORY "${TV_HOST}"
        ARCHIVE_OUTPUT_DIRECTORY "${TV_STUB}"
    )

    add_executable(tv_host tests/host/host.cpp)
    target_include_directories(tv_host PRIVATE third_party/d3d8)
    target_compile_options(tv_host PRIVATE /W4)
    target_link_libraries(tv_host PRIVATE rp8_shim dinput8 dxguid gdiplus ole32 winmm)
    set_target_properties(tv_host PROPERTIES
        OUTPUT_NAME "Freelancer"
        RUNTIME_OUTPUT_DIRECTORY "${TV_HOST}"
    )
    add_dependencies(tv_host TradeView)

    # Another program's dinput8.dll, which only the run -Mouse loader puts beside the test host.
    add_library(fake_dinput8 SHARED tests/host/fake_dinput8.cpp tests/host/fake_dinput8.def)
    set_target_properties(fake_dinput8 PROPERTIES
        PREFIX "" OUTPUT_NAME "dinput8"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/fake-dinput8/$<CONFIG>"
        ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/fake-dinput8/$<CONFIG>/lib"
    )
    add_custom_command(TARGET tv_host POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:TradeView> ${TV_HOST}/
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/dist/TradeView.ini ${TV_HOST}/
        VERBATIM
    )
endif()

# ---------------------------------------------------------------------------------------------
# The live probe (live = probe in the ini, off otherwise): src/plugin/live. Its tests load
# stand-ins for the game's server.dll and common.dll. Those are built into folders of their own,
# not next to the test host, so that only a run that asks for them (-Live) gets them.
# ---------------------------------------------------------------------------------------------
set(TV_LIVE src/plugin/live/game_api.cpp src/plugin/live/watch.cpp)
target_sources(TradeView PRIVATE ${TV_LIVE} src/plugin/live/probe.cpp)
set(TV_ECONOMY_WRITER src/plugin/live/economy_api.cpp src/plugin/live/economy_back.cpp src/plugin/live/economy_writer.cpp)
target_sources(TradeView PRIVATE ${TV_ECONOMY_WRITER} src/plugin/live/economy_run.cpp)
# The Map's button that hands the game its waypoints.
set(TV_WAYPOINTS src/plugin/live/waypoints.cpp src/plugin/live/waypoints_run.cpp)
target_sources(TradeView PRIVATE ${TV_WAYPOINTS})
# Whether the running game is a multiplayer game: the window says whose pilot it shows then.
set(TV_MULTIPLAYER src/plugin/live/multiplayer.cpp)
target_sources(TradeView PRIVATE ${TV_MULTIPLAYER})

if(TRADEVIEW_BUILD_TESTS)
    set(TV_FAKE_GAME "${CMAKE_BINARY_DIR}/fake-game/$<CONFIG>")
    set(TV_FAKE_GAME_SHORT "${CMAKE_BINARY_DIR}/fake-game-short/$<CONFIG>")

    add_library(fake_common SHARED tests/host/fake_game/common.cpp)
    set_target_properties(fake_common PROPERTIES
        PREFIX "" OUTPUT_NAME "common"
        RUNTIME_OUTPUT_DIRECTORY "${TV_FAKE_GAME}"
        ARCHIVE_OUTPUT_DIRECTORY "${TV_FAKE_GAME}/lib"
    )
    function(tv_fake_server target folder)
        add_library(${target} SHARED tests/host/fake_game/server.cpp)
        target_include_directories(${target} PRIVATE src/plugin)
        target_compile_options(${target} PRIVATE /W4)
        target_link_libraries(${target} PRIVATE fake_common)
        set_target_properties(${target} PROPERTIES
            PREFIX "" OUTPUT_NAME "server"
            RUNTIME_OUTPUT_DIRECTORY "${folder}"
            ARCHIVE_OUTPUT_DIRECTORY "${folder}/lib"
        )
        add_dependencies(fldata_tests ${target})
        add_dependencies(tv_host ${target})
    endfunction()
    target_include_directories(fake_common PRIVATE src/plugin)
    target_compile_options(fake_common PRIVATE /W4)
    # The economy's writer (economy = on): src/plugin/live/economy_*. This common.dll cannot set a price.
    add_library(fake_common_short SHARED tests/host/fake_game/common.cpp)
    target_include_directories(fake_common_short PRIVATE src/plugin)
    target_compile_options(fake_common_short PRIVATE /W4)
    target_compile_definitions(fake_common_short PRIVATE TV_WITHOUT_SETMARKETGOOD)
    set_target_properties(fake_common_short PROPERTIES
        PREFIX "" OUTPUT_NAME "common"
        RUNTIME_OUTPUT_DIRECTORY "${TV_FAKE_GAME_SHORT}"
        ARCHIVE_OUTPUT_DIRECTORY "${TV_FAKE_GAME_SHORT}/lib-common"
    )
    add_dependencies(fldata_tests fake_common_short)
    target_sources(fldata_tests PRIVATE tests/test_economy_writer.cpp ${TV_ECONOMY_WRITER})
    tv_fake_server(fake_server "${TV_FAKE_GAME}")
    tv_fake_server(fake_server_short "${TV_FAKE_GAME_SHORT}")
    target_compile_definitions(fake_server_short PRIVATE TV_WITHOUT_INSPECTCASH)

    target_sources(fldata_tests PRIVATE tests/test_live.cpp ${TV_LIVE})
    target_sources(fldata_tests PRIVATE tests/test_waypoints.cpp tests/test_pages_waypoints.cpp ${TV_WAYPOINTS})
    target_sources(fldata_tests PRIVATE tests/test_multiplayer.cpp ${TV_MULTIPLAYER})
    # From the saves to the game's prices and the page that tells of them.
    target_sources(fldata_tests PRIVATE tests/test_economy_joined.cpp tests/test_prices_in_force.cpp src/plugin/data/prices_in_force.cpp src/plugin/live/economy_run.cpp src/plugin/live/probe.cpp)
    target_compile_definitions(fldata_tests PRIVATE
        TV_FAKE_GAME="${TV_FAKE_GAME}"
        TV_FAKE_GAME_SHORT="${TV_FAKE_GAME_SHORT}"
    )

    # The host makes the ids the stand-ins hand out, and looks at the plugin's import table.
    target_sources(tv_host PRIVATE src/fldata/flhash.cpp src/plugin/hooks/iat.cpp)
    target_include_directories(tv_host PRIVATE src src/plugin)
endif()
