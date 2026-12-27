cmake_minimum_required(VERSION 3.16)
project(bytechop VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(BYTECHOP_WERROR "Treat compiler warnings as errors" OFF)
option(BYTECHOP_ENABLE_SANITIZERS "Enable ASan and UBSan (GCC/Clang)" OFF)
option(BYTECHOP_BUILD_TESTS "Build unit and CLI tests" ON)

add_library(bytechop_core STATIC
    src/bytechop.c
)
target_include_directories(bytechop_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

find_library(MATH_LIBRARY m)
if(MATH_LIBRARY)
    target_link_libraries(bytechop_core PUBLIC ${MATH_LIBRARY})
endif()

if(MSVC)
    target_compile_options(bytechop_core PRIVATE /W4)
else()
    target_compile_options(bytechop_core PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
    if(BYTECHOP_WERROR)
        target_compile_options(bytechop_core PRIVATE -Werror)
    endif()
    if(BYTECHOP_ENABLE_SANITIZERS)
        target_compile_options(bytechop_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(bytechop_core PUBLIC -fsanitize=address,undefined)
    endif()
endif()

add_executable(bytechop src/main.c)
target_link_libraries(bytechop PRIVATE bytechop_core)
if(NOT MSVC)
    target_compile_options(bytechop PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
    if(BYTECHOP_WERROR)
        target_compile_options(bytechop PRIVATE -Werror)
    endif()
endif()

install(TARGETS bytechop RUNTIME DESTINATION bin)
install(FILES include/bytechop.h DESTINATION include)

if(BYTECHOP_BUILD_TESTS)
    include(CTest)
    enable_testing()

    add_executable(test_bytechop tests/test_bytechop.c)
    target_link_libraries(test_bytechop PRIVATE bytechop_core)
    if(NOT MSVC)
        target_compile_options(test_bytechop PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME unit_tests COMMAND test_bytechop)
    add_test(NAME cli_version COMMAND bytechop --version)
    add_test(NAME cli_stats_sample COMMAND bytechop --mode stats --json ${CMAKE_CURRENT_SOURCE_DIR}/examples/sample.log)
    add_test(NAME cli_hash_sample COMMAND bytechop --mode hash ${CMAKE_CURRENT_SOURCE_DIR}/examples/sample.log)
    add_test(NAME cli_dedup_sample COMMAND bytechop --mode dedup ${CMAKE_CURRENT_SOURCE_DIR}/examples/sample.log)
    add_test(NAME cli_missing_file_exit_2 COMMAND bytechop --mode hash ${CMAKE_CURRENT_SOURCE_DIR}/examples/does_not_exist.log)
    set_tests_properties(cli_missing_file_exit_2 PROPERTIES WILL_FAIL TRUE)
endif()
