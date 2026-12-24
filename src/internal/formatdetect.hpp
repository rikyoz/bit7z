/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef FORMATDETECT_HPP
#define FORMATDETECT_HPP

#include "bitdefines.hpp" // For BIT7Z_AUTO_FORMAT.

#ifdef BIT7Z_AUTO_FORMAT

#include "internal/com.hpp"
#include "internal/fs.hpp"

#include <cstdint>

struct IInStream;

namespace bit7z {

class BitInFormat;

#ifdef BIT7Z_DETECT_FROM_EXTENSION

auto detectFormatFromExtension( const fs::path& inFile ) -> const BitInFormat&;

#endif

auto detectFormatFromSignature( IInStream* stream ) -> const BitInFormat&;

/**
 * @brief The types of data in the padding of the ELF identification (bytes 9 to 15 of an ELF file).
 */
enum struct ElfPaddingType : std::uint8_t {
    None,      ///< All the bytes are zero: a usual ELF file.
    AppImage1, ///< Type 1 AppImage: an ISO 9660 image, with the runtime in its system area.
    Other      ///< Other data (e.g., a type 2 AppImage or an AppBundle).
};

/**
 * @brief Detects the type of data in the padding of the ELF identification.
 *
 * Before it returns, the function sets the stream position to the start of the stream.
 *
 * @param stream the stream of an ELF file.
 *
 * @return the type of data in the padding, or ElfPaddingType::None if the function cannot read the padding.
 */
BIT7Z_NODISCARD
auto detectElfPaddingType( IInStream* stream ) noexcept -> ElfPaddingType;

/**
 * @brief Gives a stream that reads an ELF file, but with zero bytes in the padding of the ELF identification.
 *
 * The magic bytes of an AppImage are at bytes 8 to 10 of the ELF identification: bytes 9 and 10 are in the padding.
 * The ELF format handler of 7-Zip does not open an ELF file if the padding contains a byte that is not zero.
 *
 * @param stream the stream of the ELF file.
 *
 * @return the stream with zero bytes in the padding.
 */
BIT7Z_NODISCARD
auto hideElfPadding( IInStream* stream ) -> CMyComPtr< IInStream >;

} // namespace bit7z

#endif

#endif
