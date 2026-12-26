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

#include "utils/buffer.hpp"
#include "utils/exception.hpp"
#include "utils/filesystem.hpp"
#include "utils/format.hpp"
#include "utils/shared_lib.hpp"

#include <bit7z/bitarchivereader.hpp>
#include <bit7z/bitexception.hpp>
#include <bit7z/bitformat.hpp>
#include <bit7z/bitinputitem.hpp>
#include <bit7z/bitarchivewriter.hpp>

#include <internal/windows.hpp> // For the Win32 file time APIs used by the setPreserveAccessTime test.

#include <algorithm>
#include <cstdint>
#include <exception>
#include <functional>
#include <initializer_list>
#include <new>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

using namespace bit7z;
using namespace bit7z::test;
using namespace bit7z::test::filesystem;
using bit7z::BitArchiveWriter;

/* An item added from a stream is what the stream holds past its position when added, which its size is computed from:
 * every compression reads it from there, so one writing elsewhere, leaving the item pending, doesn't leave the stream
 * read to its end for the next one. The stream is added past its start, so reading it from its start would store
 * something else. */
// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitArchiveWriter: Every compression reads an item added from a stream from where it was added",
    "[bitarchivewriter]"
) {
    const std::string skippedContent{ "Skipped content, " };
    const std::string itemContent{ "The item content" };
    std::istringstream stream{ skippedContent + itemContent };
    stream.seekg( static_cast< std::streamoff >( skippedContent.size() ) );

    BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
    REQUIRE_NOTHROW( writer.addFile( stream, BIT7Z_STRING( "item.txt" ) ) );

    buffer_t firstArchive;
    REQUIRE_NOTHROW( writer.compressTo( firstArchive ) );
    buffer_t secondArchive;
    REQUIRE_NOTHROW( writer.compressTo( secondArchive ) );

    const buffer_t expectedContent = asBytes( itemContent );
    for ( const auto* archive : { &firstArchive, &secondArchive } ) {
        const BitArchiveReader reader{ test::sevenzipLib(), *archive, BitFormat::SevenZip };
        REQUIRE( reader.itemsCount() == 1 );
        buffer_t content;
        REQUIRE_NOTHROW( reader.extractTo( content ) );
        REQUIRE( content == expectedContent );
    }
}

#ifdef BIT7Z_TESTS_FILESYSTEM
TEST_CASE(
    "BitArchiveWriter: Constructing from a buffer or stream with an explicit start offset reads the input archive",
    "[bitarchivewriter]"
) {
    const auto inputArchive = fs::path{ test_archives_dir } / "extraction" / "multiple_items" / "multiple_items.7z";

    std::uint32_t expectedItemsCount = 0;
    {
        const BitArchiveReader reader{ test::sevenzipLib(), to_tstring( inputArchive ), BitFormat::SevenZip };
        expectedItemsCount = reader.itemsCount();
    }

    SECTION( "From a buffer" ) {
        const auto inputBuffer = loadFile( inputArchive );
        const BitArchiveWriter writer{
            test::sevenzipLib(), inputBuffer, ArchiveStartOffset::FileStart, BitFormat::SevenZip
        };
        // A non-zero item count proves the constructor actually parsed the input archive from the buffer.
        REQUIRE( writer.itemsCount() == expectedItemsCount );
    }

    SECTION( "From a stream" ) {
        fs::ifstream inputStream{ inputArchive, std::ios::binary };
        const BitArchiveWriter writer{
            test::sevenzipLib(), inputStream, ArchiveStartOffset::FileStart, BitFormat::SevenZip
        };
        REQUIRE( writer.itemsCount() == expectedItemsCount );
    }
}

#ifndef BIT7Z_USE_SYSTEM_CODEPAGE

namespace {
auto canStoreFourByteUtf8Names( const BitInOutFormat& format ) -> bool {
#if !defined( _WIN32 ) && !defined( BIT7Z_BUILD_FOR_P7ZIP )
    // NOTE: outside Windows, 7-Zip 23.01 and older do not accept the names with 4-byte UTF-8 characters as valid UTF-8.
    //       Thus, they do not set the UTF-8 flag of the ZIP items, and the names are not correct when read back.
    //       p7zip does not have this problem.
    if ( format == BitFormat::Zip ) {
        try {
            return test::sevenzipLib().version().major >= 24;
        } catch ( const BitException& ) {
            return false; // The library does not expose its version: it is older than 7-Zip 23.01.
        }
    }
#else
    ( void ) format;
#endif
    return true;
}
} // namespace

TEST_CASE( "BitArchiveWriter: Creating an archive containing files with Unicode names", "[bitarchivewriter]" ) {
    static const TestDirectory testDir{ test_filesystem_dir };

    const auto testFormat = GENERATE(
        as< TestOutputFormat >(),
        TestOutputFormat{ "7z", BitFormat::SevenZip },
        TestOutputFormat{ "tar", BitFormat::Tar },
        TestOutputFormat{ "wim", BitFormat::Wim },
        TestOutputFormat{ "zip", BitFormat::Zip }
    );

    if ( !canStoreFourByteUtf8Names( testFormat.format ) ) {
        return;
    }

    DYNAMIC_SECTION( "Archive format: " << testFormat.extension ) {
        constexpr auto renamedName = BIT7Z_STRING( "𤭢.svg" );

        BitArchiveWriter writer{ test::sevenzipLib(), testFormat.format };
        REQUIRE_NOTHROW( writer.addFile( greek.name ) );
        REQUIRE_NOTHROW( writer.addFile( italy.name, renamedName ) ); // U+24B62

        buffer_t outBuffer;
        REQUIRE_NOTHROW( writer.compressTo( outBuffer ) );

        const BitArchiveReader reader{ test::sevenzipLib(), outBuffer, testFormat.format };
        const auto greekItem = reader.find( greek.name );
        REQUIRE( greekItem != reader.cend() );
        REQUIRE( greekItem->name() == greek.name );
        REQUIRE( greekItem->path() == greek.name );

        const auto renamedItem = reader.find( renamedName );
        REQUIRE( renamedItem != reader.cend() );
        REQUIRE( renamedItem->name() == renamedName );
        REQUIRE( renamedItem->path() == renamedName );
    }
}

#endif

TEST_CASE( "BitArchiveWriter: addFile returns a reference to the added item", "[bitarchivewriter]" ) {
    static const TestDirectory testDir{ test_filesystem_dir };

    SECTION( "Filesystem file" ) {
        BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
        const BitInputItem& item = writer.addFile( loremIpsum.name );
        REQUIRE( !item.isDir() );
        REQUIRE( item.size() == static_cast< std::uint64_t >( loremIpsum.size ) );
    }

    SECTION( "Buffer" ) {
        const auto buffer = loadFile( loremIpsum.name );
        BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
        const BitInputItem& item = writer.addFile( buffer, loremIpsum.name );
        REQUIRE( !item.isDir() );
        REQUIRE( item.size() == static_cast< std::uint64_t >( loremIpsum.size ) );
    }

    SECTION( "Stream" ) {
        fs::ifstream stream{ loremIpsum.name, std::ios::binary };
        BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
        const BitInputItem& item = writer.addFile( stream, loremIpsum.name );
        REQUIRE( !item.isDir() );
    }
}

TEST_CASE( "BitArchiveWriter: addFile allows customizing the last write time", "[bitarchivewriter]" ) {
    static const TestDirectory testDir{ test_filesystem_dir };

    // 2020-01-20 17:00:00 UTC
    const auto knownTime = time_type::clock::from_time_t( 1579539600 );

    const auto testFormat = GENERATE(
        as< TestOutputFormat >(),
        TestOutputFormat{ "7z", BitFormat::SevenZip },
        TestOutputFormat{ "tar", BitFormat::Tar },
        TestOutputFormat{ "wim", BitFormat::Wim },
        TestOutputFormat{ "zip", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Format " << testFormat.extension ) {
        BitArchiveWriter writer{ test::sevenzipLib(), testFormat.format };
        auto& item = writer.addFile( italy.name );
        item.setLastWriteTime( knownTime );

        buffer_t outBuffer;
        REQUIRE_NOTHROW( writer.compressTo( outBuffer ) );

        const BitArchiveReader reader{ test::sevenzipLib(), outBuffer, testFormat.format };
        REQUIRE( reader.itemAt( 0 ).lastWriteTime() == knownTime );
    }
}

// Only 7z completely omits MTime when tm=false; see the next test for other formats.
TEST_CASE(
    "BitArchiveWriter: setStoreLastWriteTime(false) suppresses MTime in the output archive",
    "[bitarchivewriter]"
) {
    static const TestDirectory testDir{ test_filesystem_dir };

    // 2020-01-20 17:00:00 UTC
    const auto knownTime = time_type::clock::from_time_t( 1579539600 );

    BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
    writer.setStoreLastWriteTime( false );
    auto& item = writer.addFile( italy.name );
    item.setLastWriteTime( knownTime );

    buffer_t outBuffer;
    REQUIRE_NOTHROW( writer.compressTo( outBuffer ) );

    const BitArchiveReader reader{ test::sevenzipLib(), outBuffer, BitFormat::SevenZip };
    REQUIRE_FALSE( reader.itemAt( 0 ).itemProperty( BitProperty::MTime ).isFileTime() );
}

// ZIP/TAR/WIM always write some MTime into their fixed-offset structure (DOS time, zero unix timestamp,
// or zero FILETIME respectively), so the property is never fully absent. We verify instead that the
// user-set knownTime is not persisted: 7-Zip never retrieves it from the callback when tm=false,
// so whatever ends up in the archive is a zero/epoch-derived value, not knownTime.
// Note: WIM's SetProperties did not recognize tm/tc/ta until 7-Zip 23.01; passing them on older versions
// returns E_INVALIDARG ("The parameter is incorrect.").
TEST_CASE(
    "BitArchiveWriter: setStoreLastWriteTime(false) does not persist the item's MTime",
    "[bitarchivewriter]"
) {
    static const TestDirectory testDir{ test_filesystem_dir };

    // 2020-01-20 17:00:00 UTC
    const auto knownTime = time_type::clock::from_time_t( 1579539600 );

#if BIT7Z_7ZIP_VERSION_MAJOR >= 23
    const auto testFormat = GENERATE(
        as< TestOutputFormat >(),
        TestOutputFormat{ "tar", BitFormat::Tar },
        TestOutputFormat{ "wim", BitFormat::Wim },
        TestOutputFormat{ "zip", BitFormat::Zip }
    );
#elif BIT7Z_7ZIP_VERSION_MAJOR > 16
    const auto testFormat = GENERATE(
        as< TestOutputFormat >(),
        TestOutputFormat{ "tar", BitFormat::Tar },
        TestOutputFormat{ "zip", BitFormat::Zip }
    );
#else
    const auto testFormat = TestOutputFormat{ "7z", BitFormat::SevenZip };
#endif

    DYNAMIC_SECTION( "Format " << testFormat.extension ) {
        BitArchiveWriter writer{ test::sevenzipLib(), testFormat.format };
        writer.setStoreLastWriteTime( false );
        auto& item = writer.addFile( italy.name );
        item.setLastWriteTime( knownTime );

        buffer_t outBuffer;
        REQUIRE_NOTHROW( writer.compressTo( outBuffer ) );

        const BitArchiveReader reader{ test::sevenzipLib(), outBuffer, testFormat.format };
        REQUIRE_FALSE( reader.itemAt( 0 ).lastWriteTime() == knownTime );
    }
}

// TAR is excluded: 7-Zip's TAR writer maps creation time to the POSIX 'ctime' (change time) field,
// so it does not round-trip correctly.
TEST_CASE( "BitArchiveWriter: addFile allows customizing creation and last access times", "[bitarchivewriter]" ) {
    static const TestDirectory testDir{ test_filesystem_dir };

    // 2020-01-20 17:00:00 UTC
    const auto knownTime = time_type::clock::from_time_t( 1579539600 );

#if BIT7Z_7ZIP_VERSION_MAJOR >= 24
    const auto testFormat = GENERATE(
        as< TestOutputFormat >(),
        TestOutputFormat{ "7z", BitFormat::SevenZip },
        TestOutputFormat{ "wim", BitFormat::Wim },
        TestOutputFormat{ "zip", BitFormat::Zip }
    );
#elif BIT7Z_7ZIP_VERSION_MAJOR > 16
    const auto testFormat = GENERATE(
        as< TestOutputFormat >(),
        TestOutputFormat{ "7z", BitFormat::SevenZip },
        TestOutputFormat{ "zip", BitFormat::Zip }
    );
#else
    const auto testFormat = TestOutputFormat{ "7z", BitFormat::SevenZip };
#endif

    DYNAMIC_SECTION( "Format " << testFormat.extension ) {
        SECTION( "Setting the creation time" ) {
            BitArchiveWriter writer{ test::sevenzipLib(), testFormat.format };
            writer.setStoreCreationTime( true );
            auto& item = writer.addFile( italy.name );
            item.setCreationTime( knownTime );

            buffer_t outBuffer;
            REQUIRE_NOTHROW( writer.compressTo( outBuffer ) );

            const BitArchiveReader reader{ test::sevenzipLib(), outBuffer, testFormat.format };
            REQUIRE( reader.itemAt( 0 ).creationTime() == knownTime );
        }

        SECTION( "Setting the last access time" ) {
            BitArchiveWriter writer{ test::sevenzipLib(), testFormat.format };
            writer.setStoreLastAccessTime( true );
            auto& item = writer.addFile( italy.name );
            item.setLastAccessTime( knownTime );

            buffer_t outBuffer;
            REQUIRE_NOTHROW( writer.compressTo( outBuffer ) );

            const BitArchiveReader reader{ test::sevenzipLib(), outBuffer, testFormat.format };
            REQUIRE( reader.itemAt( 0 ).lastAccessTime() == knownTime );
        }
    }
}

#if defined( _WIN32 ) && defined( BIT7Z_TESTS_DATA_DIR )

TEST_CASE(
    "BitArchiveWriter: setStoreOpenFiles allows compressing a file locked for writing by another process",
    "[bitarchivewriter]"
) {
    const TempTestDirectory testDir{ "test_bitarchivewriter" };
    const fs::path lockedFilePath = testDir.path() / "locked.txt";

    // Keep ofs open for the duration of the test: on Windows, any open write handle blocks a new
    // opener whose share mode doesn't include FILE_SHARE_WRITE (the new opener must cover the
    // existing handle's access, regardless of what share mode the existing handle itself uses).
    // This is exactly the condition that the storeOpenFiles feature is designed to work around.
    fs::ofstream ofs{ lockedFilePath, std::ios::binary };
    ofs << "hello world";
    ofs.flush(); // ensure content is on disk before bit7z reads it
    REQUIRE( ofs.is_open() );

    SECTION( "Compressing a locked file fails without storeOpenFiles" ) {
        BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
        REQUIRE_FALSE( writer.storeOpenFiles() );
        REQUIRE_NOTHROW( writer.addFile( to_tstring( lockedFilePath.native() ) ) );
        buffer_t buffer;
        REQUIRE_THROWS( writer.compressTo( buffer ) );
    }

    SECTION( "Compressing a locked file succeeds with storeOpenFiles" ) {
        BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
        writer.setStoreOpenFiles( true );
        REQUIRE_NOTHROW( writer.addFile( to_tstring( lockedFilePath.native() ) ) );
        buffer_t buffer;
        REQUIRE_NOTHROW( writer.compressTo( buffer ) );

        const BitArchiveReader reader{ test::sevenzipLib(), buffer, BitFormat::SevenZip };
        REQUIRE( reader.itemsCount() == 1 );
        REQUIRE( reader.itemAt( 0 ).size() == 11 ); // "hello world" is 11 bytes
    }
}

namespace {
// Reads the file's current last access time from its standard information via an open handle.
// Unlike GetFileAttributesExW (which returns the lazily-refreshed directory-entry copy), GetFileTime
// reflects a recent read promptly. Opening with FILE_READ_ATTRIBUTES does not itself touch the access time.
auto readLastAccessTime( const fs::path& filePath ) -> FILETIME {
    auto *const handle = ::CreateFileW(
        filePath.wstring().c_str(),
        FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE, // NOLINT(*-signed-bitwise)
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    REQUIRE( handle != INVALID_HANDLE_VALUE ); // NOLINT(*-pro-type-cstyle-cast, performance-no-int-to-ptr)
    FILETIME access{};
    const BOOL queried = ::GetFileTime( handle, nullptr, &access, nullptr );
    ::CloseHandle( handle );
    REQUIRE( queried != FALSE );
    return access;
}

// Sets only the last access time, leaving the creation and last write times untouched.
void setLastAccessTime( const fs::path& filePath, const FILETIME& accessTime ) {
    auto *const handle = ::CreateFileW(
        filePath.wstring().c_str(),
        FILE_WRITE_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE, // NOLINT(*-signed-bitwise)
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    REQUIRE( handle != INVALID_HANDLE_VALUE ); // NOLINT(*-pro-type-cstyle-cast, performance-no-int-to-ptr)
    const BOOL updated = ::SetFileTime( handle, nullptr, &accessTime, nullptr );
    ::CloseHandle( handle );
    REQUIRE( updated != FALSE );
}
} // namespace

TEST_CASE(
    "BitArchiveWriter: setPreserveAccessTime keeps the last access time of the compressed source file",
    "[bitarchivewriter]"
) {
    const TempTestDirectory testDir{ "test_bitarchivewriter" };

    // Two identical files on the same volume: the "source" is compressed with preserveAccessTime enabled,
    // the "control" without it. Both have their last access time backdated to a fixed, clearly-old value so
    // that any update performed while reading them is detectable and distinct from "now".
    const fs::path sourceFilePath = testDir.path() / "source.txt";
    const fs::path controlFilePath = testDir.path() / "control.txt";
    {
        fs::ofstream ofs{ sourceFilePath, std::ios::binary };
        ofs << "hello world";
    }
    {
        fs::ofstream ofs{ controlFilePath, std::ios::binary };
        ofs << "hello world";
    }

    SYSTEMTIME oldSystemTime{};
    oldSystemTime.wYear = 2000; // NOLINT(*-magic-numbers)
    oldSystemTime.wMonth = 1;
    oldSystemTime.wDay = 1;
    FILETIME backdatedTime{};
    REQUIRE( ::SystemTimeToFileTime( &oldSystemTime, &backdatedTime ) != FALSE );
    setLastAccessTime( sourceFilePath, backdatedTime );
    setLastAccessTime( controlFilePath, backdatedTime );

    // Read the stored values back (handling any volume-specific rounding) to use as the baselines.
    const FILETIME baseline = readLastAccessTime( sourceFilePath );
    const FILETIME controlBaseline = readLastAccessTime( controlFilePath );
    REQUIRE( ::CompareFileTime( &baseline, &controlBaseline ) == 0 );

    // Control: without preserveAccessTime, reading the file content advances its last access time
    // on volumes that track it.
    {
        BitArchiveWriter control{ test::sevenzipLib(), BitFormat::SevenZip };
        REQUIRE_FALSE( control.preserveAccessTime() );
        REQUIRE_NOTHROW( control.addFile( to_tstring( controlFilePath.native() ) ) );
        buffer_t controlBuffer;
        REQUIRE_NOTHROW( control.compressTo( controlBuffer ) );
    }

    // Source: with preserveAccessTime, bit7z opens the file requesting FILE_WRITE_ATTRIBUTES and calls
    // SetFileTime to suspend last access time updates for its handle.
    BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
    writer.setPreserveAccessTime( true );
    REQUIRE( writer.preserveAccessTime() );
    REQUIRE_NOTHROW( writer.addFile( to_tstring( sourceFilePath.native() ) ) );

    buffer_t buffer;
    REQUIRE_NOTHROW( writer.compressTo( buffer ) );

    // The file content was still read and archived correctly.
    const BitArchiveReader reader{ test::sevenzipLib(), buffer, BitFormat::SevenZip };
    REQUIRE( reader.itemsCount() == 1 );
    REQUIRE( reader.itemAt( 0 ).size() == 11 ); // "hello world" is 11 bytes

    const FILETIME sourceAfter = readLastAccessTime( sourceFilePath );
    const FILETIME controlAfter = readLastAccessTime( controlFilePath );

    // Contract: with the option enabled, the source file's last access time must be left untouched.
    REQUIRE( ::CompareFileTime( &sourceAfter, &baseline ) == 0 );

    if ( ::CompareFileTime( &controlAfter, &controlBaseline ) != 0 ) {
        // The control's last access time advanced, proving this volume tracks last access updates.
        // The source's unchanged time therefore confirms SetFileTime actually suppressed the update
        // that the control just demonstrated would otherwise happen.
        SUCCEED( "Volume tracks last access updates; SetFileTime suppression verified against the control." );
    } else {
        // Last access updates are disabled on this volume (e.g., NtfsDisableLastAccessUpdate), so the
        // suppression cannot be distinguished from a no-op here; the FILE_WRITE_ATTRIBUTES open path and
        // the compression itself were still exercised.
        WARN( "Last access time updates are disabled on this volume; "
              "SetFileTime suppression could not be distinguished from a no-op." );
    }
}

#endif

using FilesystemItemInfoRef = std::reference_wrapper< const FilesystemItemInfo >;

TEST_CASE( "BitArchiveWriter: Using compression callbacks", "[bitarchivewriter]" ) {
    static const TestDirectory testDir{ test_filesystem_dir };

    const auto testFormat = GENERATE(
        as< TestOutputFormat >(),
        TestOutputFormat{ "7z", BitFormat::SevenZip },
        TestOutputFormat{ "tar", BitFormat::Tar },
        TestOutputFormat{ "wim", BitFormat::Wim },
        TestOutputFormat{ "zip", BitFormat::Zip },
        TestOutputFormat{ "gz", BitFormat::GZip },
        TestOutputFormat{ "bz2", BitFormat::BZip2 },
        TestOutputFormat{ "xz", BitFormat::Xz }
    );

    DYNAMIC_SECTION( "Archive format: " << testFormat.extension ) {
        const auto inputItems = testFormat.format.hasFeature( FormatFeatures::MultipleFiles )
            ? std::vector< FilesystemItemInfoRef >{ std::cref( italy ), std::cref( loremIpsum ) }
            : std::vector< FilesystemItemInfoRef >{ std::cref( loremIpsum ) };

        BitArchiveWriter writer{ test::sevenzipLib(), testFormat.format };
        for ( const auto& itemRef : inputItems ) {
            REQUIRE_NOTHROW( writer.addFile( itemRef.get().name ) );
        }

        const auto totalInputSize = [ &inputItems ]() -> uint64_t {
            uint64_t result = 0;
            for ( const auto& itemRef : inputItems ) {
                result += itemRef.get().size;
            }
            return result;
        }();

        uint64_t totalSize = 0;
        writer.setTotalCallback(
            [ &totalSize ] ( uint64_t total ) -> void {
                totalSize = total;
            }
        );

        std::vector< uint64_t > progressValues;
        writer.setProgressCallback(
            [ &progressValues ] ( uint64_t progress ) -> bool {
                progressValues.push_back( progress );
                return true;
            }
        );

        bool ratioCalled = false;
        writer.setRatioCallback(
            [ &ratioCalled ] ( uint64_t /* input */, uint64_t /* output */ ) -> void {
                ratioCalled = true;
            }
        );

        std::vector< tstring > visitedFiles;
        writer.setFileCallback(
            [ &visitedFiles ] ( const tstring& file ) -> void {
                visitedFiles.push_back( file );
            }
        );

        buffer_t outBuffer;
        REQUIRE_NOTHROW( writer.compressTo( outBuffer ) );

        // The total callback should have reported a total that covers the input being compressed
        // (7-Zip includes some per-item/header overhead on top of the raw file sizes).
        REQUIRE( totalSize >= totalInputSize );

        // The progress callback should have been called at least once, with non-decreasing values.
        REQUIRE( !progressValues.empty() );
        REQUIRE( std::is_sorted( progressValues.begin(), progressValues.end() ) );
#ifndef BIT7Z_BUILD_FOR_P7ZIP
        // The progress values should never exceed the reported total size.
        // NOTE: p7zip can report a final progress value slightly above the total.
        REQUIRE( progressValues.back() <= totalSize );
#endif

        // The ratio callback is only invoked for formats that actually compress the data.
        if ( formatCompressesFiles( writer.format() ) ) {
            REQUIRE( ratioCalled );
        }

        const auto expectedVisitedFiles = [ &inputItems ]() -> std::vector< tstring > {
            std::vector< tstring > result;
            result.reserve( inputItems.size() );
            for ( const auto& itemRef : inputItems ) {
                result.emplace_back( itemRef.get().name );
            }
            return result;
        }();

        // The file callback should have reported each compressed file.
        using namespace Catch::Matchers;
        REQUIRE_THAT( visitedFiles, Catch::UnorderedEquals( expectedVisitedFiles ) );
    }
}

TEST_CASE( "BitArchiveWriter: Aborting the compression via the progress callback", "[bitarchivewriter]" ) {
    static const TestDirectory testDir{ test_filesystem_dir };

    const auto testFormat = GENERATE(
        as< TestOutputFormat >(),
        TestOutputFormat{ "7z", BitFormat::SevenZip },
        TestOutputFormat{ "tar", BitFormat::Tar },
        TestOutputFormat{ "wim", BitFormat::Wim },
        TestOutputFormat{ "zip", BitFormat::Zip },
        TestOutputFormat{ "gz", BitFormat::GZip },
        TestOutputFormat{ "bz2", BitFormat::BZip2 },
        TestOutputFormat{ "xz", BitFormat::Xz }
    );

    DYNAMIC_SECTION( "Archive format: " << testFormat.extension ) {
        BitArchiveWriter writer{ test::sevenzipLib(), testFormat.format };
        REQUIRE_NOTHROW( writer.addFile( italy.name ) );
        if ( testFormat.format.hasFeature( FormatFeatures::MultipleFiles ) ) {
            REQUIRE_NOTHROW( writer.addFile( loremIpsum.name ) );
        }

        // Returning false from the progress callback must abort the ongoing operation.
        bool progressCalled = false;
        writer.setProgressCallback(
            [ &progressCalled ] ( std::uint64_t ) -> bool {
                progressCalled = true;
                return false;
            }
        );

        buffer_t outBuffer;
        REQUIRE_THROWS_CODE( writer.compressTo( outBuffer ), std::errc::operation_canceled );

        // The operation must have been aborted from within the progress callback,
        // and not have failed for some other reason.
        REQUIRE( progressCalled );
    }
}

namespace {
// Derives from std::exception (per the general "always throw std::exception-derived types" best
// practice) but not from std::system_error/BitException, so it is caught by the general
// std::exception tier of UpdateCallback::GetStream() -- wrapped into a BitException with its
// message preserved, the same treatment a std::runtime_error gets.
struct CustomFileCallbackFailure : std::exception {
    BIT7Z_NODISCARD
    auto what() const noexcept -> const char* override {
        return "custom file callback failure";
    }
};

// Deliberately not derived from std::exception at all, to exercise UpdateCallback::GetStream()'s
// catch(...) branch -- the true last resort, for exceptions the std::exception tier can't see.
struct ExoticFileCallbackFailure {};
} // namespace

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitArchiveWriter: A FileCallback throwing a custom std::exception should be wrapped, not propagated as-is",
    "[bitarchivewriter][regression]"
) {
    static const TestDirectory testDir{ test_filesystem_dir };

    BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
    REQUIRE_NOTHROW( writer.addFile( italy.name ) );
    REQUIRE_NOTHROW( writer.addFile( loremIpsum.name ) );

    // Any std::exception-derived FileCallback failure -- even one bit7z has never seen before --
    // must come back as a catchable BitException with the original message preserved, instead of
    // propagating as its original, unrelated type (or, before the fix, crashing the process).
    writer.setFileCallback( []( const tstring& ) -> void {
        throw CustomFileCallbackFailure{};
    } );

    buffer_t outBuffer;
    REQUIRE_THROWS_WITH( writer.compressTo( outBuffer ), Catch::Matchers::Contains( "custom file callback failure" ) );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitArchiveWriter: A FileCallback throwing a non-std::exception type should propagate instead of crashing",
    "[bitarchivewriter]"
) {
    static const TestDirectory testDir{ test_filesystem_dir };

    BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
    REQUIRE_NOTHROW( writer.addFile( italy.name ) );
    REQUIRE_NOTHROW( writer.addFile( loremIpsum.name ) );

    // A FileCallback throwing something that isn't even a std::exception must still propagate as
    // a catchable exception (its own original type, via the catch(...) safety net) instead of
    // escaping UpdateCallback::GetStream() -- a noexcept COM method -- and crashing the process.
    writer.setFileCallback( []( const tstring& ) -> void {
        throw ExoticFileCallbackFailure{}; // NOLINT(*-exception-baseclass)
    } );

    buffer_t outBuffer;
    REQUIRE_THROWS_AS( writer.compressTo( outBuffer ), ExoticFileCallbackFailure );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitArchiveWriter: A FileCallback throwing std::bad_alloc should propagate it unwrapped",
    "[bitarchivewriter][regression]"
) {
    static const TestDirectory testDir{ test_filesystem_dir };

    BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
    REQUIRE_NOTHROW( writer.addFile( italy.name ) );
    REQUIRE_NOTHROW( writer.addFile( loremIpsum.name ) );

    // std::bad_alloc is caught by its own tier in UpdateCallback::GetStream(), separate from the
    // general std::exception tier: wrapping it would require the same kind of allocation that may
    // have just failed, so it is stored and rethrown as-is instead of being wrapped into a BitException.
    writer.setFileCallback( []( const tstring& ) -> void {
        throw std::bad_alloc{};
    } );

    buffer_t outBuffer;
    REQUIRE_THROWS_AS( writer.compressTo( outBuffer ), std::bad_alloc );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitArchiveWriter: A FileCallback throwing std::system_error should preserve its error code",
    "[bitarchivewriter]"
) {
    static const TestDirectory testDir{ test_filesystem_dir };

    BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
    REQUIRE_NOTHROW( writer.addFile( italy.name ) );

    // The original std::error_code must survive the round trip through UpdateCallback::GetStream(),
    // instead of being flattened to a generic E_ABORT-derived code.
    writer.setFileCallback( []( const tstring& ) -> void {
        throw std::system_error( std::make_error_code( std::errc::no_space_on_device ), "disk full" );
    } );

    buffer_t outBuffer;
    REQUIRE_THROWS_CODE( writer.compressTo( outBuffer ), std::errc::no_space_on_device );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitArchiveWriter: A FileCallback throwing std::runtime_error should preserve its message",
    "[bitarchivewriter]"
) {
    static const TestDirectory testDir{ test_filesystem_dir };

    BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
    REQUIRE_NOTHROW( writer.addFile( italy.name ) );

    // A plain std::runtime_error (unlike std::system_error) carries no error code to preserve,
    // but its message must still survive the round trip through UpdateCallback::GetStream()'s
    // general std::exception tier, instead of being replaced by a generic, detail-free message.
    writer.setFileCallback( []( const tstring& ) -> void {
        throw std::runtime_error( "something went wrong in the callback" ); // NOSONAR
    } );

    buffer_t outBuffer;
    REQUIRE_THROWS_WITH(
        writer.compressTo( outBuffer ),
        Catch::Matchers::Contains( "something went wrong in the callback" )
    );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitArchiveWriter: A FileCallback throwing std::out_of_range should be wrapped, not propagated as-is",
    "[bitarchivewriter]"
) {
    static const TestDirectory testDir{ test_filesystem_dir };

    BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
    REQUIRE_NOTHROW( writer.addFile( italy.name ) );

    // std::out_of_range (e.g. from a plain std::vector/std::map::at() call inside a FileCallback)
    // is a std::logic_error, a sibling of std::runtime_error under std::exception -- NOT a
    // descendant of it. Before widening the catch tier to std::exception, this would have skipped
    // straight to catch(...) and propagated as a raw std::out_of_range instead of the BitException
    // callers of a compression API would reasonably expect.
    const std::vector< int > empty;
    writer.setFileCallback( [ &empty ]( const tstring& ) -> void {
        ( void ) empty.at( 0 );
    } );

    buffer_t outBuffer;
    REQUIRE_THROWS_AS( writer.compressTo( outBuffer ), BitException );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitArchiveWriter: A FileCallback throwing a BitException coded as E_NOTIMPL should surface it, "
    "not the generic \"unsupported operation\" message",
    "[bitarchivewriter]"
) {
    static const TestDirectory testDir{ test_filesystem_dir };

    BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
    REQUIRE_NOTHROW( writer.addFile( italy.name ) );

    // std::errc::function_not_supported maps to E_NOTIMPL, the same HRESULT compressOut()'s "format
    // doesn't support updating" fast path checks; before the fix, that check ran first and replaced the
    // callback's exception with a generic message. A BitException (not std::system_error) is used here
    // because only its catch tier in GetStream() preserves the original hresultCode().
    writer.setFileCallback( []( const tstring& ) -> void {
        throw BitException( "custom callback failure", std::make_error_code( std::errc::function_not_supported ) );
    } );

    buffer_t outBuffer;
    REQUIRE_THROWS_WITH( writer.compressTo( outBuffer ), Catch::Matchers::Contains( "custom callback failure" ) );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitArchiveWriter: Encryption scopes must be respected when creating encrypted archives",
    "[bitarchivewriter]"
) {
    constexpr auto password = BIT7Z_STRING( "helloworld" );

    static const TestDirectory testDir{ test_filesystem_dir };

    SECTION( "Using EncryptionScope::DataOnly leaves the 7z headers readable" ) {
        BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
        writer.setPassword( password, EncryptionScope::DataOnly );
        REQUIRE_FALSE( writer.cryptHeaders() );
        REQUIRE_NOTHROW( writer.addFile( italy.name ) );

        buffer_t outBuffer;
        REQUIRE_NOTHROW( writer.compressTo( outBuffer ) );

        // As the headers are not encrypted, the archive can be opened and listed without the password...
        BitArchiveReader reader{ test::sevenzipLib(), outBuffer, BitFormat::SevenZip };
        REQUIRE( reader.itemsCount() == 1 );
        REQUIRE( reader.find( italy.name ) != reader.cend() );

        // ...but its content is encrypted, meaning testing will fail until the password is provided.
        REQUIRE_THROWS( reader.test() );
        reader.setPassword( password );
        REQUIRE_NOTHROW( reader.test() );
    }

    SECTION( "Using EncryptionScope::DataAndHeaders encrypts also the 7z headers" ) {
        BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::SevenZip };
        writer.setPassword( password, EncryptionScope::DataAndHeaders );
        REQUIRE( writer.cryptHeaders() );
        REQUIRE_NOTHROW( writer.addFile( italy.name ) );

        buffer_t outBuffer;
        REQUIRE_NOTHROW( writer.compressTo( outBuffer ) );

        // The headers are encrypted, so we need the password to open the archive.
        REQUIRE_THROWS( BitArchiveReader( test::sevenzipLib(), outBuffer, BitFormat::SevenZip ) );

        const BitArchiveReader reader{ test::sevenzipLib(), outBuffer, BitFormat::SevenZip, password };
        REQUIRE( reader.itemsCount() == 1 );
        REQUIRE( reader.find( italy.name ) != reader.cend() );
        REQUIRE_NOTHROW( reader.test() );
    }

    SECTION( "Using EncryptionScope::DataAndHeaders has no effect on formats not supporting header encryption" ) {
        BitArchiveWriter writer{ test::sevenzipLib(), BitFormat::Zip };
        writer.setPassword( password, EncryptionScope::DataAndHeaders );
        REQUIRE( writer.cryptHeaders() );
        REQUIRE_NOTHROW( writer.addFile( italy.name ) );

        buffer_t outBuffer;
        REQUIRE_NOTHROW( writer.compressTo( outBuffer ) );

        // ZIP doesn't support header encryption, hence we don't need the password to open and list the archive.
        BitArchiveReader reader{ test::sevenzipLib(), outBuffer, BitFormat::Zip };
        REQUIRE( reader.itemsCount() == 1 );
        REQUIRE( reader.find( italy.name ) != reader.cend() );

        REQUIRE_THROWS( reader.test() );
        reader.setPassword( password );
        REQUIRE_NOTHROW( reader.test() );
    }
}
#endif // BIT7Z_TESTS_FILESYSTEM
