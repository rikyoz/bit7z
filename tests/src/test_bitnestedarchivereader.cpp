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

#include "utils/archive.hpp"
#include "utils/crc.hpp"
#include "utils/exception.hpp"
#include "utils/shared_lib.hpp"

#include <bit7z/bitarchivereader.hpp>
#include <bit7z/bitarchivewriter.hpp>
#include <bit7z/biterror.hpp>
#include <bit7z/bitexception.hpp>
#include <bit7z/bitfilecompressor.hpp>
#include <bit7z/bitnestedarchivereader.hpp>
#include <bit7z/bittypes.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <exception>
#include <functional>
#include <future>
#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

using namespace bit7z;
using namespace bit7z::test;
using namespace bit7z::test::filesystem;

#ifdef BIT7Z_TESTS_FILESYSTEM

namespace {
void require_extracts_to_filesystem( const BitNestedArchiveReader& info, const ExpectedItems& expectedItems ) {
    const TempTestDirectory testDir{ "test_bitinputarchive" };
    INFO( "Test directory: " << testDir )

    REQUIRE_NOTHROW( info.extractTo( testDir ) );
    for ( const auto& expectedItem : expectedItems ) {
        REQUIRE_FILESYSTEM_ITEM( expectedItem );
    }
}

void require_extracts_to_map( const BitNestedArchiveReader& info, const ExpectedItems& expectedItems ) {
    std::map< tstring, buffer_t > bufferMap;
    REQUIRE_NOTHROW( info.extractTo( bufferMap ) );
    REQUIRE( bufferMap.size() == expectedItems.size() );
    for ( const auto& expectedItem : expectedItems ) {
        INFO( "Failed while checking expected item '" << toUtf8String( expectedItem.inArchivePath ) << "'" )
        const auto& extractedItem = bufferMap.find( to_tstring( expectedItem.inArchivePath ) );
        REQUIRE( extractedItem != bufferMap.end() );
        REQUIRE( crc32( extractedItem->second ) == expectedItem.fileInfo.crc32 );
    }
}
} // namespace

#ifdef BIT7Z_AUTO_FORMAT
// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Automatic format detection is not supported",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const auto testArchive = GENERATE(
        as< TestInputFormat >(),
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "zip", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Archive format: " << testArchive.extension ) {
        const fs::path arcFileName = "nested.tar." + testArchive.extension;

        TestType inputArchive{};
        getInputArchive( arcFileName, inputArchive );
        const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, testArchive.format );

        REQUIRE_THROWS( BitNestedArchiveReader{ test::sevenzipLib(), outerArchive, BitFormat::Auto } );
    }
}
#endif

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Opening a nested archive with an unsupported format fails with UnsupportedOperation",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    // BitFormat::Zip's handler doesn't implement IArchiveOpenSeq at all (unlike Tar), so opening
    // it sequentially must fail structurally, regardless of what bytes are actually nested there.
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Zip );

    REQUIRE_THROWS_CODE( innerArchive.test(), BitError::UnsupportedOperation );
    REQUIRE( innerArchive.openCount() == 0 );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Reading nested archives",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const auto testArchive = GENERATE(
        as< TestInputFormat >(),
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "zip", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Archive format: " << testArchive.extension ) {
        const fs::path arcFileName = "nested.tar." + testArchive.extension;

        TestType inputArchive{};
        getInputArchive( arcFileName, inputArchive );
        const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, testArchive.format );
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );
        REQUIRE( innerArchive.itemsCount() == multipleFilesContent().fileCount );
        REQUIRE( innerArchive.openCount() == 1 );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Testing nested archives",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const auto testArchive = GENERATE(
        as< TestInputFormat >(),
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "zip", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Archive format: " << testArchive.extension ) {
        const fs::path arcFileName = "nested.tar." + testArchive.extension;

        TestType inputArchive{};
        getInputArchive( arcFileName, inputArchive );
        const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, testArchive.format );
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );
        REQUIRE_NOTHROW( innerArchive.test() );
        REQUIRE( innerArchive.openCount() == 1 );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Extracting nested archives",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const auto testArchive = GENERATE(
        as< TestInputFormat >(),
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "zip", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Archive format: " << testArchive.extension ) {
        const fs::path arcFileName = "nested.tar." + testArchive.extension;

        TestType inputArchive{};
        getInputArchive( arcFileName, inputArchive );
        const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, testArchive.format );
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

        // TODO: Test all kind of extraction targets (buffers, streams, etc.)
        require_extracts_to_filesystem( innerArchive, multipleFilesContent().items );
        REQUIRE( innerArchive.openCount() == 1 );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Extracting nested archives to a map of buffers",
    "[bitnestedarchivereader][regression]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const auto testArchive = GENERATE(
        as< TestInputFormat >(),
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "zip", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Archive format: " << testArchive.extension ) {
        const fs::path arcFileName = "nested.tar." + testArchive.extension;

        TestType inputArchive{};
        getInputArchive( arcFileName, inputArchive );
        const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, testArchive.format );
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

        // Regression test: for a TAR opened sequentially, itemsCount() reports UINT32_MAX,
        // so extractTo(outMap) must not pre-enumerate indices via itemsCount()/isItemFolder().
        require_extracts_to_map( innerArchive, multipleFilesContent().items );
        REQUIRE( innerArchive.openCount() == 1 );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Operations after a failed itemProperty should reopen the nested archive",
    "[bitnestedarchivereader][regression]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    // A far out-of-range index forces the sequential TAR handler to read past the end of the
    // (small) stream while looking for it, failing cleanly instead of finding the item.
    REQUIRE_THROWS( innerArchive.itemProperty( 999999, BitProperty::Path ) );
    REQUIRE( innerArchive.openCount() == 1 );

    // The next operation must not reuse the now-exhausted stream.
    require_extracts_to_filesystem( innerArchive, multipleFilesContent().items );
    REQUIRE( innerArchive.openCount() == 2 );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: itemProperty should reject the reserved sentinel index value",
    "[bitnestedarchivereader][regression]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    // UINT32_MAX doubles as the internal "not positioned yet" sentinel; no real archive item can
    // ever legitimately sit at that index, so it must be rejected outright, without even attempting
    // to open the nested archive (which would otherwise mistake the index for "already past it" and
    // read from a never-opened underlying archive).
    REQUIRE_THROWS_CODE(
        innerArchive.itemProperty( std::numeric_limits< std::uint32_t >::max(), BitProperty::Path ),
        BitError::InvalidIndex
    );
    REQUIRE( innerArchive.openCount() == 0 );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Reading items of nested archives",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const auto testArchive = GENERATE(
        as< TestInputFormat >(),
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "zip", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Archive format: " << testArchive.extension ) {
        const fs::path arcFileName = "nested.tar." + testArchive.extension;

        TestType inputArchive{};
        getInputArchive( arcFileName, inputArchive );
        const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, testArchive.format );
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

        // TODO: Test all kind of extraction targets (buffers, streams, etc.)
        const auto items = innerArchive.items();
        REQUIRE( items.size() == multipleFilesContent().fileCount );
        REQUIRE( innerArchive.openCount() == 1 );
        for ( const auto& item : items ) {
            if ( item.name() == italy.name ) {
                REQUIRE( item.size() == italy.size );
            } else if ( item.name() == loremIpsum.name ) {
                REQUIRE( item.size() == loremIpsum.size );
            } else {
                FAIL( "Unexpected item" );
            }
        }
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Multiple operations on nested archives",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const auto testArchive = GENERATE(
        as< TestInputFormat >(),
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "zip", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Archive format: " << testArchive.extension ) {
        const fs::path arcFileName = "nested.tar." + testArchive.extension;

        TestType inputArchive{};
        getInputArchive( arcFileName, inputArchive );
        const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, testArchive.format );
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

        REQUIRE_NOTHROW( innerArchive.test() );
        REQUIRE( innerArchive.openCount() == 1 );

        REQUIRE( innerArchive.itemsCount() == 2 );
        REQUIRE( innerArchive.openCount() == 2 );

        require_extracts_to_filesystem( innerArchive, multipleFilesContent().items );
        REQUIRE( innerArchive.openCount() == 3 );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Extracting multiple nested archives inside an archive",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "multiple_nested.7z";
    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );

    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::SevenZip );

    for ( const auto& item : outerArchive ) {
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, item.index(), BitFormat::Tar );

        REQUIRE_NOTHROW( innerArchive.test() );
        REQUIRE( innerArchive.openCount() == 1 );

        if ( item.name() == BIT7Z_STRING( "multiple_files.tar" ) ) {
            require_extracts_to_filesystem( innerArchive, multipleFilesContent().items );
        } else if ( item.name() == BIT7Z_STRING( "multiple_items.tar" ) ) {
            require_extracts_to_filesystem( innerArchive, multipleItemsContent().items );
        } else {
            FAIL( "Unexpected nested archive" );
        }

        REQUIRE( innerArchive.openCount() == 2 );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Extracting compressed archives inside an uncompressed tarball",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "reversed_tarball.tar";
    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );

    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::Tar );

    for ( const auto& item : outerArchive ) {
        const auto& format = [&item]() -> const BitInFormat& {
            const auto& ext = item.extension();
            if ( ext == BIT7Z_STRING( "gz" ) ) {
                return BitFormat::GZip;
            }
            if ( ext == BIT7Z_STRING( "bz2" ) ) {
                return BitFormat::BZip2;
            }
            return BitFormat::Xz;
        }();
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, item.index(), format );

        REQUIRE_NOTHROW( innerArchive.test() );
        REQUIRE( innerArchive.openCount() == 1 );

        require_extracts_to_filesystem( innerArchive, singleFileContent().items );
        REQUIRE( innerArchive.openCount() == 2 );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Usually, max memory limit should be above 4MB",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const auto testArchive = GENERATE(
        as< TestInputFormat >(),
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "zip", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Archive format: " << testArchive.extension ) {
        const fs::path arcFileName = "nested.tar." + testArchive.extension;

        TestType inputArchive{};
        getInputArchive( arcFileName, inputArchive );
        const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, testArchive.format );
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );
        REQUIRE( innerArchive.maxMemoryUsage() > ( 4ULL * 1024 * 1024 ) );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Extracting a deeply-nested archive",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "deeply_nested.tar";
    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );

    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::Tar );

    for ( const auto& item : outerArchive ) {
        const auto& format = [&item]() -> const BitInFormat& {
            const auto& ext = item.extension();
            if ( ext == BIT7Z_STRING( "gz" ) ) {
                return BitFormat::GZip;
            }
            if ( ext == BIT7Z_STRING( "bz2" ) ) {
                return BitFormat::BZip2;
            }
            return BitFormat::Xz;
        }();
        const BitArchiveReader tarballArchive( test::sevenzipLib(), outerArchive, item.index(), format );
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), tarballArchive, BitFormat::Tar );

        REQUIRE_NOTHROW( innerArchive.test() );
        REQUIRE( innerArchive.openCount() == 1 );

        require_extracts_to_filesystem( innerArchive, multipleFilesContent().items );
        REQUIRE( innerArchive.openCount() == 2 );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Extracting a multi-layered deeply-nested archive",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "deeply_nested.vdi";
    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );

    const BitArchiveReader layer0( test::sevenzipLib(), inputArchive, BitFormat::VDI );
    const BitArchiveReader layer1( test::sevenzipLib(), layer0, BitFormat::Mbr );
    const BitArchiveReader layer2( test::sevenzipLib(), layer1, 0, BitFormat::Ext );
    const BitArchiveReader layer3( test::sevenzipLib(), layer2, 1, BitFormat::Xz );
    const BitNestedArchiveReader layer4( test::sevenzipLib(), layer3, BitFormat::Tar );

    REQUIRE_NOTHROW( layer4.test() );
    REQUIRE( layer4.openCount() == 1 );

    require_extracts_to_filesystem( layer4, multipleFilesContent().items );
    REQUIRE( layer4.openCount() == 2 );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Operations after a failed extraction should reopen the nested archive",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    // The user callback extracts the first item, and then throws mid-extraction,
    // leaving the sequential stream partially consumed.
    buffer_t dummyBuffer;
    std::size_t extractedCount = 0;
    REQUIRE_THROWS( innerArchive.extractTo(
        [ &dummyBuffer, &extractedCount ]( const BitArchiveItem&, const tstring& ) -> buffer_t& {
            if ( ++extractedCount > 1 ) {
                throw std::runtime_error{ "failing user callback" };
            }
            return dummyBuffer;
        },
        []( const BitArchiveItem& ) -> FilterResult {
            return FilterResult::ProcessItem;
        }
    ) );
    REQUIRE( innerArchive.openCount() == 1 );

    // The next operation must not reuse the partially consumed stream.
    require_extracts_to_filesystem( innerArchive, multipleFilesContent().items );
    REQUIRE( innerArchive.openCount() == 2 );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Extracting nested archives to a directory with a filter callback",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    const TempTestDirectory outputDir{ "test_bitnestedarchivereader" };
    REQUIRE_NOTHROW( innerArchive.extractTo( outputDir, []( const BitArchiveItem& item ) -> FilterResult {
        return item.name() == italy.name ? FilterResult::ProcessItem : FilterResult::SkipItem;
    } ) );

    REQUIRE_FILESYSTEM_ITEM( ( ExpectedItem{ italy, italy.name, false } ) );
    REQUIRE_FALSE( fs::exists( fs::path{ loremIpsum.name } ) );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Extracting nested archives to a directory with a rename callback",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    const TempTestDirectory outputDir{ "test_bitnestedarchivereader" };
    const ExpectedItem renamedItem{ italy, BIT7Z_NATIVE_STRING( "renamed.svg" ), false };
    REQUIRE_NOTHROW( innerArchive.extractTo( outputDir, [ &renamedItem ]( const BitArchiveItem& item ) -> tstring {
        if ( item.name() == italy.name ) {
            return to_tstring( renamedItem.inArchivePath.native() ); // Renaming italy.svg...
        }
        return {}; // ...and skipping Lorem Ipsum.pdf.
    } ) );
    REQUIRE_FILESYSTEM_ITEM( renamedItem );
    REQUIRE_FALSE( fs::exists( fs::path{ italy.name } ) );
    REQUIRE_FALSE( fs::exists( fs::path{ loremIpsum.name } ) );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Extracting nested archives to buffers with a filter callback",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    std::map< tstring, buffer_t > bufferMap;
    auto bufferCallback = [ &bufferMap ]( const BitArchiveItem&, const tstring& path ) -> buffer_t& {
        return bufferMap[ path ];
    };
    REQUIRE_NOTHROW( innerArchive.extractTo(
        std::move( bufferCallback ),
        []( const BitArchiveItem& item ) -> FilterResult {
            return item.name() == italy.name ? FilterResult::ProcessItem : FilterResult::SkipItem;
        }
    ) );

    REQUIRE( bufferMap.size() == 1 );
    REQUIRE( crc32( bufferMap.begin()->second ) == italy.crc32 );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: extractTo with an empty ItemBufferCallback should reject without reopening",
    "[bitnestedarchivereader][regression]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    // An empty callback is guaranteed to fail regardless of stream state, so it must be rejected
    // before reopening the nested archive, not after.
    REQUIRE_THROWS_CODE(
        innerArchive.extractTo(
            ItemBufferCallback{},
            []( const BitArchiveItem& ) -> FilterResult {
                return FilterResult::ProcessItem;
            }
        ),
        BitError::NullCallback
    );
    REQUIRE( innerArchive.openCount() == 0 );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Reentrant calls into the same instance should be rejected",
    "[bitnestedarchivereader]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    buffer_t dummyBuffer;
    // The filter callback calls back into the same instance while extraction is still in
    // progress, which must be rejected instead of reopening the underlying sequential stream.
    REQUIRE_THROWS_AS( innerArchive.extractTo(
        [ &dummyBuffer ]( const BitArchiveItem&, const tstring& ) -> buffer_t& {
            return dummyBuffer;
        },
        [ &innerArchive ]( const BitArchiveItem& item ) -> FilterResult {
            ( void ) innerArchive.itemProperty( item.index(), BitProperty::Path );
            return FilterResult::ProcessItem;
        }
    ), BitException );

    // The guard must be released even though the reentrant call failed,
    // so the instance remains usable for subsequent, non-reentrant operations.
    require_extracts_to_filesystem( innerArchive, multipleFilesContent().items );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Reentrant archiveProperty calls into the same instance should be rejected",
    "[bitnestedarchivereader][regression]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    buffer_t dummyBuffer;
    // A FilterCallback calling archiveProperty() back into the same instance while extraction is
    // still in progress must be rejected too, instead of silently returning a possibly-incomplete
    // archive-level property (e.g., BitProperty::Characts for TAR is populated incrementally as
    // items are parsed during extraction, so a reentrant read could return a stale/partial value).
    REQUIRE_THROWS_AS( innerArchive.extractTo(
        [ &dummyBuffer ]( const BitArchiveItem&, const tstring& ) -> buffer_t& {
            return dummyBuffer;
        },
        [ &innerArchive ]( const BitArchiveItem& ) -> FilterResult {
            ( void ) innerArchive.archiveProperty( BitProperty::PhySize );
            return FilterResult::ProcessItem;
        }
    ), BitException );

    // The guard must be released even though the reentrant call failed,
    // so the instance remains usable for subsequent, non-reentrant operations.
    require_extracts_to_filesystem( innerArchive, multipleFilesContent().items );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: Reading items in non-decreasing index order should not reopen the nested archive",
    "[bitnestedarchivereader][regression]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    REQUIRE_NOTHROW( innerArchive.itemProperty( 0, BitProperty::Path ) );
    REQUIRE( innerArchive.openCount() == 1 );

    // Reading a later index than the last one read must not force a reopen.
    REQUIRE_NOTHROW( innerArchive.itemProperty( 1, BitProperty::Path ) );
    REQUIRE( innerArchive.openCount() == 1 );

    // Re-reading the same index must not force a reopen either.
    REQUIRE_NOTHROW( innerArchive.itemProperty( 1, BitProperty::Path ) );
    REQUIRE( innerArchive.openCount() == 1 );

    // Reading an earlier index than the last one read must force a reopen.
    REQUIRE_NOTHROW( innerArchive.itemProperty( 0, BitProperty::Path ) );
    REQUIRE( innerArchive.openCount() == 2 );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: itemsCount() result is cached across calls",
    "[bitnestedarchivereader][regression]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const fs::path arcFileName = "nested.tar.gz";

    TestType inputArchive{};
    getInputArchive( arcFileName, inputArchive );
    const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

    REQUIRE( innerArchive.itemsCount() == multipleFilesContent().fileCount );
    REQUIRE( innerArchive.openCount() == 1 );

    // A second call must hit the cache: no recomputation, no extra reopen of the sequential stream.
    REQUIRE( innerArchive.itemsCount() == multipleFilesContent().fileCount );
    REQUIRE( innerArchive.openCount() == 1 );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEMPLATE_TEST_CASE(
    "BitNestedArchiveReader: itemsCount() of an empty nested archive is cached across calls",
    "[bitnestedarchivereader][regression]",
    tstring,
    buffer_t,
    stream_t
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const auto testArchive = GENERATE(
        as< TestInputFormat >(),
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "zip", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Archive format: " << testArchive.extension ) {
        const fs::path arcFileName = "empty_nested.tar." + testArchive.extension;

        TestType inputArchive{};
        getInputArchive( arcFileName, inputArchive );
        const BitArchiveReader outerArchive( test::sevenzipLib(), inputArchive, testArchive.format );
        const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Tar );

        // Regression test: a legitimately empty item count must still be cached
        // (it must not be mistaken for "not cached yet" and recomputed every time).
        REQUIRE( innerArchive.itemsCount() == emptyContent().fileCount );
        REQUIRE( innerArchive.openCount() == 1 );

        // Poisons mLastReadItem via an unrelated operation, so that only a truly cached
        // itemsCount() (not a recomputed one) can avoid forcing a further reopen below.
        require_extracts_to_filesystem( innerArchive, emptyContent().items );
        REQUIRE( innerArchive.openCount() == 1 );

        REQUIRE( innerArchive.itemsCount() == emptyContent().fileCount );
        REQUIRE( innerArchive.openCount() == 1 );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: itemsCount() opens the archive before trusting the nested format's "
    "reported item count",
    "[bitnestedarchivereader]"
) {
    // SWF is the one nested-openable format whose handler reports 0 before Open() (a real,
    // empty tag list) instead of a hardcoded constant or bit7z's kItemsCountUnset sentinel:
    // exactly the case itemsCount() must open the archive to resolve correctly.
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "valid" };
    const TempDirectory outDir{ "test_bitnestedarchivereader" };

    const auto outArchive = outDir.path() / "valid.swf.gz";
    const BitFileCompressor compressor{ test::sevenzipLib(), BitFormat::GZip };
    const std::vector< tstring > inPaths{ BIT7Z_STRING( "valid.swf" ) };
    REQUIRE_NOTHROW( compressor.compress( inPaths, to_tstring( outArchive.native() ) ) );

    const BitArchiveReader outerArchive( test::sevenzipLib(), to_tstring( outArchive.native() ), BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::Swf );

    // valid.swf has 20 tags; itemsCount() must return that, not a stale 0 cached before the archive was ever opened.
    REQUIRE( innerArchive.itemsCount() == 20 );
    REQUIRE( innerArchive.openCount() == 1 );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: itemsCount() doesn't open the archive when the nested format's "
    "unopened handler already reports a trustworthy count",
    "[bitnestedarchivereader]"
) {
    // Unlike SWF, GZip's handler hardcodes GetNumberOfItems() to 1 regardless of Open() state,
    // so itemsCount() must not pay for an open to get an answer it already has for free.
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "valid" };
    const TempDirectory outDir{ "test_bitnestedarchivereader" };

    const auto outArchive = outDir.path() / "valid.gz.gz";
    const BitFileCompressor compressor{ test::sevenzipLib(), BitFormat::GZip };
    const std::vector< tstring > inPaths{ BIT7Z_STRING( "valid.gz" ) };
    REQUIRE_NOTHROW( compressor.compress( inPaths, to_tstring( outArchive.native() ) ) );

    const BitArchiveReader outerArchive( test::sevenzipLib(), to_tstring( outArchive.native() ), BitFormat::GZip );
    const BitNestedArchiveReader innerArchive( test::sevenzipLib(), outerArchive, BitFormat::GZip );

    REQUIRE( innerArchive.itemsCount() == 1 );
    REQUIRE( innerArchive.openCount() == 0 );
}

#endif // BIT7Z_TESTS_FILESYSTEM

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: Opening a nested archive with the wrong format reports an invalid archive",
    "[bitnestedarchivereader]"
) {
    const Bit7zLibrary& lib = test::sevenzipLib();

    // A ZIP archive storing as it is an item that isn't a GZip archive.
    const buffer_t content( 1024, static_cast< byte_t >( 'A' ) ); // NOLINT(*-magic-numbers)
    BitArchiveWriter writer{ lib, BitFormat::Zip };
    writer.setCompressionLevel( BitCompressionLevel::None );
    writer.addFile( content, BIT7Z_STRING( "content.txt" ) );
    buffer_t zipBuffer;
    writer.compressTo( zipBuffer );

    const BitArchiveReader parentArchive{ lib, zipBuffer, BitFormat::Zip };
    const BitNestedArchiveReader nestedArchive{ lib, parentArchive, BitFormat::GZip };

    // This behavior is similar to opening a non-nested archive with the wrong format.
    // Rather than throwing with the GZip handler's opaque S_FALSE value, we report a more specific error.
    REQUIRE_THROWS_CODE( nestedArchive.test(), BitFailureSource::InvalidArchive );
}

#ifdef BIT7Z_TESTS_FILESYSTEM

namespace {
// Returns the error code of the BitException that the operation throws, or an empty code if there is no exception.
// Note: this is for code where assertions cannot run (e.g., in runDetached).
auto errorCodeOf( const std::function< void() >& operation ) -> std::error_code {
    try {
        operation();
    } catch ( const BitException& exception ) {
        return exception.code();
    }
    return {};
}

// Reasonable value: a passing test should take a second or so, while a regression never ends.
constexpr auto kHangTimeout = std::chrono::seconds( 60 );

/* Runs the given operation on a detached thread, passing it its own library, and returns the result or rethrows
 * the exception. If a blocking regression is encountered, the test fails on timeout instead of becoming unresponsive.
 * The thread retains ownership of the resources it uses (e.g., the library, as in the BufferQueue threading tests). */
template< typename Operation >
auto runDetached( Operation operation ) -> decltype( operation( std::declval< const Bit7zLibrary& >() ) ) {
    using Result = decltype( operation( std::declval< const Bit7zLibrary& >() ) );
    auto result = std::make_shared< std::promise< Result > >();
    auto resultFuture = result->get_future();

    std::thread worker( [ result, operation ]() -> void { // NOSONAR
        try {
            // The thread might survive the main test app, so we can't use sevenzipLib(), as it is destroyed on exit.
            const Bit7zLibrary lib{ test::sevenzipLibPath() };
            result->set_value( operation( lib ) );
        } catch ( ... ) {
            result->set_exception( std::current_exception() );
        }
    } );
    worker.detach(); // NOSONAR

    REQUIRE( resultFuture.wait_for( kHangTimeout ) == std::future_status::ready );
    return resultFuture.get();
}

struct InvalidArchiveRead {
    std::error_code error;
    std::uint64_t itemSize;
    std::uint64_t parentProgress;
    std::uint64_t queueSize;
};

using NestedArchiveOperation = std::function< void( const BitNestedArchiveReader& ) >;

/* Reads, with the given format and operation, an item that is not an archive.
 * Requires an invalid archive error before the parent archive extracts the whole item. */
void requireEarlyInvalidArchiveError( const BitInFormat& format, const NestedArchiveOperation& operation ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    // Note: the detached thread can outlive this function. The reference to the format stays valid because the callers
    // always use the global BitFormat constants.
    const auto result = runDetached( [ &format, operation ]( const Bit7zLibrary& lib ) -> InvalidArchiveRead {
        BitArchiveReader parentArchive{ lib, BIT7Z_STRING( "not_archive.zip" ), BitFormat::Zip };
        InvalidArchiveRead readResult{};
        readResult.itemSize = parentArchive.itemProperty( 0, BitProperty::Size ).getUInt64();

        // Note: the extraction can use this variable until the end of the reader's destructor. Thus, it comes first.
        std::atomic< std::uint64_t > parentProgress{ 0 };
        parentArchive.setProgressCallback( [ &parentProgress ]( std::uint64_t progress ) -> bool {
            parentProgress = progress;
            return true;
        } );

        BitNestedArchiveReader nestedArchive{ lib, parentArchive, format };
        // Note: this value is too small. Thus, the reader uses its minimum.
        nestedArchive.setMaxMemoryUsage( 0 );

        readResult.error = errorCodeOf( [ &nestedArchive, &operation ]() -> void {
            operation( nestedArchive );
        } );
        readResult.queueSize = nestedArchive.maxMemoryUsage();
        readResult.parentProgress = parentProgress;
        return readResult;
    } );
    // Note: if the queue can hold the item, the parent archive can extract the whole item before the failure.
    REQUIRE( result.queueSize < result.itemSize );
    REQUIRE( result.error == BitFailureSource::InvalidArchive );
    REQUIRE( result.parentProgress < result.itemSize );
}
} // namespace

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: Reading an item that is not an archive fails without extracting the whole item",
    "[bitnestedarchivereader][threading]"
) {
    const auto testArchive = []( const BitNestedArchiveReader& nestedArchive ) -> void {
        nestedArchive.test();
    };

    // Note: the TAR handler does not fail. It finds no items, and reports an error in the headers.
    SECTION( "Testing it as a TAR archive" ) {
        requireEarlyInvalidArchiveError( BitFormat::Tar, testArchive );
    }

    SECTION( "Extracting it as a TAR archive" ) {
        requireEarlyInvalidArchiveError( BitFormat::Tar, []( const BitNestedArchiveReader& nestedArchive ) -> void {
            std::map< tstring, buffer_t > nestedItems;
            nestedArchive.extractTo( nestedItems );
        } );
    }

    SECTION( "Extracting it as a TAR archive with a filter" ) {
        // Note: without items, no item matches the filter, but this is not the cause of the failure.
        requireEarlyInvalidArchiveError( BitFormat::Tar, []( const BitNestedArchiveReader& nestedArchive ) -> void {
            buffer_t content;
            nestedArchive.extractTo(
                [ &content ]( const BitArchiveItem&, const tstring& ) -> buffer_t& { return content; },
                []( const BitArchiveItem& ) -> FilterResult { return FilterResult::ProcessItem; }
            );
        } );
    }

    SECTION( "Testing it as a GZip archive" ) {
        // Note: the GZip handler fails when it opens the data.
        requireEarlyInvalidArchiveError( BitFormat::GZip, testArchive );
    }

    SECTION( "Testing it as an XZ archive" ) {
        // Note: the XZ handler does not check the data when it opens the data. It fails when it extracts the data.
        requireEarlyInvalidArchiveError( BitFormat::Xz, testArchive );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: Reading the whole nested archive reports the parent archive's corrupted item",
    "[bitnestedarchivereader]"
) {
    const Bit7zLibrary& lib = test::sevenzipLib();
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "corrupted" };

    /* Note: the TAR archive is valid, but one byte is wrong, in the content of its item, or in the last zero-filled
     * record. Thus, the ZIP archive fails only at the end of its own item, on its CRC. The TAR handler handles a wrong
     * last record as data after the end of the archive, and stops before the end of the ZIP archive's item.
     * The item is large, and reading its header does not read all of it. */
    const bool isLastRecordWrong = GENERATE( false, true );
    const tstring arcFileName = isLastRecordWrong
                                    ? BIT7Z_STRING( "corrupted_nested_end.tar.zip" )
                                    : BIT7Z_STRING( "corrupted_nested.tar.zip" );
    INFO( "Archive: " << Catch::StringMaker< tstring >::convert( arcFileName ) )
    const BitArchiveReader parentArchive{ lib, arcFileName, BitFormat::Zip };
    REQUIRE_THROWS_CODE( parentArchive.test(), BitFailureSource::CRCError );

    const BitNestedArchiveReader nestedArchive{ lib, parentArchive, BitFormat::Tar };

    buffer_t itemBuffer;
    const auto toItemBuffer = [ &itemBuffer ]( const BitArchiveItem&, const tstring& ) -> buffer_t& {
        return itemBuffer;
    };

    SECTION( "Testing it" ) {
        REQUIRE_THROWS_CODE( nestedArchive.test(), BitFailureSource::CRCError );
    }

    SECTION( "Extracting it" ) {
        std::map< tstring, buffer_t > nestedItems;
        REQUIRE_THROWS_CODE( nestedArchive.extractTo( nestedItems ), BitFailureSource::CRCError );
    }

    SECTION( "Extracting it to buffers" ) {
        REQUIRE_THROWS_CODE(
            nestedArchive.extractTo(
                toItemBuffer,
                FilterCallback{}
            ),
            BitFailureSource::CRCError
        );
    }

    SECTION( "Extracting it to the filesystem" ) {
        const TempTestDirectory outputDir{ "test_bitnestedarchivereader" };
        REQUIRE_THROWS_CODE( nestedArchive.extractTo( outputDir ), BitFailureSource::CRCError );
    }

    SECTION( "Extracting it to the filesystem with a filter" ) {
        const TempTestDirectory outputDir{ "test_bitnestedarchivereader" };
        REQUIRE_THROWS_CODE(
            nestedArchive.extractTo( outputDir, []( const BitArchiveItem& ) -> FilterResult {
                return FilterResult::ProcessItem;
            } ),
            BitFailureSource::CRCError
        );
    }

    SECTION( "Extracting it to the filesystem with a rename callback" ) {
        const TempTestDirectory outputDir{ "test_bitnestedarchivereader" };
        REQUIRE_THROWS_CODE(
            nestedArchive.extractTo( outputDir, []( const BitArchiveItem& item ) -> tstring {
                return item.path();
            } ),
            BitFailureSource::CRCError
        );
    }

    SECTION( "Extracting none of its items" ) {
        /* No item matching the filter is the nested archive's own failure: the parent archive's is reported instead
         * only if the TAR handler read up to the end of the item, i.e., not if it took the corrupted last record for
         * data after the end of the archive. */
        const TempTestDirectory outputDir{ "test_bitnestedarchivereader" };
        const auto extractNone = [ &nestedArchive, &outputDir ]() -> void {
            nestedArchive.extractTo( outputDir, []( const BitArchiveItem& ) -> FilterResult {
                return FilterResult::SkipItem;
            } );
        };
        if ( isLastRecordWrong ) {
            REQUIRE_THROWS_CODE( extractNone(), BitError::NoMatchingItems );
        } else {
            REQUIRE_THROWS_CODE( extractNone(), BitFailureSource::CRCError );
        }
    }

    SECTION( "Extracting none of its items to buffers" ) {
        // As when extracting none of its items to the filesystem.
        const auto extractNone = [ &nestedArchive, &toItemBuffer ]() -> void {
            nestedArchive.extractTo( toItemBuffer, []( const BitArchiveItem& ) -> FilterResult {
                return FilterResult::SkipItem;
            } );
        };
        if ( isLastRecordWrong ) {
            REQUIRE_THROWS_CODE( extractNone(), BitError::NoMatchingItems );
        } else {
            REQUIRE_THROWS_CODE( extractNone(), BitFailureSource::CRCError );
        }
        REQUIRE( itemBuffer.empty() );
    }

    SECTION( "Reading its first item's header only" ) {
        // Note: the parent archive finds the CRC error only at the end of the item. This operation stops before it.
        REQUIRE( nestedArchive.itemProperty( 0, BitProperty::Path ).getString() == BIT7Z_STRING( "clouds.jpg" ) );
    }

    SECTION( "Canceling its extraction" ) {
        // Note: the extraction stops after the first item's header, and does not wait for the parent archive.
        REQUIRE_THROWS_CODE(
            nestedArchive.extractTo(
                toItemBuffer,
                []( const BitArchiveItem& ) -> FilterResult {
                    return FilterResult::AbortOperation;
                }
            ),
            std::errc::operation_canceled
        );
    }

    // Note: the corrupted item is not the cause of a callback's failure. Thus, the reader reports this failure.
    SECTION( "Throwing a system error from the buffer callback" ) {
        // Note: compared as an error code, not as a condition, which the parent archive's CRC error is equivalent to.
        const auto callbackError = std::make_error_code( std::errc::no_space_on_device );
        REQUIRE_THROWS_CODE(
            nestedArchive.extractTo(
                [ &callbackError ]( const BitArchiveItem&, const tstring& ) -> buffer_t& {
                    throw std::system_error( callbackError );
                },
                FilterCallback{}
            ),
            callbackError
        );
    }

    SECTION( "Throwing a BitException from the buffer callback" ) {
        REQUIRE_THROWS_CODE(
            nestedArchive.extractTo(
                []( const BitArchiveItem&, const tstring& ) -> buffer_t& {
                    throw BitException( "No buffer for the item", BitError::Fail );
                },
                FilterCallback{}
            ),
            BitError::Fail
        );
    }

    SECTION( "Reading it again from a callback" ) {
        REQUIRE_THROWS_CODE(
            nestedArchive.extractTo(
                toItemBuffer,
                [ &nestedArchive ]( const BitArchiveItem& ) -> FilterResult {
                    nestedArchive.test(); // Rejected, as a reentrant call.
                    return FilterResult::ProcessItem;
                }
            ),
            BitError::Fail
        );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: Reading a nested SWF file reports the parent archive's corrupted item",
    "[bitnestedarchivereader]"
) {
    // Note: the SWF handler reads all the file when it opens the file, and then releases the stream.
    const Bit7zLibrary& lib = test::sevenzipLib();
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "corrupted" };
    const BitArchiveReader parentArchive{ lib, BIT7Z_STRING( "corrupted_nested.swf.zip" ), BitFormat::Zip };
    REQUIRE_THROWS_CODE( parentArchive.test(), BitFailureSource::CRCError );

    const BitNestedArchiveReader nestedArchive{ lib, parentArchive, BitFormat::Swf };

    SECTION( "Testing it" ) {
        REQUIRE_THROWS_CODE( nestedArchive.test(), BitFailureSource::CRCError );
    }

    SECTION( "Extracting it" ) {
        std::map< tstring, buffer_t > nestedItems;
        REQUIRE_THROWS_CODE( nestedArchive.extractTo( nestedItems ), BitFailureSource::CRCError );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: Reading the nested archive reports its own failure "
    "if it fails before reaching the end of the parent archive's corrupted item",
    "[bitnestedarchivereader]"
) {
    // Note: the GZip archive fails near its start. The ZIP archive fails only at the item's end, on its CRC.
    const Bit7zLibrary& lib = test::sevenzipLib();
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "corrupted" };
    const BitArchiveReader parentArchive{ lib, BIT7Z_STRING( "corrupted_nested.gz.zip" ), BitFormat::Zip };
    REQUIRE_THROWS_CODE( parentArchive.test(), BitFailureSource::CRCError );

    const BitNestedArchiveReader nestedArchive{ lib, parentArchive, BitFormat::GZip };

    SECTION( "Testing it" ) {
        REQUIRE_THROWS_CODE( nestedArchive.test(), BitFailureSource::DataError );
    }

    SECTION( "Extracting it" ) {
        std::map< tstring, buffer_t > nestedItems;
        REQUIRE_THROWS_CODE( nestedArchive.extractTo( nestedItems ), BitFailureSource::DataError );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: Reading the nested archive reports the parent archive failing to extract it",
    "[bitnestedarchivereader]"
) {
    const Bit7zLibrary& lib = test::sevenzipLib();
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "encrypted" };

    // Note: without the password, the parent archive cannot extract the item. Thus, its format is not important.
    constexpr std::uint32_t kEncryptedItemIndex = 1;
    const BitArchiveReader parentArchive{ lib, BIT7Z_STRING( "encrypted.aes256.zip" ), BitFormat::Zip };
    constexpr auto parentError = BitFailureSource::WrongPassword;
    REQUIRE_THROWS_CODE( parentArchive.testItem( kEncryptedItemIndex ), parentError );

    const BitNestedArchiveReader nestedArchive{ lib, parentArchive, kEncryptedItemIndex, BitFormat::Tar };

    SECTION( "Reading an item's property" ) {
        REQUIRE_THROWS_CODE( static_cast< void >( nestedArchive.itemProperty( 0, BitProperty::Path ) ), parentError );
    }

    SECTION( "Counting its items" ) {
        REQUIRE_THROWS_CODE( static_cast< void >( nestedArchive.itemsCount() ), parentError );
    }

    SECTION( "Listing its items" ) {
        REQUIRE_THROWS_CODE( static_cast< void >( nestedArchive.items() ), parentError );
    }

    SECTION( "Testing it" ) {
        REQUIRE_THROWS_CODE( nestedArchive.test(), parentError );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: An exception a callback of the parent archive throws is rethrown as it is",
    "[bitnestedarchivereader]"
) {
    const Bit7zLibrary& lib = test::sevenzipLib();
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    BitArchiveReader parentArchive{ lib, BIT7Z_STRING( "nested.tar.zip" ), BitFormat::Zip };
    // Note: this is not an std::exception, but the thread that extracts the parent archive must also catch it.
    parentArchive.setFileCallback( []( const tstring& ) -> void {
        throw 42; // NOLINT(*-exception-baseclass, *-magic-numbers)
    } );

    const BitNestedArchiveReader nestedArchive{ lib, parentArchive, BitFormat::Tar };
    REQUIRE_THROWS_AS( nestedArchive.test(), int );
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: The parent archive's progress callback can cancel awaiting the rest of the item",
    "[bitnestedarchivereader][threading]"
) {
    struct CanceledRead {
        std::error_code error;
        std::uint64_t parentProgress;
        std::uint64_t itemSize;
        std::uint64_t queueSize;
    };

    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const auto result = runDetached( []( const Bit7zLibrary& lib ) -> CanceledRead {
        /* Note: the TAR archive is small, and the data after its end is not zero-filled. Thus, the TAR handler stops at
         * the start of the item, and the reader then awaits the rest, to get the ZIP archive's check of the item. */
        BitArchiveReader parentArchive{ lib, BIT7Z_STRING( "trailing_data.tar.zip" ), BitFormat::Zip };
        CanceledRead readResult{};
        readResult.itemSize = parentArchive.itemProperty( 0, BitProperty::Size ).getUInt64();

        // Note: the extraction can use this variable until the end of the reader's destructor. Thus, it comes first.
        std::atomic< std::uint64_t > parentProgress{ 0 };

        BitNestedArchiveReader nestedArchive{ lib, parentArchive, BitFormat::Tar };
        // Note: this value is too small. Thus, the reader uses its minimum.
        nestedArchive.setMaxMemoryUsage( 0 );
        readResult.queueSize = nestedArchive.maxMemoryUsage();

        // Note: the queue holds less than half of the item. Thus, the parent archive makes this progress only while the
        // reader awaits the rest of the item.
        const std::uint64_t awaitingProgress = readResult.itemSize / 2;
        parentArchive.setProgressCallback(
            [ &parentProgress, awaitingProgress ]( std::uint64_t progress ) -> bool {
                parentProgress = progress;
                return progress <= awaitingProgress;
            }
        );

        readResult.error = errorCodeOf( [ &nestedArchive ]() -> void { nestedArchive.test(); } );
        readResult.parentProgress = parentProgress;
        return readResult;
    } );
    // Note: checked here, as assertions can't run on runDetached's thread.
    REQUIRE( result.queueSize < result.itemSize / 2 );
    REQUIRE( result.error == std::errc::operation_canceled );
    REQUIRE( result.parentProgress < result.itemSize );
}

/* Regression test: when a nested archive was only partially read (e.g., just an item's header), releasing it waited
 * indefinitely for the parent archive's extraction, blocked by a full queue that was no longer being read.
 * A nested archive is released when the reader is destroyed, and when it is opened again to read a previous item. */
// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: Releasing a nested archive read in part doesn't wait for the parent archive's extraction",
    "[bitnestedarchivereader][regression][threading]"
) {
    struct ReadResult {
        tstring firstItemPath;
        std::uint64_t firstItemSize;
        std::uint64_t queueSize;
    };

    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };

    const bool reopening = GENERATE( false, true );

    DYNAMIC_SECTION( ( reopening ? "Opening the nested archive again" : "Destroying the reader" ) ) {
        const auto result = runDetached( [ reopening ]( const Bit7zLibrary& lib ) -> ReadResult {
            const BitArchiveReader parentArchive{ lib, BIT7Z_STRING( "large_nested.tar.zip" ), BitFormat::Zip };

            ReadResult readResult{};
            {
                BitNestedArchiveReader nestedArchive{ lib, parentArchive, BitFormat::Tar };
                // Note: this value is too small. Thus, the reader uses its minimum.
                nestedArchive.setMaxMemoryUsage( 0 );
                readResult.queueSize = nestedArchive.maxMemoryUsage();
                if ( reopening ) {
                    // Reading a previous item's property afterward opens the nested archive again.
                    static_cast< void >( nestedArchive.itemProperty( 1, BitProperty::Path ) );
                }
                // Reading only the first item's header leaves most of the parent archive's item to extract.
                readResult.firstItemPath = nestedArchive.itemProperty( 0, BitProperty::Path ).getString();
                readResult.firstItemSize = nestedArchive.itemProperty( 0, BitProperty::Size ).getUInt64();
            }
            return readResult;
        } );
        // A regression shows only if the data left to extract can't all fit in the queue, i.e., if an item can't.
        REQUIRE( result.queueSize < result.firstItemSize );
        REQUIRE( result.firstItemPath == BIT7Z_STRING( "first.bin" ) );
    }
}

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "BitNestedArchiveReader: Skipping all the items doesn't wait for an extraction that did not start",
    "[bitnestedarchivereader][threading]"
) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "extraction" / "nested" };
    const TempDirectory outputDir{ "test_bitnestedarchivereader" };
    const tstring outDir = outputDir;

    const auto error = runDetached( [ outDir ]( const Bit7zLibrary& lib ) -> std::error_code {
        const BitArchiveReader parentArchive{ lib, BIT7Z_STRING( "nested.xz.zip" ), BitFormat::Zip };
        const BitNestedArchiveReader nestedArchive{ lib, parentArchive, BitFormat::Xz };

        // Note: the XZ handler reads no data when it opens the archive. Because the callback skips the only item,
        // nothing reads the nested archive, and the parent archive's extraction does not start.
        return errorCodeOf( [ &nestedArchive, &outDir ]() -> void {
            nestedArchive.extractTo( outDir, []( const BitArchiveItem& ) -> tstring { return {}; } );
        } );
    } );
    REQUIRE( error == std::error_code{} );
    REQUIRE( fs::is_empty( outputDir.path() ) );
}

#endif // BIT7Z_TESTS_FILESYSTEM
