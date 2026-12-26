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

#include "bitinputarchive.hpp"

#include "bitarchiveitemoffset.hpp"
#include "biterror.hpp"
#include "bitexception.hpp"
#include "bitpropvariant.hpp"
#include "bittypes.hpp"
#include "bitformat.hpp"
#include "internal/bufferextractcallback.hpp"
#include "internal/cbufferinstream.hpp"
#include "internal/cfileinstream.hpp"
#include "internal/cmultivolumeinstream.hpp"
#include "internal/cstdinstream.hpp"
#include "internal/exceptionutil.hpp"
#include "internal/extractcallback.hpp"
#include "internal/fileextractcallback.hpp"
#include "internal/fixedbufferextractcallback.hpp"
#include "internal/fsutil.hpp"
#include "internal/opencallback.hpp"
#include "internal/openerror.hpp"
#include "internal/operationresult.hpp"
#include "internal/rawdataextractcallback.hpp"
#include "internal/sequentialextractcallback.hpp"
#include "internal/streamextractcallback.hpp"
#include "internal/stringutil.hpp"
#include "internal/util.hpp"

#ifdef BIT7Z_AUTO_FORMAT
#include "internal/ctailinstream.hpp"
#include "internal/formatdetect.hpp"
#endif

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <istream>
#include <limits>
#include <map>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

using namespace NWindows;
using namespace NArchive;

namespace bit7z {

namespace {
void allowTailData( IInArchive* inArchive ) noexcept {
    CMyComPtr< IArchiveAllowTail > allowTail;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    ( void )inArchive->QueryInterface( bit7z::IID_IArchiveAllowTail, reinterpret_cast< void** >( &allowTail ) );
    if ( allowTail != nullptr ) {
        ( void )allowTail->AllowTail( 1 );
    }
}

/**
 * @brief Gets a property of an opened archive.
 *
 * @param inArchive the opened archive.
 * @param property  the property to get.
 *
 * @return the value of the property.
 *
 * @throws BitException if the format handler cannot give the property.
 */
BIT7Z_NODISCARD
auto archivePropertyOf( IInArchive* inArchive, BitProperty property ) -> BitPropVariant {
    BitPropVariant archiveProperty;
    const HRESULT res = inArchive->GetArchiveProperty( static_cast< PROPID >( property ), &archiveProperty );
    if ( res != S_OK ) {
        throw BitException( "Could not retrieve archive's " + to_string( property ), make_hresult_code( res ) );
    }
    return archiveProperty;
}

/**
 * @brief Gets the number of items in an opened archive.
 *
 * @param inArchive the opened archive.
 *
 * @return the number of items.
 *
 * @throws BitException if the format handler cannot give the number of items.
 */
BIT7Z_NODISCARD
auto archiveItemsCount( IInArchive* inArchive ) -> std::uint32_t {
    std::uint32_t itemsCount{};
    const HRESULT res = inArchive->GetNumberOfItems( &itemsCount );
    if ( res != S_OK ) {
        throw BitException( "Could not retrieve the number of items in the archive", make_hresult_code( res ) );
    }
    return itemsCount;
}

/**
 * @brief Gets the index of the main subfile of an opened archive.
 *
 * @param inArchive the opened archive.
 *
 * @return the item index of the main subfile.
 *
 * @throws BitException if the format handler cannot give a valid main subfile index.
 */
BIT7Z_NODISCARD
auto archiveMainSubfileIndex( IInArchive* inArchive ) -> std::uint32_t {
    const BitPropVariant prop = archivePropertyOf( inArchive, BitProperty::MainSubfile );
    if ( !prop.isUInt32() ) {
        throw BitException{ "Could not retrieve the index of the main subfile", make_hresult_code( E_FAIL ) };
    }

    const std::uint32_t mainSubfileIndex = prop.getUInt32();
    if ( mainSubfileIndex >= archiveItemsCount( inArchive ) ) {
        throw BitException{
            "Could not retrieve the index of the main subfile",
            make_error_code( BitError::InvalidIndex )
        };
    }
    return mainSubfileIndex;
}

/**
 * @brief Gets a seekable stream on a subfile of an opened archive.
 *
 * @param inArchive the opened archive.
 * @param index     the item index of the subfile.
 *
 * @return the stream on the subfile.
 *
 * @throws BitException if the format handler cannot give a seekable stream on the subfile.
 */
BIT7Z_NODISCARD
auto archiveSubfileStream( IInArchive* inArchive, std::uint32_t index ) -> CMyComPtr< IInStream > {
    CMyComPtr< IInArchiveGetStream > getStream;

    // NOLINTNEXTLINE(*-pro-type-reinterpret-cast)
    HRESULT res = inArchive->QueryInterface( IID_IInArchiveGetStream, reinterpret_cast< void** >( &getStream ) );
    if ( res != S_OK ) {
        throw BitException{ "The archive format doesn't support subfile streams", make_hresult_code( res ) };
    }

    CMyComPtr< ISequentialInStream > subSequentialInStream;
    res = getStream->GetStream( index, &subSequentialInStream );
    if ( res != S_OK ) {
        throw BitException{ "Could not get the subfile sequential stream", make_hresult_code( res ) };
    }
    if ( subSequentialInStream == nullptr ) {
        // Like 7-Zip, we also reject an S_OK result without a stream.
        throw BitException{ "Could not get the subfile sequential stream", make_hresult_code( E_FAIL ) };
    }

    CMyComPtr< IInStream > subInStream;
    res = subSequentialInStream.QueryInterface( IID_IInStream, &subInStream );
    if ( res != S_OK ) {
        throw BitException{ "Could not get the subfile stream", make_hresult_code( res ) };
    }
    return subInStream;
}

#ifdef BIT7Z_AUTO_FORMAT
// Executable formats that 7-Zip opens strictly (no appended data) unless IArchiveAllowTail is enabled.
BIT7Z_NODISCARD
auto isExecutableFormat( const BitInFormat& format ) noexcept -> bool {
    return format == BitFormat::Pe || format == BitFormat::Elf || format == BitFormat::Macho || format == BitFormat::TE;
}
#endif

BIT7Z_NODISCARD
auto openInputArchive(
    IInArchive* inArchive,
    IInStream* inStream,
    ArchiveStartOffset startOffset,
    OpenCallback* openCallback
) noexcept -> HRESULT {
    // Making the executable format handlers (PE, TE, ELF, Mach-O) accept files
    // with data appended after the executable image (e.g., SFX archives), like 7-Zip does.
    allowTailData( inArchive );

    if ( startOffset == ArchiveStartOffset::FileStart ) {
        static constexpr UInt64 maxCheckStartPosition = 0;
        return inArchive->Open( inStream, &maxCheckStartPosition, openCallback );
    }
    return inArchive->Open( inStream, nullptr, openCallback );
}

BIT7Z_NODISCARD
auto makeOpenError( const OpenCallback* openCallback, IInArchive* inArchive, HRESULT res ) -> std::error_code {
    if ( openCallback->passwordWasAsked() ) {
        return make_error_code( OperationResult::OpenErrorEncrypted );
    }

    BitPropVariant errorFlagsProp;
    ( void )inArchive->GetArchiveProperty( static_cast< PROPID >( BitProperty::ErrorFlags ), &errorFlagsProp );
    if ( errorFlagsProp.isUInt32() ) {
        const auto errorFlags = errorFlagsProp.getUInt32();
        if ( errorFlags != 0 ) {
            return make_open_error_code( errorFlags );
        }
    }
    if ( res == S_FALSE ) {
        // 7-Zip reported no specific error flags. An S_FALSE result means the handler couldn't
        // open the stream as the requested format (wrong format, or corrupted/truncated data)
        // but set no flag (e.g., the Pe handler rejecting trailing data). We report it as IsNotArc
        // instead of the opaque raw HRESULT (S_FALSE == 1).
        return make_error_code( OpenError::IsNotArc );
    }
    return make_hresult_code( res );
}
} // namespace

#ifdef BIT7Z_AUTO_FORMAT
/**
 * @brief Tries to open the stream as one of the formats that SFX archives usually use.
 *
 * If the stream opens, this function sets mDetectedFormat.
 *
 * @param inStream     the stream of the executable.
 * @param openCallback the callback that gives the volumes and the password to the format handlers.
 * @param name         the archive path, for the exception message.
 *
 * @return the opened archive, or nullptr if no format opens the stream.
 *
 * @throws BitException if a format handler finds an encrypted archive but cannot open it.
 */
auto BitInputArchive::tryOpenSfxArchive(
    IInStream* inStream,
    OpenCallback* openCallback,
    const fs::path& name
) -> IInArchive* {
    // Note: Nsis must be the first candidate. An NSIS installer can store archives of the other formats
    // without compression, and the handlers of these formats can find these archives in the installer.
    // Note 2: Zip must be the last candidate, as its handler matches any PK record within the search limit.
    // Note 3: Cannot be constexpr on MSVC 2015.
    // ReSharper disable once CppVariableCanBeMadeConstexpr
    static const std::initializer_list< const BitInFormat* > kSfxFormats = {
        &BitFormat::Nsis, &BitFormat::SevenZip, &BitFormat::Rar5, &BitFormat::Rar, &BitFormat::Cab, &BitFormat::Zip
    };
    // Limit within which the handlers search for the start of the embedded archive (like 7-Zip's scan limit).
    static constexpr UInt64 kSfxSearchLimit = 1ULL << 23ULL; // 8 MiB

    for ( const auto* sfxFormat : kSfxFormats ) {
        CMyComPtr< IInArchive > sfxArchive;
        try {
            sfxArchive = mArchiveHandler.library().initInArchive( *sfxFormat );
        } catch ( const BitException& ) {
            continue; // The loaded 7-Zip library does not have the handler of this format.
        }
        inStream->Seek( 0, STREAM_SEEK_SET, nullptr );
        if ( sfxArchive->Open( inStream, &kSfxSearchLimit, openCallback ) == S_OK ) {
            mDetectedFormat = sfxFormat;
            return sfxArchive.Detach();
        }
        if ( openCallback->passwordWasAsked() ) {
            // The handler found an embedded archive but needs a password to open it: stop searching.
            throw BitException(
                "Could not open the archive",
                make_error_code( OperationResult::OpenErrorEncrypted ),
                pathToTstring( name )
            );
        }
    }
    inStream->Seek( 0, STREAM_SEEK_SET, nullptr );
    return nullptr;
}

/**
 * @brief Tries to open the archive at the start of a stream, but not if it is an executable.
 *
 * If the archive opens, this function sets mDetectedFormat.
 *
 * @param inStream     the stream that possibly starts with an archive. Its position must be at the start.
 * @param openCallback the callback that gives the volumes and the password to the format handlers.
 * @param name         the archive path, for the exception message.
 *
 * @return the opened archive, or nullptr if no archive opens at the start of the stream.
 *
 * @throws BitException if the format handler finds an encrypted archive but cannot open it.
 */
auto BitInputArchive::tryOpenStreamStart(
    IInStream* inStream,
    OpenCallback* openCallback,
    const fs::path& name
) -> IInArchive* {
    try {
        const BitInFormat& format = detectFormatFromSignature( inStream );
        if ( isExecutableFormat( format ) ) {
            return nullptr;
        }
        CMyComPtr< IInArchive > archive = mArchiveHandler.library().initInArchive( format );
        if ( openInputArchive( archive, inStream, ArchiveStartOffset::FileStart, openCallback ) == S_OK ) {
            mDetectedFormat = &format;
            return archive.Detach();
        }
    } catch ( const BitException& ) {
        // The stream has no known signature, or the loaded 7-Zip library does not have the format handler.
        return nullptr;
    }
    if ( openCallback->passwordWasAsked() ) {
        // The archive is encrypted, and the format handler cannot open it without a password.
        throw BitException(
            "Could not open the archive",
            make_error_code( OperationResult::OpenErrorEncrypted ),
            pathToTstring( name )
        );
    }
    return nullptr;
}

/**
 * @brief Tries to open the archive in the main subfile of an opened executable, like 7-Zip.
 *
 * The format handler of the executable selects the main subfile: usually, it is the largest part of the file
 * that is not the code or the usual data of the executable. For example:
 * - a resource (e.g., the CAB archive of an IExpress installer);
 * - the data between the executable and its certificate (e.g., the archive of a signed installer).
 *
 * The main subfile can start after the first 8 MiB of the file: tryOpenSfxArchive does not find an archive there.
 * Also, some format handlers open an archive only if the stream starts with the archive
 * (e.g., the Cab handler from 7-Zip 26.06).
 * If the archive opens, this function sets mDetectedFormat.
 *
 * @note If the main subfile is available, openCallback stays in sub-archive mode,
 *       also if this function returns nullptr.
 * @note 7-Zip also opens an executable in the main subfile, but this function does not.
 *
 * @param exeArchive   the opened executable.
 * @param openCallback the callback that gives the volumes and the password to the format handlers.
 * @param name         the archive path, for the exception message.
 *
 * @return the opened archive, or nullptr if no archive opens at the start of the main subfile.
 *
 * @throws BitException if the format handler finds an encrypted archive but cannot open it.
 */
auto BitInputArchive::tryOpenMainSubfile(
    IInArchive* exeArchive,
    OpenCallback* openCallback,
    const fs::path& name
) -> IInArchive* {
    std::uint32_t subfileIndex = 0;
    CMyComPtr< IInStream > subfileStream;
    try {
        subfileIndex = archiveMainSubfileIndex( exeArchive );
        subfileStream = archiveSubfileStream( exeArchive, subfileIndex );
    } catch ( const BitException& ) {
        // The executable has no main subfile,
        // or the format handler of the executable cannot give a seekable stream on the main subfile.
        return nullptr;
    }

    // Like 7-Zip, we give the subfile path to the open callback as the archive name.
    // After this call, the open callback does not open the volumes of a multi-volume archive next to the executable.
    BitPropVariant subfilePath;
    ( void )exeArchive->GetProperty( subfileIndex, static_cast< PROPID >( BitProperty::Path ), &subfilePath );
    // In COM, a null BSTR is an empty string. OpenCallback::SetSubArchiveName cannot accept a null pointer.
    // NOLINTBEGIN(*-pro-type-union-access)
    const bool hasSubfilePath = subfilePath.isString() && subfilePath.bstrVal != nullptr;
    const wchar_t* subArchiveName = hasSubfilePath ? subfilePath.bstrVal : L"";
    // NOLINTEND(*-pro-type-union-access)
    ( void )openCallback->SetSubArchiveName( subArchiveName );

    return tryOpenStreamStart( subfileStream, openCallback, name );
}

/**
 * @brief Tries to open the stream as an ISO 9660 image.
 *
 * An ISO image can have an executable in its system area (e.g., a type 1 AppImage).
 * If the ISO image opens, this function sets mDetectedFormat.
 *
 * @param inStream     the stream of the executable.
 * @param openCallback the callback that gives the volumes and the password to the format handlers.
 *
 * @return the opened ISO image, or nullptr if the stream does not open as an ISO image.
 */
auto BitInputArchive::tryOpenIsoImage( IInStream* inStream, OpenCallback* openCallback ) -> IInArchive* {
    CMyComPtr< IInArchive > isoArchive;
    try {
        isoArchive = mArchiveHandler.library().initInArchive( BitFormat::Iso );
    } catch ( const BitException& ) {
        return nullptr; // The loaded 7-Zip library does not have the Iso handler.
    }

    inStream->Seek( 0, STREAM_SEEK_SET, nullptr );
    if ( openInputArchive( isoArchive, inStream, ArchiveStartOffset::FileStart, openCallback ) != S_OK ) {
        return nullptr;
    }
    mDetectedFormat = &BitFormat::Iso;
    return isoArchive.Detach();
}

/**
 * @brief Gets the size of the ELF executable at the start of a stream, from the ELF format handler of 7-Zip.
 *
 * The data after this size is not part of the executable.
 *
 * @param inStream     the stream of the executable (e.g., a stream from hideElfPadding).
 * @param openCallback the callback that the format handler receives when it opens the stream.
 *
 * @return the size of the ELF executable, or 0 if the ELF format handler is not available, cannot open the stream,
 *         or cannot give the size.
 */
auto BitInputArchive::elfExecutableSize( IInStream* inStream, OpenCallback* openCallback ) const -> std::uint64_t try {
    const auto elfArchive = mArchiveHandler.library().initInArchive( BitFormat::Elf );
    if ( inStream->Seek( 0, STREAM_SEEK_SET, nullptr ) != S_OK ) {
        return 0;
    }
    if ( openInputArchive( elfArchive, inStream, ArchiveStartOffset::FileStart, openCallback ) != S_OK ) {
        return 0;
    }
    return archivePropertyOf( elfArchive, BitProperty::PhySize ).getUInt64();
} catch ( const BitException& ) {
    // The loaded 7-Zip library does not have the ELF format handler, or the handler cannot give the size.
    return 0;
}

/**
 * @brief Tries to open the archive after an ELF executable (the payload).
 *
 * For example, the SquashFS image of a type 2 AppImage, or the archive of an ELF SFX archive.
 * If the payload opens, this function sets mDetectedFormat and mArchiveStreamOffset.
 *
 * @param inStream      the stream of the executable.
 * @param openCallback  the callback that gives the volumes and the password to the format handlers.
 * @param name          the archive path, for the exception message.
 * @param payloadOffset the position of the payload in the stream (the size of the ELF executable).
 *
 * @return the opened payload, or nullptr if no payload opens.
 *
 * @throws BitException if the format handler of the payload finds an encrypted archive but cannot open it,
 *         or if the size of the stream is not available.
 */
auto BitInputArchive::tryOpenElfPayload(
    IInStream* inStream,
    OpenCallback* openCallback,
    const fs::path& name,
    std::uint64_t payloadOffset
) -> IInArchive* {
    const auto payloadStream = bit7z::make_com< CTailInStream, IInStream >( inStream, payloadOffset );
    IInArchive* payloadArchive = tryOpenStreamStart( payloadStream, openCallback, name );
    if ( payloadArchive != nullptr ) {
        mArchiveStreamOffset = payloadOffset;
    }
    return payloadArchive;
}

/**
 * @brief Opens the archive in the executable stream (e.g., an SFX archive).
 *        If the executable contains no archive, opens the executable.
 *
 * @param inStream     the stream of the executable.
 * @param openCallback the callback that gives the volumes and the password to the format handlers.
 * @param name         the archive path, for the exception message.
 * @param archive      the opened archive. On failure, archive contains the format handler of the executable,
 *                     because the caller uses this handler to find the cause of the open failure.
 *
 * @return S_OK if an archive or the executable opens, otherwise the open result of the executable.
 *
 * @throws BitException if a format handler finds an encrypted archive but cannot open it,
 *         or if the loaded 7-Zip library does not have the handler of the executable format.
 */
auto BitInputArchive::openExecutableArchive(
    IInStream* inStream,
    OpenCallback* openCallback,
    const fs::path& name,
    CMyComPtr< IInArchive >& archive
) -> HRESULT {
    // The data after the executable (the tail) can contain an SFX archive.
    // If the size of the executable is not available, the executable possibly has a tail.
    bool hasTail = true;
    if ( *mDetectedFormat == BitFormat::Elf ) {
        IInArchive* payloadArchive = nullptr;
        const ElfPaddingType paddingType = detectElfPaddingType( inStream );
        if ( paddingType == ElfPaddingType::AppImage1 ) {
            // A type 1 AppImage is an ISO image, with the executable in its system area.
            payloadArchive = tryOpenIsoImage( inStream, openCallback );
        } else {
            // For 7-Zip, an ELF file with data in the padding (e.g., a type 2 AppImage) is not an executable.
            // In this case, the size with the hidden padding gives only the position of the payload.
            const bool hasPaddingData = paddingType != ElfPaddingType::None;
            const std::uint64_t executableSize = hasPaddingData
                ? elfExecutableSize( hideElfPadding( inStream ), openCallback )
                : elfExecutableSize( inStream, openCallback );
            UInt64 streamSize = 0;
            const bool hasExecutableSize = executableSize > 0 &&
                                           inStream->Seek( 0, STREAM_SEEK_END, &streamSize ) == S_OK;
            hasTail = hasPaddingData || !hasExecutableSize || executableSize < streamSize;
            if ( hasExecutableSize && executableSize < streamSize ) {
                // The payload of an ELF executable (e.g., an AppImage) can contain archives without compression
                // (e.g., ZIP files). The format handlers in tryOpenSfxArchive can find these archives before
                // the payload. Thus, we open the payload first.
                payloadArchive = tryOpenElfPayload( inStream, openCallback, name, executableSize );
            }
        }
        if ( payloadArchive != nullptr ) {
            archive.Attach( payloadArchive );
            return S_OK;
        }
    }

    // Like 7-Zip, we do not examine an ELF executable without a tail for an SFX archive.
    // An archive in the data of such an executable (e.g., in an ELF section) is a part of the executable.
    if ( hasTail ) {
        IInArchive* sfxArchive = tryOpenSfxArchive( inStream, openCallback, name );
        if ( sfxArchive != nullptr ) {
            archive.Attach( sfxArchive ); // We own the reference that tryOpenSfxArchive gives.
            return S_OK;
        }
    }

    // The steps before can change the stream position, but the format handler must read from the start.
    inStream->Seek( 0, STREAM_SEEK_SET, nullptr );
    archive = mArchiveHandler.library().initInArchive( *mDetectedFormat );
    const HRESULT res = openInputArchive( archive, inStream, ArchiveStartOffset::None, openCallback );
    if ( res != S_OK ) {
        return res;
    }

    // Of the format handlers of the executables, only the PE format handler gives a main subfile.
    if ( *mDetectedFormat == BitFormat::Pe ) {
        IInArchive* subfileArchive = tryOpenMainSubfile( archive, openCallback, name );
        if ( subfileArchive != nullptr ) {
            // Attach() releases the format handler of the executable.
            // The subfile stream keeps a reference to the data that it reads (the format handler or the input stream).
            archive.Attach( subfileArchive );
        }
    }
    return S_OK;
}
#endif

auto BitInputArchive::openArchiveStream(
    const fs::path& name,
    IInStream* inStream,
    ArchiveStartOffset startOffset
) -> IInArchive* {
    const auto openCallback = bit7z::make_com< OpenCallback >( mArchiveHandler, name );

#ifdef BIT7Z_AUTO_FORMAT
    bool detectedBySignature = false;
    if ( *mDetectedFormat == BitFormat::Auto ) {
        // Format detection from file extension didn't run, or it didn't find a match.
        // Hence, we detect the format from the file signature.
        mDetectedFormat = &detectFormatFromSignature( inStream );
        detectedBySignature = true;
    }

    // Here, a format was detected, either from the file extension, or from the file signature.
    // If no format was detected from either, an exception would have been thrown after failing to detect
    // the format from the signature.

    // If this function throws an exception, CMyComPtr releases the IInArchive object.
    CMyComPtr< IInArchive > inArchive;
    HRESULT res = E_FAIL;
    if (
        mArchiveHandler.format() == BitFormat::Auto &&
        startOffset == ArchiveStartOffset::None &&
        isExecutableFormat( *mDetectedFormat )
    ) {
        // Executable formats are what 7-Zip calls "pre-arc" formats: an embedded archive, if present,
        // takes precedence over the executable containing it (e.g., SFX archives, installers).
        res = openExecutableArchive( inStream, openCallback, name, inArchive );
    } else {
        inArchive = mArchiveHandler.library().initInArchive( *mDetectedFormat );
        res = openInputArchive( inArchive, inStream, startOffset, openCallback );
    }
    if ( res == S_OK ) {
        return inArchive.Detach();
    }

    if ( mArchiveHandler.format() == BitFormat::Auto && !detectedBySignature ) {
        /* User wanted auto-detection of the format, an extension was detected but opening failed, so we try a more
         * precise detection by checking the signature.
         * Note: if the user explicitly specified a format (i.e., not BitFormat::Auto), this check is not performed,
         * and an exception is thrown.
         * Note 2: if signature detection was already performed (detectedBySignature == true), it detected
         * a wrong format (since the open failed), so no further check can be done, and an exception must be thrown. */

        // Opening the file might have changed the current file pointer, so we reset it to the beginning of the file
        // to correctly read the file signature.
        inStream->Seek( 0, STREAM_SEEK_SET, nullptr );
        mDetectedFormat = &detectFormatFromSignature( inStream );
        if ( startOffset == ArchiveStartOffset::None && isExecutableFormat( *mDetectedFormat ) ) {
            // The extension pointed to a non-executable format, so the first SFX scan above was skipped.
            // Now that the signature reveals an executable, we must scan here too: otherwise, an SFX archive
            // with a misleading extension would be opened as its executable wrapper (e.g., Pe), losing access
            // to the embedded archive.
            res = openExecutableArchive( inStream, openCallback, name, inArchive );
        } else {
            inArchive = mArchiveHandler.library().initInArchive( *mDetectedFormat );
            res = openInputArchive( inArchive, inStream, ArchiveStartOffset::None, openCallback );
        }
        if ( res == S_OK ) {
            return inArchive.Detach();
        }
    }
#else
    // NOTE: CMyComPtr ensures the IInArchive is released if an exception is thrown.
    CMyComPtr< IInArchive > inArchive = mArchiveHandler.library().initInArchive( mArchiveHandler.format() );
    const HRESULT res = openInputArchive( inArchive, inStream, startOffset, openCallback );
    if ( res == S_OK ) {
        return inArchive.Detach();
    }
#endif

    throw BitException(
        "Could not open the archive",
        makeOpenError( openCallback, inArchive, res ),
        pathToTstring( name )
    );
}

namespace {
auto detectFormat( const BitInFormat& format, const fs::path& arcPath ) -> const BitInFormat* {
#if defined( BIT7Z_AUTO_FORMAT ) && defined( BIT7Z_DETECT_FROM_EXTENSION )
    return ( format == BitFormat::Auto ? &detectFormatFromExtension( arcPath ) : &format );
#else
    ( void )arcPath; // unused when auto format detection is enabled!
    return &format;
#endif
}
} // namespace

BitInputArchive::BitInputArchive(
    const BitAbstractArchiveHandler& handler,
    const tstring& inFile,
    ArchiveStartOffset startOffset
) : BitInputArchive( handler, tstringToPath( inFile ), startOffset ) {}

BitInputArchive::BitInputArchive(
    const BitAbstractArchiveHandler& handler,
    const fs::path& arcPath,
    ArchiveStartOffset startOffset
) : mDetectedFormat{ detectFormat( handler.format(), arcPath ) },
    mArchiveHandler{ handler },
    mArchivePath{ pathToTstring( arcPath ) } {
    CMyComPtr< IInStream > fileStream;
    if ( *mDetectedFormat != BitFormat::Split && arcPath.extension() == ".001" ) {
        fileStream = bit7z::make_com< CMultiVolumeInStream, IInStream >( arcPath );
    } else {
        fileStream = bit7z::make_com< CFileInStream, IInStream >( arcPath.native() );
    }
    mInArchive = openArchiveStream( arcPath, fileStream, startOffset );
}

BitInputArchive::BitInputArchive(
    const BitAbstractArchiveHandler& handler,
    const buffer_t& inBuffer,
    ArchiveStartOffset startOffset
) : mDetectedFormat{ &handler.format() }, // if auto, detect the format from content, otherwise try the passed format.
    mArchiveHandler{ handler } {
    const auto bufStream = bit7z::make_com< CBufferInStream, IInStream >( inBuffer );
    mInArchive = openArchiveStream( fs::path{}, bufStream, startOffset );
}

BitInputArchive::BitInputArchive(
    const BitAbstractArchiveHandler& handler,
    std::istream& inStream,
    ArchiveStartOffset startOffset
) : mDetectedFormat{ &handler.format() }, // if auto, detect the format from content, otherwise try the passed format.
    mArchiveHandler{ handler } {
    const auto stdStream = bit7z::make_com< CStdInStream, IInStream >( inStream );
    mInArchive = openArchiveStream( fs::path{}, stdStream, startOffset );
}

auto BitInputArchive::detectedFormat() const noexcept -> const BitInFormat& {
#ifdef BIT7Z_AUTO_FORMAT
    // Defensive programming: for how the archive format is detected,
    // a correct BitInputArchive instance should have a non-null mDetectedFormat.
    return mDetectedFormat == nullptr ? BitFormat::Auto : *mDetectedFormat;
#else
    return *mDetectedFormat;
#endif
}

auto BitInputArchive::archiveProperty( BitProperty property ) const -> BitPropVariant {
    auto value = archivePropertyOf( inArchive(), property );
    if ( property != BitProperty::Offset || mArchiveStreamOffset == 0 ) {
        return value;
    }
    // The format handler gives the offset of the archive in its stream only.
    // Like 7-Zip, we add the position of this stream in the input.
    // The positions in some archives are relative to the start of the input (e.g., in a ZIP archive after "zip -A").
    // For these archives, the format handler gives a negative offset as an unsigned value.
    // The unsigned addition wraps around, and its result is the correct offset.
    const std::uint64_t handlerOffset = value.isEmpty() ? 0 : value.getUInt64();
    return BitPropVariant{ mArchiveStreamOffset + handlerOffset };
}

auto BitInputArchive::itemProperty( std::uint32_t index, BitProperty property ) const -> BitPropVariant {
    BitPropVariant itemProperty;
    const HRESULT res = inArchive()->GetProperty( index, static_cast< PROPID >( property ), &itemProperty );
    if ( res != S_OK ) {
        throw BitException(
            "Could not retrieve " + to_string( property ) +
            " of the item at the index " + std::to_string( index ),
            make_hresult_code( res )
        );
    }
    if ( property == BitProperty::Path && itemProperty.isEmpty() && itemsCount() == 1 ) {
        if ( mArchivePath.empty() ) {
            itemProperty = kEmptyFileWideAlias;
        } else {
            auto itemPath = tstringToPath( mArchivePath );
            if ( *mDetectedFormat != BitFormat::Split && itemPath.extension() == ".001" ) {
                itemPath = itemPath.stem();
            }
            itemProperty = pathToSevenzipString( itemPath.stem() );
        }
    }
    return itemProperty;
}

auto BitInputArchive::itemHasProperty( std::uint32_t index, BitProperty property ) const noexcept -> bool {
    BitPropVariant itemProperty;
    return inArchive()->GetProperty( index, static_cast< PROPID >( property ), &itemProperty ) == S_OK;
}

auto BitInputArchive::itemsCount() const -> std::uint32_t {
    return archiveItemsCount( inArchive() );
}

auto BitInputArchive::isItemFolder( std::uint32_t index ) const -> bool {
    const BitPropVariant isItemFolder = itemProperty( index, BitProperty::IsDir );
    return !isItemFolder.isEmpty() && isItemFolder.getBool();
}

auto BitInputArchive::isItemEncrypted( std::uint32_t index ) const -> bool {
    const BitPropVariant isItemEncrypted = itemProperty( index, BitProperty::Encrypted );
    return isItemEncrypted.isBool() && isItemEncrypted.getBool();
}

auto BitInputArchive::archivePath() const noexcept -> const tstring& {
    return mArchivePath;
}

auto BitInputArchive::archiveHasPath() const noexcept -> bool {
    return !mArchivePath.empty();
}

BitInputArchive::BitInputArchive(
    const BitAbstractArchiveHandler& handler,
    const BitInputArchive& parentArchive,
    std::uint32_t subfileIndex,
    ArchiveStartOffset archiveStart
) : mDetectedFormat{ &handler.format() },
    mArchiveHandler{ handler },
    mArchivePath{ parentArchive.itemAt( subfileIndex ).path() } {
    const CMyComPtr< IInStream > subStream = parentArchive.getSubfileStream( subfileIndex );
    mInArchive = openArchiveStream( fs::path{}, subStream, archiveStart );
}

auto BitInputArchive::initUpdatableArchive( IOutArchive** newArc ) const -> HRESULT {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    return inArchive()->QueryInterface( bit7z::IID_IOutArchive, reinterpret_cast< void** >( newArc ) );
}

BitInputArchive::BitInputArchive( const BitAbstractArchiveHandler& handler, const BitArchiveItemOffset& nestedItem )
    : mDetectedFormat{ &handler.format() },
      mArchiveHandler{ handler },
      mArchivePath{ nestedItem.path() } {
    CMyComPtr< IInArchive > arc = mArchiveHandler.library().initInArchive( mArchiveHandler.format() );
    mInArchive = arc.Detach();
}

namespace {
BIT7Z_NODISCARD
auto itemRootFolder( native_string path, const bool isDir ) -> native_string {
#ifdef _WIN32
    const auto firstSeparator = path.find_first_of( L"/\\" );
#else
    const auto firstSeparator = path.find_first_of( '/' );
#endif
    if ( firstSeparator == native_string::npos ) {
        // The path has no components: if it's a folder itself, it is the root element;
        // otherwise, it doesn't have a root folder component.
        if ( isDir ) {
            return path; // `path` is implicitly moved on return.
        }
        return native_string{};
    }

    if ( firstSeparator == 0 ) {
        return {}; // The path starts with a separator (should not happen in well-formed archives).
    }

    return path.substr( 0, firstSeparator );
}
} // namespace

auto BitInputArchive::rootFolder() const -> tstring {
    auto currentItem = cbegin();
    const auto archiveEnd = cend();

    if ( currentItem == archiveEnd ) {
        return {}; // Archive is empty (no items).
    }

    native_string rootFolder;
    do { // NOLINT(*-avoid-do-while)
        auto currentRoot = itemRootFolder( currentItem->nativePath(), currentItem->isDir() );
        if ( currentRoot.empty() ) {
            return {};
        }

        if ( rootFolder.empty() ) {
            rootFolder = std::move( currentRoot );
        } else if ( rootFolder != currentRoot ) {
            return {};
        } else {
            // Do nothing.
        }

        ++currentItem;
    } while ( currentItem != archiveEnd );

    // If we exit the loop, it means that all the items have the same root folder;
    // otherwise, we would have already exited the function.
    return to_tstring( rootFolder );
}

auto BitInputArchive::handler() const noexcept -> const BitAbstractArchiveHandler& {
    return mArchiveHandler;
}

void BitInputArchive::useFormatProperty( const wchar_t* name, const BitPropVariant& property ) const {
    CMyComPtr< ISetProperties > setProperties;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    HRESULT res = inArchive()->QueryInterface( IID_ISetProperties, reinterpret_cast< void** >( &setProperties ) );
    if ( res != S_OK ) {
        throw BitException( "ISetProperties unsupported", make_hresult_code( res ) );
    }

    const auto propertyNames = { name };
    const auto propertyValues = { property };
    res = setProperties->SetProperties(
        propertyNames.begin(),
        propertyValues.begin(),
        static_cast< std::uint32_t >( propertyNames.size() )
    );
    if ( res != S_OK ) {
        throw BitException( "Cannot use the archive format property", make_hresult_code( res ) );
    }
}

void BitInputArchive::extractTo( const tstring& outDir, BitIndicesView indices ) const {
    // Find if any index passed by the user is not in the valid range [0, itemsCount() - 1]
    const auto invalidIndex = findInvalidIndex( indices );
    if ( invalidIndex != indices.cend() ) {
        throw BitException(
            "Cannot extract item at the index " + std::to_string( *invalidIndex ),
            make_error_code( BitError::InvalidIndex )
        );
    }

    const auto callback = bit7z::make_com< FileExtractCallback, ExtractCallback >( *this, outDir );
    extractArchive( callback, ExtractMode::Extract, indices );
}

namespace {
BIT7Z_ALWAYS_INLINE
auto shouldProcessItem( const BitArchiveItem& item, const tstring& itemFilter, bool extractMatchingItems ) -> bool {
    /* This condition is true only if the current item either:
     *  - matches the wildcard pattern, and we must include any matching item; or
     *  - doesn't match the wildcard pattern, and we must exclude those that match. */
    return filesystem::fsutil::wildcardMatch( itemFilter, item.path() ) == extractMatchingItems;
}

#ifdef BIT7Z_REGEX_MATCHING
BIT7Z_ALWAYS_INLINE
auto shouldProcessItem( const BitArchiveItem& item, const tregex& itemFilter, bool extractMatchingItems ) -> bool {
    /* This condition is true only if the current item either:
     *  - matches the regex pattern, and we must include any matching item; or
     *  - doesn't match the regex pattern, and we must exclude those that match. */
    return std::regex_match( item.path(), itemFilter ) == extractMatchingItems;
}
#endif
} // namespace

void BitInputArchive::extractMatchingTo(
    const tstring& outDir,
    const tstring& itemFilter,
    FilterPolicy policy
) const {
    if ( itemFilter.empty() ) {
        throw BitException( "Cannot extract items", make_error_code( BitError::FilterNotSpecified ) );
    }

    const bool extractMatchingItems = policy == FilterPolicy::Include;
    extractTo(
        outDir,
        [ &itemFilter, extractMatchingItems ] ( const BitArchiveItem& item ) -> FilterResult {
            return shouldProcessItem( item, itemFilter, extractMatchingItems )
                       ? FilterResult::ProcessItem
                       : FilterResult::SkipItem;
        }
    );
}

#ifdef BIT7Z_REGEX_MATCHING

void BitInputArchive::extractMatchingRegexTo(
    const tstring& outDir,
    const tstring& regex,
    FilterPolicy policy
) const {
    if ( regex.empty() ) {
        throw BitException( "Cannot extract items", make_error_code( BitError::FilterNotSpecified ) );
    }

    const tregex regexFilter( regex, tregex::ECMAScript | tregex::optimize ); //-V2006
    extractMatchingTo( outDir, regexFilter, policy );
}

void BitInputArchive::extractMatchingTo( const tstring& outDir, const tregex& regex, FilterPolicy policy ) const {
    const bool extractMatchingItems = policy == FilterPolicy::Include;
    extractTo(
        outDir,
        [ &regex, extractMatchingItems ] ( const BitArchiveItem& item ) -> FilterResult {
            return shouldProcessItem( item, regex, extractMatchingItems )
                       ? FilterResult::ProcessItem
                       : FilterResult::SkipItem;
        }
    );
}

#endif

/* Note: even though BitIndicesView is implicitly constructible from a single index, this overload is needed
 * because plain zero indices (e.g., a literal 0) are also null pointer constants: without it, they would be
 * ambiguously convertible to both BitIndicesView and the std::function-based callbacks of the sibling
 * overloads. A std::uint32_t argument instead binds here via a standard conversion,
 * which takes precedence over the user-defined ones. */
void BitInputArchive::extractTo( const tstring& outDir, std::uint32_t index ) const {
    // Note: the explicit BitIndicesView is needed to avoid recursing into this same overload.
    extractTo( outDir, BitIndicesView{ index } );
}

void BitInputArchive::extractTo( const tstring& outDir, FilterCallback filterCallback ) const {
    const auto callback = bit7z::make_com< FileExtractCallback, ExtractCallback >(
        *this,
        outDir,
        std::move( filterCallback )
    );
    extractArchive( callback, ExtractMode::Extract );
    if ( !callback->extractionAttempted() ) {
        throw BitException( "Cannot extract items", make_error_code( BitError::NoMatchingItems ) );
    }
}

void BitInputArchive::extractTo( const tstring& outDir, RenameCallback renameCallback ) const {
    const auto callback = bit7z::make_com< FileExtractCallback, ExtractCallback >(
        *this,
        outDir,
        FilterCallback{},
        std::move( renameCallback )
    );
    extractArchive( callback, ExtractMode::Extract );
}

void BitInputArchive::extractTo( const tstring& outDir, LegacyRenameCallback renameCallback ) const {
    // Adapt the deprecated (index, path) callback to the item-based RenameCallback.
    extractTo( outDir, [ legacyCallback = std::move( renameCallback ) ] ( const BitArchiveItem& item ) -> tstring {
        return legacyCallback( item.index(), item.path() );
    } );
}

namespace {
constexpr auto nativeDot = BIT7Z_NATIVE_STRING( "." );

BIT7Z_ALWAYS_INLINE
auto shouldFilterItem( const native_string& path, const BitArchiveItem& item, FolderPathPolicy policy ) -> bool {
    constexpr auto nativeDotDot = BIT7Z_NATIVE_STRING( ".." );
    return ( starts_with( path, nativeDotDot ) ||
             ( ( path.empty() || path == nativeDot ) && ( policy == FolderPathPolicy::Strip || !item.isDir() ) ) );
}

// Computes the destination path (relative to the output directory) for an item being extracted
// from the folder at folderFsPath, or an empty path if the item must be skipped.
// The FolderPathPolicy shapes the prefix (the selected folder's own path); when directories must
// not be retained, the remainder (the part below the folder) is flattened to its filename.
auto folderItemDestination(
    const BitArchiveItem& item,
    const fs::path& folderFsPath,
    const fs::path& folderName,
    FolderPathPolicy policy,
    bool retainDirs
) -> fs::path {
    fs::path itemPath{ item.nativePath() };
    const fs::path relativePath = itemPath.lexically_relative( folderFsPath );
    if ( shouldFilterItem( relativePath.native(), item, policy ) ) {
        return {}; // Skipping the item.
    }

    const bool flattenRemainder = !retainDirs && relativePath.native() != nativeDot;
    fs::path remainder = flattenRemainder ? relativePath.filename() : relativePath;
    switch ( policy ) {
        case FolderPathPolicy::KeepPath:
            if ( flattenRemainder ) {
                return folderFsPath / remainder;
            }
            return itemPath; // Separate return (not a ternary) to allow moving itemPath.
        case FolderPathPolicy::KeepName:
            return relativePath.native() == nativeDot ? folderName : folderName / remainder;
        case FolderPathPolicy::Strip:
        default:
            return remainder;
    }
}
} // namespace

void BitInputArchive::extractFolderTo(
    const tstring& outDir,
    const tstring& folderPath,
    FolderPathPolicy policy
) const {
    if ( folderPath.empty() || filesystem::fsutil::containsDotReferences( folderPath ) ) {
        throw BitException(
            "Invalid folder path to be extracted from the archive",
            std::make_error_code( std::errc::invalid_argument )
        );
    }

    if ( isPathSeparator( folderPath.front() ) ) {
        throw BitException(
            "The folder path must be relative",
            std::make_error_code( std::errc::invalid_argument )
        );
    }

    const auto folderFsPath = tstringToPath( folderPath );
    const auto folderName = isPathSeparator( folderPath.back() )
                                ? folderFsPath.parent_path().filename()
                                : folderFsPath.filename();
    const bool retainDirs = handler().retainDirectories();

    std::uint32_t matchingCount = 0;
    auto renameCallback =
        [ &folderFsPath, &folderName, &policy, &retainDirs, &matchingCount ] ( const BitArchiveItem& item ) -> tstring {
        const auto destination = folderItemDestination( item, folderFsPath, folderName, policy, retainDirs );
        if ( destination.empty() ) {
            return {}; // Skipping the item.
        }
        ++matchingCount;
        return pathToTstring( destination );
    };
    const auto callback = bit7z::make_com< FileExtractCallback, ExtractCallback >(
        *this,
        outDir,
        FilterCallback{},
        std::move( renameCallback )
    );
    extractArchive( callback, ExtractMode::Extract );
    if ( matchingCount == 0 ) {
        throw BitException(
            "No item inside the given folder path within the archive",
            std::make_error_code( std::errc::invalid_argument )
        );
    }
}

void BitInputArchive::extractRootFolderContentTo( const tstring& outDir ) const {
    const auto folderPath = rootFolder();
    if ( folderPath.empty() ) {
        throw BitException(
            "The archive does not have a single root folder",
            make_error_code( BitError::NoMatchingItems )
        );
    }

    // Note: if we are here, it means that all the items in the archive have the same root folder prefix.
    // So we can simply strip it from the path to obtain the path of the item within the root folder.
    const auto stripDirs = !handler().retainDirectories();
    const auto rootPrefixLength = folderPath.length();
    auto renameCallback = [ stripDirs, rootPrefixLength ]( const BitArchiveItem& item ) -> tstring {
        auto originalItemPath = item.path();
        if ( originalItemPath.length() <= rootPrefixLength ) {
            // Should not happen, but better be safe.
            return {};
        }

        // The returned string starts just after the root prefix and any separators following it.
        auto startPos = originalItemPath.find_first_not_of( kSeparators, rootPrefixLength );
        if ( startPos == tstring::npos ) {
            // No non-separator character after the root prefix (should not happen).
            return {};
        }

        if ( stripDirs ) {
            // Flatten: the basename begins right after the last separator.
            const auto lastSeparator = originalItemPath.find_last_of( kSeparators );
            if ( lastSeparator != tstring::npos ) {
                startPos = lastSeparator + 1;
            }
        }
        originalItemPath.erase( 0, startPos );
        return originalItemPath;
    };
    extractTo( outDir, std::move( renameCallback ) );
}

void BitInputArchive::extractTo( buffer_t& outBuffer, std::uint32_t index ) const {
    if ( isInvalidIndex( index ) ) {
        throw BitException(
            "Cannot extract item at the index " + std::to_string( index ),
            make_error_code( BitError::InvalidIndex )
        );
    }

    if ( isItemFolder( index ) ) { // Consider only files, not folders
        throw BitException(
            "Cannot extract item at the index " + std::to_string( index ) + " to the buffer",
            make_error_code( BitError::ItemIsAFolder )
        );
    }

    auto bufferCallback = [ &outBuffer ] ( const BitArchiveItem&, const tstring& ) -> buffer_t& {
        return outBuffer;
    };
    const auto extractCallback = bit7z::make_com< BufferExtractCallback, ExtractCallback >(
        *this,
        std::move( bufferCallback )
    );
    /* Note: if the extraction fails, the buffer keeps what was extracted into it, if anything, as a file extracted to
     * disk would; otherwise, it's left as it was (e.g., if OverwriteMode::None refused to erase it). */
    extractArchive( extractCallback, ExtractMode::Extract, index );
}

void BitInputArchive::extractMatchingTo( buffer_t& outBuffer, const tstring& itemFilter, FilterPolicy policy ) const {
    if ( itemFilter.empty() ) {
        throw BitException( "Cannot extract items", make_error_code( BitError::FilterNotSpecified ) );
    }

    const bool extractMatchingItems = policy == FilterPolicy::Include;
    extractTo(
        outBuffer,
        [ &itemFilter, extractMatchingItems ] ( const BitArchiveItem& item ) -> FilterResult {
            return shouldProcessItem( item, itemFilter, extractMatchingItems )
                       ? FilterResult::ProcessItem
                       : FilterResult::SkipItem;
        }
    );
}

#ifdef BIT7Z_REGEX_MATCHING

void BitInputArchive::extractMatchingRegexTo( buffer_t& outBuffer, const tstring& regex, FilterPolicy policy ) const {
    if ( regex.empty() ) {
        throw BitException( "Cannot extract items", make_error_code( BitError::FilterNotSpecified ) );
    }

    const tregex regexFilter( regex, tregex::ECMAScript | tregex::optimize ); //-V2006
    extractMatchingTo( outBuffer, regexFilter, policy );
}

void BitInputArchive::extractMatchingTo( buffer_t& outBuffer, const tregex& regex, FilterPolicy policy ) const {
    const bool extractMatchingItems = policy == FilterPolicy::Include;
    extractTo(
        outBuffer,
        [ &regex, &extractMatchingItems ] ( const BitArchiveItem& item ) -> FilterResult {
            return shouldProcessItem( item, regex, extractMatchingItems )
                       ? FilterResult::ProcessItem
                       : FilterResult::SkipItem;
        }
    );
}

#endif

BitInputArchive::~BitInputArchive() {
    if ( mInArchive != nullptr ) {
        inArchive()->Close();
        mInArchive->Release();
    }
}

void BitInputArchive::extractTo( buffer_t& outBuffer, FilterCallback filterCallback ) const {
    auto bufferCallback = [ &outBuffer ] ( const BitArchiveItem&, const tstring& ) -> buffer_t& {
        return outBuffer;
    };
    const auto callback = bit7z::make_com< BufferExtractCallback, ExtractCallback >(
        *this,
        std::move( bufferCallback ),
        std::move( filterCallback )
    );
    extractArchive( callback, ExtractMode::Extract );
    if ( !callback->extractionAttempted() ) {
        throw BitException( "Cannot extract items", make_error_code( BitError::NoMatchingFile ) );
    }
}

void BitInputArchive::extractTo( byte_t* outBuffer, std::size_t size, std::uint32_t index ) const {
    if ( outBuffer == nullptr ) {
        throw BitException(
            "Cannot extract the item at the index " + std::to_string( index ) + " to the buffer",
            make_error_code( BitError::NullOutputBuffer )
        );
    }

    if ( isInvalidIndex( index ) ) {
        throw BitException(
            "Cannot extract the item at the index " + std::to_string( index ) + " to the buffer",
            make_error_code( BitError::InvalidIndex )
        );
    }

    if ( isItemFolder( index ) ) { // Consider only files, not folders
        throw BitException(
            "Cannot extract the item at the index " + std::to_string( index ) + " to the buffer",
            make_error_code( BitError::ItemIsAFolder )
        );
    }

    const auto itemSize = itemProperty( index, BitProperty::Size ).getUInt64();
    if ( size != itemSize ) {
        throw BitException(
            "Cannot extract archive to pre-allocated buffer",
            make_error_code( BitError::InvalidOutputBufferSize )
        );
    }

    const auto extractCallback = bit7z::make_com< FixedBufferExtractCallback, ExtractCallback >(
        *this,
        outBuffer,
        size
    );
    extractArchive( extractCallback, ExtractMode::Extract, index );
}

void BitInputArchive::extractTo( std::ostream& outStream, std::uint32_t index ) const {
    if ( isInvalidIndex( index ) ) {
        throw BitException(
            "Cannot extract item at the index " + std::to_string( index ),
            make_error_code( BitError::InvalidIndex )
        );
    }

    if ( isItemFolder( index ) ) { // Consider only files, not folders
        throw BitException(
            "Cannot extract item at the index " + std::to_string( index ) + " to the buffer",
            make_error_code( BitError::ItemIsAFolder )
        );
    }

    const auto extractCallback = bit7z::make_com< StreamExtractCallback, ExtractCallback >( *this, outStream );
    extractArchive( extractCallback, ExtractMode::Extract, index );
}

void BitInputArchive::extractTo( std::map< tstring, buffer_t >& outMap ) const {
    // Note: the [] operator creates the buffer if it does not already exist.
    auto bufferCallback = [ &outMap ] ( const BitArchiveItem&, const tstring& path ) -> buffer_t& {
        return outMap[ path ];
    };
    extractTo( std::move( bufferCallback ) );
}

void BitInputArchive::extractTo( ItemBufferCallback callback, BitIndicesView indices ) const {
    requireCallbackForExtraction( callback );

    // Find if any index passed by the user is not in the valid range [0, itemsCount() - 1]
    const auto invalidIndex = findInvalidIndex( indices );
    if ( invalidIndex != indices.cend() ) {
        throw BitException(
            "Cannot extract item at the index " + std::to_string( *invalidIndex ),
            make_error_code( BitError::InvalidIndex )
        );
    }
    const auto extractCallback = bit7z::make_com< BufferExtractCallback, ExtractCallback >(
        *this,
        std::move( callback )
    );
    extractArchive( extractCallback, ExtractMode::Extract, indices );
}

/* Note: even though BitIndicesView is implicitly constructible from a single index, this overload is needed
 * because plain zero indices (e.g., a literal 0) are also null pointer constants: without it, they would be
 * ambiguously convertible to both BitIndicesView and the FilterCallback of the sibling overload.
 * A std::uint32_t argument instead binds here via a standard conversion,
 * which takes precedence over the user-defined ones. */
void BitInputArchive::extractTo( ItemBufferCallback callback, std::uint32_t index ) const {
    // Note: the explicit BitIndicesView is needed to avoid recursing into this same overload.
    extractTo( std::move( callback ), BitIndicesView{ index } );
}

void BitInputArchive::extractTo( ItemBufferCallback callback, FilterCallback filterCallback ) const {
    requireCallbackForExtraction( callback );

    const auto extractCallback = bit7z::make_com< BufferExtractCallback, ExtractCallback >(
        *this,
        std::move( callback ),
        std::move( filterCallback )
    );
    extractArchive( extractCallback, ExtractMode::Extract );
    if ( !extractCallback->extractionAttempted() ) {
        throw BitException( "Cannot extract items", make_error_code( BitError::NoMatchingItems ) );
    }
}

void BitInputArchive::extractTo( BufferCallback callback, BitIndicesView indices ) const {
    // Checked here since the delegated overload can't detect the wrapped callback being empty.
    requireCallbackForExtraction( callback );

    extractTo(
        [ legacyCallback = std::move( callback ) ]( const BitArchiveItem& item, const tstring& path ) -> buffer_t& {
            return legacyCallback( item.index(), path );
        },
        indices
    );
}

void BitInputArchive::extractTo( RawDataCallback callback, BitIndicesView indices ) const {
    requireCallbackForExtraction( callback );

    // Find if any index passed by the user is not in the valid range [0, itemsCount() - 1]
    const auto invalidIndex = findInvalidIndex( indices );
    if ( invalidIndex != indices.cend() ) {
        throw BitException(
            "Cannot extract item at the index " + std::to_string( *invalidIndex ),
            make_error_code( BitError::InvalidIndex )
        );
    }

    const auto extractCallback = bit7z::make_com< RawDataExtractCallback, ExtractCallback >(
        *this,
        std::move( callback )
    );
    extractArchive( extractCallback, ExtractMode::Extract, indices );
}

void BitInputArchive::test( BitIndicesView indices ) const {
    // Find if any index passed by the user is not in the valid range [0, itemsCount() - 1]
    const auto invalidIndex = findInvalidIndex( indices );
    if ( invalidIndex != indices.cend() ) {
        throw BitException(
            "Cannot extract item at the index " + std::to_string( *invalidIndex ),
            make_error_code( BitError::InvalidIndex )
        );
    }

    testArchive( indices );
}

void BitInputArchive::testItem( std::uint32_t index ) const {
    test( index );
}

auto BitInputArchive::ConstIterator::operator++() noexcept -> BitInputArchive::ConstIterator& {
    ++mItemOffset;
    return *this;
}

// NOLINTNEXTLINE(cert-dcl21-cpp)
auto BitInputArchive::ConstIterator::operator++( int ) noexcept -> BitInputArchive::ConstIterator {
    ConstIterator incremented = *this;
    ++( *this );
    return incremented;
}

auto BitInputArchive::ConstIterator::operator==( const BitInputArchive::ConstIterator& other ) const noexcept -> bool {
    return mItemOffset == other.mItemOffset;
}

auto BitInputArchive::ConstIterator::operator!=( const BitInputArchive::ConstIterator& other ) const noexcept -> bool {
    return !( *this == other );
}

auto BitInputArchive::ConstIterator::operator*() const noexcept -> BitInputArchive::ConstIterator::reference {
    return mItemOffset;
}

auto BitInputArchive::ConstIterator::operator->() const noexcept -> BitInputArchive::ConstIterator::pointer {
    return &mItemOffset;
}

BitInputArchive::ConstIterator::ConstIterator( std::uint32_t itemIndex, const BitInputArchive& itemArchive ) noexcept
    : mItemOffset( itemArchive, itemIndex ) {}

auto BitInputArchive::begin() const noexcept -> BitInputArchive::ConstIterator {
    return ConstIterator{ 0, *this };
}

auto BitInputArchive::end() const noexcept -> BitInputArchive::ConstIterator try {
    return ConstIterator{ itemsCount(), *this }; //-V509
} catch ( const BitException& ) {
    return begin();
}

auto BitInputArchive::cbegin() const noexcept -> BitInputArchive::ConstIterator {
    return begin();
}

auto BitInputArchive::cend() const noexcept -> BitInputArchive::ConstIterator {
    return end();
}

auto BitInputArchive::find( const tstring& path ) const noexcept -> BitInputArchive::ConstIterator {
    /* Windows supports both '/' and '\' characters as path separators,
     * but 7-Zip reports item paths with the \ path separator.
     * To support both path separators in the user-supplied path,
     * we use the fs::path's element-wise path equality operator.
     *
     * Other operating systems usually only support the '/' path separator,
     * and 7-Zip uses this in the item paths, so we only need to compare the path strings. */
#ifdef _WIN32
    const auto pathToFind = tstringToPath( path );
    return std::find_if(
        begin(),
        end(),
        [ &pathToFind ] ( const BitArchiveItemOffset& oldItem ) -> bool {
            return oldItem.nativePath() == pathToFind;
        }
    );
#else
    return std::find_if(
        begin(),
        end(),
        [ &path ] ( const BitArchiveItemOffset& oldItem ) -> bool {
            return oldItem.path() == path;
        }
    );
#endif
}

auto BitInputArchive::findByName( const tstring& name ) const noexcept -> BitInputArchive::ConstIterator {
    // Note: when tstring is the same type as native_string (BIT7Z_USE_NATIVE_STRING is ON, or we are on a POSIX system)
    // we just take a reference to the name string; in other cases, we get a new string, and the reference variable
    // extends its lifetime.
    const auto& nameToFind = to_native_string( name );
    return std::find_if(
        begin(),
        end(),
        [ &nameToFind ] ( const BitArchiveItemOffset& oldItem ) -> bool {
            return oldItem.nativeName() == nameToFind;
        }
    );
}

auto BitInputArchive::contains( const tstring& path ) const noexcept -> bool {
    return find( path ) != end();
}

auto BitInputArchive::itemAt( std::uint32_t index ) const -> BitArchiveItemOffset {
    if ( isInvalidIndex( index ) ) {
        throw BitException(
            "Cannot get the item at the index " + std::to_string( index ),
            make_error_code( BitError::InvalidIndex )
        );
    }
    return { *this, index };
}

auto BitInputArchive::mainSubfileIndex() const -> std::uint32_t {
    return archiveMainSubfileIndex( inArchive() );
}

void BitInputArchive::openArchiveSeqStream( ISequentialInStream* inStream ) const {
    // Trying to open the archive as a sequential stream.
    CMyComPtr< IArchiveOpenSeq > inSeqArchive{};

    // NOLINTNEXTLINE(*-pro-type-reinterpret-cast)
    HRESULT res = inArchive()->QueryInterface( IID_IArchiveOpenSeq, reinterpret_cast< void** >( &inSeqArchive ) );
    if ( res != S_OK ) {
        // The format's handler doesn't implement IArchiveOpenSeq at all: a structural, permanent
        // limitation of the format, not a transient failure of this particular call, so it gets
        // its own error code instead of the raw (and, here, uninformative) HRESULT.
        throw BitException( "Archive format not supported as a nested archive", BitError::UnsupportedOperation );
    }

    res = inSeqArchive->OpenSeq( inStream );
    if ( res != S_OK ) {
        // Note: as when opening a non-nested archive (see makeOpenError), an S_FALSE result means the handler couldn't
        // open the stream as the requested format, reported as IsNotArc instead of the opaque raw HRESULT.
        throw BitException(
            "Could not open the nested archive",
            res == S_FALSE ? make_error_code( OpenError::IsNotArc ) : make_hresult_code( res )
        );
    }
}

auto BitInputArchive::getSubfileStream( std::uint32_t index ) const -> CMyComPtr< IInStream > {
    return archiveSubfileStream( inArchive(), index );
}

void BitInputArchive::extractSequentially( BufferQueue& queue, std::uint32_t index ) const {
    const auto extractCallback = bit7z::make_com< SequentialExtractCallback, ExtractCallback >( *this, queue );
    extractArchive( extractCallback, ExtractMode::Extract, index );
}

void BitInputArchive::extractArchive( ExtractCallback* callback, ExtractMode mode, BitIndicesView indices ) const {
    const auto numItems = indices.empty() ? std::numeric_limits< std::uint32_t >::max() : indices.size();
    const HRESULT res = inArchive()->Extract( indices.data(), numItems, static_cast< std::int32_t >( mode ), callback );
    /* Note: also if the extraction succeeded, as some formats' handlers ignore a callback's failure, going on
     * extracting: e.g., the AR, CramFS, FLV, Mach-O, and NSIS ones, reporting the total size; and the BZip2, XZ, and
     * Zstandard ones, reporting the progress once done. */
    callback->rethrowStoredException();
    if ( res == S_OK ) {
        return;
    }
    throw BitException(
        mode == ExtractMode::Test ? "Could not test the archive" : "Could not extract the archive",
        make_hresult_code( res )
    );
}

auto BitInputArchive::isInvalidIndex( std::uint32_t index ) const -> bool {
    return index >= itemsCount();
}

auto BitInputArchive::findInvalidIndex( BitIndicesView indices ) const -> BitIndicesView::const_iterator {
    if ( indices.data() == nullptr ) {
        return indices.cend();
    }

    const auto count = itemsCount();
    return std::find_if(
        indices.cbegin(),
        indices.cend(),
        [ &count ] ( std::uint32_t index ) noexcept -> bool {
            return index >= count;
        }
    );
}

auto BitInputArchive::inArchive() const noexcept -> IInArchive* {
    return mInArchive;
}

auto BitInputArchive::close() const noexcept -> HRESULT {
    return inArchive()->Close();
}

void BitInputArchive::testArchive( BitIndicesView indices ) const {
    byte_t dummyBuffer{};
    const auto extractCallback = bit7z::make_com< FixedBufferExtractCallback, ExtractCallback >(
        *this,
        &dummyBuffer,
        1u
    );
    extractArchive( extractCallback, ExtractMode::Test, indices );
}

auto BitInputArchive::itemAtUnchecked( std::uint32_t index ) const -> BitArchiveItemOffset {
    return { *this, index };
}

} // namespace bit7z
