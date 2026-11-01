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

#include "internal/sequentialextractcallback.hpp"

#include "bitinputarchive.hpp"
#include "internal/csynchronizedoutstream.hpp"
#include "internal/extractcallback.hpp"
#include "internal/util.hpp"

#include <cstdint>

using namespace NWindows;

namespace bit7z {

SequentialExtractCallback::SequentialExtractCallback( const BitInputArchive& inputArchive, BufferQueue& queue )
    : ExtractCallback( inputArchive ),
      mBufferQueue{ queue } {}

COM_DECLSPEC_NOTHROW
STDMETHODIMP SequentialExtractCallback::SetCompleted( const UInt64* completeValue ) noexcept {
    /* Note: the consumer won't read anything anymore: the extraction stops at its next progress report, rather than
     * decoding up to its next write (see CSynchronizedOutStream::Write), which the consumer's stream waits for (see
     * CSynchronizedInStream's destructor). The parent archive's progress callback isn't called anymore, either. */
    if ( mBufferQueue.isCancelled() ) {
        return E_ABORT;
    }
    return ExtractCallback::SetCompleted( completeValue );
}

COM_DECLSPEC_NOTHROW
STDMETHODIMP SequentialExtractCallback::SetRatioInfo( const UInt64* inSize, const UInt64* outSize ) noexcept {
    // Note: stops the extraction, as SetCompleted does, without calling the parent archive's ratio callback.
    if ( mBufferQueue.isCancelled() ) {
        return E_ABORT;
    }
    return ExtractCallback::SetRatioInfo( inSize, outSize );
}

auto SequentialExtractCallback::finishOperation( OperationResult operationResult ) -> HRESULT {
    mSeqOutStream.Release();
    return ExtractCallback::finishOperation( operationResult );
}

void SequentialExtractCallback::releaseStream() {
    mSeqOutStream.Release();
}

auto SequentialExtractCallback::getOutStream( const BitArchiveItem& item, ISequentialOutStream** outStream ) -> HRESULT {
    if ( item.isDir() ) {
        return S_OK;
    }

    if ( mHandler.fileCallback() ) {
        const auto fullPath = itemExtractionPath( item );
        if ( !fullPath ) {
            return E_FAIL;
        }
        mHandler.fileCallback()( *fullPath );
    }

    auto outStreamLoc = bit7z::make_com< CSynchronizedOutStream, ISequentialOutStream >( mBufferQueue );
    mSeqOutStream = outStreamLoc;
    *outStream = outStreamLoc.Detach();
    return S_OK;
}

} // namespace bit7z
