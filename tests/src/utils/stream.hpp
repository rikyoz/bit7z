/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef STREAM_HPP
#define STREAM_HPP

#include <catch2/catch.hpp>

#include <bit7z/bitwindows.hpp>

#include <7zip/IStream.h>

#include <string>

namespace bit7z { // NOLINT(modernize-concat-nested-namespaces)
namespace test {

/**
 * @brief Reads data from the current position of a stream, with only one call to Read().
 *
 * @param inStream the stream to read.
 * @param size     the maximum number of bytes to read.
 *
 * @return the data that the stream gives.
 */
inline auto readOnce( IInStream& inStream, UInt32 size ) -> std::string {
    std::string result( size, '\0' );
    UInt32 processedSize{ 0 };
    REQUIRE( inStream.Read( &result[ 0 ], size, &processedSize ) == S_OK );
    result.resize( processedSize );
    return result;
}

} // namespace test
} // namespace bit7z

#endif //STREAM_HPP
