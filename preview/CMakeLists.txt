cmake_minimum_required(VERSION 3.28)
project(PirateHatPreview LANGUAGES C CXX)
include(../cmake/Architecture.cmake)
include(FetchContent)

set(BUILD_SHARED_LIBS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(../cmake/RmlUi.cmake)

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
