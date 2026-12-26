/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
#ifndef BITINPUTARCHIVE_HPP
#define BITINPUTARCHIVE_HPP

#include "bit7zlibrary.hpp"
#include "bitabstractarchivehandler.hpp"
#include "bitarchiveitemoffset.hpp"
#include "bitdefines.hpp"
#include "bitformat.hpp"
#include "bitfs.hpp"
#include "bitindicesview.hpp"
#include "bitpropvariant.hpp"
#include "bittypes.hpp"
#include "bitwindows.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <istream>
#include <map>
#include <ostream>
#include <vector>

struct IInStream;
struct IInArchive;
struct IOutArchive;
struct ISequentialInStream;

namespace bit7z {

class BufferQueue;
class ExtractCallback;
class OpenCallback;

enum struct ExtractMode : std::uint8_t;

/**
 * @brief Offset from where the archive starts within the input file.
 */
enum struct ArchiveStartOffset : std::uint8_t {
    None,   ///< Don't specify an archive start offset. For some formats, like Zip archives,
            ///< this means that the whole input file will be searched for the archive's start.
    FileStart ///< Check only the file start for the archive's start.
};

/**
 * @brief Policy controlling how a folder's path is reflected in the extracted items' paths.
 */
enum struct FolderPathPolicy : std::uint8_t {
    Strip,      ///< Remove the folder path from the extracted path.
    KeepName,   ///< Preserve the folder name in the extracted path.
    KeepPath,   ///< Preserve the full folder path in the extracted path.
};

/**
 * @brief The BitInputArchive class, given a handler object, allows reading/extracting the content of archives.
 */
class BitInputArchive {
    public:
        /**
         * @brief Constructs a BitInputArchive object, opening the input file archive.
         *
         * @param handler     the reference to the BitAbstractArchiveHandler object containing all the settings to
         *                    be used for reading the input archive
         * @param inFile      the path to the input archive file
         * @param startOffset (optional) specifies whether to search for the archive's start throughout the
 *                            entire file or only at the beginning. The default behavior is to search at the beginning.
         */
        BitInputArchive(
            const BitAbstractArchiveHandler& handler,
            const tstring& inFile,
            ArchiveStartOffset startOffset = ArchiveStartOffset::None
        );

        /**
         * @brief Constructs a BitInputArchive object, opening the input file archive.
         *
         * @param handler     the reference to the BitAbstractArchiveHandler object containing all the settings to
         *                    be used for reading the input archive
         * @param arcPath     the path to the input archive file
         * @param startOffset (optional) whether to search for the archive's start throughout the entire file
         *                    or only at the beginning. The default behavior is to search at the beginning.
         */
        BitInputArchive(
            const BitAbstractArchiveHandler& handler,
            const bit7zfs::path& arcPath,
            ArchiveStartOffset startOffset = ArchiveStartOffset::None
        );

        /**
         * @brief Constructs a BitInputArchive object, opening the archive given in the input buffer.
         *
         * @param handler     the reference to the BitAbstractArchiveHandler object containing all the settings to
         *                    be used for reading the input archive
         * @param inBuffer    the buffer containing the input archive
         * @param startOffset (optional) whether to search for the archive's start throughout the entire file
         *                    or only at the beginning. The default behavior is to search at the beginning.
         */
        BitInputArchive(
            const BitAbstractArchiveHandler& handler,
            const buffer_t& inBuffer,
            ArchiveStartOffset startOffset = ArchiveStartOffset::None
        );

        /**
         * @brief Constructs a BitInputArchive object, opening the archive by reading the given input stream.
         *
         * @param handler     the reference to the BitAbstractArchiveHandler object containing all the settings to
         *                    be used for reading the input archive
         * @param inStream    the standard input stream of the input archive
         * @param startOffset (optional) whether to search for the archive's start throughout the entire file
         *                    or only at the beginning. The default behavior is to search at the beginning.
         */
        BitInputArchive(
            const BitAbstractArchiveHandler& handler,
            std::istream& inStream,
            ArchiveStartOffset startOffset = ArchiveStartOffset::None
        );

        BitInputArchive( const BitInputArchive& ) = delete;

        BitInputArchive( BitInputArchive&& ) = delete;

        auto operator=( const BitInputArchive& ) -> BitInputArchive& = delete;

        auto operator=( BitInputArchive&& ) -> BitInputArchive& = delete;

        virtual ~BitInputArchive();

        /**
         * @return the detected format of the file.
         */
        BIT7Z_NODISCARD auto detectedFormat() const noexcept -> const BitInFormat&;

        /**
         * @brief Gets the specified archive property.
         *
         * @param property  the property to be retrieved.
         *
         * @return the current value of the archive property or an empty BitPropVariant if no value is specified.
         */
        BIT7Z_NODISCARD auto archiveProperty( BitProperty property ) const -> BitPropVariant;

        /**
         * @brief Gets the specified property of an item in the archive.
         *
         * @param index     the index (in the archive) of the item.
         * @param property  the property to be retrieved.
         *
         * @return the current value of the item property or an empty BitPropVariant if the item has no value for
         * the property.
         */
        BIT7Z_NODISCARD auto itemProperty( std::uint32_t index, BitProperty property ) const -> BitPropVariant;

        /**
         * Checks whether the item at the given index has the specified property.
        *
         * @param index     the index (in the archive) of the item.
         * @param property  the property to be checked for existence.
         *
         * @return true if the item has the property, false otherwise.
         */
        BIT7Z_NODISCARD auto itemHasProperty( std::uint32_t index, BitProperty property ) const noexcept -> bool;

        /**
         * @return the number of items contained in the archive.
         */
        BIT7Z_NODISCARD auto itemsCount() const -> std::uint32_t;

        /**
         * @param index the index of an item in the archive.
         *
         * @return true if and only if the item at the given index is a folder.
         */
        BIT7Z_NODISCARD auto isItemFolder( std::uint32_t index ) const -> bool;

        /**
         * @param index the index of an item in the archive.
         *
         * @return true if and only if the item at the given index is encrypted.
         */
        BIT7Z_NODISCARD auto isItemEncrypted( std::uint32_t index ) const -> bool;

        /**
         * @return the path to the archive (the empty string for buffer/stream archives).
         */
        BIT7Z_NODISCARD auto archivePath() const noexcept -> const tstring&;

        /**
         * @return whether the archive has a path (i.e., filesystem archive), or not (e.g., buffer archive).
         */
        BIT7Z_NODISCARD auto archiveHasPath() const noexcept -> bool;

        /**
         * @brief Returns the single top-level folder that contains all of the archive's items.
         *
         * The archive is considered to have a root folder only when every item is contained
         * within the same top-level folder. There is no common root folder if the items belong
         * to different top-level folders, if the archive contains a file at its root, or if the
         * archive is empty.
         *
         * @note The returned value is the folder's name, without any trailing path separator.
         *
         * @return the name of the archive's root folder, or an empty string if the archive does
         *         not have a single common root folder.
         */
        BIT7Z_NODISCARD auto rootFolder() const -> tstring;

        /**
         * @return the BitAbstractArchiveHandler object containing the settings for reading the archive.
         */
        BIT7Z_NODISCARD auto handler() const noexcept -> const BitAbstractArchiveHandler&;

        /**
         * @brief Use the given format property to read the archive.
         *
         * @param name      the name of the property.
         * @param property  the property value.
         */
        void useFormatProperty( const wchar_t* name, const BitPropVariant& property ) const;

        /**
         * @brief Use the given format property to read the archive.
         *
         * @tparam T    the type of the property.
         * @param name  the name of the property.
         * @param value the property value.
         */
        template<
            typename T,
            typename = typename std::enable_if< is_explicitly_convertible< T, BitPropVariant >::value >::type
        >
        void useFormatProperty( const wchar_t* name, T&& value ) const { // NOLINT(*-avoid-c-arrays)
            useFormatProperty( name, BitPropVariant{ std::forward< T >( value ) } );
        }

        BIT7Z_DEPRECATED_MSG( "Since v4.0; please, use the extractTo method." )
        void extract( const tstring& outDir, const IndicesVector& indices = {} ) const {
            extractTo( outDir, indices );
        }

        /**
         * @brief Extracts the specified items to the chosen directory.
         *
         * @param outDir   the output directory where the extracted files will be put.
         * @param indices  (optional) the indices of the files in the archive that must be extracted.
         */
        void extractTo( const tstring& outDir, BitIndicesView indices = {} ) const;

        /**
         * @brief Extracts the item at the given index to the chosen directory.
         *
         * @param outDir  the output directory where the extracted file will be put.
         * @param index   the index of the item to be extracted.
         */
        void extractTo( const tstring& outDir, std::uint32_t index ) const;

        /**
         * @brief Extracts to the output directory all the items whose paths match the given wildcard pattern.
         *
         * @param outDir       the output directory where extracted files will be put.
         * @param itemFilter   the wildcard pattern used for matching the paths of items inside the archive.
         * @param policy       (optional) the filtering policy to be applied to the matching items.
         */
        void extractMatchingTo(
            const tstring& outDir,
            const tstring& itemFilter,
            FilterPolicy policy = FilterPolicy::Include
        ) const;

#ifdef BIT7Z_REGEX_MATCHING
        /**
         * @brief Extracts to the output directory all the items whose paths match the given regex pattern.
         *
         * @note Available only when compiling bit7z using the BIT7Z_REGEX_MATCHING preprocessor define.
         *
         * @param outDir       the output directory where extracted files will be put.
         * @param regex        the regex used for matching the paths of files inside the archive.
         * @param policy       (optional) the filtering policy to be applied to the matching items.
         */
        void extractMatchingRegexTo(
            const tstring& outDir,
            const tstring& regex,
            FilterPolicy policy = FilterPolicy::Include
        ) const;

        /**
         * @brief Extracts to the output directory all the items whose paths match the given regex pattern.
         *
         * @note Available only when compiling bit7z using the BIT7Z_REGEX_MATCHING preprocessor define.
         *
         * @param outDir       the output directory where extracted files will be put.
         * @param regex        the regex used for matching the paths of files inside the archive.
         * @param policy       (optional) the filtering policy to be applied to the matching items.
         */
        void extractMatchingTo(
            const tstring& outDir,
            const tregex& regex,
            FilterPolicy policy = FilterPolicy::Include
        ) const;
#endif

        /**
         * @brief Extracts to the output directory all the items that satisfy the given filtering criteria.
         *
         * @param outDir            the output directory where extracted files will be put.
         * @param filterCallback    the filtering callback that specifies whether to extract an item or not.
         */
        void extractTo( const tstring& outDir, FilterCallback filterCallback ) const;

        /**
         * @brief Extracts the archive to the chosen directory,
         * specifying the names of the extracted items via a RenameCallback.
         *
         * @note The callback receives the archive item being extracted and must return the path
         * that the extracted item must have on the filesystem.
         * If the path of the item must not change, simply return the item's path in the callback.
         * If the item must not be extracted, return an empty string in the callback.
         *
         * @param outDir            the output directory where the extracted files will be put.
         * @param renameCallback    the callback that returns the names for the extracted files.
         */
        void extractTo( const tstring& outDir, RenameCallback renameCallback ) const;

        BIT7Z_DEPRECATED_MSG(
            "Since v4.1; the RenameCallback now receives the BitArchiveItem being extracted. "
            "The (index, path) form will be removed in v4.2."
        )
        void extractTo( const tstring& outDir, LegacyRenameCallback renameCallback ) const;

        /**
         * @brief Extracts a folder from the archive to the chosen directory.
         *
         * @param outDir        the output directory where the extracted folder will be put.
         * @param folderPath    the path of the folder inside the archive to be extracted.
         * @param policy        (optional) the path policy to be used for extracting the folder.
         */
        void extractFolderTo(
            const tstring& outDir,
            const tstring& folderPath,
            FolderPathPolicy policy = FolderPathPolicy::Strip
        ) const;

        /**
         * @brief Extracts the content of the archive's root folder to the chosen directory.
         *
         * The archive's root folder is the single top-level folder shared by all the items
         * in the archive; its name is stripped from the extracted items' paths.
         *
         * @note If the archive does not have a single root folder, a BitException is thrown.
         *
         * @param outDir    the output directory where the root folder's content will be put.
         */
        void extractRootFolderContentTo(
            const tstring& outDir
        ) const;

        BIT7Z_DEPRECATED_MSG( "Since v4.0; please, use the extractTo method." )
        void extract( buffer_t& outBuffer, std::uint32_t index = 0 ) const {
            extractTo( outBuffer, index );
        }

        /**
         * @brief Extracts a file to the output buffer.
         *
         * @param outBuffer   the output buffer where the content of the archive will be put.
         * @param index       (optional) the index of the file to be extracted.
         */
        void extractTo( buffer_t& outBuffer, std::uint32_t index = 0 ) const;

        /**
         * @brief Extracts to the output buffer the first file whose path matches the given wildcard pattern.
         *
         * @param outBuffer    the output buffer where to extract the file.
         * @param itemFilter   the wildcard pattern used for matching the paths of files inside the archive.
         * @param policy       (optional) the filtering policy to be applied to the matched items.
         */
        void extractMatchingTo(
            buffer_t& outBuffer,
            const tstring& itemFilter,
            FilterPolicy policy = FilterPolicy::Include
        ) const;

#ifdef BIT7Z_REGEX_MATCHING
        /**
         * @brief Extracts to the output buffer the first file in the archive that matches the given regex pattern.
         *
         * @note Available only when compiling bit7z using the BIT7Z_REGEX_MATCHING preprocessor define.
         *
         * @param outBuffer    the output buffer where the extracted file will be put.
         * @param regex        the regex used for matching the paths of files inside the archive.
         * @param policy       (optional) the filtering policy to be applied to the matched items.
         */
        void extractMatchingRegexTo(
            buffer_t& outBuffer,
            const tstring& regex,
            FilterPolicy policy = FilterPolicy::Include
        ) const;

        /**
         * @brief Extracts to the output buffer the first file in the archive that matches the given regex pattern.
         *
         * @note Available only when compiling bit7z using the BIT7Z_REGEX_MATCHING preprocessor define.
         *
         * @param outBuffer    the output buffer where the extracted file will be put.
         * @param regex        the regex used for matching the paths of files inside the archive.
         * @param policy       (optional) the filtering policy to be applied to the matched items.
         */
        void extractMatchingTo(
            buffer_t& outBuffer,
            const tregex& regex,
            FilterPolicy policy = FilterPolicy::Include
        ) const;
#endif

        /**
         * @brief Extracts to the output buffer the first item satisfying the given filtering criteria.
         *
         * @param outBuffer         the output buffer where the extracted file will be put.
         * @param filterCallback    the filtering callback that specifies whether to extract an item or not.
         */
        void extractTo( buffer_t& outBuffer, FilterCallback filterCallback ) const;

        template< std::size_t N >
        BIT7Z_DEPRECATED_MSG( "Since v4.0; please, use the extractTo method." )
        void extract( std::array< byte_t, N >& buffer, std::uint32_t index = 0 ) const {
            extractTo( buffer.data(), buffer.size(), index );
        }

        /**
         * @brief Extracts a file to the pre-allocated output buffer.
         *
         * @tparam N        the size of the output buffer (it must be equal to the unpacked size
         *                  of the item to be extracted).
         * @param outBuffer the pre-allocated output buffer.
         * @param index     the index of the file to be extracted.
         */
        template< std::size_t N >
        void extractTo( std::array< byte_t, N >& outBuffer, std::uint32_t index = 0 ) const {
            extractTo( outBuffer.data(), outBuffer.size(), index );
        }

        template< std::size_t N >
        BIT7Z_DEPRECATED_MSG( "Since v4.0; please, use the extractTo method." )
        void extract( byte_t (&buffer)[ N ], std::uint32_t index = 0 ) const { // NOLINT(*-avoid-c-arrays)
            extractTo( buffer, N, index );
        }

        /**
         * @brief Extracts a file to the pre-allocated output buffer.
         *
         * @tparam N        the size of the output buffer (it must be equal to the unpacked size
         *                  of the item to be extracted).
         * @param outBuffer the pre-allocated output buffer.
         * @param index     the index of the file to be extracted.
         */
        template< std::size_t N >
        void extractTo( byte_t (&outBuffer)[ N ], std::uint32_t index = 0 ) const { // NOLINT(*-avoid-c-arrays)
            extractTo( outBuffer, N, index );
        }

        BIT7Z_DEPRECATED_MSG( "Since v4.0; please, use the extractTo method." )
        void extract( byte_t* buffer, std::size_t size, std::uint32_t index = 0 ) const {
            extractTo( buffer, size, index );
        }

        /**
         * @brief Extracts a file to the pre-allocated output buffer.
         *
         * @param outBuffer the pre-allocated output buffer.
         * @param size      the size of the output buffer (it must be equal to the unpacked size
         *                  of the item to be extracted).
         * @param index     the index of the file to be extracted.
         */
        void extractTo( byte_t* outBuffer, std::size_t size, std::uint32_t index = 0 ) const;

        BIT7Z_DEPRECATED_MSG( "Since v4.0; please, use the extractTo method." )
        void extract( std::ostream& outStream, std::uint32_t index = 0 ) const {
            extractTo( outStream, index );
        }

        /**
         * @brief Extracts a file to the output stream.
         *
         * @param outStream   the (binary) stream where the content of the archive will be put.
         * @param index       the index of the file to be extracted.
         */
        void extractTo( std::ostream& outStream, std::uint32_t index = 0 ) const;

        BIT7Z_DEPRECATED_MSG( "Since v4.0; please, use the extractTo method." )
        void extract( std::map< tstring, buffer_t >& outMap ) const {
            extractTo( outMap );
        }

        /**
         * @brief Extracts the content of the archive to a map of memory buffers, where the keys are the paths
         * of the files (inside the archive), and the values are their decompressed contents.
         *
         * @param outMap   the output map.
         */
        void extractTo( std::map< tstring, buffer_t >& outMap ) const;

        /**
         * @brief Extracts the content of the archive to the buffers provided by the given ItemBufferCallback.
         *
         * @param callback the function providing the buffers.
         * @param indices  (optional) the indices of the files in the archive that must be extracted.
         */
        void extractTo( ItemBufferCallback callback, BitIndicesView indices = {} ) const;

        /**
         * @brief Extracts the item at the given index to the buffer provided by the given ItemBufferCallback.
         *
         * @param callback  the function providing the buffer.
         * @param index     the index of the item to be extracted.
         */
        void extractTo( ItemBufferCallback callback, std::uint32_t index ) const;

        /**
         * @brief Extracts to the buffers provided by the given ItemBufferCallback
         *        all the items that satisfy the given filtering criteria.
         *
         * @param callback          the function providing the buffers.
         * @param filterCallback    the filtering callback that specifies whether to extract an item or not.
         */
        void extractTo( ItemBufferCallback callback, FilterCallback filterCallback ) const;

        /**
         * @brief Extracts the content of the archive to the buffers provided by the given BufferCallback.
         *
         * @param callback the function providing the buffers (receives the item index and its archive path).
         * @param indices  (optional) the indices of the files in the archive that must be extracted.
         */
        void extractTo( BufferCallback callback, BitIndicesView indices = {} ) const;

        /**
         * @brief Extracts the raw content of the archive to the given callback.
         *
         * @note You can set a FileCallback to check the file being extracted.
         *
         * @param callback  a function providing the extracted raw data to the user.
         * @param indices   (optional) the indices of the files in the archive that must be extracted.
         */
        void extractTo( RawDataCallback callback, BitIndicesView indices = {} ) const;

        /**
         * @brief Tests the archive without extracting its content.
         *
         * @param indices  (optional) the indices of the items to be tested.
         *
         * @throws BitException if the archive is not valid.
         */
        void test( BitIndicesView indices = {} ) const;

        /**
         * @brief Tests the archive item at the given index without extracting it.
         *
         * @param index  the index of the item to be tested.
         *
         * @throws BitException if the index is not valid, or the item at the given index is not valid,
         *                      or the whole archive is not valid.
         */
        void testItem( std::uint32_t index ) const;

        /**
         * @brief An iterator for the elements contained in an archive.
         */
        class ConstIterator {
            public:
                // iterator traits
                using iterator_category BIT7Z_MAYBE_UNUSED = std::input_iterator_tag;
                using value_type BIT7Z_MAYBE_UNUSED = BitArchiveItemOffset;
                using reference = const BitArchiveItemOffset&;
                using pointer = const BitArchiveItemOffset*;
                using difference_type BIT7Z_MAYBE_UNUSED = std::uint32_t; //so that count_if returns an std::uint32_t

                /**
                 * @brief Advances the iterator to the next element in the archive.
                 *
                 * @return the iterator pointing to the next element in the archive.
                 */
                auto operator++() noexcept -> ConstIterator&;

                /**
                 * @brief Advances the iterator to the next element in the archive.
                 *
                 * @return the iterator before the advancement.
                 */
                auto operator++( int ) noexcept -> ConstIterator; // NOLINT(cert-dcl21-cpp)

                /**
                 * @brief Compares the iterator with another iterator.
                 *
                 * @param other Another iterator.
                 *
                 * @return whether the two iterators point to the same element in the archive or not.
                 */
                auto operator==( const ConstIterator& other ) const noexcept -> bool;

                /**
                 * @brief Compares the iterator with another iterator.
                 *
                 * @param other Another iterator.
                 *
                 * @return whether the two iterators point to the different elements in the archive or not.
                 */
                auto operator!=( const ConstIterator& other ) const noexcept -> bool;

                /**
                 * @brief Accesses the pointed-to element in the archive.
                 *
                 * @return a reference to the pointed-to element in the archive.
                 */
                auto operator*() const noexcept -> reference;

                /**
                 * @brief Accesses the pointed-to element in the archive.
                 *
                 * @return a pointer to the pointed-to element in the archive.
                 */
                auto operator->() const noexcept -> pointer;

            private:
                BitArchiveItemOffset mItemOffset;

                ConstIterator( std::uint32_t itemIndex, const BitInputArchive& itemArchive ) noexcept;

                friend class BitInputArchive;
        };

        BIT7Z_DEPRECATED_TYPEDEF( const_iterator, ConstIterator, "Use ConstIterator" );

        /**
         * @return an iterator to the first element of the archive; if the archive is empty,
         *         the returned iterator will be equal to the end() iterator.
         */
        BIT7Z_NODISCARD auto begin() const noexcept -> BitInputArchive::ConstIterator;

        /**
         * @return an iterator to the element following the last element of the archive;
         *         this element acts as a placeholder: attempting to access it results in undefined behavior.
         */
        BIT7Z_NODISCARD auto end() const noexcept -> BitInputArchive::ConstIterator;

        /**
         * @return an iterator to the first element of the archive; if the archive is empty,
         *         the returned iterator will be equal to the end() iterator.
         */
        BIT7Z_NODISCARD auto cbegin() const noexcept -> BitInputArchive::ConstIterator;

        /**
         * @return an iterator to the element following the last element of the archive;
         *         this element acts as a placeholder: attempting to access it results in undefined behavior.
         */
        BIT7Z_NODISCARD auto cend() const noexcept -> BitInputArchive::ConstIterator;

        /**
         * @brief Find an item in the archive that has the given path.
         *
         * @param path the path to be searched in the archive.
         *
         * @return an iterator to the item with the given path, or an iterator equal to the end() iterator
         * if no item is found.
         */
        BIT7Z_NODISCARD auto find( const tstring& path ) const noexcept -> BitInputArchive::ConstIterator;

        /**
         * @brief Find an item in the archive that has the given name (last component of its path within the archive).
         *
         * @param name the name to be searched in the archive.
         *
         * @return an iterator to the item with the given name, or an iterator equal to the end() iterator
         * if no item is found.
         */
        BIT7Z_NODISCARD auto findByName( const tstring& name ) const noexcept -> BitInputArchive::ConstIterator;

        /**
         * @brief Find if there is an item in the archive that has the given path.
         *
         * @param path the path to be searched in the archive.
         *
         * @return true if and only if an item with the given path exists in the archive.
         */
        BIT7Z_NODISCARD auto contains( const tstring& path ) const noexcept -> bool;

        /**
         * @brief Retrieve the item at the given index.
         *
         * @param index the index of the item to be retrieved.
         *
         * @return the item at the given index within the archive.
         */
        BIT7Z_NODISCARD auto itemAt( std::uint32_t index ) const -> BitArchiveItemOffset;

        /**
         * @return the index of the main subfile of the archive, if any.
         *
         * @throws BitException if the archive format doesn't have a main subfile.
         */
        BIT7Z_NODISCARD auto mainSubfileIndex() const -> std::uint32_t;

    protected:
        explicit BitInputArchive(
            const BitAbstractArchiveHandler& handler,
            const BitInputArchive& parentArchive,
            std::uint32_t subfileIndex,
            ArchiveStartOffset archiveStart
        );

        BIT7Z_NODISCARD
        auto initUpdatableArchive( IOutArchive** newArc ) const -> HRESULT;

        void openArchiveSeqStream( ISequentialInStream* inStream ) const;

        BIT7Z_NODISCARD
        auto getSubfileStream( std::uint32_t index ) const -> CMyComPtr< IInStream >;

        void extractSequentially( BufferQueue& queue, std::uint32_t index ) const;

        void extractArchive( ExtractCallback* callback, ExtractMode mode, BitIndicesView indices = {} ) const;

        BIT7Z_NODISCARD
        auto isInvalidIndex( std::uint32_t index ) const -> bool;

        BIT7Z_NODISCARD
        auto findInvalidIndex( BitIndicesView indices ) const -> BitIndicesView::const_iterator;

        BIT7Z_NODISCARD
        auto close() const noexcept -> HRESULT;

    private:
        // Note: once the archive is opened, used only through inArchive().
        IInArchive* mInArchive;
        const BitInFormat* mDetectedFormat;
        const BitAbstractArchiveHandler& mArchiveHandler;
        tstring mArchivePath;

        // The position in the input where the stream of the format handler starts (e.g., the payload after an ELF
        // executable). The format handler does not know this position: archiveProperty adds it to the offset
        // of the archive, like 7-Zip does.
        // For an archive in the main subfile of a PE executable, this value is 0: like in 7-Zip, the offset
        // of the archive is its position in the main subfile, not in the input.
        std::uint64_t mArchiveStreamOffset{ 0 };

        explicit BitInputArchive( const BitAbstractArchiveHandler& handler, const BitArchiveItemOffset& nestedItem );

        // The archive's handler, for every use of it once the archive is opened.
        BIT7Z_NODISCARD
        auto inArchive() const noexcept -> IInArchive*;

        BIT7Z_NODISCARD
        auto openArchiveStream(
            const bit7zfs::path& name,
            IInStream* inStream,
            ArchiveStartOffset startOffset
        ) -> IInArchive*;

#ifdef BIT7Z_AUTO_FORMAT
        BIT7Z_NODISCARD
        auto tryOpenSfxArchive(
            IInStream* inStream,
            OpenCallback* openCallback,
            const bit7zfs::path& name
        ) -> CMyComPtr< IInArchive >;

        BIT7Z_NODISCARD
        auto tryOpenStreamStart(
            IInStream* inStream,
            OpenCallback* openCallback,
            const bit7zfs::path& name
        ) -> CMyComPtr< IInArchive >;

        BIT7Z_NODISCARD
        auto tryOpenMainSubfile(
            IInArchive* exeArchive,
            OpenCallback* openCallback,
            const bit7zfs::path& name
        ) -> CMyComPtr< IInArchive >;

        BIT7Z_NODISCARD
        auto tryOpenIsoImage( IInStream* inStream, OpenCallback* openCallback ) -> CMyComPtr< IInArchive >;

        BIT7Z_NODISCARD
        auto elfExecutableSize( IInStream* inStream, OpenCallback* openCallback ) const -> std::uint64_t;

        BIT7Z_NODISCARD
        auto tryOpenElfPayload(
            IInStream* inStream,
            OpenCallback* openCallback,
            const bit7zfs::path& name,
            std::uint64_t payloadOffset
        ) -> CMyComPtr< IInArchive >;

        BIT7Z_NODISCARD
        auto openExecutableArchive(
            IInStream* inStream,
            OpenCallback* openCallback,
            const bit7zfs::path& name,
            CMyComPtr< IInArchive >& archive
        ) -> HRESULT;
#endif

        void testArchive( BitIndicesView indices ) const;

        /**
         * @brief Retrieves the item at the given index, without validating the index.
         *
         * For internal use during extraction, where the index is provided by 7-Zip and is therefore
         * guaranteed to be valid: it skips the index-validity check (and the archive item-count query
         * it performs) done by itemAt.
         *
         * @param index the (trusted) index of the item to be retrieved.
         *
         * @return the item at the given index within the archive.
         */
        BIT7Z_NODISCARD auto itemAtUnchecked( std::uint32_t index ) const -> BitArchiveItemOffset;

        friend class ExtractCallback;

        friend class BitAbstractArchiveOpener;

        friend class BitAbstractArchiveCreator;

        friend class BitNestedArchiveReader;

        friend class BitOutputArchive;

        friend class CSynchronizedInStream;
};

} // namespace bit7z

#endif //BITINPUTARCHIVE_HPP
