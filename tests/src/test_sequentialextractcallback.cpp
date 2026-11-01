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

#include <bit7z/bitarchivereader.hpp>
#include <bit7z/bitarchivewriter.hpp>
#include <bit7z/bitformat.hpp>
#include <bit7z/bittypes.hpp>
#include <bit7z/bitwindows.hpp>
#include <internal/bufferqueue.hpp>
#include <internal/extractcallback.hpp>
#include <internal/sequentialextractcallback.hpp>
#include <internal/util.hpp>

#include <cstdint>

using namespace bit7z;

// NOLINTNEXTLINE(*-err58-cpp)
TEST_CASE(
    "SequentialExtractCallback: A progress report stops the extraction once the consumer cancelled",
    "[sequentialextractcallback]"
) {
    const Bit7zLibrary& lib = test::sevenzipLib();

    const buffer_t content( 16, static_cast< byte_t >( 'a' ) ); // NOLINT(*-magic-numbers)
    BitArchiveWriter writer{ lib, BitFormat::Zip };
    writer.addFile( content, BIT7Z_STRING( "content.txt" ) );
    buffer_t zipBuffer;
    writer.compressTo( zipBuffer );

    BitArchiveReader parentArchive{ lib, zipBuffer, BitFormat::Zip };
    int progressReports = 0;
    parentArchive.setProgressCallback( [ &progressReports ]( std::uint64_t ) -> bool {
        ++progressReports;
        return true;
    } );
    int ratioReports = 0;
    parentArchive.setRatioCallback( [ &ratioReports ]( std::uint64_t, std::uint64_t ) -> void {
        ++ratioReports;
    } );

    BufferQueue queue{ 1024 }; // NOLINT(*-magic-numbers)
    const auto callback = bit7z::make_com< SequentialExtractCallback, ExtractCallback >( parentArchive, queue );
    constexpr UInt64 completed = 0;
    constexpr UInt64 inSize = 0;
    constexpr UInt64 outSize = 0;

    REQUIRE( callback->SetCompleted( &completed ) == S_OK );
    REQUIRE( progressReports == 1 );
    REQUIRE( callback->SetRatioInfo( &inSize, &outSize ) == S_OK );
    REQUIRE( ratioReports == 1 );

    /* The consumer won't read anything anymore: the extraction stops at its next progress report, rather than decoding
     * up to its next write, which the consumer's stream waits for; neither the progress nor the ratio is reported
     * anymore. */
    queue.cancel();
    REQUIRE( callback->SetCompleted( &completed ) == E_ABORT );
    REQUIRE( progressReports == 1 );
    REQUIRE( callback->SetRatioInfo( &inSize, &outSize ) == E_ABORT );
    REQUIRE( ratioReports == 1 );
}
