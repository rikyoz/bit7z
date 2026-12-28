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

#include "bitexception.hpp"
#include "internal/csynchronizedinstream.hpp"
#include "internal/extractcallback.hpp"

#include <algorithm> // For std::copy_n
#include <exception>
#include <system_error>
#include <utility> // For std::move

#if defined( _MSC_VER ) && _MSC_VER <= 1900 && !defined( _SCL_SECURE_NO_WARNINGS )
#   define _SCL_SECURE_NO_WARNINGS
#endif

namespace bit7z {

CSynchronizedInStream::CSynchronizedInStream(
    std::uint64_t maxMemoryUsage,
    const BitInputArchive& parentArchive,
    std::uint32_t index
) : mBufferQueue{ maxMemoryUsage },
    mParentArchive{ parentArchive },
    mIndex{ index },
    mExtractionStarted{ false },
    mExtractionFinished{ false } {
    mCurrentReadPosition = mReadBuffer.begin();
}

CSynchronizedInStream::~CSynchronizedInStream() {
    /* Note: the nested archive releases the stream once the reader is destroyed or opens it again, possibly before
     * reading the whole item (e.g., its first item's properties only). The extraction may then be waiting for room in
     * a full queue nobody pops anymore, so joining it would wait forever: canceling makes it stop at its next write or
     * progress report instead. */
    stopExtraction();
    if ( mExtractorThread.joinable() ) {
        mExtractorThread.join();
    }
}

COM_DECLSPEC_NOTHROW
STDMETHODIMP CSynchronizedInStream::Read( void* data, UInt32 size, UInt32* processedSize ) noexcept { // NOSONAR
    if ( processedSize != nullptr ) {
        *processedSize = 0;
    }

    if ( size == 0 ) {
        return S_OK;
    }

    if ( !mExtractionStarted ) {
        mExtractionStarted = true;
        startExtraction();
    }

    if ( mCurrentReadPosition == mReadBuffer.end() ) {
        mReadBuffer = mBufferQueue.pop();
        mCurrentReadPosition = mReadBuffer.begin();

        if ( mReadBuffer.empty() ) {
            // The end of the data, or the point where the parent archive's extraction failed. The error code does not
            // show the cause, because BitNestedArchiveReader rethrows the parent archive's exception.
            return parentError() == nullptr ? S_OK : E_FAIL;
        }
    }

    const auto copyableSize = std::min( static_cast< UInt32 >( mReadBuffer.end() - mCurrentReadPosition ), size );

    std::copy_n( mCurrentReadPosition, copyableSize, static_cast< byte_t* >( data ) ); //-V2571
    std::advance( mCurrentReadPosition, copyableSize );

    if ( processedSize != nullptr ) {
        *processedSize = copyableSize;
    }

    return S_OK;
}

auto CSynchronizedInStream::parentError() const -> std::exception_ptr {
    return mBufferQueue.reachedError();
}

void CSynchronizedInStream::awaitExtraction() {
    // Note: if the extraction did not start, nothing marks the end of the data, and drain() waits forever.
    if ( mExtractionStarted ) {
        mBufferQueue.drain();
    }
}

void CSynchronizedInStream::stopExtraction() noexcept {
    mBufferQueue.cancel();
}

void CSynchronizedInStream::startExtraction() noexcept {
    // Note: if the thread does not start, nothing else marks the end of the data, and the consumer waits forever.
    try {
        mExtractorThread = std::thread( &CSynchronizedInStream::extractParentArchive, this );
    } catch ( const std::system_error& error ) {
        // E.g., the system does not have the resources for a new thread.
        mBufferQueue.notifyFinished(
            std::make_exception_ptr(
                BitException( "Could not start the extraction of the parent archive", error.code() )
            )
        );
    } catch ( ... ) {
        mBufferQueue.notifyFinished( std::current_exception() );
    }
}

void CSynchronizedInStream::extractParentArchive() noexcept {
    std::exception_ptr error;
    try {
        mParentArchive.extractSequentially( mBufferQueue, mIndex );
    } catch ( ... ) {
        error = std::current_exception();
    }
    mBufferQueue.notifyFinished( std::move( error ) ); // NOSONAR
}

} // namespace bit7z
