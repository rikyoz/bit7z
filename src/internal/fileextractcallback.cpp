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

#include "internal/fileextractcallback.hpp"

#include "bitexception.hpp"
#include "bitinputarchive.hpp"
#include "bittypes.hpp"
#include "internal/extractcallback.hpp"
#include "internal/fsutil.hpp"
#include "internal/operationresult.hpp"
#include "internal/stringutil.hpp"
#include "internal/util.hpp"

#include <cstdint>
#include <system_error>

using namespace NWindows;

namespace bit7z {

FileExtractCallback::FileExtractCallback(
    const BitInputArchive& inputArchive,
    const tstring& directoryPath,
    FilterCallback filterCallback,
    RenameCallback renameCallback
) : ExtractCallback( inputArchive, std::move( filterCallback ) ),
    mOutPathBuilder( directoryPath ),
    mRetainDirectories( inputArchive.handler().retainDirectories() ),
    mRenameCallback{ std::move( renameCallback ) },
    mExtractionAttempted{ false } {}

auto FileExtractCallback::extractionAttempted() const -> bool {
    return mExtractionAttempted;
}

void FileExtractCallback::releaseStream() {
    mFileOutStream.Release();
}

auto FileExtractCallback::finishOperation( OperationResult operationResult ) -> HRESULT {
    const HRESULT result = operationResult != OperationResult::Success ? E_FAIL : S_OK;
    if ( mFileOutStream == nullptr ) {
        return result;
    }

    // Note: here mCurrentItem is engaged with a value, so there's no need to check if it has one.

#ifdef _WIN32
    if ( extractMode() == ExtractMode::Extract && mCurrentItem->hasTimeAttributes() ) {
        const auto creationTime = mCurrentItem->creationTime();
        const auto accessTime = mCurrentItem->accessTime();
        const auto modifiedTime = mCurrentItem->modifiedTime();
        mFileOutStream->setFileTime( creationTime, accessTime, modifiedTime );
    }
#endif

    mFileOutStream.Release();

    if ( extractMode() != ExtractMode::Extract ) { // No need to set attributes or modified time of the file.
        return result;
    }

#ifndef _WIN32
    if ( mCurrentItem->hasTimeAttributes() ) {
        filesystem::fsutil::setFileModifiedTime( mFilePathOnDisk, mCurrentItem->modifiedTime() );
    }
#endif

    if ( mCurrentItem->areAttributesDefined() ) {
        filesystem::fsutil::setFileAttributes( mOutPathBuilder, mFilePathOnDisk, mCurrentItem->attributes() );
    }
    return result;
}

constexpr auto kCannotDeleteOutput = "Cannot delete output file";

auto FileExtractCallback::getOutStream( const BitArchiveItem& item, ISequentialOutStream** outStream ) -> HRESULT {
    const auto& processedItem = mCurrentItem.emplace( inputArchive(), item.index() );

    auto filePath = processedItem.path();

    if ( mRenameCallback ) {
        // The callback receives the archive item (with its original path) and returns the
        // destination path on the filesystem; an empty result skips the item.
        filePath = tstringToPath( mRenameCallback( item ) );
    }

    const auto itemIsFolder = item.isDir();

    if ( filePath.empty() || ( itemIsFolder && filePath == BIT7Z_NATIVE_STRING( "/" ) ) ) {
        return S_OK;
    }

    mFilePathOnDisk = mOutPathBuilder.buildPath( filePath );

    if ( !itemIsFolder ) { // File
        if ( mHandler.fileCallback() ) {
#if !defined( _WIN32 ) || defined( BIT7Z_USE_NATIVE_STRING )
            // Here we don't use the path_to_tstring function to avoid allocating a new string object.
            const auto& filePathString = filePath.native();
#else
            const auto filePathString = pathToTstring( filePath );
#endif
            mHandler.fileCallback()( filePathString );
        }

        std::error_code error;

        // Note: fs::exists( path ) follows the symbolic links, thus it does not find the dangling ones.
        if ( fs::exists( fs::symlink_status( mFilePathOnDisk, error ) ) ) {
            const OverwriteMode overwriteMode = mHandler.overwriteMode();

            switch ( overwriteMode ) {
                case OverwriteMode::None: {
                    throw BitException(
                        kCannotDeleteOutput,
                        make_hresult_code( E_ABORT ),
                        pathToTstring( mFilePathOnDisk )
                    );
                }
                case OverwriteMode::Skip: {
                    return S_OK;
                }
                case OverwriteMode::Overwrite:
                default: {
                    if ( !fs::remove( mFilePathOnDisk, error ) ) {
                        throw BitException( kCannotDeleteOutput, error, pathToTstring( mFilePathOnDisk ) );
                    }
                    break;
                }
            }
        } else {
            const auto parentPath = mFilePathOnDisk.parent_path();
            if ( !fs::exists( parentPath, error ) ) {
                fs::create_directories( parentPath, error );
            }
            // TODO: Handle errors
        }

        auto outStreamLoc = bit7z::make_com< CFileOutStream >( mFilePathOnDisk, FileFlag::CreateAlways );
        mFileOutStream = outStreamLoc;
        *outStream = outStreamLoc.Detach();
    } else if ( mRetainDirectories ) { // Directory, and we must retain it
        std::error_code error;
        if ( !fs::exists( mFilePathOnDisk, error ) ) {
            fs::create_directories( mFilePathOnDisk, error );
        }
        // TODO: Handle errors
    } else {
        // No action needed
    }
    mExtractionAttempted = true;
    return S_OK;
}

} // namespace bit7z
