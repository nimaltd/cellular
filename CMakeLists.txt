cmake_minimum_required(VERSION 3.16)

# For a CMake project that does not use libnima. In your CMakeLists.txt:
#
#   add_subdirectory(osal)
#   add_subdirectory(at-command)
#   add_subdirectory(cellular)
#   target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::cell)
#
# INTERFACE on purpose, the same kind of target libnima writes: the sources are
# compiled as part of your own target, so they find main.h and the HAL with your
# include paths and defines. The host tests are a project of their own, in test/.

add_library(cell_lib INTERFACE)
add_library(nimaltd::cell ALIAS cell_lib)

# All of them, whatever cell_config.h says: a part that is off there is an empty file.
target_sources(cell_lib INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_sms.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_call.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_tcp.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_http.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_ftp.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_mqtt.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_file.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_audio.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_bt.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_bt_common.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_bt_file.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_bt_music.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_bt_phone.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_ble.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_sim800.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_sim7600.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cell_quectel.c)
target_include_directories(cell_lib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(cell_lib INTERFACE c_std_11)

# The commands go through atc, and the waits and the mutex through osal. Add them to
# the build as well, with add_subdirectory(at-command) and add_subdirectory(osal), before or
# after this one.
target_link_libraries(cell_lib INTERFACE nimaltd::atc nimaltd::osal)
