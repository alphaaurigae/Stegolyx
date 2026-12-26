# Single & multi bin template

# Main --------------------------------------------------------------------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.28.3)


set(PROJECT_NAME "Stegolyx")
set(PROJECT_VERSION "888.0.0")


set(BIN1 "stegolyx")
# [add executeables here] main name definition


# Compiler choice ---------------------------------------------------------------------------------------------------------------------------
option(USE_CLANG "Clang as compiler instead of g++" ON)

if(NOT CMAKE_CXX_COMPILER)
    if(USE_CLANG)
       find_program(CXX_COMPILER NAMES clang++-21 clang++-20 clang++-19 clang++ PATHS /usr/bin /usr/local/bin /usr/lib/llvm-21/bin /usr/lib/llvm-20/bin /usr/lib/llvm-19/bin)

    else()
        find_program(CXX_COMPILER NAMES g++-15 g++-14 g++-13 PATHS /usr/bin /usr/local/bin)
    endif()
else()
    set(CXX_COMPILER ${CMAKE_CXX_COMPILER})
endif()


if(NOT CXX_COMPILER)
    message(FATAL_ERROR "Compiler not found! Please install Clang >= 19 (apt install clang-19+) or GCC >= 13 (configure with -DUSE_CLANG=OFF).")
endif()


execute_process(
    COMMAND ${CXX_COMPILER} --version
    OUTPUT_VARIABLE COMPILER_VERSION_OUTPUT
    ERROR_VARIABLE COMPILER_VERSION_ERROR
    RESULT_VARIABLE COMPILER_VERSION_RESULT
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

if(NOT COMPILER_VERSION_RESULT EQUAL 0)
    message(FATAL_ERROR "Failed to determine compiler version: ${COMPILER_VERSION_ERROR}")
endif()

if(COMPILER_VERSION_OUTPUT MATCHES "[Cc]lang")
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" COMPILER_VERSION "${COMPILER_VERSION_OUTPUT}")
    if(COMPILER_VERSION VERSION_LESS "19.0.0")
        message(FATAL_ERROR "Compiler version Clang >= 19.0.0 is required (std::expected with libstdc++), found version: ${COMPILER_VERSION}")
    endif()
elseif(COMPILER_VERSION_OUTPUT MATCHES "GCC|gcc|g\\+\\+|Free Software Foundation")
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" COMPILER_VERSION "${COMPILER_VERSION_OUTPUT}")
    if(COMPILER_VERSION VERSION_LESS "13.0.0")
        message(FATAL_ERROR "Compiler version GCC >= 13.0.0 is required, found version: ${COMPILER_VERSION}")
    endif()
else()
    message(FATAL_ERROR "Unsupported compiler: ${COMPILER_VERSION_OUTPUT}")
endif()

set(CMAKE_CXX_COMPILER ${CXX_COMPILER})


project(${PROJECT_NAME} VERSION ${PROJECT_VERSION} LANGUAGES CXX)


set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)


# Compiler flags main -----------------------------------------------------------------------------------------------------------------------
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
endif()


set(COMPILER_FLAGS_BASE "-Wall -Wextra -Wpedantic -fPIC -pthread")
set(COMPILER_FLAGS_DEBUG "-O0 -g")
set(COMPILER_FLAGS_RELEASE "-O3")
set(COMPILER_FLAGS_RELWITHDEBINFO "-O2 -g")
set(COMPILER_FLAGS_MINSIZEREL "-Os")


if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(CMAKE_CXX_FLAGS "${COMPILER_FLAGS_BASE} ${COMPILER_FLAGS_DEBUG}")
elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_CXX_FLAGS "${COMPILER_FLAGS_BASE} ${COMPILER_FLAGS_RELEASE}")
elseif(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    set(CMAKE_CXX_FLAGS "${COMPILER_FLAGS_BASE} ${COMPILER_FLAGS_RELWITHDEBINFO}")
elseif(CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
    set(CMAKE_CXX_FLAGS "${COMPILER_FLAGS_BASE} ${COMPILER_FLAGS_MINSIZEREL}")
endif()


# Compiler flags ON/OFF ---------------------------------------------------------------------------------------------------------------------
option(ENABLE_DEPENDENCY_GENERATION "Enable dependency generation compile flags" OFF)
if(ENABLE_DEPENDENCY_GENERATION)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -MMD -MP")
endif()

## generalized, needs update, maybe
option(ENABLE_SANITIZERS "Enable sanitizer compile flags for runtime debugging" ON)
# man gcc | grep -A 10 'sanitize'
# clang --help | grep -A 10 'sanitize'
if(ENABLE_SANITIZERS)
    set(COMMON_SANITIZERS
        "undefined"
        "shift"
        "shift-exponent"
        "shift-base"
        "integer-divide-by-zero"
        "vla-bound"
        "null"
        "return"
        "signed-integer-overflow"
        "bounds"
        "alignment"
        "object-size"
        "float-divide-by-zero"
        "float-cast-overflow"
        "nonnull-attribute"
        "returns-nonnull-attribute"
        "bool"
        "enum"
        "vptr"
        "pointer-overflow"
        "builtin"
        "address"
        "leak"
        "pointer-compare"
    )

    set(SANITIZER_FLAGS "")
    foreach(SANITIZER ${COMMON_SANITIZERS})
        list(APPEND SANITIZER_FLAGS "-fsanitize=${SANITIZER}")
    endforeach()

    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        list(APPEND SANITIZER_FLAGS
            "-fsanitize=shadow-call-stack"
            "-fno-sanitize-address-globals-dead-stripping"
            "-fno-sanitize-address-outline-instrumentation"
            "-fno-sanitize-address-poison-custom-array-cookie"
            "-fno-sanitize-address-use-odr-indicator"
            "-fno-sanitize-cfi-cross-dso"
        )

    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        list(APPEND SANITIZER_FLAGS
            #"-fsanitize=kernel-address"
            #"-fsanitize-address-use-odr-indicator"
            "-Wno-maybe-uninitialized"  # as, clang ignoring the warnings.
            "-fsanitize=leak"
            "-fsanitize=bounds-strict"
            "-fsanitize=pointer-compare"
        )
    endif()

    string(REPLACE ";" " " SANITIZER_FLAGS "${SANITIZER_FLAGS}")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${SANITIZER_FLAGS}")
endif()


option(ENABLE_EXTRA_WARNINGS "Enable extended warning flags" ON)
if(ENABLE_EXTRA_WARNINGS)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast -Wnull-dereference -Wdouble-promotion -Wformat=2 -Wcast-align -Wnon-virtual-dtor -Woverloaded-virtual")
endif()


option(ENABLE_HARDENING "Enable security hardening flags (stack protector, CET, relro/now, fortify, libstdc++ assertions)" ON)
if(ENABLE_HARDENING)
    set(HARDENING_FLAGS "-fstack-protector-strong -fstack-clash-protection -D_GLIBCXX_ASSERTIONS")
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|i[3-6]86")
        set(HARDENING_FLAGS "${HARDENING_FLAGS} -fcf-protection=full")
    endif()
    if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(HARDENING_FLAGS "${HARDENING_FLAGS} -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3")
    endif()
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${HARDENING_FLAGS}")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack")
endif()


option(ENABLE_LTO "Enable link time optimisation (not for Debug)" OFF)
if(ENABLE_LTO AND NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
    include(CheckIPOSupported)
    check_ipo_supported(RESULT IPO_SUPPORTED OUTPUT IPO_MESSAGE LANGUAGES CXX)
    if(IPO_SUPPORTED)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
    else()
        message(WARNING "LTO requested but not supported: ${IPO_MESSAGE}")
    endif()
endif()


option(ENABLE_CLANG_TIDY "Run clang-tidy on project sources during the build" OFF)
if(ENABLE_CLANG_TIDY)
    find_program(CLANG_TIDY_EXE NAMES clang-tidy-20 clang-tidy-19 clang-tidy)
    if(CLANG_TIDY_EXE)
        set(CMAKE_CXX_CLANG_TIDY ${CLANG_TIDY_EXE})
    else()
        message(WARNING "ENABLE_CLANG_TIDY requested but clang-tidy was not found")
    endif()
endif()


option(BUILD_TESTS "Build and register the test suite" ON)


option(ENABLE_COMPILE_COMMANDS "Enable generation of compile_commands.json" ON)
if(ENABLE_COMPILE_COMMANDS)
    set(CMAKE_EXPORT_COMPILE_COMMANDS YES CACHE BOOL "Export compile commands" FORCE)
endif()


option(ENABLE_VERBOSE_MAKEFILES "Enable verbose makefiles" ON)
if(ENABLE_VERBOSE_MAKEFILES)
    set(CMAKE_VERBOSE_MAKEFILE ON CACHE BOOL "Enable verbose makefile output" FORCE)
endif()


option(ENABLE_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
if(ENABLE_WARNINGS_AS_ERRORS)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Werror")
endif()


option(ENABLE_LOGGING "Enable detailed logging" ON)
if(ENABLE_LOGGING)
    add_definitions(-DENABLE_LOGGING)
else()
    add_definitions(-DDISABLE_LOGGING)
endif()


# Directories -------------------------------------------------------------------------------------------------------------------------------
set(SRC_DIR ${CMAKE_SOURCE_DIR}/src)
set(BUILD_DIR ${CMAKE_BINARY_DIR})
set(BIN_DIR ${CMAKE_SOURCE_DIR}/bin)


include_directories(
#    /usr/include
    ${SRC_DIR}
    ${SRC_DIR}/shared
    ${SRC_DIR}/${BIN1}
)


file(GLOB_RECURSE SRCS ${SRC_DIR}/*.cpp)  # depth 1
file(GLOB_RECURSE SHARED_SRCS CONFIGURE_DEPENDS ${SRC_DIR}/shared/*.cpp)
file(GLOB BIN1_SRCS CONFIGURE_DEPENDS ${SRC_DIR}/${BIN1}/*.cpp)
# file(GLOB_RECURSE SRCS ${SRC_DIR}/**/*.cpp)  # depth 1+


# Build -------------------------------------------------------------------------------------------------------------------------------------


#find_package(OpenCV REQUIRED)
#
#if(NOT (OpenCV_VERSION VERSION_GREATER "4.6.0" OR OpenCV_VERSION VERSION_EQUAL "4.6.0"))
#    message(FATAL_ERROR "OpenCV version must be 4.6.0 or higher, found version ${OpenCV_VERSION}")
#endif()

# find_package(OpenCV REQUIRED VERSION 4.5.0 EXACT)
# find_package(OpenCV REQUIRED VERSION 3.4.0 EXACT 4.5.0)
find_package(OpenCV REQUIRED COMPONENTS core imgcodecs imgproc)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)


# global
set(LIBS_MAIN
)

# per bin
set(LIBS_${BIN1}
${OpenCV_LIBS}  # too much to sort this out, lets include all for now. see debug bottom.
PkgConfig::SODIUM
)


option(BUILD_${BIN1} "Enable ${BIN1}" ON)
# [add executeables here]


function(add_feature_executable FEATURE FEATURE_SOURCES)
    set(FEATURE_OPTION "BUILD_${FEATURE}")

    if(${${FEATURE_OPTION}})
        add_executable(${FEATURE} ${FEATURE_SOURCES})
        target_link_libraries(${FEATURE} PRIVATE ${LIBS_MAIN})

        # Conditionally link feature-specific libraries
        if(${FEATURE} STREQUAL ${BIN1})
            target_link_libraries(${FEATURE} PRIVATE ${BIN1}_shared ${LIBS_${BIN1}})
        endif()
        # [add executeables here]

        set_target_properties(${FEATURE} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${BIN_DIR})
    endif()
endfunction()


add_library(${BIN1}_shared STATIC ${SHARED_SRCS})
target_link_libraries(${BIN1}_shared PUBLIC ${LIBS_MAIN} ${LIBS_${BIN1}})


add_feature_executable(${BIN1} "${BIN1_SRCS}")
# [add executeables here]


file(MAKE_DIRECTORY ${BIN_DIR})
# Tests -------------------------------------------------------------------------------------------------------------------------------------
if(BUILD_TESTS)
    enable_testing()
    find_program(LLVM_SYMBOLIZER NAMES llvm-symbolizer-20 llvm-symbolizer-19 llvm-symbolizer PATHS /usr/lib/llvm-20/bin /usr/lib/llvm-19/bin /usr/bin)
    set(TEST_ENVIRONMENT "ASAN_OPTIONS=strict_string_checks=1:detect_stack_use_after_return=1:abort_on_error=0" "UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1")
    if(LLVM_SYMBOLIZER)
        list(APPEND TEST_ENVIRONMENT "ASAN_SYMBOLIZER_PATH=${LLVM_SYMBOLIZER}" "UBSAN_SYMBOLIZER_PATH=${LLVM_SYMBOLIZER}")
    endif()
    foreach(TEST_NAME core roundtrip obfuscation)
        add_executable(test_${TEST_NAME} ${CMAKE_SOURCE_DIR}/tests/test_${TEST_NAME}.cpp)
        target_link_libraries(test_${TEST_NAME} PRIVATE ${BIN1}_shared ${LIBS_${BIN1}})
        set_target_properties(test_${TEST_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${BIN_DIR}/tests)
        add_test(NAME ${TEST_NAME} COMMAND test_${TEST_NAME})
        set_tests_properties(${TEST_NAME} PROPERTIES ENVIRONMENT "${TEST_ENVIRONMENT}")
    endforeach()
    if(BUILD_${BIN1})
        add_test(NAME cli COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_cli.sh $<TARGET_FILE:${BIN1}>)
        set_tests_properties(cli PROPERTIES ENVIRONMENT "${TEST_ENVIRONMENT}")
    endif()
endif()


# Clean -------------------------------------------------------------------------------------------------------------------------------------
cmake_path(IS_PREFIX BUILD_DIR "${CMAKE_SOURCE_DIR}" NORMALIZE BUILD_DIR_HOLDS_SOURCES)
if(NOT BUILD_DIR_HOLDS_SOURCES)
    add_custom_target(my_clean
        COMMAND rm -rf "${BUILD_DIR}" "${BIN_DIR}"
        COMMENT "Clean build and bin directories"
        VERBATIM
    )
endif()


# Print settings info (before build) --------------------------------------------------------------------------------------------------------
message(STATUS "------------------------------------------------------------")
#message(STATUS "Project: ${PROJECT_NAME} (Version: ${PROJECT_VERSION})")
set(ASCII_ART "
           .-. .               .;               
   .;;;.`-'...;...            .;'   .;.    _    
  ;;  (_)   .'.-. ,:.,'.-.   .;.    .-.`.,' '   
  `;;;.   .;.;.-':   ;;   ;'::  `:  ;  ,'`.     
  _   `:.;   `:::'`-:'`;;'_;;_.- `.' -'    `._. 
 (_.;;;'        -._:'         -.;'              


VERSION ${PROJECT_VERSION}")
message(STATUS "${ASCII_ART}")
message(STATUS "------------------------------------------------------------")
message(STATUS "CMake generator: ${CMAKE_GENERATOR}")
message(STATUS "Compiler: ${CXX_COMPILER}")
message(STATUS "------------------------------------------------------------")
message(STATUS "Build Type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Default flags: ${COMPILER_FLAGS_BASE}")
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
message(STATUS "Debug build! Additional flags: ${COMPILER_FLAGS_DEBUG}")
elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
message(STATUS "Release build! Additional flags: ${COMPILER_FLAGS_RELEASE}")
elseif(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
message(STATUS "RelWithDebInfo build! Additional flags: ${COMPILER_FLAGS_RELWITHDEBINFO}")
elseif(CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
message(STATUS "MinSizeRel build! Additional flags: ${COMPILER_FLAGS_MINSIZEREL}")
endif()
#message(STATUS "Flags all: ${CMAKE_CXX_FLAGS}")
message(STATUS "------------------------------------------------------------")
message(STATUS "Dependency Generation: ${ENABLE_DEPENDENCY_GENERATION}")
message(STATUS "Enable sanitizer compile flags for runtime debugging: ${ENABLE_SANITIZERS}")
message(STATUS "Warnings as Errors: ${ENABLE_WARNINGS_AS_ERRORS}")
message(STATUS "Verbose Makefiles: ${ENABLE_VERBOSE_MAKEFILES}")
message(STATUS "Compile Commands Export: ${ENABLE_COMPILE_COMMANDS}")
message(STATUS "Extra warnings: ${ENABLE_EXTRA_WARNINGS}  Hardening: ${ENABLE_HARDENING}  LTO: ${ENABLE_LTO}  clang-tidy: ${ENABLE_CLANG_TIDY}  Tests: ${BUILD_TESTS}")
message(STATUS "------------------------------------------------------------")
message(STATUS "Build ${BIN1}: ${BUILD_${BIN1}}")
# [add executeables here]
message(STATUS "------------------------------------------------------------")
message(STATUS "Found OpenCV version: ${OpenCV_VERSION}")
message(STATUS "OpenCV_LIBS: ${OpenCV_LIBS}")
message(STATUS "OpenCV_INCLUDE_DIRS: ${OpenCV_INCLUDE_DIRS}")
message(STATUS "Found libsodium version: ${SODIUM_VERSION}")
message(STATUS "------------------------------------------------------------")


