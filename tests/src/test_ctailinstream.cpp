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
#include "utils/faultyinstream.hpp"
#include "utils/stream.hpp"

#include <bit7z/bitexception.hpp>
#include <bit7z/bitwindows.hpp>
#include <bit7z/bittypes.hpp>
#include <internal/cbufferinstream.hpp>
#include <internal/ctailinstream.hpp>
#include <internal/util.hpp>

#include <7zip/IStream.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <limits>

using bit7z::buffer_t;
using bit7z::CBufferInStream;
using bit7z::CTailInStream;
using bit7z::test::asBytes;
using bit7z::test::FaultyInStream;
using bit7z::test::readOnce;

TEST_CASE( "CTailInStream: Seeking a tail stream", "[ctailinstream][seeking]" ) {
    const buffer_t buffer = asBytes( "0123456789" );
    const auto baseStream = bit7z::make_com< CBufferInStream, IInStream >( buffer );
    CTailInStream inStream{ baseStream, 4 }; // The tail stream is "456789".
    UInt64 newPosition{ 0 };

    SECTION( "Invalid seek origin" ) {
        const UInt32 invalidOrigin = GENERATE( 3u, 42u, 258u, std::numeric_limits< UInt32 >::max() );
        REQUIRE( inStream.Seek( 0, invalidOrigin, &newPosition ) == STG_E_INVALIDFUNCTION );
        REQUIRE( newPosition == 0 );
    }

    SECTION( "Seeking to the end gives the size of the tail" ) {
        REQUIRE( inStream.Seek( 0, STREAM_SEEK_END, &newPosition ) == S_OK );
        REQUIRE( newPosition == 6 );
    }

    SECTION( "Seeking relative to each origin" ) {
        REQUIRE( inStream.Seek( 2, STREAM_SEEK_SET, &newPosition ) == S_OK );
        REQUIRE( newPosition == 2 );

        REQUIRE( inStream.Seek( 1, STREAM_SEEK_CUR, &newPosition ) == S_OK );
        REQUIRE( newPosition == 3 );

        REQUIRE( inStream.Seek( -1, STREAM_SEEK_END, &newPosition ) == S_OK );
        REQUIRE( newPosition == 5 );
    }

    SECTION( "Seeking before the start of the tail fails" ) {
        REQUIRE( inStream.Seek( 3, STREAM_SEEK_SET, &newPosition ) == S_OK );

        REQUIRE( inStream.Seek( -1, STREAM_SEEK_SET, &newPosition ) == HRESULT_WIN32_ERROR_NEGATIVE_SEEK );
        REQUIRE( inStream.Seek( -4, STREAM_SEEK_CUR, &newPosition ) == HRESULT_WIN32_ERROR_NEGATIVE_SEEK );
        REQUIRE( inStream.Seek( -7, STREAM_SEEK_END, &newPosition ) == HRESULT_WIN32_ERROR_NEGATIVE_SEEK );

        // The position does not change.
        REQUIRE( inStream.Seek( 0, STREAM_SEEK_CUR, &newPosition ) == S_OK );
        REQUIRE( newPosition == 3 );
    }

    SECTION( "Seeking after the end of the tail is possible, like in a file" ) {
        REQUIRE( inStream.Seek( 10, STREAM_SEEK_SET, &newPosition ) == S_OK );
        REQUIRE( newPosition == 10 );
    }

    SECTION( "Seeking after the maximum position fails" ) {
        constexpr auto maxOffset = ( std::numeric_limits< Int64 >::max )();
        REQUIRE( inStream.Seek( maxOffset, STREAM_SEEK_SET, &newPosition ) == S_OK );
        REQUIRE( inStream.Seek( maxOffset, STREAM_SEEK_CUR, &newPosition ) == S_OK );
        REQUIRE( newPosition == ( std::numeric_limits< UInt64 >::max )() - 1 );

        REQUIRE( inStream.Seek( 2, STREAM_SEEK_CUR, &newPosition ) == E_INVALIDARG );

        // The position does not change.
        REQUIRE( inStream.Seek( 0, STREAM_SEEK_CUR, &newPosition ) == S_OK );
        REQUIRE( newPosition == ( std::numeric_limits< UInt64 >::max )() - 1 );
    }
}

TEST_CASE( "CTailInStream: Reading a tail stream", "[ctailinstream][reading]" ) {
    const buffer_t buffer = asBytes( "0123456789" );
    const auto baseStream = bit7z::make_com< CBufferInStream, IInStream >( buffer );
    CTailInStream inStream{ baseStream, 4 }; // The tail stream is "456789".
    UInt64 newPosition{ 0 };

    SECTION( "Reading the whole tail" ) {
        REQUIRE( readOnce( inStream, 10 ) == "456789" );
    }

    SECTION( "Reading after a seek" ) {
        REQUIRE( inStream.Seek( 2, STREAM_SEEK_SET, &newPosition ) == S_OK );
        REQUIRE( readOnce( inStream, 3 ) == "678" );
        REQUIRE( readOnce( inStream, 3 ) == "9" );
    }

    SECTION( "Reading at and after the end of the tail gives no data" ) {
        REQUIRE( inStream.Seek( 0, STREAM_SEEK_END, &newPosition ) == S_OK );
        REQUIRE( readOnce( inStream, 3 ).empty() );

        REQUIRE( inStream.Seek( 10, STREAM_SEEK_SET, &newPosition ) == S_OK );
        REQUIRE( readOnce( inStream, 3 ).empty() );
    }

    SECTION( "Reading does not depend on the position of the base stream" ) {
        REQUIRE( readOnce( inStream, 2 ) == "45" );

        // Another user of the base stream moves its position.
        REQUIRE( baseStream->Seek( 0, STREAM_SEEK_SET, nullptr ) == S_OK );

        REQUIRE( readOnce( inStream, 2 ) == "67" );
    }

    SECTION( "Reading with a null processed size" ) {
        std::array< char, 2 > data{};
        REQUIRE( inStream.Read( data.data(), 2, nullptr ) == S_OK );
        REQUIRE( std::memcmp( data.data(), "45", 2 ) == 0 );
    }
}

TEST_CASE( "CTailInStream: Tail streams with an offset at or after the end", "[ctailinstream]" ) {
    const buffer_t buffer = asBytes( "0123456789" );
    const auto baseStream = bit7z::make_com< CBufferInStream, IInStream >( buffer );
    const std::uint64_t offset = GENERATE( 10u, 11u, 1000u );

    DYNAMIC_SECTION( "Offset " << offset ) {
        CTailInStream inStream{ baseStream, offset };
        UInt64 newPosition{ 42 };
        REQUIRE( inStream.Seek( 0, STREAM_SEEK_END, &newPosition ) == S_OK );
        REQUIRE( newPosition == 0 );
        REQUIRE( readOnce( inStream, 3 ).empty() );
    }
}

TEST_CASE( "CTailInStream: The constructor throws if it cannot get the size of the base stream", "[ctailinstream]" ) {
    const buffer_t buffer = asBytes( "0123456789" );
    const auto baseStream = bit7z::make_com< FaultyInStream >( buffer );
    baseStream->setSeekResult( E_ABORT );
    REQUIRE_THROWS_CODE( CTailInStream( baseStream, 4 ), bit7z::make_hresult_code( E_ABORT ) );
}

TEST_CASE( "CTailInStream: Failures of the base stream when reading", "[ctailinstream][reading]" ) {
    const buffer_t buffer = asBytes( "0123456789" );
    const auto baseStream = bit7z::make_com< FaultyInStream >( buffer );
    CTailInStream inStream{ baseStream, 4 }; // The tail stream is "456789".
    std::array< char, 3 > data{};
    UInt32 processedSize{ 42 };
    UInt64 newPosition{ 42 };

    SECTION( "Read() gives the seek failure of the base stream and reads no data" ) {
        // The constructor moves the base stream to its end. There, an incorrect read of the base stream gives no bytes,
        // and the buffer check cannot find the error. Thus, move the base stream to its start.
        REQUIRE( baseStream->Seek( 0, STREAM_SEEK_SET, nullptr ) == S_OK );
        baseStream->setSeekResult( E_ABORT );
        REQUIRE( inStream.Read( data.data(), 3, &processedSize ) == E_ABORT );
        REQUIRE( processedSize == 0 );
        REQUIRE( data == std::array< char, 3 >{} ); // Read() writes no data.

        // The position does not change.
        baseStream->setSeekResult( S_OK );
        REQUIRE( inStream.Seek( 0, STREAM_SEEK_CUR, &newPosition ) == S_OK );
        REQUIRE( newPosition == 0 );
        REQUIRE( readOnce( inStream, 3 ) == "456" );
    }

    SECTION( "Read() gives less data when the base stream gives less data" ) {
        baseStream->setMaxReadSize( 2 );
        REQUIRE( readOnce( inStream, 3 ) == "45" );
        REQUIRE( readOnce( inStream, 3 ) == "67" );
    }

    SECTION( "Read() gives the read failure of the base stream and the data read before the failure" ) {
        baseStream->setMaxReadSize( 1 );
        baseStream->setReadResult( E_ABORT );
        REQUIRE( inStream.Read( data.data(), 3, &processedSize ) == E_ABORT );
        REQUIRE( processedSize == 1 );
        REQUIRE( data == std::array< char, 3 >{ { '4', '\0', '\0' } } ); // Read() writes only the first byte.

        // The position moves after the data read before the failure.
        baseStream->setMaxReadSize( 3 );
        baseStream->setReadResult( S_OK );
        REQUIRE( readOnce( inStream, 3 ) == "567" );
    }
}
