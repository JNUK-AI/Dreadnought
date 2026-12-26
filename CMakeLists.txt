cmake_minimum_required(VERSION 3.24)
project(dreadnought LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

enable_testing()
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
find_package(GTest REQUIRED)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 QUIET IMPORTED_TARGET sdl2-compat)
    if(NOT SDL2_FOUND)
        pkg_check_modules(SDL2 QUIET IMPORTED_TARGET sdl2)
    endif()
endif()

add_library(dreadnought INTERFACE)
target_include_directories(dreadnought INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")

add_executable(dreadnought_phase001_tests tests/host/TestPhase001Foundation.cpp)
target_link_libraries(dreadnought_phase001_tests PRIVATE dreadnought GTest::gtest GTest::gtest_main)
target_compile_options(dreadnought_phase001_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME unit_phase001_foundation COMMAND dreadnought_phase001_tests)

add_executable(dreadnought_phase002_tests tests/host/TestPhase002Isolation.cpp)
target_link_libraries(dreadnought_phase002_tests PRIVATE dreadnought GTest::gtest GTest::gtest_main)
target_compile_options(dreadnought_phase002_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME unit_phase002_isolation COMMAND dreadnought_phase002_tests)

add_executable(dreadnought_phase003_tests tests/host/TestPhase003Transport.cpp)
target_link_libraries(dreadnought_phase003_tests PRIVATE dreadnought GTest::gtest GTest::gtest_main)
target_compile_options(dreadnought_phase003_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME unit_phase003_transport COMMAND dreadnought_phase003_tests)

add_executable(dreadnought_phase004_tests tests/host/TestPhase004Colour.cpp)
target_link_libraries(dreadnought_phase004_tests PRIVATE dreadnought GTest::gtest GTest::gtest_main)
target_compile_options(dreadnought_phase004_tests PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)
add_test(NAME unit_phase004_colour COMMAND dreadnought_phase004_tests)

add_executable(dreadnought_phase005_tests tests/host/TestPhase005Compositor.cpp)
target_link_libraries(dreadnought_phase005_tests PRIVATE dreadnought GTest::gtest GTest::gtest_main)
target_compile_options(dreadnought_phase005_tests PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)
add_test(NAME unit_phase005_compositor COMMAND dreadnought_phase005_tests)

add_executable(dreadnought_phase006_tests tests/host/TestPhase006Wm.cpp)
target_link_libraries(dreadnought_phase006_tests PRIVATE dreadnought GTest::gtest GTest::gtest_main)
target_compile_options(dreadnought_phase006_tests PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)
add_test(NAME unit_phase006_wm COMMAND dreadnought_phase006_tests)

add_executable(dreadnought_phase007_tests tests/host/TestPhase007Supervision.cpp)
target_link_libraries(dreadnought_phase007_tests PRIVATE dreadnought GTest::gtest GTest::gtest_main)
target_compile_options(dreadnought_phase007_tests PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)
add_test(NAME unit_phase007_supervision COMMAND dreadnought_phase007_tests)

add_executable(dreadnought-display apps/display.cpp)
target_link_libraries(dreadnought-display PRIVATE dreadnought rt)
target_compile_options(dreadnought-display PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)
if(SDL2_FOUND)
    target_link_libraries(dreadnought-display PRIVATE PkgConfig::SDL2)
    target_compile_definitions(dreadnought-display PRIVATE DREADNOUGHT_HAS_SDL2=1)
endif()

add_executable(dreadnought-demo apps/demo_client.cpp)
target_link_libraries(dreadnought-demo PRIVATE dreadnought rt)
target_compile_options(dreadnought-demo PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)

add_executable(dreadnought-wm apps/wm.cpp)
target_link_libraries(dreadnought-wm PRIVATE dreadnought)
target_compile_options(dreadnought-wm PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)

add_executable(dreadnought-displaycal apps/displaycal.cpp)
target_link_libraries(dreadnought-displaycal PRIVATE dreadnought)
target_compile_options(dreadnought-displaycal PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)

add_executable(dreadnoughtctl apps/dreadnoughtctl.cpp)
target_link_libraries(dreadnoughtctl PRIVATE dreadnought)
target_compile_options(dreadnoughtctl PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)

add_executable(displayconf apps/displayconf.cpp)
target_link_libraries(displayconf PRIVATE dreadnought rt)
target_compile_options(displayconf PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)

add_executable(dreadnought_phase008_tests tests/host/TestPhase008Release.cpp)
target_link_libraries(dreadnought_phase008_tests PRIVATE dreadnought GTest::gtest GTest::gtest_main)
target_compile_options(dreadnought_phase008_tests PRIVATE -O2 -Wall -Wextra -Wpedantic -Werror)
add_test(NAME unit_phase008_release COMMAND dreadnought_phase008_tests)

add_test(
    NAME idl_bindings_check
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_bindings.py" --check
)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/Doxyfile.in"
    "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile"
    @ONLY
)

include("${CMAKE_CURRENT_SOURCE_DIR}/tools/vanguard/cmake/VanguardGates.cmake")
vanguard_register_gates(
    VANGUARD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tools/vanguard"
    CONFIG "${CMAKE_CURRENT_SOURCE_DIR}/vanguard.toml"
    ENABLE_DAG
    ENABLE_TEST_MATRIX
    ENABLE_CODE_STANDARDS
    ENABLE_COMMIT_REPORT
)
