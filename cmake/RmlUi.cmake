include(FetchContent)
set(BUILD_SHARED_LIBS OFF)
foreach(dep ZLIB BZIP2 PNG HARFBUZZ BROTLI)
  set(FT_DISABLE_${dep} ON CACHE BOOL "" FORCE)
endforeach()

function(phi_ui_dependency name repo tag sha)
  set(url "https://codeload.github.com/${repo}/tar.gz/refs/tags/${tag}")
  set(archive "${CMAKE_CURRENT_LIST_DIR}/../build/rml-download/${tag}.tar.gz")
  if(EXISTS "${archive}")
    set(url "${archive}")
  endif()
  FetchContent_Declare(${name} URL "${url}" URL_HASH "SHA256=${sha}" EXCLUDE_FROM_ALL)
endfunction()

phi_ui_dependency(freetype freetype/freetype VER-2-14-1
  44BD69D1F0750603410CFD4F26F1C5523C5A3A087A2DFA8639B757DC7C6677BE)
phi_ui_dependency(rmlui mikke89/RmlUi 6.3
  D977298BB6147610E5984D5DB85DDF284020D655A8713913F6982074F1DBDEDE)
FetchContent_MakeAvailable(freetype)
add_library(Freetype::Freetype ALIAS freetype)
set(CMAKE_DISABLE_FIND_PACKAGE_Freetype ON)
FetchContent_MakeAvailable(rmlui)
