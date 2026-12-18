cmake_minimum_required(VERSION 3.28)
project(PirateHatPreview LANGUAGES C CXX)
include(../cmake/Architecture.cmake)
include(FetchContent)

set(BUILD_SHARED_LIBS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
foreach(dep ZLIB BZIP2 PNG HARFBUZZ BROTLI)
  set(FT_DISABLE_${dep} ON CACHE BOOL "" FORCE)
endforeach()

function(preview_dependency name repo tag sha)
  set(url "https://codeload.github.com/${repo}/tar.gz/refs/tags/${tag}")
  set(archive "${CMAKE_CURRENT_SOURCE_DIR}/../build/rml-download/${tag}.tar.gz")
  if(EXISTS "${archive}")
    set(url "${archive}")
  endif()
  FetchContent_Declare(${name} URL "${url}" URL_HASH "SHA256=${sha}" EXCLUDE_FROM_ALL)
endfunction()

preview_dependency(freetype freetype/freetype VER-2-14-1
  44BD69D1F0750603410CFD4F26F1C5523C5A3A087A2DFA8639B757DC7C6677BE)
preview_dependency(rmlui mikke89/RmlUi 6.3
  D977298BB6147610E5984D5DB85DDF284020D655A8713913F6982074F1DBDEDE)
FetchContent_MakeAvailable(freetype)
add_library(Freetype::Freetype ALIAS freetype)
set(CMAKE_DISABLE_FIND_PACKAGE_Freetype ON)
FetchContent_MakeAvailable(rmlui)

set(backend "${rmlui_SOURCE_DIR}/Backends")
add_executable(PirateHatPreview WIN32 ../src/preview/main.cpp
  ../src/preview/panel.cpp ../src/platform/wave_pcm.cpp
  "${backend}/RmlUi_Platform_Win32.cpp"
  "${backend}/RmlUi_Renderer_DX11.cpp"
  "${backend}/RmlUi_Backend_Win32_DX11.cpp")
target_compile_features(PirateHatPreview PRIVATE cxx_std_23)
target_compile_options(PirateHatPreview PRIVATE /utf-8 /EHsc)
target_include_directories(PirateHatPreview PRIVATE ../include "${backend}")
target_compile_definitions(PirateHatPreview PRIVATE PREVIEW_ROOT="${PROJECT_ROOT}")
target_link_libraries(PirateHatPreview PRIVATE RmlUi::Core d3d11 dxgi d3dcompiler imm32 winmm shell32)
phi_check_target(PirateHatPreview RmlUi::Core d3d11 dxgi d3dcompiler imm32 winmm shell32)

enable_testing()
add_executable(preview_tests ../tests/render/preview_tests.cpp
  ../src/preview/panel.cpp ../src/platform/wave_pcm.cpp)
target_compile_features(preview_tests PRIVATE cxx_std_23)
target_include_directories(preview_tests PRIVATE ../include "${backend}")
target_compile_options(preview_tests PRIVATE /utf-8 /EHsc)
target_link_libraries(preview_tests PRIVATE RmlUi::Core winmm shell32)
set(fixture "${CMAKE_CURRENT_BINARY_DIR}/fixture")
file(MAKE_DIRECTORY "${fixture}/preview" "${fixture}/build/preview")
add_test(NAME preview_interaction COMMAND preview_tests "${CMAKE_CURRENT_SOURCE_DIR}")
set_tests_properties(preview_interaction PROPERTIES WORKING_DIRECTORY "${fixture}")
