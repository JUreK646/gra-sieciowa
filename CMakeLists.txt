# Budowanie wersji na Windows (clang-cl + biblioteki MSVC). Na Linuksie używaj Makefile.
#   cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -T ClangCL
#   cmake --build build-win --config Release
cmake_minimum_required(VERSION 3.21)
project(Operator C CXX)
if(NOT WIN32)
  message(FATAL_ERROR "Na Linuksie: make -j4")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")   # bez osobnych bibliotek DLL do instalowania

set(TP engine/third_party)
file(GLOB_RECURSE GAME CONFIGURE_DEPENDS engine/src/*.cpp)
set(GLFW context init input monitor platform vulkan window egl_context osmesa_context null_init null_monitor null_window null_joystick
         win32_module win32_time win32_thread win32_init win32_joystick win32_monitor win32_window wgl_context)
list(TRANSFORM GLFW PREPEND ${TP}/glfw-3.4/src/)
list(TRANSFORM GLFW APPEND .c)

add_library(glfw_static STATIC ${GLFW} ${TP}/glad/src/gl.c)
target_include_directories(glfw_static PUBLIC ${TP}/glfw-3.4/include ${TP}/glad/include)
target_compile_definitions(glfw_static PRIVATE _GLFW_WIN32 UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)

add_executable(Operator WIN32 ${GAME} windows/operator.rc windows/operator.manifest)
target_include_directories(Operator PRIVATE engine/src ${TP}/glm ${TP}/stb ${TP}/nanosvg ${TP}/json ${TP}/miniaudio)
target_compile_definitions(Operator PRIVATE NOMINMAX _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS timegm=_mkgmtime)
target_compile_options(Operator PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8 /EHsc /W0 /bigobj>)
target_link_libraries(Operator PRIVATE glfw_static gdi32 user32 shell32 ole32 winmm)
target_link_options(Operator PRIVATE /ENTRY:mainCRTStartup /STACK:8388608 /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT)
