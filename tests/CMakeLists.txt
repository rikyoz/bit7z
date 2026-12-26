# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

cmake_minimum_required( VERSION 3.14 )

option( BIT7Z_TESTS_FILESYSTEM "Enable or disable testing filesystem-related classes" ON )
message( STATUS "Testing filesystem-related classes: ${BIT7Z_TESTS_FILESYSTEM}" )

# base source files
set(
    BASE_FILES
        src/utils/archive.cpp
        src/utils/filesystem.cpp
        src/utils/crc.cpp
)

# public API test sources
set(
    PUBLIC_API_SOURCE_FILES
        src/test_bit7zlibrary.cpp
        src/test_bit7zlibraryloader.cpp
        src/test_bitabstractarchivecreator.cpp
        src/test_bitabstractarchivehandler.cpp
        src/test_bitabstractarchiveopener.cpp
        src/test_bitarchiveeditor.cpp
        src/test_bitarchiveiteminfo.cpp
        src/test_bitarchivereader.cpp
        src/test_bitarchivewriter.cpp
        src/test_biterror.cpp
        src/test_bitexception.cpp
        src/test_bitfilecompressor.cpp
        src/test_bitfileextractor.cpp
        src/test_bitindicesview.cpp
        src/test_bitinputitem.cpp
        src/test_bitinputarchive.cpp
        src/test_bitmemcompressor.cpp
        src/test_bitmemextractor.cpp
        src/test_bitnestedarchivereader.cpp
        src/test_bitoutputarchive.cpp
        src/test_bitpropvariant.cpp
        src/test_bitsharedlibrary.cpp
        src/test_bitstreamcompressor.cpp
        src/test_bitstreamextractor.cpp
)

# internal API sources
set(
    INTERNAL_API_SOURCE_FILES
        src/test_bititemsvector.cpp # BitItemsVector is not meant to be used by the user
        src/test_bufferqueue.cpp
        src/test_cbufferinstream.cpp
        src/test_cbufferoutstream.cpp
        src/test_cfileinstream.cpp
        src/test_cfileoutstream.cpp
        src/test_cfixedbufferoutstream.cpp
        src/test_cmaskedinstream.cpp
        src/test_cmultivolumeinstream.cpp
        src/test_cmultivolumeoutstream.cpp
        src/test_cpp26.cpp
        src/test_csynchronizedoutstream.cpp
        src/test_cstdinstream.cpp
        src/test_cstdoutstream.cpp
        src/test_ctailinstream.cpp
        src/test_dateutil.cpp
        src/test_formatdetect.cpp
        src/test_fsutil.cpp
        src/test_sequentialextractcallback.cpp
        src/test_util.cpp
        src/test_stringutil.cpp
        src/test_volumescache.cpp
        src/test_windows.cpp
        src/test_optional.cpp
)

set( TESTS_BASE_TARGET bit7z-tests-base )
add_library( ${TESTS_BASE_TARGET} INTERFACE )
target_sources( ${TESTS_BASE_TARGET} INTERFACE ${BASE_FILES} )
target_include_directories(
    ${TESTS_BASE_TARGET} INTERFACE
        "${PROJECT_SOURCE_DIR}/include/bit7z"
        "${PROJECT_SOURCE_DIR}/src"
)

if( BIT7Z_TESTS_FILESYSTEM )
    if( NOT BIT7Z_TESTS_DATA_DIR )
        if( BIT7Z_USE_SYSTEM_DEPENDENCIES )
            message( FATAL_ERROR
                "BIT7Z_USE_SYSTEM_DEPENDENCIES is enabled, so the test data cannot be fetched via CPM. "
                "Set BIT7Z_TESTS_DATA_DIR to a local checkout of rikyoz/bit7z-test-data, "
                "or disable BIT7Z_TESTS_FILESYSTEM." )
        endif()
        CPMAddPackage(
            NAME bit7z_test_data
            GITHUB_REPOSITORY "rikyoz/bit7z-test-data"
            VERSION 1.19.12
            DOWNLOAD_ONLY YES
            GIT_PROGRESS ON
        )
        if( bit7z_test_data_ADDED )
            set( BIT7Z_TESTS_DATA_DIR ${bit7z_test_data_SOURCE_DIR} )
            message( STATUS "Tests data directory: ${BIT7Z_TESTS_DATA_DIR}" )
        else()
            message( FATAL_ERROR "Could not download the test data repository" )
        endif()
    else()
        file( TO_CMAKE_PATH ${BIT7Z_TESTS_DATA_DIR} BIT7Z_TESTS_DATA_DIR )
        message( STATUS "Custom test data dir: ${BIT7Z_TESTS_DATA_DIR}" )
    endif()

    target_compile_definitions(
        ${TESTS_BASE_TARGET} INTERFACE BIT7Z_TESTS_FILESYSTEM BIT7Z_TESTS_DATA_DIR="${BIT7Z_TESTS_DATA_DIR}"
    )

    if( NOT EXISTS ${BIT7Z_TESTS_DATA_DIR}/test_filesystem/empty )
        file( MAKE_DIRECTORY ${BIT7Z_TESTS_DATA_DIR}/test_filesystem/empty )
    endif()

    if( NOT EXISTS ${BIT7Z_TESTS_DATA_DIR}/test_filesystem/folder/subfolder )
        file( MAKE_DIRECTORY ${BIT7Z_TESTS_DATA_DIR}/test_filesystem/folder/subfolder )
    endif()
endif()

string( REPLACE "." ";" VERSION_LIST ${BIT7Z_7ZIP_VERSION} )
list( GET VERSION_LIST 0 BIT7Z_7ZIP_VERSION_MAJOR )
list( GET VERSION_LIST 1 BIT7Z_7ZIP_VERSION_MINOR )
target_compile_definitions(
    ${TESTS_BASE_TARGET} INTERFACE
        BIT7Z_7ZIP_VERSION_MAJOR=${BIT7Z_7ZIP_VERSION_MAJOR}
        BIT7Z_7ZIP_VERSION_MINOR=${BIT7Z_7ZIP_VERSION_MINOR}
)

set( BIT7Z_TESTS_7Z_LIBRARY_PATH "" CACHE STRING "The path of the 7-Zip library to be used for running the tests" )
if( NOT BIT7Z_TESTS_7Z_LIBRARY_PATH STREQUAL "" )
    message( STATUS "Use custom 7-zip library for tests: ${BIT7Z_TESTS_7Z_LIBRARY_PATH}" )
    target_compile_definitions(
            ${TESTS_BASE_TARGET} INTERFACE BIT7Z_TESTS_7Z_LIBRARY_PATH="${BIT7Z_TESTS_7Z_LIBRARY_PATH}"
    )
else()
    option(
        BIT7Z_TESTS_USE_SYSTEM_7ZIP "Enable or disable using system's 7-zip shared library when executing tests" ON
    )
    message( STATUS "Use system 7-zip for tests: ${BIT7Z_TESTS_USE_SYSTEM_7ZIP}" )
    if( BIT7Z_TESTS_USE_SYSTEM_7ZIP )
        target_compile_definitions( ${TESTS_BASE_TARGET} INTERFACE BIT7Z_TESTS_USE_SYSTEM_7ZIP )
    endif()
endif()

# Avoiding linking unnecessary libraries.
# The main project's CMakeLists.txt should provide the needed libraries to link!
set( CMAKE_CXX_STANDARD_LIBRARIES "" )

target_link_libraries( ${TESTS_BASE_TARGET} INTERFACE ${LIB_TARGET} 7-zip )

if(
    CMAKE_CXX_COMPILER_ID MATCHES "GNU" OR
    ( CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND NOT CMAKE_CXX_SIMULATE_ID MATCHES "MSVC" )
)
    target_link_libraries( ${TESTS_BASE_TARGET} INTERFACE pthread )
endif()

if( CMAKE_CXX_COMPILER_ID MATCHES "Clang" )
    if( CMAKE_CXX_COMPILER_VERSION VERSION_GREATER 3.6 )
        target_compile_options( ${TESTS_BASE_TARGET} INTERFACE -Wno-inconsistent-missing-override )
    endif()
    if( CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 3.8 )
        target_compile_options( ${TESTS_BASE_TARGET} INTERFACE -Wdouble-promotion )
    endif()
endif()

if( CMAKE_GENERATOR MATCHES "Visual Studio" )
    set_property( DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT ${TESTS_TARGET} )
endif()

if( MSVC )
    target_compile_options( ${TESTS_BASE_TARGET} INTERFACE /utf-8 )
    target_compile_definitions( ${TESTS_BASE_TARGET} INTERFACE _CRT_DECLARE_NONSTDC_NAMES=1 )
else()
    target_compile_options( ${TESTS_BASE_TARGET} INTERFACE -Wno-deprecated -Wno-deprecated-declarations )
endif()

if( WIN32 )
    if( MINGW )
        set( CMAKE_RC_COMPILER_INIT windres )
        SET( CMAKE_RC_COMPILE_OBJECT "<CMAKE_RC_COMPILER> <FLAGS> -O coff <DEFINES> -i <SOURCE> -o <OBJECT>" )
        enable_language( RC )
        target_compile_definitions( ${TESTS_BASE_TARGET} INTERFACE WINDRES NTDDI_VERSION=NTDDI_VISTA )
        set( RES_EXTENSION "rc" )
    else()
        set( RES_EXTENSION "manifest" )
    endif()

    message( STATUS "Using legacy string encoding for tests: ON" )
    target_sources( ${TESTS_BASE_TARGET} INTERFACE res/encodingLegacy.${RES_EXTENSION} )
    target_compile_definitions( ${TESTS_BASE_TARGET} INTERFACE WIN32_LEAN_AND_MEAN NOMINMAX )
    target_link_libraries( ${TESTS_BASE_TARGET} INTERFACE shell32 ole32 version )
endif()

if ( APPLE AND ${CMAKE_SYSTEM_PROCESSOR} STREQUAL "arm64" )
    target_link_options( ${TESTS_BASE_TARGET} INTERFACE -Wl,-ld_classic )
endif()

# Catch2
if( BIT7Z_USE_SYSTEM_DEPENDENCIES )
    # The system package ships its own CMake integration and appends it to CMAKE_MODULE_PATH, so
    # include( Catch ) below resolves without the source-tree contrib directory.
    find_package( Catch2 CONFIG REQUIRED )
else()
    CPMAddPackage(
        NAME Catch2
        GIT_TAG 1e582928a85408fc9a21c316aa5c94f56447a9f3
        OPTIONS "CATCH_CONFIG_CONSOLE_WIDTH 512" "CATCH_CONFIG_ENABLE_ALL_STRINGMAKERS ON"
        GITHUB_REPOSITORY "rikyoz/Catch2"
        GIT_PROGRESS ON
    )
    list( APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/contrib" )
endif()

include( CTest )
include( Catch )
target_link_libraries( ${TESTS_BASE_TARGET} INTERFACE Catch2::Catch2 )
target_compile_definitions( ${TESTS_BASE_TARGET} INTERFACE CATCH_CONFIG_CONSOLE_WIDTH=512 )

set( TESTS_TARGET bit7z-tests )
add_executable( ${TESTS_TARGET} src/main.cpp ${PUBLIC_API_SOURCE_FILES} ${INTERNAL_API_SOURCE_FILES} )
target_link_libraries( ${TESTS_TARGET} PRIVATE ${TESTS_BASE_TARGET} )
if( BIT7Z_TESTS_FILESYSTEM )
    target_link_libraries( ${TESTS_TARGET} PRIVATE filesystem_lib )
endif()

set( TESTS_TARGET_PUBLIC bit7z-tests-public )
add_executable( ${TESTS_TARGET_PUBLIC} src/main.cpp ${PUBLIC_API_SOURCE_FILES} )
target_link_libraries( ${TESTS_TARGET_PUBLIC} PRIVATE ghc_filesystem ${TESTS_BASE_TARGET} )
target_compile_definitions( ${TESTS_TARGET_PUBLIC} PRIVATE BIT7Z_TESTS_PUBLIC_API_ONLY )
set_property( TARGET ${TESTS_TARGET_PUBLIC} PROPERTY CXX_STANDARD 11 )
set_property( TARGET ${TESTS_TARGET_PUBLIC} PROPERTY CXX_STANDARD_REQUIRED ON )

if( "cxx_std_20" IN_LIST CMAKE_CXX_COMPILE_FEATURES )
    set( TESTS_TARGET_PUBLIC_CPP20 bit7z-tests-public-cpp20 )
    add_executable( ${TESTS_TARGET_PUBLIC_CPP20} src/main.cpp ${PUBLIC_API_SOURCE_FILES} )
    target_link_libraries( ${TESTS_TARGET_PUBLIC_CPP20} PRIVATE ${TESTS_BASE_TARGET} )
    target_compile_definitions( ${TESTS_TARGET_PUBLIC_CPP20} PRIVATE BIT7Z_TESTS_PUBLIC_API_ONLY )
    set_property( TARGET ${TESTS_TARGET_PUBLIC_CPP20} PROPERTY CXX_STANDARD 20 )
    set_property( TARGET ${TESTS_TARGET_PUBLIC_CPP20} PROPERTY CXX_STANDARD_REQUIRED ON )
endif()

catch_discover_tests( ${TESTS_TARGET} )