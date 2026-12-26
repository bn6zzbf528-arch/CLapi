cmake_minimum_required(VERSION 3.20)

# macOS: ein Build laeuft auf Intel UND Apple Silicon.
set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")

project(CLapi VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra)

include(FetchContent)
FetchContent_Declare(clap GIT_REPOSITORY https://github.com/free-audio/clap.git GIT_TAG 1.2.11)
FetchContent_MakeAvailable(clap)

# --- Kern: Partitur und Spieler, ohne DAW testbar ------------------------------
add_library(clapi_core STATIC src/core/score.cc src/core/player.cc)
target_include_directories(clapi_core PUBLIC src)

# --- Oberflaeche als Zeichenfeld ------------------------------------------------
set(UI_CC ${CMAKE_CURRENT_BINARY_DIR}/ui_html.cc)
add_custom_command(OUTPUT ${UI_CC}
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/ui/index.html -DOUT=${UI_CC} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS ui/index.html cmake/embed.cmake VERBATIM)

# --- Das Plugin -----------------------------------------------------------------
add_library(clapi MODULE src/plugin/plugin.cc ${UI_CC})
target_link_libraries(clapi PRIVATE clapi_core clap)
target_compile_definitions(clapi PRIVATE CLAPI_VERSION="${PROJECT_VERSION}")
if(APPLE)
  enable_language(OBJCXX)
  set(CMAKE_OBJCXX_STANDARD 17)
  target_sources(clapi PRIVATE src/gui/gui_mac.mm)
  set_source_files_properties(src/gui/gui_mac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc;-std=c++17")
  target_link_libraries(clapi PRIVATE "-framework Cocoa" "-framework WebKit")
  set_target_properties(clapi PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION clap OUTPUT_NAME CLapi
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.bn6zzbf528-arch.clapi
    MACOSX_BUNDLE_BUNDLE_NAME CLapi
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in)
  set(PLUGIN_PATH $<TARGET_BUNDLE_DIR:clapi>)
else()
  target_sources(clapi PRIVATE src/gui/gui_none.cc)
  set_target_properties(clapi PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME CLapi)
  target_link_options(clapi PRIVATE -Wl,--no-undefined)
  set(PLUGIN_PATH $<TARGET_FILE:clapi>)
endif()

# --- Tests ------------------------------------------------------------------------
enable_testing()
add_executable(core_test tests/core_test.cc)
target_link_libraries(core_test PRIVATE clapi_core)
target_compile_definitions(core_test PRIVATE CLAPI_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
add_test(NAME kern COMMAND core_test)

add_executable(host_test tests/host_test.cc)
target_link_libraries(host_test PRIVATE clap ${CMAKE_DL_LIBS})
target_compile_definitions(host_test PRIVATE CLAPI_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
add_dependencies(host_test clapi)
add_test(NAME plugin COMMAND host_test ${PLUGIN_PATH})

if(APPLE)
  target_link_libraries(host_test PRIVATE "-framework CoreFoundation")
  add_executable(gui_test tests/gui_test.mm)
  set_source_files_properties(tests/gui_test.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc;-std=c++17")
  target_link_libraries(gui_test PRIVATE clap "-framework Cocoa" "-framework WebKit")
  add_dependencies(gui_test clapi)
  add_test(NAME fenster COMMAND gui_test ${PLUGIN_PATH} ${CMAKE_CURRENT_BINARY_DIR}/fenster.png)
  set_tests_properties(fenster PROPERTIES TIMEOUT 180)
endif()
