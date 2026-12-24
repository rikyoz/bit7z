/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef FAULTYINSTREAM_HPP
#define FAULTYINSTREAM_HPP

#include <bit7z/bittypes.hpp>
#include <bit7z/bitwindows.hpp>
#include <internal/cbufferinstream.hpp>
#include <internal/com.hpp>
#include <internal/guids.hpp>
#include <internal/macros.hpp>
#include <internal/util.hpp>

#include <7zip/IStream.h>

#include <algorithm>
#include <limits>

namespace bit7z { // NOLINT(modernize-concat-nested-namespaces)
namespace test {

/**
 * @brief A stream that reads and seeks a base stream. Tests set the results of Seek() and Read(),
 *        the maximum size of each read, and a value that Read() adds to the size that it gives.
 *
 * @note Only the tests of the internal API can use this class, because it uses internal headers.
 *
 * @note FaultyInStream is in a namespace of bit7z, because MY_UNKNOWN_IMP1 must find bit7z::IID_IInStream
 *       before the ::IID_IInStream that some platforms declare in the global namespace.
 */
class FaultyInStream final : public IInStream, public CMyUnknownImp {
    public:
        explicit FaultyInStream( const buffer_t& buffer )
            : mBaseStream{ bit7z::make_com< CBufferInStream >( buffer ) } {}

        FaultyInStream( const FaultyInStream& ) = delete;

        FaultyInStream( FaultyInStream&& ) = delete;

        auto operator=( const FaultyInStream& ) -> FaultyInStream& = delete;

        auto operator=( FaultyInStream&& ) -> FaultyInStream& = delete;

        MY_UNKNOWN_DESTRUCTOR( ~FaultyInStream() ) = default;

        // NOLINTNEXTLINE(*-const-correctness, *-use-noexcept, *-use-trailing-return-type)
        MY_UNKNOWN_IMP1( IInStream ) //-V2507 //-V2511 //-V835 //-V3504

        BIT7Z_STDMETHOD( Read, void* data, UInt32 size, UInt32* processedSize ) {
            UInt32 bytesRead{ 0 };
            RINOK( mBaseStream->Read( data, ( std::min )( size, mMaxReadSize ), &bytesRead ) ) //-V3504
            if ( processedSize != nullptr ) {
                *processedSize = bytesRead + mExtraProcessedSize;
            }
            return mReadResult;
        }

        BIT7Z_STDMETHOD( Seek, Int64 offset, UInt32 seekOrigin, UInt64* newPosition ) {
            if ( mSeekResult != S_OK ) {
                return mSeekResult;
            }
            return mBaseStream->Seek( offset, seekOrigin, newPosition );
        }

        void setSeekResult( HRESULT result ) {
            mSeekResult = result;
        }

        void setReadResult( HRESULT result ) {
            mReadResult = result;
        }

        void setMaxReadSize( UInt32 maxReadSize ) {
            mMaxReadSize = maxReadSize;
        }

        void setExtraProcessedSize( UInt32 extraSize ) {
            mExtraProcessedSize = extraSize;
        }

    private:
        CMyComPtr< IInStream > mBaseStream;
        HRESULT mSeekResult{ S_OK };
        HRESULT mReadResult{ S_OK };
        UInt32 mMaxReadSize{ ( std::numeric_limits< UInt32 >::max )() };
        UInt32 mExtraProcessedSize{ 0 };
};

} // namespace test
} // namespace bit7z

#endif //FAULTYINSTREAM_HPP
