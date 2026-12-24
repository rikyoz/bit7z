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

#include "internal/ctailinstream.hpp"

#include "bitexception.hpp"
#include "internal/cpp26.hpp"
#include "internal/seekorigin.hpp"
#include "internal/util.hpp"

#include <algorithm>

namespace bit7z {

CTailInStream::CTailInStream( IInStream* baseStream, std::uint64_t offset )
    : mBaseStream{ baseStream },
      mOffset{ offset },
      mSize{ 0 },
      mPosition{ 0 } {
    // Because the size of the base stream does not change, the constructor gets this size only one time.
    // If the offset is at or after the end of the base stream, the tail is empty.
    const std::uint64_t baseSize = [&baseStream]() -> std::uint64_t {
        UInt64 size{};
        const HRESULT res = baseStream->Seek( 0, STREAM_SEEK_END, &size );
        if ( res != S_OK ) {
            throw BitException( "Could not get the size of the stream", make_hresult_code( res ) );
        }
        return size;
    }();
    mSize = cpp26::saturating_sub( baseSize, offset );
}

COM_DECLSPEC_NOTHROW
STDMETHODIMP CTailInStream::Read( void* data, UInt32 size, UInt32* processedSize ) noexcept {
    if ( processedSize != nullptr ) {
        *processedSize = 0;
    }

    if ( size == 0 || mPosition >= mSize ) {
        return S_OK;
    }

    // Because other users can change the position of the base stream, Read() sets this position before each read.
    RINOK( mBaseStream->Seek( static_cast< Int64 >( mOffset + mPosition ), STREAM_SEEK_SET, nullptr ) )

    const auto readSize = static_cast< UInt32 >( std::min< std::uint64_t >( size, mSize - mPosition ) );
    UInt32 bytesRead{ 0 };
    const HRESULT res = mBaseStream->Read( data, readSize, &bytesRead );
    mPosition += bytesRead;
    if ( processedSize != nullptr ) {
        *processedSize = bytesRead;
    }
    return res;
}

COM_DECLSPEC_NOTHROW
STDMETHODIMP CTailInStream::Seek( Int64 offset, UInt32 seekOrigin, UInt64* newPosition ) noexcept {
    SeekOrigin origin; // NOLINT(cppcoreguidelines-init-variables)
    RINOK( toSeekOrigin( seekOrigin, origin ) ) //-V3504

    std::uint64_t seekPosition{};
    switch ( origin ) {
        case SeekOrigin::Begin:
            break;
        case SeekOrigin::CurrentPosition:
            seekPosition = mPosition;
            break;
        case SeekOrigin::End:
            seekPosition = mSize;
            break;
    }

    RINOK( seekToOffset( seekPosition, offset ) ) //-V3504
    mPosition = seekPosition;

    if ( newPosition != nullptr ) {
        *newPosition = mPosition;
    }
    return S_OK;
}

} // namespace bit7z
