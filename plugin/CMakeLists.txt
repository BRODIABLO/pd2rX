# PD2 Resurrected's D2RLoader plugins (ADR 0004): one project, d2rAI-toolkit's plugin_common static library plus our
# engine facts (common/pd2_engine.h) in each plugin DLL. Target: D2RLoader 1.4.2 (its D2R 3.4 image), PluginSDK pinned below.
#
# Build:  powershell -ExecutionPolicy Bypass -File build.ps1   (the toolkit's plugin-template build.ps1, see there)
# Output: build/Release/core-rules.dll, core-events.dll and core-ui.dll -> tools/install.ps1 copies them to <game>/d2rloader/plugins/.
cmake_minimum_required(VERSION 3.29)
project(pd2_resurrected_plugins LANGUAGES C CXX RC)

if(MSVC AND DEFINED ENV{PD2R_MSVC_MP})
	if(NOT "$ENV{PD2R_MSVC_MP}" MATCHES "^[1-4]$")
		message(FATAL_ERROR "PD2R_MSVC_MP must be between 1 and 4")
	endif()
	# Apply before declaring targets so the plugins, native checks and SQLite all inherit the compiler limit.
	add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/MP$ENV{PD2R_MSVC_MP}>)
endif()

if(MSVC AND MSVC_VERSION GREATER_EQUAL 1950)
	# pd2rX: Visual Studio 2026 (seen with 19.52) miscompiles at /O2: a 16-byte member cleared with `= {}` after a struct
	# copy still reads as its old value. guest_progress_check fails without this. Try it without on a newer compiler.
	add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/d2SSAOptimizer->)
endif()

function(core_options target)
	if(MSVC)
		target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /EHsc /utf-8>)
		set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")  # static CRT: no VC++ runtime
	endif()
endfunction()

# Shared code: d2rAI-toolkit's plugin_common (log, off switch, crash and image guards, d2r::api, shared RVAs), plus
# our own engine facts in common/pd2_engine.h. The toolkit comes from its finder (docs/toolkit-finder.md there):
# D2R_TOOLKIT, else a walk up from here (so worktrees find it), checked against ../toolkit.version. plugin_common
# also adds the PluginSDK, from the folder pinned below.
if(D2R_TOOLKIT)  # -DD2R_TOOLKIT=<checkout> works as the environment variable does
	set(ENV{D2R_TOOLKIT} "${D2R_TOOLKIT}")
endif()
if(DEFINED ENV{D2R_TOOLKIT})
	list(APPEND CMAKE_MODULE_PATH "$ENV{D2R_TOOLKIT}/cmake")
else()
	set(_d "${CMAKE_CURRENT_SOURCE_DIR}")
	while(NOT EXISTS "${_d}/d2rAI-toolkit/cmake/FindD2rToolkit.cmake")
		get_filename_component(_p "${_d}" DIRECTORY)
		if(_p STREQUAL _d)
			message(FATAL_ERROR "d2rAI-toolkit not found beside any parent folder: set D2R_TOOLKIT")
		endif()
		set(_d "${_p}")
	endwhile()
	list(APPEND CMAKE_MODULE_PATH "${_d}/d2rAI-toolkit/cmake")
endif()
# build.ps1 passes the template's variables; this project sets each plugin's own id, version and mod in modkit_add_plugin
set(_modkit_template_vars "${MODKIT_PLUGIN_NAME}${MODKIT_MOD_NAME}${MODKIT_SOUND_ROWS}${MODKIT_TOOLKIT_DIR}")
find_package(D2rToolkit REQUIRED)  # sets D2R_TOOLKIT_DIR; a toolkit.version mismatch is a warning (fatal when D2R_TOOLKIT_STRICT=1)
# pd2rX pins its own PluginSDK (v0.6.0, plugin ABI 5): the toolkit at toolkit.version still carries 0.4.0
# (BRODIABLO/Diablo#1400). plugin_common adds the SDK from this folder instead of its own copy. SOURCE_SUBDIR names no
# CMakeLists.txt, so MakeAvailable only downloads. Drop this block when the pinned toolkit carries 0.6.0 or later.
include(FetchContent)
FetchContent_Declare(pluginsdk
    URL https://codeload.github.com/D2RLoader/PluginSDK/zip/9345b9508b2448189fc41c97d7c31cbce07a0311
    URL_HASH SHA256=7ac64d407a6fc4985baee93660615b514846e786b744026c7a4882451364a469
    SOURCE_SUBDIR download-only)
FetchContent_MakeAvailable(pluginsdk)
set(PLUGIN_COMMON_SDK_DIR "${pluginsdk_SOURCE_DIR}" CACHE PATH "D2RLoader PluginSDK directory" FORCE)
add_subdirectory("${D2R_TOOLKIT_DIR}/shared/plugin-common" plugin-common)
message(STATUS "plugin_common from ${D2R_TOOLKIT_DIR}")
include(ModkitPlugin)  # modkit_add_plugin(): one plugin DLL per call, linked to plugin_common, /W4, static CRT

include(buffhud/plugin.cmake)

add_library(core_common INTERFACE)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(_grid_script "${CMAKE_CURRENT_SOURCE_DIR}/../tools/guest_item_grid.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_grid_script}"
    ../files/data/global/excel/armor.txt ../files/data/global/excel/weapons.txt ../files/data/global/excel/misc.txt)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${_grid_script}"
    OUTPUT_VARIABLE _grid_cases COMMAND_ERROR_IS_FATAL ANY)
file(CONFIGURE OUTPUT guest_item_grid.inc CONTENT "${_grid_cases}" @ONLY)
target_include_directories(core_common INTERFACE common)
target_link_libraries(core_common INTERFACE plugin_common)

# SQLite is part of core-rules.dll. Only a build needs the pinned source archive.
# Read the same MPQ format used in the #3124 trial. Link statically so packed installs need no extra DLL.
set(STORM_UNICODE ON)
set(STORM_SKIP_INSTALL ON)
set(STORM_USE_BUNDLED_LIBRARIES ON)
FetchContent_Declare(stormlib
    URL https://codeload.github.com/ladislav-zezula/StormLib/zip/44ebfbfc109d76e2a85bbd5d8b0c949df7e65c6f
    URL_HASH SHA256=f41099372958a149134751090047105d75020f5c0ad0003505151b4b5d6c2fac)
FetchContent_MakeAvailable(stormlib)
if(MSVC)
    set_property(TARGET storm PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    file(TO_NATIVE_PATH "${stormlib_SOURCE_DIR}" _storm_root)
    target_compile_options(storm PRIVATE /Brepro "/d1trimfile:${_storm_root}")
endif()
add_library(mod_resources STATIC common/mod_resources.cpp)
target_compile_features(mod_resources PRIVATE cxx_std_20)
target_compile_definitions(mod_resources PRIVATE UNICODE _UNICODE)
target_link_libraries(mod_resources PRIVATE plugin_common StormLib::storm)
core_options(mod_resources)
target_link_libraries(core_common INTERFACE mod_resources)

# Ed25519 verification of signed player presentations (#3540) and account grants (#3602): Monocypher 4.0.2's release
# archive (audited, BSD-2/CC0).
FetchContent_Declare(monocypher
    URL https://github.com/LoupVaillant/Monocypher/releases/download/4.0.2/monocypher-4.0.2.tar.gz
    URL_HASH SHA256=38d07179738c0c90677dba3ceb7a7b8496bcfea758ba1a53e803fed30ae0879c)
FetchContent_MakeAvailable(monocypher)
add_library(monocypher STATIC "${monocypher_SOURCE_DIR}/src/monocypher.c" "${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c")
target_include_directories(monocypher PUBLIC "${monocypher_SOURCE_DIR}/src" "${monocypher_SOURCE_DIR}/src/optional")
# account_grant.h includes it wherever ownership is read; only core-rules verifies, so only it links the library.
target_include_directories(core_common INTERFACE "${monocypher_SOURCE_DIR}/src" "${monocypher_SOURCE_DIR}/src/optional")
if(MSVC)
    set_property(TARGET monocypher PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    file(TO_NATIVE_PATH "${monocypher_SOURCE_DIR}" _mono_root)
    target_compile_options(monocypher PRIVATE /Brepro "/d1trimfile:${_mono_root}")
endif()

# Presentation trust (#3540). Release builds trust only the live keys pinned in cosmetics/presentation.h. A disposable
# test build may pin test public keys: -DPD2R_TEST_PRESENTATION_KEYS="<id>=<key>;..." (id: 1-32 of [A-Za-z0-9_-], key:
# 32 bytes, unpadded base64url). Anything else stops configuration. That DLL carries a mark plugin_repro_check refuses.
set(PD2R_TEST_PRESENTATION_KEYS "" CACHE STRING "Test-only presentation public keys; such a build never ships")
set(PD2R_PRESENTATION_TRUST "// No test presentation keys: release trust (cosmetics/presentation.h).\n")
if(PD2R_TEST_PRESENTATION_KEYS)
    set(_keys "")
    foreach(_pair IN LISTS PD2R_TEST_PRESENTATION_KEYS)
        if(NOT _pair MATCHES "^([A-Za-z0-9_-]+)=([A-Za-z0-9_-]+)$")
            message(FATAL_ERROR "PD2R_TEST_PRESENTATION_KEYS: '${_pair}' is not <id>=<key>")
        endif()
        string(LENGTH "${CMAKE_MATCH_1}" _id_size)
        string(LENGTH "${CMAKE_MATCH_2}" _key_size)
        if(_id_size GREATER 32 OR NOT _key_size EQUAL 43)
            message(FATAL_ERROR "PD2R_TEST_PRESENTATION_KEYS: '${_pair}' needs an id of 1-32 characters and a 43-character key")
        endif()
        string(APPEND _keys "{\"${CMAKE_MATCH_1}\", \"${CMAKE_MATCH_2}\"}, ")
    endforeach()
    message(WARNING "core-rules trusts TEST presentation keys: this build must not ship")
    set(PD2R_PRESENTATION_TRUST "#define PD2R_PRESENTATION_TEST_TRUST 1\n#define PD2R_PRESENTATION_TEST_KEYS ${_keys}\n")
endif()
file(CONFIGURE OUTPUT presentation_trust.h CONTENT "#pragma once\n${PD2R_PRESENTATION_TRUST}")

FetchContent_Declare(sqlite
    URL https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip
    URL_HASH SHA256=0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9)
FetchContent_MakeAvailable(sqlite)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS common/player_identity.sql common/lan_progress.sql common/character_time.sql common/account_stats.sql)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/common/player_identity.sql" PLAYER_IDENTITY_SQL)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/common/lan_progress.sql" LAN_PROGRESS_SQL)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/common/character_time.sql" CHARACTER_TIME_SQL)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/common/account_stats.sql" ACCOUNT_STATS_SQL)
configure_file(common/player_identity_sql.h.in player_identity_sql.h @ONLY)
add_library(player_store STATIC common/player_store.cpp "${sqlite_SOURCE_DIR}/sqlite3.c")
target_include_directories(player_store PUBLIC common "${monocypher_SOURCE_DIR}/src" "${monocypher_SOURCE_DIR}/src/optional" PRIVATE "${sqlite_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(player_store PUBLIC cxx_std_20)
target_compile_definitions(player_store PRIVATE SQLITE_OMIT_LOAD_EXTENSION SQLITE_DQS=0)
core_options(player_store)
if(MSVC)
    # Match the toolkit's reproducible object flags for both the C amalgamation and its C++ wrapper.
    target_compile_options(player_store PRIVATE /Brepro)
    foreach(_root "${CMAKE_CURRENT_SOURCE_DIR}" "${sqlite_SOURCE_DIR}")
        file(TO_NATIVE_PATH "${_root}" _root)
        target_compile_options(player_store PRIVATE "/d1trimfile:${_root}")
    endforeach()
endif()

# Bump with every release: Shared plugins must match between host and client.
set(CORE_RULES_VERSION "0.11.0")
modkit_add_plugin(core-rules VERSION "${CORE_RULES_VERSION}" SOURCES
	"${D2R_TOOLKIT_DIR}/plugin-template/src/skill_router.cpp"  # the toolkit's router: slot 190 dispatches this mod's skill routes
	core-events/arena_spots.cpp  # Royal Fire's ring centre reads the arena's centre spot (#962)
	core-rules/plugin.rc  # ABI manifest resource: D2RLoader rejects a plugin DLL without it
)
# The per-encounter placement data (#947), one file per encounter: built into every plugin that reads placements.h.
# Every skill/<rule>.cpp registers itself (skill/registry.h): no list to edit (#2060). Sources go straight into the DLL, so no object file is dropped.
file(GLOB CORE_RULE_SOURCES CONFIGURE_DEPENDS core-rules/skill/*.cpp)
target_sources(plugin_core_rules PRIVATE ${CORE_RULE_SOURCES})
file(GLOB CORE_PLACEMENT_SOURCES CONFIGURE_DEPENDS placements/*.cpp)
target_sources(plugin_core_rules PRIVATE ${CORE_PLACEMENT_SOURCES})
target_include_directories(plugin_core_rules PRIVATE "${D2R_TOOLKIT_DIR}/plugin-template/src")
file(GLOB PD2R_CORE_RULES_OWN CONFIGURE_DEPENDS core-rules/*.cpp core-rules/alpha/*.cpp core-rules/cosmetics/*.cpp core-rules/guest_progress/*.cpp core-rules/item/*.cpp core-rules/missile/*.cpp)
target_sources(plugin_core_rules PRIVATE ${PD2R_CORE_RULES_OWN})
# pd2rX (BRODIABLO/Diablo#1416): the rows sdk_functions.cpp binds, read from the mod's own tables.
set(_function_excel "${CMAKE_CURRENT_SOURCE_DIR}/../files/data/global/excel")
set(_function_rows "${CMAKE_CURRENT_BINARY_DIR}/function-rows/function_rows.inc")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/function-rows")
add_custom_command(OUTPUT "${_function_rows}"
	COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/core-rules/sdk_functions/function_rows.py" "${_function_excel}" "${_function_rows}"
	DEPENDS core-rules/sdk_functions/function_rows.py "${_function_excel}/skills.txt" "${_function_excel}/missiles.txt" "${_function_excel}/objects.txt" VERBATIM)
add_custom_target(pd2rx_function_rows DEPENDS "${_function_rows}")  # one build of the list for every target that reads it
file(GLOB SDK_FUNCTION_SOURCES CONFIGURE_DEPENDS core-rules/sdk_functions/*.cpp)
target_sources(plugin_core_rules PRIVATE ${SDK_FUNCTION_SOURCES} "${_function_rows}")
add_dependencies(plugin_core_rules pd2rx_function_rows)
target_include_directories(plugin_core_rules PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/function-rows")
target_link_libraries(plugin_core_rules PRIVATE core_common player_store monocypher bcrypt ncrypt iphlpapi ws2_32 advapi32)
target_include_directories(plugin_core_rules PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

set(CORE_EVENTS_VERSION "0.11.0")
modkit_add_plugin(core-events VERSION "${CORE_EVENTS_VERSION}" SOURCES
	core-events/plugin.rc
	core-rules/sdk_functions/monster_ai.cpp  # pd2rX: monster AI on D2RLoader 1.4.2 (BRODIABLO/Diablo#1417)
	core-rules/sdk_functions/object_functions.cpp  # pd2rX: object functions on D2RLoader 1.4.2 (BRODIABLO/Diablo#1433)
)
add_dependencies(plugin_core_events pd2rx_function_rows)
target_include_directories(plugin_core_events PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/function-rows")
# Feature folders (maps/, ubers/, generic/) register their parts from there (#943): new files there need no edit here.
file(GLOB CORE_EVENTS_FOLDER_SOURCES CONFIGURE_DEPENDS core-events/maps/*.cpp core-events/ubers/*.cpp core-events/generic/*.cpp)
target_sources(plugin_core_events PRIVATE ${CORE_EVENTS_FOLDER_SOURCES})
target_sources(plugin_core_events PRIVATE ${CORE_PLACEMENT_SOURCES})
target_include_directories(plugin_core_events PRIVATE core-events)
file(GLOB PD2R_CORE_EVENTS_OWN CONFIGURE_DEPENDS core-events/*.cpp)
target_sources(plugin_core_events PRIVATE ${PD2R_CORE_EVENTS_OWN})
target_link_libraries(plugin_core_events PRIVATE core_common)

# Client-only: not Shared, so its version need not match between host and client.
set(CORE_UI_VERSION "0.11.0")
modkit_add_plugin(core-ui VERSION "${CORE_UI_VERSION}" SOURCES
	core-ui/plugin.rc
)
file(GLOB PD2R_CORE_UI_OWN CONFIGURE_DEPENDS core-ui/*.cpp core-ui/binds/*.cpp core-ui/stash_affinity_parts/*.cpp core-ui/item_notes/*.cpp core-ui/ground_tags/*.cpp core-ui/cube_moves/*.cpp core-ui/shadow_inspect_parts/*.cpp core-ui/weapon_set/*.cpp core-ui/whisper/*.cpp)
target_sources(plugin_core_ui PRIVATE ${PD2R_CORE_UI_OWN})
file(GLOB PD2R_CORE_UI_STAT_BUTTONS CONFIGURE_DEPENDS core-ui/stat_buttons/*.cpp)
target_sources(plugin_core_ui PRIVATE ${PD2R_CORE_UI_STAT_BUTTONS})
file(GLOB PD2R_CORE_UI_BULK CONFIGURE_DEPENDS core-ui/bulk_skill_points_parts/*.cpp)
target_sources(plugin_core_ui PRIVATE ${PD2R_CORE_UI_BULK})
file(GLOB PD2R_CORE_UI_WEAPON_SWAP CONFIGURE_DEPENDS core-ui/weapon_swap_queue_parts/*.cpp)
target_sources(plugin_core_ui PRIVATE ${PD2R_CORE_UI_WEAPON_SWAP})
file(GLOB PD2RX_CORE_UI_WIKI CONFIGURE_DEPENDS core-ui/wiki/*.cpp)
target_sources(plugin_core_ui PRIVATE ${PD2RX_CORE_UI_WIKI})
target_link_libraries(plugin_core_ui PRIVATE core_common xinput)
target_compile_definitions(plugin_core_ui PRIVATE PD2RX_COMPENDIUM_MAP_UI=1)

# The settings host Pyre-Flies' companions look for (#2237): SDK only, client-only. Its id is the provider id they acquire.
set(SETTINGS_HOST_VERSION "0.11.0")
modkit_add_plugin(aa-settings-host VERSION "${SETTINGS_HOST_VERSION}" SOURCES
	settings-host/plugin.cpp
	settings-host/plugin.rc
)
target_link_libraries(plugin_aa_settings_host PRIVATE core_common)

# pd2rX: Ragdoll Launch (plugin id ruffneckk-ragdoll-launch), client-only. It hooks 4Spartah's d2r-ragdoll.dll 1.1.0,
# which pd2rX bundles (pd2rx/companions/d2r-ragdoll/), and stays off without it. Its PluginInfo sets the id and version; keep them here too.
# Its own version, inline: not a set(<NAME>_VERSION) line, which tools/prepare_release.py bumps with the core plugins.
modkit_add_plugin(d2rl-ruffneckk-ragdoll-launch VERSION "0.4.1" SOURCES
	ragdoll-launch/plugin.cpp
	ragdoll-launch/plugin.rc
)
target_compile_features(plugin_d2rl_ruffneckk_ragdoll_launch PRIVATE cxx_std_20)
target_compile_definitions(plugin_d2rl_ruffneckk_ragdoll_launch PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(plugin_d2rl_ruffneckk_ragdoll_launch PRIVATE plugin_common)  # sigscan::Find for the d2r-ragdoll.dll sites

# pd2rX: Merc Belt (plugin id ruffneckk-merc-belt): the mercenary's potion belt. PluginSDK services only. Its own version,
# inline, like Ragdoll Launch's. MERC_BELT_TEST builds let `mercbelt <n>` set the mercenary's life to n percent.
option(MERC_BELT_TEST "Merc Belt with its test command" OFF)
modkit_add_plugin(d2rl-ruffneckk-merc-belt VERSION "0.1.2" SOURCES
	merc-belt/plugin.cpp
	merc-belt/plugin.rc
)
target_compile_features(plugin_d2rl_ruffneckk_merc_belt PRIVATE cxx_std_20)
target_compile_definitions(plugin_d2rl_ruffneckk_merc_belt PRIVATE _CRT_SECURE_NO_WARNINGS $<$<BOOL:${MERC_BELT_TEST}>:MERC_BELT_TEST>)
target_link_libraries(plugin_d2rl_ruffneckk_merc_belt PRIVATE plugin_common)

# pd2rX: Ruff Loot Filter (plugin id loot-filter), built from PyreFly's Pyre Loot Filter. It ships
# in place of PD2R's prebuilt filter, under that same file name (BRODIABLO/Diablo#1932).
modkit_add_plugin(loot-filter VERSION "0.1.0" SOURCES
	ruff-loot-filter/plugin.cpp
	ruff-loot-filter/plugin.rc
)
target_include_directories(plugin_loot_filter PRIVATE common)
target_compile_features(plugin_loot_filter PRIVATE cxx_std_20)
target_compile_definitions(plugin_loot_filter PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)

# pd2rX: A Darker Atmosphere (plugin id horror-night), latedozer's MIT plugin built from source with pd2rX's night storms
# (BRODIABLO/Diablo#1386). It reads the game's own sounds through CascLib, vendored in horror-night/third_party (the CI
# toolkit clone fetches only PluginSDK), built static here.
# Its own version, inline, like Ragdoll Launch's.
set(_casc "${CMAKE_CURRENT_SOURCE_DIR}/horror-night/third_party/CascLib/src")
add_library(horror_night_casc STATIC
	${_casc}/CascDecompress.cpp ${_casc}/CascDecrypt.cpp ${_casc}/CascDumpData.cpp ${_casc}/CascFiles.cpp ${_casc}/CascFindFile.cpp
	${_casc}/CascIndexFiles.cpp ${_casc}/CascOpenFile.cpp ${_casc}/CascOpenStorage.cpp ${_casc}/CascReadFile.cpp
	${_casc}/CascRootFile_Diablo3.cpp ${_casc}/CascRootFile_Install.cpp ${_casc}/CascRootFile_MNDX.cpp ${_casc}/CascRootFile_OW.cpp
	${_casc}/CascRootFile_TVFS.cpp ${_casc}/CascRootFile_Text.cpp ${_casc}/CascRootFile_WoW.cpp
	${_casc}/common/Common.cpp ${_casc}/common/Csv.cpp ${_casc}/common/Directory.cpp ${_casc}/common/FileStream.cpp
	${_casc}/common/FileTree.cpp ${_casc}/common/ListFile.cpp ${_casc}/common/Mime.cpp ${_casc}/common/RootHandler.cpp
	${_casc}/common/Sockets.cpp ${_casc}/hashes/md5.cpp ${_casc}/hashes/sha1.cpp
	${_casc}/overwatch/aes.cpp ${_casc}/overwatch/apm.cpp ${_casc}/overwatch/cmf.cpp
	${_casc}/jenkins/lookup3.c ${_casc}/zlib/adler32.c ${_casc}/zlib/crc32.c ${_casc}/zlib/inffast.c ${_casc}/zlib/inflate.c
	${_casc}/zlib/inftrees.c ${_casc}/zlib/zutil.c)
target_compile_definitions(horror_night_casc PUBLIC CASCLIB_NO_AUTO_LINK_LIBRARY CASCLIB_NODEBUG UNICODE _UNICODE CASCLIB_UNICODE
	PRIVATE __CASCLIB_SELF__ _CRT_SECURE_NO_WARNINGS)
target_include_directories(horror_night_casc PUBLIC "${_casc}")
set_property(TARGET horror_night_casc PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
target_compile_options(horror_night_casc PRIVATE /w)
modkit_add_plugin(d2rl-horror-night VERSION "1.6.1" SOURCES
	horror-night/horror_night.cpp
	horror-night/game_sounds.cpp
	horror-night/horror-night.rc
)
target_compile_features(plugin_d2rl_horror_night PRIVATE cxx_std_20)
target_compile_definitions(plugin_d2rl_horror_night PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_include_directories(plugin_d2rl_horror_night PRIVATE horror-night)
target_link_libraries(plugin_d2rl_horror_night PRIVATE horror_night_casc winmm ws2_32 shell32 ole32 uuid advapi32 user32)

# Native checks: every tests/<name>_check.cpp is a host executable (not shipped, not in `all`). A check that needs an
# extra production source names it in PD2R_CHECK_EXTRA_<name>.
set(PD2R_CHECK_EXTRA_altar_page_check core-events/altar_page.cpp)
# The shared pickup wrapper with both of its rules (BRODIABLO/Diablo#2188).
set(PD2R_CHECK_EXTRA_heirloom_carry_check core-events/generic/heirloom_carry.cpp core-events/generic/pickup_block.cpp
	core-events/ubers/beacon_drop.cpp)
set(PD2R_CHECK_EXTRA_invader_owner_check core-events/quantity_drops.cpp)
set(PD2R_CHECK_EXTRA_fortify_death_check core-events/maps/native_stats.cpp core-events/maps/native_area.cpp
	core-events/quantity_drops.cpp core-events/tc_roll.cpp)
set(PD2R_CHECK_EXTRA_uber_scaling_check placements/rathma.cpp placements/lucion.cpp)
set(PD2R_CHECK_EXTRA_stack_split_network_check core-rules/item/stack_split_network.cpp)
set(PD2R_CHECK_EXTRA_presentation_flow_check core-rules/cosmetics/presentation_link.cpp)
set(PD2R_CHECK_EXTRA_guest_record_check core-rules/sdk_functions/guest_record.cpp)
set(PD2R_CHECK_EXTRA_account_grant_check core-rules/cosmetics/device_key.cpp)
set(PD2R_CHECK_EXTRA_hosted_guests_check core-rules/cosmetics/presentation_link.cpp)
file(GLOB PD2R_CHECK_SOURCES CONFIGURE_DEPENDS tests/*_check.cpp)
foreach(_source IN LISTS PD2R_CHECK_SOURCES)
	get_filename_component(_check "${_source}" NAME_WLE)
	add_executable(${_check} EXCLUDE_FROM_ALL "${_source}" ${PD2R_CHECK_EXTRA_${_check}})
	target_include_directories(${_check} PRIVATE common core-rules core-rules/skill core-events core-ui "${D2R_TOOLKIT_DIR}/plugin-template/src" "${CMAKE_CURRENT_BINARY_DIR}")
	target_link_libraries(${_check} PRIVATE core_common)
	target_compile_features(${_check} PRIVATE cxx_std_20)
	core_options(${_check})
endforeach()
# The item notes against the committed tables (BRODIABLO/Diablo#1536).
target_compile_definitions(item_notes_tables_check PRIVATE PD2RX_EXCEL_DIR="${_function_excel}")
target_compile_definitions(item_notes_totals_check PRIVATE PD2RX_EXCEL_DIR="${_function_excel}")  # BRODIABLO/Diablo#1540
target_compile_definitions(item_notes_highlights_check PRIVATE PD2RX_EXCEL_DIR="${_function_excel}")  # BRODIABLO/Diablo#1629
target_compile_definitions(ground_tags_check PRIVATE PD2RX_EXCEL_DIR="${_function_excel}")  # BRODIABLO/Diablo#1539
target_compile_definitions(map_notes_wiring_check PRIVATE PD2RX_EXCEL_DIR="${_function_excel}")  # BRODIABLO/Diablo#1538
target_compile_definitions(heirloom_carry_check PRIVATE PD2RX_EXCEL_DIR="${_function_excel}")  # BRODIABLO/Diablo#2188
target_include_directories(plugin_core_ui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_include_directories(guest_receipt_check PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
# The one check that needs SQLite links the store library instead of a source.
target_include_directories(player_store_check PRIVATE "${sqlite_SOURCE_DIR}")
target_link_libraries(player_store_check PRIVATE player_store)
target_link_libraries(save_file_check PRIVATE player_store bcrypt)
target_link_libraries(hosted_guests_check PRIVATE monocypher bcrypt)
target_link_libraries(presentation_check PRIVATE monocypher)
target_link_libraries(account_grant_check PRIVATE monocypher bcrypt ncrypt)
target_link_libraries(presentation_flow_check PRIVATE monocypher)
target_link_libraries(played_time_check PRIVATE bcrypt)
target_link_libraries(hosted_games_check PRIVATE bcrypt)
target_link_libraries(lan_identity_check PRIVATE monocypher bcrypt iphlpapi ws2_32 advapi32)
target_compile_definitions(mod_resources_check PRIVATE UNICODE _UNICODE)
target_link_libraries(mod_resources_check PRIVATE StormLib::storm)
add_dependencies(object_functions_check pd2rx_function_rows)
target_include_directories(object_functions_check PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/function-rows")
add_dependencies(sdk_functions_check pd2rx_function_rows)
target_include_directories(sdk_functions_check PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/function-rows")
target_include_directories(ragdoll_launch_check PRIVATE ragdoll-launch)
target_include_directories(merc_belt_check PRIVATE merc-belt)
foreach(_check IN ITEMS loot_rules_check loot_match_check loot_effects_check loot_exit_check)
	target_include_directories(${_check} PRIVATE ruff-loot-filter)
	target_compile_definitions(${_check} PRIVATE PD2RX_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/.." WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
endforeach()
# Loads the built DLL and ends its process as the game does.
target_compile_definitions(loot_exit_check PRIVATE LOOT_FILTER_DLL="$<TARGET_FILE:plugin_loot_filter>")
add_dependencies(loot_exit_check plugin_loot_filter)
target_compile_definitions(merc_belt_check PRIVATE PD2RX_EXCEL_DIR="${_function_excel}" _CRT_SECURE_NO_WARNINGS)
target_compile_definitions(merc_belt_click_check PRIVATE _CRT_SECURE_NO_WARNINGS)
# Under build.ps1 -Tests, each native check source must have a matching CTest target.
if(MODKIT_BUILD_TESTS)
	enable_testing()
	file(GLOB _check_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*_check.cpp")
	if(NOT _check_sources)
		message(FATAL_ERROR "No native check sources found in plugin/tests")
	endif()
	foreach(_source IN LISTS _check_sources)
		get_filename_component(_check "${_source}" NAME_WLE)
		if(NOT TARGET "${_check}")
			message(FATAL_ERROR "Missing CMake target ${_check} for plugin/tests/${_check}.cpp")
		endif()
		set_property(TARGET "${_check}" PROPERTY EXCLUDE_FROM_ALL OFF)
		add_test(NAME "${_check}" COMMAND "${_check}")
	endforeach()
	# The shipped DLLs rebuild byte for byte (#2537): linked /Brepro, no checkout or toolkit path inside.
	add_test(NAME plugin_repro_check COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/../tools/check_plugin_repro.py"
		--root "${CMAKE_CURRENT_SOURCE_DIR}/.." --root "${D2R_TOOLKIT_DIR}"
		$<TARGET_FILE:plugin_core_rules> $<TARGET_FILE:plugin_core_events> $<TARGET_FILE:plugin_core_ui> $<TARGET_FILE:plugin_aa_settings_host> $<TARGET_FILE:d2rl-buffhud>
		$<TARGET_FILE:plugin_d2rl_ruffneckk_ragdoll_launch> $<TARGET_FILE:plugin_d2rl_horror_night> $<TARGET_FILE:plugin_d2rl_ruffneckk_merc_belt> $<TARGET_FILE:plugin_loot_filter>)
	# Every signature entry an install can reach is in its plugin's entry_uses.inc, so a missing one turns it off (#1080).
	add_test(NAME entry_uses_check COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/../tools/entry_uses.py" --check
		--build "${CMAKE_CURRENT_BINARY_DIR}" --api "${D2R_TOOLKIT_DIR}/shared/plugin-common/src/d2r.h")
endif()
