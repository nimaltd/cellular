# The host tests, a CMake project of their own: python test/run_tests.py builds
# and runs them. The CMakeLists.txt at the top of the repository is the one for
# your application, and has nothing of the tests.
cmake_minimum_required(VERSION 3.16)
project(cell_tests LANGUAGES C)
enable_testing()

# The tests play hours of a module's life, which takes three times as long without -O2.
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# The commands go through the real atc: the one beside this repository, or else
# the one on GitHub.
set(ATC ${CMAKE_CURRENT_SOURCE_DIR}/../../at-command)
if(NOT EXISTS ${ATC}/src/atc.c)
    include(FetchContent)
    FetchContent_Declare(atc GIT_REPOSITORY https://github.com/nimaltd/at-command GIT_TAG main
        GIT_SHALLOW TRUE SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(atc)
    set(ATC ${atc_SOURCE_DIR})
endif()

# Unity is vendored in test/unity. It is third party code, so it is built as its
# own target and is deliberately left out of this project's -Werror.
add_library(unity STATIC unity/unity.c)
target_include_directories(unity PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/unity)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(CELL_WARNINGS -Wall -Wextra -Wpedantic -Werror -Wundef -Wformat -Wformat-security)
endif()

file(GLOB CELL_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../src/*.c)
file(GLOB CELL_TESTS ${CMAKE_CURRENT_SOURCE_DIR}/*.c)

# The stub main.h stands in for your project's, and the osal in fake/ for the real one,
# which has its own tests. fake_module.c has the UART, the clock, and a module of each
# family with its SIM card, its files and the servers it talks to.
function(cell_suite name)
    add_executable(test_${name} ${CELL_TESTS} ${CELL_SOURCES} ${ATC}/src/atc.c)
    target_include_directories(test_${name} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}/stub
        ${CMAKE_CURRENT_SOURCE_DIR}/fake
        ${ATC}/src)
    target_compile_features(test_${name} PRIVATE c_std_11)
    target_compile_definitions(test_${name} PRIVATE ${ARGN})
    target_compile_options(test_${name} PRIVATE ${CELL_WARNINGS})
    target_link_libraries(test_${name} PRIVATE unity)
    add_test(NAME ${name} COMMAND test_${name})

    # A fault that never lets a loop end fails here, not hangs.
    set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

# The first line is the guard of cell_config.h, so that file is skipped and the settings
# are those of the build. CELL_USE_UDP and all of Bluetooth are left out where nothing is on,
# as they are in a cell_config.h from before there were any.
function(cell_suite_with name module power auto rtos use memory mqtt_size)
    cell_suite(${name}
        CELL_CONFIG_H
        CELL_MODULE=CELL_MODULE_${module}
        CELL_UART=huart2
        CELL_MEMORY_SIZE=${memory}
        CELL_POWER=CELL_POWER_${power}
        CELL_POWER_PORT=CELL_PWR_GPIO_Port
        CELL_POWER_PIN=CELL_PWR_Pin
        CELL_POWER_LEVEL=GPIO_PIN_SET
        CELL_AUTO_ON=${auto}
        CELL_USE_SMS=${use}
        CELL_USE_CALL=${use}
        CELL_USE_TCP=${use}
        $<${use}:CELL_USE_UDP=1>
        CELL_USE_HTTP=${use}
        CELL_USE_FTP=${use}
        CELL_USE_MQTT=${use}
        CELL_USE_FILE=${use}
        CELL_USE_AUDIO=${use}
        $<${use}:CELL_USE_BT=1>
        $<${use}:CELL_USE_BT_PHONE=1>
        $<${use}:CELL_USE_BT_MUSIC=1>
        $<${use}:CELL_USE_BT_FILE=1>
        $<${use}:CELL_USE_BLE=1>
        CELL_SMS_SIZE=512U
        CELL_MQTT_SIZE=${mqtt_size}
        OSAL_RTOS=OSAL_RTOS_${rtos}
        ${ARGN})
endfunction()

# The settings users get first.
cell_suite(shipped)

# The least memory that is allowed has to hold up too, so half of these have it.
foreach(module SIM800 SIM7600 A7670 QUECTEL)
    string(TOLOWER ${module} name)
    cell_suite_with(${name}_key ${module} KEY 1 NONE 1 1280U 512U)
    cell_suite_with(${name}_switch ${module} SWITCH 0 CMSIS_V2 1 CELL_MEMORY_MIN 512U)
    cell_suite_with(${name}_bare ${module} SELF 1 NONE 0 CELL_MEMORY_MIN 512U)
endforeach()

# The least room, where an MQTT message comes in many pieces.
cell_suite_with(small_mqtt QUECTEL SELF 0 NONE 1 1280U 64U)

# The longest values and many of them, which are the longest commands too.
foreach(module A7670 QUECTEL)
    string(TOLOWER ${module} name)
    cell_suite_with(${name}_long ${module} SELF 1 NONE 1 1280U 512U
        CELL_BLE_VALUE=244U CELL_BLE_COUNT=20U CELL_BLE_SIZE=600U)
endforeach()
