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

#include <bit7z/bittypes.hpp>
#include <bit7z/bitwindows.hpp>
#include <internal/bufferqueue.hpp>
#include <internal/csynchronizedoutstream.hpp>

using bit7z::buffer_t;
using bit7z::byte_t;
using bit7z::BufferQueue;
using bit7z::CSynchronizedOutStream;

TEST_CASE(
    "CSynchronizedOutStream: Writing discards the data once the consumer drained the queue",
    "[csynchronizedoutstream]"
) {
    BufferQueue queue{ 1024 }; // NOLINT(*-magic-numbers)
    queue.notifyFinished();
    queue.drain();

    CSynchronizedOutStream outStream{ queue };
    const buffer_t data( 3, static_cast< byte_t >( 1 ) );
    UInt32 processedSize = 0;

    // Reported as written, as the extraction must go on to the end of the item, where the parent archive checks it.
    REQUIRE( outStream.Write( data.data(), static_cast< UInt32 >( data.size() ), &processedSize ) == S_OK );
    REQUIRE( processedSize == data.size() );
    REQUIRE( queue.empty() );
}

TEST_CASE(
    "CSynchronizedOutStream: Writing stops the extraction once the queue was canceled",
    "[csynchronizedoutstream]"
) {
    BufferQueue queue{ 1024 }; // NOLINT(*-magic-numbers)
    queue.cancel();

    CSynchronizedOutStream outStream{ queue };
    const buffer_t data( 3, static_cast< byte_t >( 1 ) );
    UInt32 processedSize = 0;

    REQUIRE( outStream.Write( data.data(), static_cast< UInt32 >( data.size() ), &processedSize ) == E_ABORT );
    REQUIRE( processedSize == 0 );
    REQUIRE( queue.empty() );
}
