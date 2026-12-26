/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef BIT7ZLIBRARY_HPP
#define BIT7ZLIBRARY_HPP

#include "bitdefines.hpp"
#include "bitformat.hpp"
#include "bitsharedlibrary.hpp"
#include "bittypes.hpp"

//! @cond IGNORE_BLOCK_IN_DOXYGEN
struct IInArchive;
struct IOutArchive;

template< typename T >
class CMyComPtr;
//! @endcond

/**
 * @brief The main namespace of the bit7z library.
 */
namespace bit7z {

/**
 * @brief The default file path for the 7-zip shared library to be used by bit7z
 * in case the user doesn't pass a path to the constructor of the Bit7zLibrary class.
 *
 * @note On Windows, the default library is 7z.dll, and it is searched following the Win32 API rules
 * (https://learn.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-search-order).
 *
 * @note On Linux, the default library is the absolute path to the "7z.so" installed by p7zip.
 *
 * @note In all other cases, the value will be the relative path to a "7z.so" in the working directory of the program.
 */
#ifdef __DOXYGEN__
constexpr auto kDefaultLibrary = "<platform-dependent value>";
#elif defined( _WIN32 )
constexpr auto kDefaultLibrary = BIT7Z_STRING( "7z.dll" );
#elif defined( __linux__ )
constexpr auto kDefaultLibrary = "/usr/lib/p7zip/7z.so"; // Default installation path of the p7zip shared library.
#else
constexpr auto kDefaultLibrary = "./7z.so";
#endif

/**
 * The version of the library.
 */
struct SevenzipLibVersion final {
    std::uint32_t major;
    std::uint32_t minor;
};

/**
 * @brief The Bit7zLibrary class allows accessing the basic functionalities provided by the 7z DLLs.
 */
class Bit7zLibrary final {
    public:
        Bit7zLibrary( const Bit7zLibrary& ) = delete;

        Bit7zLibrary( Bit7zLibrary&& ) = delete;

        auto operator=( const Bit7zLibrary& ) -> Bit7zLibrary& = delete;

        auto operator=( Bit7zLibrary&& ) -> Bit7zLibrary& = delete;

        /**
         * @brief Constructs a Bit7zLibrary object by loading the specified 7zip shared library.
         *
         * By default, it searches a 7z.dll in the same path of the application.
         *
         * @param libraryPath  the path to the shared library file to be loaded.
         */
        explicit Bit7zLibrary( const tstring& libraryPath = kDefaultLibrary );

        /**
         * @brief Destructs the Bit7zLibrary object, freeing the loaded shared library.
         */
        ~Bit7zLibrary() = default;

        /**
         * @brief Set the 7-zip shared library to use large memory pages.
         *
         * @deprecated Since v4.1. Please use the useLargePages() method.
         */
        BIT7Z_DEPRECATED_MSG( "Since v4.1. Please use the useLargePages() method." )
        void setLargePageMode();

        /**
         * @brief Set the 7-zip shared library to use large memory pages.
         */
        void useLargePages() const;

        /**
         * @return the version of the library.
         *
         * @throws BitException if the library does not expose its version (p7zip, or 7-Zip before 23.01).
         */
        BIT7Z_NODISCARD
        auto version() const -> SevenzipLibVersion;

        /**
         * @brief Checks whether the loaded library can read archives of the given format.
         *
         * The archives of a readable format can be opened and listed.
         * Use isFormatExtractable() to check whether they can also be tested and extracted,
         * and isFormatWritable() to check whether they can also be created or updated.
         *
         * @note BitFormat::Auto is not an actual format of the library, so it is never reported as readable.
         *
         * @param format  the archive format to be checked.
         *
         * @throws BitException if the check fails for a reason other than the format not being available.
         *
         * @return true if the library can read archives of the given format, false otherwise.
         */
        BIT7Z_NODISCARD
        auto isFormatReadable( const BitInFormat& format ) const -> bool;

        /**
         * @brief Checks whether the loaded library can test and extract archives of the given format.
         *
         * An extractable format is always readable, but a readable format may not be extractable.
         * For example, the 7-Zip packages of some Linux distributions do not have the RAR decoders:
         * they can open and list RAR archives, but they cannot extract the compressed items.
         *
         * @note Only the RAR formats need an additional check: the library must also have the RAR decoder.
         *       For all the other formats, the result is the same as isFormatReadable().
         *       This is also the result for the RAR formats if the library does not expose its decoders.
         *
         * @note If a RAR format is not extractable, the items stored without compression might still be extractable.
         *
         * @note An archive of an extractable format can still have items that the library cannot extract,
         *       for example, if they use a compression method that the library does not support.
         *
         * @param format  the archive format to be checked.
         *
         * @throws BitException if the check fails for a reason other than the format not being available.
         *
         * @return true if the library can test and extract archives of the given format, false otherwise.
         */
        BIT7Z_NODISCARD
        auto isFormatExtractable( const BitInFormat& format ) const -> bool;

        /**
         * @brief Checks whether the loaded library can create and update archives of the given format.
         *
         * A format can be writable in bit7z (i.e., be a BitInOutFormat) but still be read-only
         * in the loaded library, for example, the 7z format in 7zxa.dll, which supports only extraction.
         *
         * @param format  the archive format to be checked.
         *
         * @throws BitException if the check fails for a reason other than the format not being writable.
         *
         * @return true if the library can create and update archives of the given format, false otherwise.
         */
        BIT7Z_NODISCARD
        auto isFormatWritable( const BitInFormat& format ) const -> bool;

    private:
        BitSharedLibrary mLibrary;
        LibrarySymbol mCreateObjectFunc;

        BIT7Z_NODISCARD
        auto initInArchive( const BitInFormat& format ) const -> CMyComPtr< IInArchive >;

        BIT7Z_NODISCARD
        auto initOutArchive( const BitInOutFormat& format ) const -> CMyComPtr< IOutArchive >;

        friend class BitInputArchive;
        friend class BitOutputArchive;
};

} // namespace bit7z

#endif // BIT7ZLIBRARY_HPP
