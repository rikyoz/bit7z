// This is an open source non-commercial project. Dear PVS-Studio, please check it.
// PVS-Studio Static Code Analyzer for C, C++ and C#: http://www.viva64.com

/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include <catch2/catch.hpp>

#include "utils/shared_lib.hpp"

#ifndef _WIN32
#include "utils/exception.hpp"
#endif

#include <bit7z/bit7zlibrary.hpp>
#include <bit7z/bitexception.hpp>
#include <bit7z/bitformat.hpp>
#include <bit7z/bittypes.hpp>

#include <system_error>

namespace bit7z {
namespace test {

TEST_CASE( "Bit7zLibrary: Constructing from a non-existing shared library", "[bit7zlibrary]" ) {
    REQUIRE_THROWS_WITH(
        Bit7zLibrary( BIT7Z_STRING( "NonExisting7z.dll" ) ),
        Catch::Matchers::StartsWith( "Failed to load the library" )
    );

#ifdef _WIN32
    REQUIRE_THROWS_MATCHES(
        Bit7zLibrary( BIT7Z_STRING( "NonExisting7z.dll" ) ),
        BitException,
        Catch::Matchers::Predicate< BitException >(
            [ & ]( const BitException& exception ) -> bool {
            return exception.code().value() == ERROR_MOD_NOT_FOUND;
            },
            "Error code should be ERROR_MOD_NOT_FOUND"
        )
    );
#else
    REQUIRE_THROWS_CODE( Bit7zLibrary( BIT7Z_STRING( "NonExisting7z.so" ) ), std::errc::bad_file_descriptor );
#endif
}

TEST_CASE( "Bit7zLibrary: Normal construction", "[bit7zlibrary]" ) {
    const fs::path libPath = sevenzipLibPath();
    INFO( "Library path: " << libPath.string() )

    REQUIRE( fs::exists( libPath ) );
    REQUIRE_NOTHROW( Bit7zLibrary{ to_tstring( libPath.native() ) } );
}

// Note: we are assuming that the 7-zip shared library was built with support to large pages.
// This is usually true due to the default compilation flags of the 7-zip libraries.
TEST_CASE( "Bit7zLibrary: Set 7-zip to use the large page mode", "[bit7zlibrary]" ) {
    const auto& libPath = sevenzipLibPath();

    const Bit7zLibrary lib{ libPath };
    REQUIRE_NOTHROW( lib.useLargePages() );
}

TEST_CASE( "Bit7zLibrary: Checking whether a format is supported or writable", "[bit7zlibrary]" ) {
    const auto& lib = sevenzipLib();

    REQUIRE( lib.isFormatSupported( BitFormat::SevenZip ) );
    REQUIRE( lib.isFormatWritable( BitFormat::SevenZip ) );

    REQUIRE( lib.isFormatSupported( BitFormat::Zip ) );
    REQUIRE( lib.isFormatWritable( BitFormat::Zip ) );

    // The ISO handler of 7-Zip is read-only: the library can open ISO images, but it cannot create them.
    REQUIRE( lib.isFormatSupported( BitFormat::Iso ) );
    REQUIRE_FALSE( lib.isFormatWritable( BitFormat::Iso ) );

    // No 7-Zip archive handler uses this ID, so no library can support it.
    const BitInFormat unknownFormat{ 0x7F };
    REQUIRE_FALSE( lib.isFormatSupported( unknownFormat ) );
    REQUIRE_FALSE( lib.isFormatWritable( unknownFormat ) );

#ifdef BIT7Z_AUTO_FORMAT
    // BitFormat::Auto is not an actual archive handler of the library.
    REQUIRE_FALSE( lib.isFormatSupported( BitFormat::Auto ) );
#endif
}

} // namespace test
} // namespace bit7z
