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

#include "utils/exception.hpp"
#include "utils/filesystem.hpp"
#include "utils/format.hpp"
#include "utils/shared_lib.hpp"

#include <bit7z/bit7zlibrary.hpp>
#include <bit7z/bitarchivereader.hpp>
#include <bit7z/bitcompressionmethod.hpp>
#include <bit7z/biterror.hpp>
#include <bit7z/bitexception.hpp>
#include <bit7z/bitformat.hpp>
#include <bit7z/bitsharedlibrary.hpp>
#include <bit7z/bittypes.hpp>

#ifdef _WIN32
#include <winver.h>
#include <vector>
#endif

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

namespace {
// Note: 7-Zip 23.01 is the first version exporting the GetModuleProp function used by Bit7zLibrary::version().
auto isAtLeast2301( const SevenzipLibVersion& version ) -> bool {
    return version.major > 23 || ( version.major == 23 && version.minor >= 1 );
}
} // namespace

TEST_CASE( "Bit7zLibrary: Getting the version of the library", "[bit7zlibrary]" ) {
    const auto& lib = sevenzipLib();

    const BitSharedLibrary sharedLib{ sevenzipLibPath() };
    if ( sharedLib.tryGetSymbol( "GetModuleProp" ) == nullptr ) {
        // 7-Zip < 23.01 or p7zip: the library doesn't expose its version.
        REQUIRE_THROWS_CODE( lib.version(), BitError::UnsupportedOperation );
    } else {
        SevenzipLibVersion version{};
        REQUIRE_NOTHROW( version = lib.version() );
        INFO( "Library version: " << version.major << "." << version.minor )
        REQUIRE( isAtLeast2301( version ) );
        REQUIRE( version.minor < 100 ); // 7-Zip's minor version numbers always have at most two digits.
    }
}

TEST_CASE( "Bit7zLibrary: Checking whether a format is readable or writable", "[bit7zlibrary]" ) {
    const auto& lib = sevenzipLib();

    REQUIRE( lib.isFormatReadable( BitFormat::SevenZip ) );
    REQUIRE( lib.isFormatWritable( BitFormat::SevenZip ) );

    REQUIRE( lib.isFormatReadable( BitFormat::Zip ) );
    REQUIRE( lib.isFormatWritable( BitFormat::Zip ) );

    // The ISO handler of 7-Zip is read-only: the library can open ISO images, but it cannot create them.
    REQUIRE( lib.isFormatReadable( BitFormat::Iso ) );
    REQUIRE_FALSE( lib.isFormatWritable( BitFormat::Iso ) );

    // No 7-Zip archive handler uses this ID, so no library can support it.
    const BitInFormat unknownFormat{ 0x7F };
    REQUIRE_FALSE( lib.isFormatReadable( unknownFormat ) );
    REQUIRE_FALSE( lib.isFormatWritable( unknownFormat ) );

#ifdef BIT7Z_AUTO_FORMAT
    // BitFormat::Auto is not an actual archive handler of the library.
    REQUIRE_FALSE( lib.isFormatReadable( BitFormat::Auto ) );
#endif
}

TEST_CASE( "Bit7zLibrary: Checking whether a format is extractable", "[bit7zlibrary]" ) {
    const auto& lib = sevenzipLib();

    REQUIRE( lib.isFormatExtractable( BitFormat::SevenZip ) );
    REQUIRE( lib.isFormatExtractable( BitFormat::Zip ) );
    REQUIRE( lib.isFormatExtractable( BitFormat::Iso ) );

    // A format that is not readable is not extractable.
    REQUIRE_FALSE( lib.isFormatExtractable( BitInFormat{ 0x7F } ) );
#ifdef BIT7Z_AUTO_FORMAT
    REQUIRE_FALSE( lib.isFormatExtractable( BitFormat::Auto ) );
#endif
}

#ifdef BIT7Z_TESTS_FILESYSTEM
TEST_CASE( "Bit7zLibrary: The RAR formats are extractable only if the library has the RAR decoders", "[bit7zlibrary]" ) {
    const filesystem::TestDirectory testDir{ fs::path{ filesystem::test_archives_dir } / "extraction" / "single_file" };

    const auto test = GENERATE(
        as< TestInputFormat >(),
        TestInputFormat{ "rar4.rar", BitFormat::Rar },
        TestInputFormat{ "rar5.rar", BitFormat::Rar5 }
    );

    DYNAMIC_SECTION( test.extension ) {
        const auto& lib = sevenzipLib();
        REQUIRE( lib.isFormatReadable( test.format ) );

        const auto fileBuffer = filesystem::loadFile( "clouds.jpg." + test.extension );
        REQUIRE_FALSE( fileBuffer.empty() );
        const BitArchiveReader reader{ lib, fileBuffer, test.format };
        REQUIRE( reader.itemsCount() == 1 );

        // The decoders depend on the loaded library, so we compare the result with an actual test of the archive.
        if ( lib.isFormatExtractable( test.format ) ) {
            REQUIRE_NOTHROW( reader.test() );
        } else {
            REQUIRE_THROWS_AS( reader.test(), BitException );
        }
    }
}
#endif

#ifdef _WIN32
namespace {
// Reads the file version from the VERSIONINFO resource of the given file.
// 7-Zip's DLLs set it as MY_VER_MAJOR,MY_VER_MINOR,MY_VER_BUILD,0 (see 7-Zip's C/7zVersion.rc),
// so the most significant DWORD uses the same packing as the version returned by GetModuleProp.
auto fileVersionOf( const fs::path& filePath ) -> SevenzipLibVersion {
    const std::wstring path = filePath.wstring();

    DWORD handle = 0;
    const DWORD infoSize = GetFileVersionInfoSizeW( path.c_str(), &handle );
    REQUIRE( infoSize != 0 );

    std::vector< BYTE > versionInfo( infoSize );
    REQUIRE( GetFileVersionInfoW( path.c_str(), 0, infoSize, versionInfo.data() ) != FALSE );

    VS_FIXEDFILEINFO* fileInfo = nullptr;
    UINT fileInfoSize = 0;
    REQUIRE(
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        VerQueryValueW( versionInfo.data(), L"\\", reinterpret_cast< LPVOID* >( &fileInfo ), &fileInfoSize ) != FALSE
    );
    REQUIRE( fileInfo != nullptr );
    REQUIRE( fileInfoSize >= sizeof( VS_FIXEDFILEINFO ) );
    REQUIRE( fileInfo->dwSignature == 0xFEEF04BDu );

    return { HIWORD( fileInfo->dwFileVersionMS ), LOWORD( fileInfo->dwFileVersionMS ) };
}
} // namespace

TEST_CASE( "Bit7zLibrary: The library version matches the DLL's version resource", "[bit7zlibrary]" ) {
    const fs::path libPath = sevenzipLibPath();
    INFO( "Library path: " << libPath.string() )

    const auto expectedVersion = fileVersionOf( libPath );
    INFO( "File version: " << expectedVersion.major << "." << expectedVersion.minor )

    const auto& lib = sevenzipLib();
    if ( isAtLeast2301( expectedVersion ) ) {
        SevenzipLibVersion version{};
        REQUIRE_NOTHROW( version = lib.version() );
        REQUIRE( version.major == expectedVersion.major );
        REQUIRE( version.minor == expectedVersion.minor );
    } else {
        REQUIRE_THROWS_CODE( lib.version(), BitError::UnsupportedOperation );
    }
}
#endif

} // namespace test
} // namespace bit7z
