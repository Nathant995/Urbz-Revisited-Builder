cmake_minimum_required(VERSION 3.22)
project(UrbzX64 LANGUAGES CXX)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "WindowsStore" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Use Build.ps1 for the WindowsStore x64 target")
endif()
option(ENABLE_DLSS "Request desktop-only NVIDIA DLSS integration (not available in this UWP target)" OFF)
if(ENABLE_DLSS)
  message(FATAL_ERROR "DLSS is not supported by this shared WindowsStore/Xbox target; a desktop renderer integration is required")
endif()
set(GEN .local/Generated/x86_func_mapping.cpp)
foreach(i RANGE 0 63)
  list(APPEND GEN .local/Generated/x86_recomp.${i}.cpp)
endforeach()
file(GLOB_RECURSE SDK_SOURCES CONFIGURE_DEPENDS Source/*.cpp)
list(APPEND SDK_SOURCES Port/game_info.cpp .local/Title/game/hooks.cpp .local/Title/game/hud_state.cpp .local/Title/game/cheats.cpp .local/Title/common/hud_draw.cpp)
file(GLOB IMGUI CONFIGURE_DEPENDS Vendor/imgui/*.cpp)
# Direct objects preserve host overrides and the registration-only kernel units.
add_executable(XboxHost WIN32 ${GEN} ${SDK_SOURCES} ${IMGUI}
  Vendor/imgui/backends/imgui_impl_dx12.cpp)
target_compile_features(XboxHost PRIVATE cxx_std_20)
target_include_directories(XboxHost PRIVATE Source .local/Generated .local/Title Vendor Vendor/imgui)
target_compile_definitions(XboxHost PRIVATE XBE_UWP=1 NOMINMAX WIN32_LEAN_AND_MEAN
  IMGUI_DISABLE_WIN32_FUNCTIONS IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS
  IMGUI_DISABLE_WIN32_DEFAULT_CLIPBOARD_FUNCTIONS IMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS
  _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE _USE_MATH_DEFINES)
option(M6_LTCG "Enable experimental whole-program optimization" OFF)
if(MSVC)
  target_compile_options(XboxHost PRIVATE $<$<CONFIG:Release>:/O2>)
  if(M6_LTCG)
    target_compile_options(XboxHost PRIVATE $<$<CONFIG:Release>:/GL>)
    target_link_options(XboxHost PRIVATE $<$<CONFIG:Release>:/LTCG>)
  endif()
  target_compile_options(XboxHost PRIVATE /bigobj /utf-8 /Zc:__cplusplus /EHsc /Zc:preprocessor /MP4)
  set_source_files_properties(${GEN} PROPERTIES COMPILE_OPTIONS "/wd4102;/wd4101;/wd4309;/wd4244;/wd4127")
  target_link_options(XboxHost PRIVATE /APPCONTAINER /SUBSYSTEM:WINDOWS /STACK:67108864 /INCREMENTAL:NO /OPT:REF /OPT:ICF)
endif()
target_link_libraries(XboxHost PRIVATE windowsapp xinput dxgi dxguid d3d12 d3dcompiler xaudio2 ws2_32)
set_target_properties(XboxHost PROPERTIES
    VS_GLOBAL_AppxPackage false VS_GLOBAL_AppxPackageSigningEnabled false
    VS_GLOBAL_GenerateAppxPackageOnBuild false VS_WINRT_COMPONENT FALSE
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release")
