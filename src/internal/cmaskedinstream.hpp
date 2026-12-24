/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef CMASKEDINSTREAM_HPP
#define CMASKEDINSTREAM_HPP

#include "internal/com.hpp"
#include "internal/guids.hpp"
#include "internal/macros.hpp"

#include <7zip/IStream.h>

#include <cstdint>

namespace bit7z {

/**
 * @brief A stream that reads a base stream, but gives zero bytes in a range of positions (the mask).
 *
 * The position of this stream is the position of the base stream:
 * Seek() and Read() use the base stream directly.
 */
class CMaskedInStream final : public IInStream, public CMyUnknownImp {
    public:
        /**
         * @param baseStream the stream to read. The masked stream keeps a COM reference to the base stream.
         * @param maskOffset the position of the first byte of the mask.
         * @param maskSize   the number of bytes in the mask.
         */
        CMaskedInStream( IInStream* baseStream, std::uint64_t maskOffset, std::uint64_t maskSize );

        CMaskedInStream( const CMaskedInStream& ) = delete;

        CMaskedInStream( CMaskedInStream&& ) = delete;

        auto operator=( const CMaskedInStream& ) -> CMaskedInStream& = delete;

        auto operator=( CMaskedInStream&& ) -> CMaskedInStream& = delete;

        MY_UNKNOWN_DESTRUCTOR( ~CMaskedInStream() ) = default;

        // IInStream
        BIT7Z_STDMETHOD( Read, void* data, UInt32 size, UInt32* processedSize );

        BIT7Z_STDMETHOD( Seek, Int64 offset, UInt32 seekOrigin, UInt64* newPosition );

        // NOLINTNEXTLINE(modernize-use-noexcept, modernize-use-trailing-return-type, readability-identifier-length)
        MY_UNKNOWN_IMP1( IInStream ) //-V2507 //-V2511 //-V835 //-V3504

    private:
        CMyComPtr< IInStream > mBaseStream;
        std::uint64_t mMaskStart;
        std::uint64_t mMaskEnd;
};

} // namespace bit7z

#endif // CMASKEDINSTREAM_HPP
