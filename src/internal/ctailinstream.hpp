/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef CTAILINSTREAM_HPP
#define CTAILINSTREAM_HPP

#include "internal/com.hpp"
#include "internal/guids.hpp"
#include "internal/macros.hpp"

#include <7zip/IStream.h>

#include <cstdint>

namespace bit7z {

/**
 * @brief A stream on the tail of a base stream: the data from an offset to the end of the base stream.
 *
 * Position 0 of this stream is the offset in the base stream.
 * Thus, a format handler can open an archive that starts in the middle of a file (e.g., after an executable),
 * also when the format handler cannot find the start of the archive.
 */
class CTailInStream final : public IInStream, public CMyUnknownImp {
    public:
        /**
         * @param baseStream the stream that contains the tail.
         *                   The tail stream keeps a COM reference to the base stream.
         * @param offset     the start of the tail in the base stream.
         *
         * @throws BitException if this stream cannot get the size of the base stream.
         *
         * @note The constructor moves the position of the base stream to the end.
         *       A caller that reads the base stream directly must set the position of the base stream first.
         */
        CTailInStream( IInStream* baseStream, std::uint64_t offset );

        CTailInStream( const CTailInStream& ) = delete;

        CTailInStream( CTailInStream&& ) = delete;

        auto operator=( const CTailInStream& ) -> CTailInStream& = delete;

        auto operator=( CTailInStream&& ) -> CTailInStream& = delete;

        MY_UNKNOWN_DESTRUCTOR( ~CTailInStream() ) = default;

        // IInStream
        BIT7Z_STDMETHOD( Read, void* data, UInt32 size, UInt32* processedSize );

        BIT7Z_STDMETHOD( Seek, Int64 offset, UInt32 seekOrigin, UInt64* newPosition );

        // NOLINTNEXTLINE(modernize-use-noexcept, modernize-use-trailing-return-type, readability-identifier-length)
        MY_UNKNOWN_IMP1( IInStream ) //-V2507 //-V2511 //-V835 //-V3504

    private:
        CMyComPtr< IInStream > mBaseStream;
        std::uint64_t mOffset;
        std::uint64_t mSize;
        std::uint64_t mPosition;
};

} // namespace bit7z

#endif // CTAILINSTREAM_HPP
