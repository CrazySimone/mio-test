cmake_minimum_required(VERSION 3.20)

# Runtime statico (/MT): la DLL non richiede il VC++ Redistributable. Deve stare PRIMA di project().
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(ResolumeCountdown VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(BUILD_TESTS "Compila i test della logica del countdown" ON)
set(FFGL_GIT_TAG "master" CACHE STRING "Tag/commit di https://github.com/resolume/ffgl da usare (fissare un commit per build riproducibili)")

# ---- test della logica (portabili: Windows / Linux / macOS) ----------------------------------------
if(BUILD_TESTS)
  enable_testing()
  add_executable(core_tests tests/test_core.cpp)
  add_test(NAME core_tests COMMAND core_tests)
endif()

# ---- plugin FFGL (solo Windows x64) ---------------------------------------------------------------
if(WIN32)
  include(FetchContent)
  FetchContent_Declare(ffgl
    GIT_REPOSITORY https://github.com/resolume/ffgl.git
    GIT_TAG        ${FFGL_GIT_TAG})
  # Il CMakeLists dell'SDK non compila gli esempi quando e' incluso da un altro progetto.
  FetchContent_MakeAvailable(ffgl)

  find_package(GLEW REQUIRED)

  add_library(CountdownTimer SHARED
    src/CountdownPlugin.cpp
    src/TextRasterizerWin.cpp
    src/TextRasterizerWin.h
    src/CountdownCore.h
    src/FontName.h)
  target_include_directories(CountdownTimer PRIVATE src)
  target_compile_definitions(CountdownTimer PRIVATE GLEW_STATIC NOMINMAX WIN32_LEAN_AND_MEAN)
  target_compile_options(CountdownTimer PRIVATE /utf-8 /W3)
  target_link_libraries(CountdownTimer PRIVATE ffgl::sdk GLEW::GLEW opengl32 gdi32 user32)
  set_target_properties(CountdownTimer PROPERTIES PREFIX "" OUTPUT_NAME "CountdownTimer")
else()
  message(STATUS "Il plugin usa GDI per il testo: viene compilato solo su Windows. Qui si compilano solo i test.")
endif()
