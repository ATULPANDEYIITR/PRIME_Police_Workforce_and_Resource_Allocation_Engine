cmake_minimum_required(VERSION 3.20)
project(PRIME VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)

add_library(prime_engine src/engine.cpp)
target_include_directories(prime_engine PUBLIC include)

add_executable(prime src/main.cpp)
target_link_libraries(prime PRIVATE prime_engine)

if(MSVC)
    target_compile_options(prime_engine PRIVATE /W4 /permissive-)
    target_compile_options(prime PRIVATE /W4 /permissive-)
else()
    target_compile_options(prime_engine PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    target_compile_options(prime PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(prime_tests tests/test_engine.cpp)
    target_link_libraries(prime_tests PRIVATE prime_engine)
    if(MSVC)
        target_compile_options(prime_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(prime_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
    add_test(NAME prime_unit_tests COMMAND prime_tests)
    add_test(NAME prime_cli_smoke COMMAND ${CMAKE_COMMAND}
        "-DPRIME_EXECUTABLE=$<TARGET_FILE:prime>"
        "-DSOURCE_DIRECTORY=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DTEST_OUTPUT_DIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/cli-smoke"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_smoke.cmake")
endif()

install(TARGETS prime prime_engine
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
