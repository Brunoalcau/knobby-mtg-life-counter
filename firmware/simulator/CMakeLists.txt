# Arrudeia Studio (desktop simulator) and the platform tests.
# Uses the same component files as the board, including their dependencies.
cmake_minimum_required(VERSION 3.22)
project(arrudeia_studio C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(SANITIZE "Detect memory errors and leaks" ON)
if(SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

set(FIRMWARE "${CMAKE_CURRENT_LIST_DIR}/..")

# Same LVGL version as firmware/main/idf_component.yml.
include(FetchContent)
FetchContent_Declare(lvgl
    GIT_REPOSITORY https://github.com/lvgl/lvgl.git
    GIT_TAG v9.6.1
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR no-cmake)
FetchContent_MakeAvailable(lvgl)
file(GLOB_RECURSE LVGL_SRCS "${lvgl_SOURCE_DIR}/src/*.c")
add_library(lvgl STATIC ${LVGL_SRCS})
target_include_directories(lvgl PUBLIC "${lvgl_SOURCE_DIR}" "${FIRMWARE}")
target_compile_definitions(lvgl PUBLIC LV_CONF_INCLUDE_SIMPLE LV_LVGL_H_INCLUDE_SIMPLE)

# Desktop version of the ESP-IDF function, so each component has one
# CMakeLists.txt and a missing dependency fails here too.
function(idf_component_register)
    cmake_parse_arguments(ARG "" "" "SRCS;INCLUDE_DIRS;REQUIRES;PRIV_REQUIRES" ${ARGN})
    get_filename_component(name "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
    if(ARG_SRCS)
        add_library(${name} STATIC ${ARG_SRCS})
        target_include_directories(${name} PUBLIC ${ARG_INCLUDE_DIRS})
        target_link_libraries(${name} PUBLIC ${ARG_REQUIRES} PRIVATE ${ARG_PRIV_REQUIRES})
        target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
    else()
        add_library(${name} INTERFACE)
        target_include_directories(${name} INTERFACE ${ARG_INCLUDE_DIRS})
    endif()
endfunction()

foreach(component hal core navigation ui sdk shell)
    add_subdirectory("${FIRMWARE}/components/arrudeia_${component}" "arrudeia_${component}")
endforeach()
add_subdirectory("${FIRMWARE}/apps/air" air)
add_subdirectory("${FIRMWARE}/apps/clock" clock)
add_subdirectory("${FIRMWARE}/apps/demo" demo)
add_subdirectory("${FIRMWARE}/apps/dice" dice)
add_subdirectory("${FIRMWARE}/apps/life" life)
add_subdirectory("${FIRMWARE}/apps/media" media)

# The desktop "board".
add_library(sim_board OBJECT sim_board.c sim_wifi.c sim_http.c sim_devices.c sim_update.c sim_room.c)
target_link_libraries(sim_board PUBLIC lvgl arrudeia_hal)

add_executable(platform_tests "${FIRMWARE}/tests/platform_tests.c")
target_link_libraries(platform_tests PRIVATE sim_board arrudeia_shell air clock demo dice life media)
target_include_directories(platform_tests PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
enable_testing()
add_test(NAME platform COMMAND platform_tests)

add_executable(room_tests "${FIRMWARE}/tests/room_tests.c")
target_link_libraries(room_tests PRIVATE sim_board arrudeia_ui)
target_include_directories(room_tests PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
add_test(NAME room COMMAND room_tests)

find_package(SDL2 QUIET)
if(SDL2_FOUND)
    add_executable(arrudeia_studio studio.c "${FIRMWARE}/main/apps.c")
    target_include_directories(arrudeia_studio PRIVATE "${FIRMWARE}/main")
    target_link_libraries(arrudeia_studio PRIVATE sim_board arrudeia_shell air clock demo dice life media SDL2::SDL2)
else()
    message(STATUS "SDL2 not found: building the tests only")
endif()
