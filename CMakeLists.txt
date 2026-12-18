cmake_minimum_required(VERSION 3.28)
project(PirateHatHUD VERSION 1.2.12 LANGUAGES C CXX RC)

include(cmake/Architecture.cmake)
add_custom_target(architecture-check ALL
  COMMAND ${CMAKE_COMMAND} -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Architecture.cmake"
  VERBATIM)

set(CLANG_FORMAT "" CACHE FILEPATH "Path to clang-format 22.1.8")
add_custom_target(format
  COMMAND ${CMAKE_COMMAND} "-DCLANG_FORMAT=${CLANG_FORMAT}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Format.cmake"
  VERBATIM)
add_custom_target(format-check
  COMMAND ${CMAKE_COMMAND} "-DCLANG_FORMAT=${CLANG_FORMAT}" -DCHECK=ON
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Format.cmake"
  VERBATIM)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "PirateHatHUD requires Windows x64")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Identify production source content without exposing checkout paths or user data.
file(GLOB_RECURSE PHI_BUILD_INPUTS CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/assets/*"
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/*.cmake")
list(FILTER PHI_BUILD_INPUTS EXCLUDE REGEX "/(src|include)/preview/")
list(APPEND PHI_BUILD_INPUTS "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/editor.inc.in")
list(APPEND PHI_BUILD_INPUTS "${CMAKE_CURRENT_SOURCE_DIR}/preview/editor.rml"
  "${CMAKE_CURRENT_SOURCE_DIR}/preview/theme.rcss" "${CMAKE_CURRENT_SOURCE_DIR}/preview/looks.rcss")
list(SORT PHI_BUILD_INPUTS)
set(PHI_BUILD_HASHES "")
foreach(input IN LISTS PHI_BUILD_INPUTS)
  file(SHA256 "${input}" input_hash)
  string(APPEND PHI_BUILD_HASHES "${input_hash}")
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PHI_BUILD_INPUTS})
string(SHA256 PHI_BUILD_ID "${PHI_BUILD_HASHES}")
string(SUBSTRING "${PHI_BUILD_ID}" 0 16 PHI_BUILD_ID)
set(PHI_ICON_RESOURCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png")
set(PHI_SOUND_RESOURCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/assets/treasure.wav")
configure_file(assets/icon.rc.in "${CMAKE_CURRENT_BINARY_DIR}/generated/icon.rc" @ONLY)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/generated/icon.rc"
  PROPERTIES OBJECT_DEPENDS "${PHI_ICON_RESOURCE_PATH};${PHI_SOUND_RESOURCE_PATH}")
configure_file(cmake/modinfo.json.in "${CMAKE_CURRENT_BINARY_DIR}/generated/modinfo.json" @ONLY)
include(FetchContent)
set(SAFETYHOOK_FETCH_ZYDIS ON CACHE BOOL "Fetch Zydis" FORCE)
FetchContent_Declare(safetyhook GIT_REPOSITORY https://github.com/cursey/safetyhook.git
  GIT_TAG f44cc070a8340f2f26649553c49533475417304d)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.92.9b)
FetchContent_MakeAvailable(safetyhook imgui)
include(cmake/RmlUi.cmake)
get_target_property(PHI_ZYDIS_SOURCE_DIR Zydis SOURCE_DIR)

add_library(imgui_static STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_dx12.cpp)
target_include_directories(imgui_static PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
# This flag changes ImGuiIO and backend structure layouts for consumers too.
target_compile_definitions(imgui_static PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)

add_library(game_observers STATIC src/game/treasure/observer.cpp src/game/treasure/memory.cpp src/game/minimap/observer.cpp
  src/game/menu/observer.cpp src/game/shared/ui_poll.cpp src/game/shared/ui_memory.cpp src/game/minimap/memory.cpp src/game/menu/memory.cpp
  src/game/audio/observer.cpp src/game/audio/memory.cpp src/game/audio/scan.cpp
  src/game/range/modifier.cpp src/game/range/memory.cpp src/game/range/scan.cpp
  src/game/shared/memory_reader.cpp src/game/shared/address.cpp src/game/treasure/scan.cpp src/game/menu/scan.cpp src/game/shared/ui_root_scan.cpp src/pattern_scan.cpp)
target_include_directories(game_observers PUBLIC include)
target_compile_definitions(game_observers PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_compile_options(game_observers PRIVATE /W4 /EHsc)
target_link_libraries(game_observers PRIVATE safetyhook)

add_library(treasure_indicator STATIC src/features/treasure_indicator.cpp src/features/treasure_sound.cpp)
target_include_directories(treasure_indicator PUBLIC include)
target_compile_options(treasure_indicator PRIVATE /W4 /EHsc)

# Embed only the editor. The preview scenes and toolbar are never loaded by the ASI.
file(READ preview/editor.rml markup)
file(READ preview/theme.rcss base_style)
file(READ preview/looks.rcss looks)
# Exclude alternate preview layouts. The DX12 adapter handles the glass backdrop
# directly and does not provide RmlUi's optional offscreen shadow layers.
string(FIND "${looks}" "/* A. Atlas */" first_layout)
string(FIND "${looks}" "/* Original editor." accents)
if(first_layout LESS 0 OR accents LESS first_layout)
  message(FATAL_ERROR "Missing editor styles")
endif()
string(SUBSTRING "${looks}" 0 ${first_layout} shared_style)
string(SUBSTRING "${looks}" ${accents} -1 accents_style)
string(REGEX REPLACE "(box-shadow|backdrop-filter):[^;]*;" "" looks "${shared_style}${accents_style}")
string(REGEX REPLACE "box-shadow:[^;]*;" "" base_style "${base_style}")
string(FIND "${markup}" "<div id=\"panel\">" panel_start)
if(panel_start LESS 0)
  message(FATAL_ERROR "Missing settings panel")
endif()
string(SUBSTRING "${markup}" ${panel_start} -1 panel)
configure_file(cmake/editor.inc.in generated/editor.inc @ONLY)
add_library(rml_editor STATIC src/render/rml_editor.cpp src/render/rml_backend.cpp)
target_compile_definitions(rml_editor PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(rml_editor PRIVATE include "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_options(rml_editor PRIVATE /utf-8 /EHsc /W4)
target_link_libraries(rml_editor PRIVATE RmlUi::Core imgui_static d3d12 d3dcompiler)
phi_check_target(rml_editor RmlUi::Core imgui_static d3d12 d3dcompiler)

add_library(PirateHatHUD SHARED "${CMAKE_CURRENT_BINARY_DIR}/generated/icon.rc"
  src/main.cpp src/app.cpp src/app/diagnostics.cpp src/app/ui_schedule_trial.cpp src/overlay.cpp
  src/render/dxgi_hooks.cpp src/render/dxgi_probe.cpp src/render/dxgi_swapchains.cpp
  src/render/dxgi_diagnostics.cpp src/render/dx12_renderer.cpp src/render/dx12_frames.cpp
  src/render/dx12_texture.cpp src/render/dx12_hdr.cpp src/render/hdr_bytecode.cpp
  src/render/image.cpp src/render/hud_draw.cpp src/render/editor.cpp src/render/editor_panel.cpp
  src/render/editor_input.cpp src/render/font_texture.cpp
  src/platform/config.cpp src/platform/editor_config.cpp src/platform/hotkeys.cpp src/platform/hotkey_binding.cpp
  src/platform/logger.cpp src/platform/sound.cpp src/platform/wave_pcm.cpp)
target_include_directories(PirateHatHUD PRIVATE include)
target_compile_definitions(PirateHatHUD PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE
  PHI_VERSION="${PROJECT_VERSION}")
target_compile_options(PirateHatHUD PRIVATE /W4 /EHsc /utf-8)
target_link_libraries(PirateHatHUD PRIVATE game_observers treasure_indicator safetyhook
  rml_editor imgui_static d3d12 dxgi d3dcompiler ole32 windowscodecs winmm version shell32 comctl32)
set_target_properties(PirateHatHUD PROPERTIES PREFIX "" SUFFIX ".asi")

add_custom_command(TARGET PirateHatHUD POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:PirateHatHUD>" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/PirateHatHUD.asi"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/config.ini" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/PirateHatHUD.ini"
  COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/PirateHatHUD_treasure.wav"
  COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/config.ini" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/icon.png"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_BINARY_DIR}/generated/modinfo.json" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/modinfo.json"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/LICENSE"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/THIRD_PARTY_NOTICES.md"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${safetyhook_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/LICENSE-SafetyHook.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${imgui_SOURCE_DIR}/LICENSE.txt" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/LICENSE-DearImGui.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${rmlui_SOURCE_DIR}/LICENSE.txt" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/LICENSE-RmlUi.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${freetype_SOURCE_DIR}/docs/FTL.TXT" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/LICENSE-FreeType.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PHI_ZYDIS_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:PirateHatHUD>/PirateHatHUD/LICENSE-Zydis.txt")

install(TARGETS PirateHatHUD RUNTIME DESTINATION PirateHatHUD COMPONENT Mod
  LIBRARY DESTINATION PirateHatHUD COMPONENT Mod)
install(FILES config.ini DESTINATION PirateHatHUD RENAME PirateHatHUD.ini COMPONENT Mod)
install(FILES LICENSE THIRD_PARTY_NOTICES.md "${CMAKE_CURRENT_BINARY_DIR}/generated/modinfo.json"
  DESTINATION PirateHatHUD COMPONENT Mod)
install(FILES "${safetyhook_SOURCE_DIR}/LICENSE" DESTINATION PirateHatHUD
  RENAME LICENSE-SafetyHook.txt COMPONENT Mod)
install(FILES "${imgui_SOURCE_DIR}/LICENSE.txt" DESTINATION PirateHatHUD
  RENAME LICENSE-DearImGui.txt COMPONENT Mod)
install(FILES "${PHI_ZYDIS_SOURCE_DIR}/LICENSE" DESTINATION PirateHatHUD
  RENAME LICENSE-Zydis.txt COMPONENT Mod)
install(FILES "${rmlui_SOURCE_DIR}/LICENSE.txt" DESTINATION PirateHatHUD RENAME LICENSE-RmlUi.txt COMPONENT Mod)
install(FILES "${freetype_SOURCE_DIR}/docs/FTL.TXT" DESTINATION PirateHatHUD RENAME LICENSE-FreeType.txt COMPONENT Mod)
set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "PirateHatHUD-${PROJECT_VERSION}")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_SOURCE_DIR}/dist")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};PirateHatHUD;Mod;/")
include(CPack)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

foreach(target IN ITEMS PirateHatHUD app_tests)
  if(TARGET ${target})
    target_compile_definitions(${target} PRIVATE
      PHI_BUILD_ID="${PHI_BUILD_ID}" PHI_BUILD_CONFIG="$<CONFIG>")
  endif()
endforeach()

phi_check_target(game_observers safetyhook)
phi_check_target(treasure_indicator)
phi_check_target(PirateHatHUD game_observers treasure_indicator safetyhook
  rml_editor imgui_static d3d12 dxgi d3dcompiler ole32 windowscodecs winmm version shell32 comctl32)
