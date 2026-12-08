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
 * @brief The types of AppImage files.
 */
enum struct AppImageType : std::uint8_t {
    None,  ///< The file is not an AppImage.
    Type1  ///< ISO 9660 image, with the runtime in its system area.
};

/**
 * @brief Gets the AppImage type from the magic bytes in the padding of the ELF identification.
 *
 * Before it returns, the function sets the stream position to the start of the stream.
 *
 * @param stream the stream of an ELF executable.
 *
 * @return the AppImage type, or AppImageType::None if the stream does not have the AppImage magic bytes.
 */
BIT7Z_NODISCARD
auto detectAppImageType( IInStream* stream ) noexcept -> AppImageType;

} // namespace bit7z

#endif

#endif
