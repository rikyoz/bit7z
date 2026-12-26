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

#include "bit7zlibrary.hpp"

#include "bitdefines.hpp"
#include "biterror.hpp"
#include "bitexception.hpp"
#include "bitformat.hpp"
#include "bitpropvariant.hpp"
#include "bitsharedlibrary.hpp"
#include "bittypes.hpp"
#include "bitwindows.hpp"
#include "internal/com.hpp"
#include "internal/guiddef.hpp"
#include "internal/guids.hpp"

#include <7zip/Archive/IArchive.h>
#include <7zip/ICoder.h>

#include <cstdint>

namespace bit7z {

Bit7zLibrary::Bit7zLibrary( const tstring& libraryPath )
    : mLibrary{ libraryPath }, mCreateObjectFunc{ mLibrary.getSymbol( "CreateObject" ) } {}

void Bit7zLibrary::setLargePageMode() {
    useLargePages();
}

void Bit7zLibrary::useLargePages() const {
    using SetLargePageMode = HRESULT (WINAPI*)();

    const auto pSetLargePageMode = mLibrary.getFunction< SetLargePageMode >( "SetLargePageMode" );
    const HRESULT res = pSetLargePageMode();
    if ( res != S_OK ) {
        throw BitException( "Failed to set the large page mode", make_hresult_code( res ) );
    }
}

auto Bit7zLibrary::version() const -> SevenzipLibVersion {
    using GetModuleProp = HRESULT(WINAPI*)( PROPID propID, PROPVARIANT *value );

    const auto getModuleProp = mLibrary.tryGetFunction< GetModuleProp >( "GetModuleProp" );
    if ( getModuleProp == nullptr ) {
        throw BitException(
            "The library does not expose its version (7-Zip < 23.01 or p7zip)",
            make_error_code( BitError::UnsupportedOperation )
        );
    }

    // This is the value of NModulePropID::kVersion. We cannot use the enumerator itself, because bit7z
    // can also be built with the headers of p7zip or 7-Zip < 23.01, which do not declare it.
    constexpr PROPID kModulePropVersion = 1;
    BitPropVariant version;
    const auto res = getModuleProp( kModulePropVersion, &version );
    if ( res != S_OK ) {
        throw BitException( "Failed to get the version property", make_hresult_code( res ) );
    }

    const auto packedVersion = version.getUInt32();
    return { packedVersion >> 16, packedVersion & 0xFFFF };
}

using CreateObjectFunc = HRESULT (WINAPI*)( const GUID* clsID, const GUID* interfaceID, void** out );

namespace {
// Making the code not build when choosing a wrong interface type (only IInArchive and IOutArchive are supported!).
// Note: use template variables once we drop support to GCC 4.9.
template< typename T >
constexpr auto interfaceId() -> const GUID& = delete;

template<>
constexpr auto interfaceId< IInArchive >() -> const GUID& {
    return bit7z::IID_IInArchive;
}

template<>
constexpr auto interfaceId< IOutArchive >() -> const GUID& {
    return bit7z::IID_IOutArchive;
}

template< typename T >
BIT7Z_NODISCARD
auto createArchiveObject( LibrarySymbol creatorFunction, const BitInFormat& format, T** object ) -> HRESULT {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto createObject = reinterpret_cast< CreateObjectFunc >( creatorFunction );
    const auto formatID = formatGuid( format );
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    return createObject( &formatID, &interfaceId< T >(), reinterpret_cast< void** >( object ) );
}

template< typename T >
auto probeArchiveObject( LibrarySymbol creator, const BitInFormat& format, const char* errorMsg ) -> bool {
    CMyComPtr< T > object{};
    const HRESULT res = createArchiveObject( creator, format, &object );
    if ( res == CLASS_E_CLASSNOTAVAILABLE ) {
        return false;
    }
    if ( res != S_OK ) {
        throw BitException( errorMsg, make_hresult_code( res ) );
    }
    return object != nullptr;
}

auto mayHaveDecoder( const BitSharedLibrary& library, std::uint64_t methodId ) -> bool {
    using GetNumberOfMethods = HRESULT (WINAPI*)( UInt32* numMethods );
    using GetMethodProperty = HRESULT (WINAPI*)( UInt32 index, PROPID propID, PROPVARIANT* value );

    const auto getNumberOfMethods = library.tryGetFunction< GetNumberOfMethods >( "GetNumberOfMethods" );
    const auto getMethodProperty = library.tryGetFunction< GetMethodProperty >( "GetMethodProperty" );
    if ( getNumberOfMethods == nullptr || getMethodProperty == nullptr ) {
        // The library does not expose its decoders: we have no evidence that the decoder is missing.
        return true;
    }

    UInt32 methodsCount = 0;
    HRESULT res = getNumberOfMethods( &methodsCount );
    if ( res != S_OK ) {
        throw BitException( "Failed to get the number of methods", make_hresult_code( res ) );
    }

    for ( UInt32 idx = 0; idx < methodsCount; ++idx ) {
        BitPropVariant id;
        res = getMethodProperty( idx, NMethodPropID::kID, &id );
        if ( res != S_OK ) {
            throw BitException( "Failed to get the ID of the method", make_hresult_code( res ) );
        }
        if ( id.getUInt64() == methodId ) {
            return true;
        }
    }
    return false;
}
} // namespace

auto Bit7zLibrary::isFormatReadable( const BitInFormat& format ) const -> bool {
    return probeArchiveObject< IInArchive >( mCreateObjectFunc, format, "Failed to check if the format is readable" );
}

auto Bit7zLibrary::isFormatExtractable( const BitInFormat& format ) const -> bool {
    if ( !isFormatReadable( format ) ) {
        return false;
    }
    if ( format == BitFormat::Rar ) {
        // The ID that 7-Zip gives to the old RAR decoder (see 7-Zip's DOC/Methods.txt).
        // 7-Zip registers the decoders for the older RAR versions together with the RAR3 decoder.
        constexpr std::uint64_t kRar3MethodId = 0x40303;
        return mayHaveDecoder( mLibrary, kRar3MethodId );
    }
    if ( format == BitFormat::Rar5 ) {
        constexpr std::uint64_t kRar5MethodId = 0x40305;
        return mayHaveDecoder( mLibrary, kRar5MethodId );
    }
    return true;
}

auto Bit7zLibrary::isFormatWritable( const BitInFormat& format ) const -> bool {
    return probeArchiveObject< IOutArchive >( mCreateObjectFunc, format, "Failed to check if the format is writable" );
}

BIT7Z_NODISCARD
auto Bit7zLibrary::initInArchive( const BitInFormat& format ) const -> CMyComPtr< IInArchive > {
    CMyComPtr< IInArchive > inArchive{};
    const HRESULT res = createArchiveObject( mCreateObjectFunc, format, &inArchive );
    if ( res != S_OK || inArchive == nullptr ) {
        throw BitException( "Failed to initialize the input archive object", make_hresult_code( res ) );
    }
    return inArchive;
}

BIT7Z_NODISCARD
auto Bit7zLibrary::initOutArchive( const BitInOutFormat& format ) const -> CMyComPtr< IOutArchive > {
    CMyComPtr< IOutArchive > outArchive{};
    const HRESULT res = createArchiveObject( mCreateObjectFunc, format, &outArchive );
    if ( res != S_OK || outArchive == nullptr ) {
        throw BitException( "Failed to initialize the output archive object", make_hresult_code( res ) );
    }
    return outArchive;
}

} // namespace bit7z
