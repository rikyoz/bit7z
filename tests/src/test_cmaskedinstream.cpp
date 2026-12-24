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
#include "utils/faultyinstream.hpp"
#include "utils/stream.hpp"

#include <bit7z/bitwindows.hpp>
#include <bit7z/bittypes.hpp>
#include <internal/cbufferinstream.hpp>
#include <internal/cmaskedinstream.hpp>
#include <internal/util.hpp>

#include <7zip/IStream.h>

#include <cstdint>
#include <limits>
#include <string>

using bit7z::buffer_t;
using bit7z::CBufferInStream;
using bit7z::CMaskedInStream;
using bit7z::test::asBytes;
using bit7z::test::FaultyInStream;
using bit7z::test::readOnce;

namespace {
/**
 * @brief Reads data from a position of a stream, with only one call to Read().
 *
 * @param inStream the stream to read.
 * @param position the position of the first byte to read.
 * @param size     the maximum number of bytes to read.
 *
 * @return the data that the stream gives.
 */
auto readAt( IInStream& inStream, Int64 position, UInt32 size ) -> std::string {
    REQUIRE( inStream.Seek( position, STREAM_SEEK_SET, nullptr ) == S_OK );
    return readOnce( inStream, size );
}
} // namespace

TEST_CASE( "CMaskedInStream: Reading a masked stream", "[cmaskedinstream][reading]" ) {
    const buffer_t buffer = asBytes( "0123456789" );
    const auto baseStream = bit7z::make_com< CBufferInStream, IInStream >( buffer );
    CMaskedInStream inStream{ baseStream, 3, 4 }; // The mask is "3456".

    SECTION( "Reading the full stream" ) {
        REQUIRE( readAt( inStream, 0, 10 ) == std::string( "012\0\0\0\0" "789", 10 ) );
    }

    SECTION( "Reading before the mask" ) {
        REQUIRE( readAt( inStream, 0, 3 ) == "012" );
    }

    SECTION( "Reading after the mask" ) {
        REQUIRE( readAt( inStream, 7, 3 ) == "789" );
    }

    SECTION( "Reading the start of the mask" ) {
        REQUIRE( readAt( inStream, 1, 3 ) == std::string( "12\0", 3 ) );
    }

    SECTION( "Reading the end of the mask" ) {
        REQUIRE( readAt( inStream, 6, 3 ) == std::string( "\0" "78", 3 ) );
    }

    SECTION( "Reading in the mask" ) {
        REQUIRE( readAt( inStream, 4, 2 ) == std::string( 2, '\0' ) );
    }

    SECTION( "Reading the whole mask" ) {
        REQUIRE( readAt( inStream, 3, 4 ) == std::string( 4, '\0' ) );
    }

    SECTION( "Reading after the end of the stream" ) {
        REQUIRE( readAt( inStream, 8, 5 ) == "89" );
        REQUIRE( readOnce( inStream, 5 ).empty() );
    }

    SECTION( "Consecutive reads continue from the position of the base stream" ) {
        REQUIRE( inStream.Seek( 0, STREAM_SEEK_SET, nullptr ) == S_OK );
        REQUIRE( readOnce( inStream, 2 ) == "01" );
        REQUIRE( readOnce( inStream, 3 ) == std::string( "2\0\0", 3 ) );
        REQUIRE( readOnce( inStream, 5 ) == std::string( "\0\0" "789", 5 ) );
    }

    SECTION( "The masked stream does not change the base stream" ) {
        REQUIRE( readAt( inStream, 0, 10 ) == std::string( "012\0\0\0\0" "789", 10 ) );
        REQUIRE( readAt( *baseStream, 0, 10 ) == "0123456789" );
    }

    SECTION( "Reading without the processed size" ) {
        std::string result( 5, 'x' );
        REQUIRE( inStream.Seek( 1, STREAM_SEEK_SET, nullptr ) == S_OK );
        REQUIRE( inStream.Read( &result[ 0 ], 5, nullptr ) == S_OK );
        REQUIRE( result == std::string( "12\0\0\0", 5 ) );
    }
}

TEST_CASE( "CMaskedInStream: Seeking a masked stream", "[cmaskedinstream][seeking]" ) {
    const buffer_t buffer = asBytes( "0123456789" );
    const auto baseStream = bit7z::make_com< CBufferInStream, IInStream >( buffer );
    CMaskedInStream inStream{ baseStream, 3, 4 };
    UInt64 newPosition{ 0 };

    // The position of the masked stream is the position of the base stream.
    REQUIRE( inStream.Seek( 0, STREAM_SEEK_END, &newPosition ) == S_OK );
    REQUIRE( newPosition == 10 );

    REQUIRE( inStream.Seek( -4, STREAM_SEEK_CUR, &newPosition ) == S_OK );
    REQUIRE( newPosition == 6 );

    UInt64 basePosition{ 0 };
    REQUIRE( baseStream->Seek( 0, STREAM_SEEK_CUR, &basePosition ) == S_OK );
    REQUIRE( basePosition == 6 );

    REQUIRE( baseStream->Seek( 2, STREAM_SEEK_SET, nullptr ) == S_OK );
    REQUIRE( readOnce( inStream, 3 ) == std::string( "2\0\0", 3 ) );
}

TEST_CASE( "CMaskedInStream: Masks at the limits of the stream positions", "[cmaskedinstream][reading]" ) {
    const buffer_t buffer = asBytes( "0123456789" );
    const auto baseStream = bit7z::make_com< CBufferInStream, IInStream >( buffer );

    SECTION( "A mask at the start of the stream" ) {
        CMaskedInStream inStream{ baseStream, 0, 2 };
        REQUIRE( readAt( inStream, 0, 10 ) == std::string( "\0\0" "23456789", 10 ) );
    }

    SECTION( "A mask that continues after the end of the stream" ) {
        CMaskedInStream inStream{ baseStream, 8, 100 };
        REQUIRE( readAt( inStream, 0, 10 ) == std::string( "01234567\0\0", 10 ) );
    }

    SECTION( "An empty mask" ) {
        CMaskedInStream inStream{ baseStream, 3, 0 };
        REQUIRE( readAt( inStream, 0, 10 ) == "0123456789" );
    }

    SECTION( "A mask that continues after the maximum position" ) {
        constexpr auto kMaxPosition = ( std::numeric_limits< std::uint64_t >::max )();
        CMaskedInStream inStream{ baseStream, 5, kMaxPosition };
        REQUIRE( readAt( inStream, 0, 10 ) == std::string( "01234\0\0\0\0\0", 10 ) );
    }
}

TEST_CASE( "CMaskedInStream: Failures of the base stream", "[cmaskedinstream][reading]" ) {
    const buffer_t buffer = asBytes( "0123456789" );

    SECTION( "The position of the base stream is not available" ) {
        const auto baseStream = bit7z::make_com< FaultyInStream >( buffer );
        CMaskedInStream inStream{ baseStream, 3, 4 };
        baseStream->setSeekResult( E_FAIL );

        std::string result( 4, 'x' );
        UInt32 processedSize{ 1 };
        REQUIRE( inStream.Read( &result[ 0 ], 4, &processedSize ) == E_FAIL );
        REQUIRE( processedSize == 0 );
        REQUIRE( result == "xxxx" );
    }

    SECTION( "A read error does not show the data of the mask" ) {
        const auto baseStream = bit7z::make_com< FaultyInStream >( buffer );
        CMaskedInStream inStream{ baseStream, 3, 4 };
        baseStream->setReadResult( E_FAIL );

        std::string result( 10, 'x' );
        UInt32 processedSize{ 0 };
        REQUIRE( inStream.Read( &result[ 0 ], 10, &processedSize ) == E_FAIL );
        REQUIRE( processedSize == 10 );
        REQUIRE( result == std::string( "012\0\0\0\0" "789", 10 ) );
    }

    SECTION( "An incorrect processed size does not move the mask after the data" ) {
        const auto baseStream = bit7z::make_com< FaultyInStream >( buffer );
        CMaskedInStream inStream{ baseStream, 3, 4 };
        baseStream->setExtraProcessedSize( 10 );

        // The read gives 2 bytes, but the base stream gives 12 as the processed size.
        // The bytes after the 2 bytes are not data of the read: the masked stream must not change them.
        std::string result( 10, 'x' );
        REQUIRE( inStream.Seek( 1, STREAM_SEEK_SET, nullptr ) == S_OK );
        UInt32 processedSize{ 0 };
        REQUIRE( inStream.Read( &result[ 0 ], 2, &processedSize ) == S_OK );
        REQUIRE( result == std::string( "12xxxxxxxx", 10 ) );
    }
}
