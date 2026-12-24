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

#include "internal/cmaskedinstream.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>

namespace bit7z {

CMaskedInStream::CMaskedInStream( IInStream* baseStream, std::uint64_t maskOffset, std::uint64_t maskSize )
    : mBaseStream{ baseStream },
      mMaskStart{ maskOffset },
      // If the mask continues after the maximum position, the mask stops at the maximum position.
      mMaskEnd{
          maskSize > ( std::numeric_limits< std::uint64_t >::max )() - maskOffset
              ? ( std::numeric_limits< std::uint64_t >::max )()
              : maskOffset + maskSize
      } {}

COM_DECLSPEC_NOTHROW
STDMETHODIMP CMaskedInStream::Read( void* data, UInt32 size, UInt32* processedSize ) noexcept {
    if ( processedSize != nullptr ) {
        *processedSize = 0;
    }

    UInt64 readStart{ 0 };
    RINOK( mBaseStream->Seek( 0, STREAM_SEEK_CUR, &readStart ) ) //-V3504

    UInt32 bytesRead{ 0 };
    const HRESULT res = mBaseStream->Read( data, size, &bytesRead );

    // Also after a read error, the bytes that the base stream gave must not show the data of the mask.
    // The function changes only the first size bytes of data, also if the base stream gives an incorrect bytesRead.
    constexpr auto kMaxPosition = ( std::numeric_limits< std::uint64_t >::max )();
    const std::uint64_t dataSize = ( std::min )( bytesRead, size );
    const std::uint64_t readEnd = dataSize > kMaxPosition - readStart ? kMaxPosition : readStart + dataSize;
    const std::uint64_t zeroStart = std::max< std::uint64_t >( readStart, mMaskStart );
    const std::uint64_t zeroEnd = ( std::min )( readEnd, mMaskEnd );
    if ( zeroStart < zeroEnd ) {
        // Both values are less than or equal to size: they fit in a std::size_t.
        const auto zeroOffset = static_cast< std::size_t >( zeroStart - readStart );
        const auto zeroSize = static_cast< std::size_t >( zeroEnd - zeroStart );
        // NOLINTNEXTLINE(*-pro-bounds-pointer-arithmetic)
        std::memset( static_cast< unsigned char* >( data ) + zeroOffset, 0, zeroSize );
    }

    if ( processedSize != nullptr ) {
        *processedSize = bytesRead;
    }
    return res;
}

COM_DECLSPEC_NOTHROW
STDMETHODIMP CMaskedInStream::Seek( Int64 offset, UInt32 seekOrigin, UInt64* newPosition ) noexcept {
    return mBaseStream->Seek( offset, seekOrigin, newPosition );
}

} // namespace bit7z
