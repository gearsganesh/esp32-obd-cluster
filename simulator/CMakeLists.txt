cmake_minimum_required(VERSION 3.16)
project(cluster_sim C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# LVGL: use a local checkout with -DLVGL_DIR=/path/to/lvgl, otherwise fetch it.
set(LVGL_VERSION v9.4.0)
if(NOT LVGL_DIR)
  include(FetchContent)
  FetchContent_Declare(lvgl GIT_REPOSITORY https://github.com/lvgl/lvgl.git GIT_TAG ${LVGL_VERSION} GIT_SHALLOW TRUE)
  FetchContent_GetProperties(lvgl)
  if(NOT lvgl_POPULATED)
    FetchContent_Populate(lvgl)
  endif()
  set(LVGL_DIR ${lvgl_SOURCE_DIR})
endif()

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)
find_package(ZLIB REQUIRED)

file(GLOB_RECURSE LVGL_SOURCES ${LVGL_DIR}/src/*.c ${LVGL_DIR}/src/*.cpp)
add_library(lvgl STATIC ${LVGL_SOURCES})
target_include_directories(lvgl PUBLIC ${LVGL_DIR} ${ROOT}/include ${SDL2_INCLUDE_DIRS})
target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE CLUSTER_SIMULATOR)

file(GLOB APP_SOURCES
  ${ROOT}/src/core/*.cpp
  ${ROOT}/src/obd/obd.cpp ${ROOT}/src/obd/obd_parse.cpp ${ROOT}/src/obd/emulator.cpp
  ${ROOT}/src/ui/*.cpp ${ROOT}/src/ui/fonts/*.c)

add_executable(cluster_sim main.cpp platform_pc.cpp ${APP_SOURCES})
target_include_directories(cluster_sim PRIVATE ${ROOT}/src)
target_compile_options(cluster_sim PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wno-unused-parameter>)
target_link_libraries(cluster_sim lvgl ${SDL2_LIBRARIES} ZLIB::ZLIB pthread m)

# Host unit tests for the ELM327 parser and the OBD pipeline.
add_executable(obd_tests ${ROOT}/test/test_obd.cpp platform_pc.cpp
  ${ROOT}/src/obd/obd_parse.cpp ${ROOT}/src/obd/obd.cpp ${ROOT}/src/obd/emulator.cpp
  ${ROOT}/src/core/channels.cpp ${ROOT}/src/core/settings.cpp ${ROOT}/src/core/units.cpp)
target_include_directories(obd_tests PRIVATE ${ROOT}/src)
target_link_libraries(obd_tests pthread m)
enable_testing()
add_test(NAME obd_tests COMMAND obd_tests)
