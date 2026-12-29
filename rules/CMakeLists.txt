cmake_minimum_required(VERSION 3.20)
set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")
project(Rules VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra)
find_package(Threads REQUIRED)

include(FetchContent)
FetchContent_Declare(clap GIT_REPOSITORY https://github.com/free-audio/clap.git GIT_TAG 1.2.11)
FetchContent_MakeAvailable(clap)

# --- Kern, Leitung und Oberflaeche: ohne DAW und ohne Fenster testbar ---
add_library(rules_core STATIC src/core/pattern.cc src/core/document.cc src/link/link.cc src/ui/surface.cc)
target_include_directories(rules_core PUBLIC src)
target_link_libraries(rules_core PUBLIC Threads::Threads)

# --- Das Plugin ---
add_library(rules MODULE src/plugin/plugin.cc)
target_link_libraries(rules PRIVATE rules_core clap)
target_compile_definitions(rules PRIVATE RULES_VERSION="${PROJECT_VERSION}")
if(APPLE)
  enable_language(OBJCXX)
  set(CMAKE_OBJCXX_STANDARD 17)
  target_sources(rules PRIVATE src/ui/window_mac.mm)
  set_source_files_properties(src/ui/window_mac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc;-std=c++17")
  target_link_libraries(rules PRIVATE "-framework Cocoa" "-framework CoreText" "-framework QuartzCore")
  set_target_properties(rules PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION clap OUTPUT_NAME Rules
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.bn6zzbf528-arch.rules
    MACOSX_BUNDLE_BUNDLE_NAME Rules
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in)
  set(PLUGIN_PATH $<TARGET_BUNDLE_DIR:rules>)
else()
  target_sources(rules PRIVATE src/ui/window_none.cc)
  set_target_properties(rules PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME Rules)
  target_link_options(rules PRIVATE -Wl,--no-undefined)
  set(PLUGIN_PATH $<TARGET_FILE:rules>)
endif()

# --- Tests ---
enable_testing()
add_executable(core_test tests/core_test.cc)
target_link_libraries(core_test PRIVATE rules_core)
add_test(NAME kern COMMAND core_test)

add_executable(surface_test tests/surface_test.cc)
target_link_libraries(surface_test PRIVATE rules_core)
add_test(NAME oberflaeche COMMAND surface_test ${CMAKE_CURRENT_BINARY_DIR})

add_executable(host_test tests/host_test.cc)
target_link_libraries(host_test PRIVATE clap ${CMAKE_DL_LIBS})
add_dependencies(host_test rules)
add_test(NAME plugin COMMAND host_test ${PLUGIN_PATH})

add_executable(probe tests/probe.cc)               # fuer tests/verbund_test.py
target_link_libraries(probe PRIVATE rules_core)

if(APPLE)
  target_link_libraries(host_test PRIVATE "-framework CoreFoundation")
  add_executable(window_test tests/window_test.mm)  # fuer tests/fenster_test.py
  set_source_files_properties(tests/window_test.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc;-std=c++17")
  target_link_libraries(window_test PRIVATE clap "-framework Cocoa")
  add_dependencies(window_test rules)
endif()
