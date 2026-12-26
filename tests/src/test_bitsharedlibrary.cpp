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

#include <bit7z/bitexception.hpp>
#include <bit7z/bitsharedlibrary.hpp>
#include <bit7z/bitwindows.hpp>

#include <system_error>

namespace bit7z {
namespace test {

namespace {
using SetLargePageModeFunc = HRESULT( WINAPI* )();

constexpr auto kExistingSymbol = "SetLargePageMode";
constexpr auto kNonExistingSymbol = "NonExistingSymbol";
} // namespace

TEST_CASE( "BitSharedLibrary: Trying to get an existing symbol", "[bitsharedlibrary]" ) {
    const BitSharedLibrary lib{ sevenzipLibPath() };

    const auto symbol = lib.tryGetSymbol( kExistingSymbol );
    REQUIRE( symbol != nullptr );
    REQUIRE( lib.getSymbol( kExistingSymbol ) == symbol );
}

TEST_CASE( "BitSharedLibrary: Trying to get a non-existing symbol", "[bitsharedlibrary]" ) {
    const BitSharedLibrary lib{ sevenzipLibPath() };

    REQUIRE( lib.tryGetSymbol( kNonExistingSymbol ) == nullptr );
}

TEST_CASE( "BitSharedLibrary: Getting a non-existing symbol", "[bitsharedlibrary]" ) {
    const BitSharedLibrary lib{ sevenzipLibPath() };

    REQUIRE_THROWS_WITH(
        lib.getSymbol( kNonExistingSymbol ),
        Catch::Matchers::StartsWith( "Failed to get the function symbol" )
    );

#ifdef _WIN32
    REQUIRE_THROWS_MATCHES(
        lib.getSymbol( kNonExistingSymbol ),
        BitException,
        Catch::Matchers::Predicate< BitException >(
            [ & ]( const BitException& exception ) -> bool {
            return exception.code().value() == ERROR_PROC_NOT_FOUND;
            },
            "Error code should be ERROR_PROC_NOT_FOUND"
        )
    );
#else
    REQUIRE_THROWS_CODE( lib.getSymbol( kNonExistingSymbol ), std::errc::invalid_seek );
#endif
}

TEST_CASE( "BitSharedLibrary: Trying to get an existing function", "[bitsharedlibrary]" ) {
    const BitSharedLibrary lib{ sevenzipLibPath() };

    const auto function = lib.tryGetFunction< SetLargePageModeFunc >( kExistingSymbol );
    REQUIRE( function != nullptr );
    REQUIRE( lib.getFunction< SetLargePageModeFunc >( kExistingSymbol ) == function );
}

TEST_CASE( "BitSharedLibrary: Trying to get a non-existing function", "[bitsharedlibrary]" ) {
    const BitSharedLibrary lib{ sevenzipLibPath() };

    REQUIRE( lib.tryGetFunction< SetLargePageModeFunc >( kNonExistingSymbol ) == nullptr );
}

} // namespace test
} // namespace bit7z
