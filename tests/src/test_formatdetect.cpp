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

#ifdef BIT7Z_AUTO_FORMAT

#include <catch2/catch.hpp>

#include "utils/crc.hpp"
#include "utils/exception.hpp"
#include "utils/format.hpp"
#include "utils/filesystem.hpp"
#include "utils/shared_lib.hpp"

#include <bitarchivereader.hpp>
#include <bitexception.hpp>
#include <bitformat.hpp>
#include <internal/cbufferinstream.hpp>
#include <internal/formatdetect.hpp>
#include <internal/openerror.hpp>
#include <internal/operationresult.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

using bit7z::BitInFormat;
using namespace bit7z;
using namespace bit7z::test;
using namespace bit7z::test::filesystem;

#ifdef BIT7Z_TESTS_FILESYSTEM

#ifdef BIT7Z_DETECT_FROM_EXTENSION
// Note: format detection by extension doesn't actually require the file to exist.
TEST_CASE( "formatdetect: Format detection by extension", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "valid" };

    const auto test = GENERATE(
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "7z.001", BitFormat::Split },
        TestInputFormat{ "ar", BitFormat::Deb },
        TestInputFormat{ "arj", BitFormat::Arj },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "bzip2", BitFormat::BZip2 },
        TestInputFormat{ "cab", BitFormat::Cab },
        TestInputFormat{ "chi", BitFormat::Chm },
        TestInputFormat{ "chm", BitFormat::Chm },
        TestInputFormat{ "cpio", BitFormat::Cpio },
        TestInputFormat{ "cramfs", BitFormat::CramFS },
        TestInputFormat{ "deb", BitFormat::Deb },
        TestInputFormat{ "deflate.swfc", BitFormat::Auto },
        TestInputFormat{ "dmg", BitFormat::Dmg },
        TestInputFormat{ "doc", BitFormat::Compound },
        TestInputFormat{ "docx", BitFormat::Zip },
        TestInputFormat{ "dylib", BitFormat::Macho },
        TestInputFormat{ "elf", BitFormat::Auto }, // The elf extension doesn't really exist.
        TestInputFormat{ "exe", BitFormat::Pe }, // We don't consider SFX executables!
        TestInputFormat{ "ext2", BitFormat::Ext },
        TestInputFormat{ "ext3", BitFormat::Ext },
        TestInputFormat{ "ext4", BitFormat::Ext },
        TestInputFormat{ "ext4.img", BitFormat::Auto }, // The img extension is used for many formats
        TestInputFormat{ "fat", BitFormat::Fat },
        TestInputFormat{ "fat12.img", BitFormat::Auto },
        TestInputFormat{ "fat16.img", BitFormat::Auto },
        TestInputFormat{ "flv", BitFormat::Flv },
        TestInputFormat{ "gpt", BitFormat::GPT },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "gzip", BitFormat::GZip },
        TestInputFormat{ "hfs", BitFormat::Hfs },
        TestInputFormat{ "hxs", BitFormat::Hxs },
        TestInputFormat{ "iso", BitFormat::Auto }, // An iso file can be either Iso or Udf
        TestInputFormat{ "iso.img", BitFormat::Auto },
        TestInputFormat{ "lha", BitFormat::Lzh },
        TestInputFormat{ "lzh", BitFormat::Lzh },
        TestInputFormat{ "lzma", BitFormat::Lzma },
        TestInputFormat{ "lzma86", BitFormat::Lzma86 },
        TestInputFormat{ "lzma.swfc", BitFormat::Auto },
        TestInputFormat{ "macho", BitFormat::Auto }, // The macho extension doesn't really exist.
        TestInputFormat{ "mbr", BitFormat::Mbr },
        TestInputFormat{ "mslz", BitFormat::Mslz },
        TestInputFormat{ "nsis", BitFormat::Nsis },
        TestInputFormat{ "ntfs", BitFormat::Ntfs },
        TestInputFormat{ "ntfs.img", BitFormat::Auto },
        TestInputFormat{ "obj", BitFormat::COFF },
        TestInputFormat{ "odp", BitFormat::Zip },
        TestInputFormat{ "ods", BitFormat::Zip },
        TestInputFormat{ "odt", BitFormat::Zip },
        TestInputFormat{ "ova", BitFormat::Tar },
        TestInputFormat{ "part1.rar", BitFormat::Auto }, // Rar files can be Rar4 or Rar5
        TestInputFormat{ "part2.rar", BitFormat::Auto },
        TestInputFormat{ "part3.rar", BitFormat::Auto },
        TestInputFormat{ "pkg", BitFormat::Xar },
        TestInputFormat{ "pmd", BitFormat::Ppmd },
        TestInputFormat{ "ppmd", BitFormat::Ppmd },
        TestInputFormat{ "ppt", BitFormat::Compound },
        TestInputFormat{ "pptx", BitFormat::Zip },
        TestInputFormat{ "qcow", BitFormat::QCow },
        TestInputFormat{ "qcow2", BitFormat::QCow },
        TestInputFormat{ "r00", BitFormat::Rar }, // Old-style multi-volume RAR4 extension
        TestInputFormat{ "r01", BitFormat::Rar },
        TestInputFormat{ "r42", BitFormat::Rar },
        TestInputFormat{ "rar4.rar", BitFormat::Auto }, // Rar files can be Rar4 or Rar5
        TestInputFormat{ "rar5.rar", BitFormat::Auto },
        TestInputFormat{ "rpm", BitFormat::Rpm },
        TestInputFormat{ "squashfs", BitFormat::SquashFS },
        TestInputFormat{ "swf", BitFormat::Swf },
        TestInputFormat{ "swm", BitFormat::Wim },
        TestInputFormat{ "tar", BitFormat::Tar },
        TestInputFormat{ "taz", BitFormat::Z },
        TestInputFormat{ "tbz", BitFormat::BZip2 },
        TestInputFormat{ "tbz2", BitFormat::BZip2 },
        TestInputFormat{ "tgz", BitFormat::GZip },
        TestInputFormat{ "txz", BitFormat::Xz },
        TestInputFormat{ "udf", BitFormat::Udf },
        TestInputFormat{ "udf.img", BitFormat::Auto },
        TestInputFormat{ "udf.iso", BitFormat::Auto },
        TestInputFormat{ "vdi", BitFormat::VDI },
        TestInputFormat{ "vhd", BitFormat::Vhd },
        TestInputFormat{ "vmdk", BitFormat::VMDK },
        TestInputFormat{ "wim", BitFormat::Wim },
        TestInputFormat{ "xar", BitFormat::Xar },
        TestInputFormat{ "xls", BitFormat::Compound },
        TestInputFormat{ "xlsx", BitFormat::Zip },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "z", BitFormat::Z },
        TestInputFormat{ "z00", BitFormat::Zip }, // Old-style multi-volume ZIP extension
        TestInputFormat{ "z01", BitFormat::Zip },
        TestInputFormat{ "z21", BitFormat::Zip },
        TestInputFormat{ "zip", BitFormat::Zip },
        TestInputFormat{ "zipx", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Extension: " << test.extension ) {
        REQUIRE( detectFormatFromExtension( "valid." + test.extension ) == test.format );
    }
}
#endif

TEST_CASE( "formatdetect: Format detection by signature", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "valid" };

    auto test = GENERATE(
        TestInputFormat{ "7z", BitFormat::SevenZip },
        TestInputFormat{ "ar", BitFormat::Deb },
        TestInputFormat{ "arj", BitFormat::Arj },
        TestInputFormat{ "bz2", BitFormat::BZip2 },
        TestInputFormat{ "bzip2", BitFormat::BZip2 },
        TestInputFormat{ "cab", BitFormat::Cab },
        TestInputFormat{ "chi", BitFormat::Chm },
        TestInputFormat{ "chm", BitFormat::Chm },
        TestInputFormat{ "cpio", BitFormat::Cpio },
        TestInputFormat{ "cramfs", BitFormat::CramFS },
        TestInputFormat{ "deb", BitFormat::Deb },
        TestInputFormat{ "deflate.swfc", BitFormat::Swfc },
        TestInputFormat{ "doc", BitFormat::Compound },
        TestInputFormat{ "docx", BitFormat::Zip },
        TestInputFormat{ "dylib", BitFormat::Macho },
        TestInputFormat{ "elf", BitFormat::Elf },
        TestInputFormat{ "exe", BitFormat::Pe }, // We don't consider SFX executables!
        TestInputFormat{ "ext2", BitFormat::Ext },
        TestInputFormat{ "ext3", BitFormat::Ext },
        TestInputFormat{ "ext4", BitFormat::Ext },
        TestInputFormat{ "ext4.img", BitFormat::Ext },
        TestInputFormat{ "fat", BitFormat::Fat },
        TestInputFormat{ "fat12.img", BitFormat::Fat },
        TestInputFormat{ "fat16.img", BitFormat::Fat },
        TestInputFormat{ "flv", BitFormat::Flv },
        TestInputFormat{ "gpt", BitFormat::GPT },
        TestInputFormat{ "gz", BitFormat::GZip },
        TestInputFormat{ "gzip", BitFormat::GZip },
        TestInputFormat{ "hfs", BitFormat::Hfs },
        TestInputFormat{ "iso", BitFormat::Iso },
        TestInputFormat{ "iso.img", BitFormat::Iso },
        TestInputFormat{ "lha", BitFormat::Lzh },
        TestInputFormat{ "lzh", BitFormat::Lzh },
        TestInputFormat{ "lzma", BitFormat::Lzma },
        TestInputFormat{ "lzma86", BitFormat::Lzma86 },
        TestInputFormat{ "lzma.swfc", BitFormat::Swfc },
        TestInputFormat{ "macho", BitFormat::Macho },
        TestInputFormat{ "mslz", BitFormat::Mslz },
        TestInputFormat{ "nsis", BitFormat::Nsis },
        TestInputFormat{ "ntfs", BitFormat::Ntfs },
        TestInputFormat{ "ntfs.img", BitFormat::Ntfs },
        TestInputFormat{ "odp", BitFormat::Zip },
        TestInputFormat{ "ods", BitFormat::Zip },
        TestInputFormat{ "odt", BitFormat::Zip },
        TestInputFormat{ "ova", BitFormat::Tar },
        TestInputFormat{ "part1.rar", BitFormat::Rar5 },
        TestInputFormat{ "part2.rar", BitFormat::Rar5 },
        TestInputFormat{ "part3.rar", BitFormat::Rar5 },
        TestInputFormat{ "pkg", BitFormat::Xar },
        TestInputFormat{ "pmd", BitFormat::Ppmd },
        TestInputFormat{ "ppmd", BitFormat::Ppmd },
        TestInputFormat{ "ppt", BitFormat::Compound },
        TestInputFormat{ "pptx", BitFormat::Zip },
        TestInputFormat{ "qcow", BitFormat::QCow },
        TestInputFormat{ "qcow2", BitFormat::QCow },
        TestInputFormat{ "rar4.rar", BitFormat::Rar },
        TestInputFormat{ "rar5.rar", BitFormat::Rar5 },
        TestInputFormat{ "rpm", BitFormat::Rpm },
        TestInputFormat{ "sqsh", BitFormat::SquashFS },
        TestInputFormat{ "squashfs", BitFormat::SquashFS },
        TestInputFormat{ "swf", BitFormat::Swf },
        TestInputFormat{ "swm", BitFormat::Wim },
        TestInputFormat{ "tar", BitFormat::Tar },
        TestInputFormat{ "taz", BitFormat::Z },
        TestInputFormat{ "tbz", BitFormat::BZip2 },
        TestInputFormat{ "tbz2", BitFormat::BZip2 },
        TestInputFormat{ "tgz", BitFormat::GZip },
        TestInputFormat{ "txz", BitFormat::Xz },
        TestInputFormat{ "vdi", BitFormat::VDI },
        TestInputFormat{ "vhd", BitFormat::Vhd },
        TestInputFormat{ "vmdk", BitFormat::VMDK },
        TestInputFormat{ "wim", BitFormat::Wim },
        TestInputFormat{ "xar", BitFormat::Xar },
        TestInputFormat{ "xls", BitFormat::Compound },
        TestInputFormat{ "xlsx", BitFormat::Zip },
        TestInputFormat{ "xz", BitFormat::Xz },
        TestInputFormat{ "z", BitFormat::Z },
        TestInputFormat{ "zip", BitFormat::Zip },
        TestInputFormat{ "zipx", BitFormat::Zip }
    );

    DYNAMIC_SECTION( "Extension: " << test.extension ) {
        // We might directly test the detect_format_from_signature function, but it would require us to include
        // too many internal headers, and it easily gives compilation problems.
        // Hence, we use BitArchiveReader for reading the file from a buffer (to avoid detection via file extensions).

        REQUIRE_LOAD_FILE( fileBuffer, "valid." + test.extension );
        const BitArchiveReader reader{ test::sevenzipLib(), fileBuffer };
        REQUIRE( reader.detectedFormat() == test.format );
    }
}

#ifdef _WIN32

// For some reason, 7-zip fails to open UDF files on Linux, so we test them only on Windows.
TEST_CASE( "formatdetect: Format detection by signature (UDF files)", "[formatdetect]" ) {
    const fs::path oldCurrentDir = currentDir();
    const auto testDir = fs::path{ test_archives_dir } / "detection" / "valid";
    REQUIRE( setCurrentDir( testDir ) );

    auto test = GENERATE(
        TestInputFormat{ "udf", BitFormat::Udf },
        TestInputFormat{ "udf.img", BitFormat::Udf },
        TestInputFormat{ "udf.iso", BitFormat::Udf }
    );

    DYNAMIC_SECTION( "Extension: " << test.extension ) {
        REQUIRE_LOAD_FILE( fileBuffer, "valid." + test.extension );
        const BitArchiveReader reader{ test::sevenzipLib(), fileBuffer };
        REQUIRE( reader.detectedFormat() == test.format );
    }

    REQUIRE( setCurrentDir( oldCurrentDir ) );
}

#endif

TEST_CASE( "formatdetect: Format detection of hybrid ISO images", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "hybrid" };

    // A hybrid ISO has a partition table in its system area (the first 32 KiB). With this table, the ISO can also
    // start from a USB drive. Thus, a hybrid ISO also has signatures of other formats, at lower offsets than the
    // ISO signature (0x8001). An MBR and a FAT boot sector have 0x55 0xAA at 0x1FE. A GPT has "EFI PART" at 0x200.
    // Like 7-Zip, bit7z must open these files as Iso.
    const auto filename = GENERATE(
        as< tstring >(),
        BIT7Z_STRING( "hybrid_gpt.iso" ), // ISO + MBR + GPT (e.g., Alpine, Ubuntu); the GPT handler can open it too.
        BIT7Z_STRING( "hybrid_mbr.iso" )  // ISO + MBR only (e.g., ReactOS).
    );

    const auto requireIsoContent = []( const BitArchiveReader& reader ) -> void {
        REQUIRE( reader.detectedFormat() == BitFormat::Iso );
        REQUIRE_NOTHROW( reader.test() );

        const auto item = reader.find( BIT7Z_STRING( "clouds.jpg" ) );
        REQUIRE( item != reader.cend() );
        buffer_t content;
        REQUIRE_NOTHROW( reader.extractTo( content, item->index() ) );
        REQUIRE( crc32( content ) == clouds.crc32 );
    };

    DYNAMIC_SECTION( Catch::StringMaker< tstring >::convert( filename ) ) {
        SECTION( "From buffer" ) {
            REQUIRE_LOAD_FILE( isoBuffer, filename );
            const BitArchiveReader reader{ test::sevenzipLib(), isoBuffer };
            requireIsoContent( reader );
        }

        SECTION( "From file" ) {
            const BitArchiveReader reader{ test::sevenzipLib(), filename };
            requireIsoContent( reader );
        }
    }
}

TEST_CASE( "formatdetect: Format detection of ISO+UDF bridge images", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "bridge" };

    // A bridge image (e.g., a DVD) has an ISO and a UDF directory tree for the same files. Thus, it has the ISO
    // signature (CD001) at 0x8001, and a UDF signature (NSR0) in a subsequent descriptor. The Iso handler of 7-Zip
    // can also open this image. Thus, only the check of the detected format finds an incorrect detection as Iso.
    const tstring filename = BIT7Z_STRING( "iso_udf.iso" );

    const auto requireUdfContent = []( const BitArchiveReader& reader ) -> void {
        REQUIRE( reader.detectedFormat() == BitFormat::Udf );
        REQUIRE_NOTHROW( reader.test() );

        const auto item = reader.find( BIT7Z_STRING( "clouds.jpg" ) );
        REQUIRE( item != reader.cend() );
        buffer_t content;
        REQUIRE_NOTHROW( reader.extractTo( content, item->index() ) );
        REQUIRE( crc32( content ) == clouds.crc32 );
    };

    SECTION( "From buffer" ) {
        REQUIRE_LOAD_FILE( bridgeBuffer, filename );
        const BitArchiveReader reader{ test::sevenzipLib(), bridgeBuffer };
        requireUdfContent( reader );
    }

    SECTION( "From file" ) {
        const BitArchiveReader reader{ test::sevenzipLib(), filename };
        requireUdfContent( reader );
    }
}

TEST_CASE( "formatdetect: Format detection of invalid archives", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" };

    const Bit7zLibrary lib{ test::sevenzipLibPath() };

    REQUIRE_THROWS_AS( BitArchiveReader( lib, BIT7Z_STRING( "small" ) ), BitException );
    REQUIRE_THROWS_AS( BitArchiveReader( lib, BIT7Z_STRING( "invalid" ) ), BitException );
}

TEST_CASE( "formatdetect: Format detection of archive with a wrong extension (Issue #134)", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" };

    const Bit7zLibrary lib{ test::sevenzipLibPath() };

    auto testFile = GENERATE(
        as< tstring >(),
        BIT7Z_STRING( "wrong_extension.rar" ),
        BIT7Z_STRING( "wrong_extension.bz2" )
    );

    DYNAMIC_SECTION( "Reading file with a wrong extension: " << Catch::StringMaker< tstring >::convert( testFile ) ) {
        // From file
        REQUIRE_THROWS( BitArchiveReader( lib, testFile, BitFormat::Rar ) );
        REQUIRE_NOTHROW( BitArchiveReader( lib, testFile, BitFormat::SevenZip ) );
        REQUIRE_NOTHROW( BitArchiveReader( lib, testFile ) );

        // From buffer
        auto fileBuffer = loadFile( testFile );
        REQUIRE_THROWS( BitArchiveReader( lib, fileBuffer, BitFormat::Rar ) );
        REQUIRE_NOTHROW( BitArchiveReader( lib, fileBuffer, BitFormat::SevenZip ) );
        REQUIRE_NOTHROW( BitArchiveReader( lib, fileBuffer ) );
    }
}

#ifdef BIT7Z_DETECT_FROM_EXTENSION
TEST_CASE( "formatdetect: Format detection of an executable with a wrong extension", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" };

    // Executables given a wrong, concrete (non-executable) extension. Extension-based detection
    // guesses the wrong format and fails to open, so bit7z falls back to signature detection and the
    // SFX scan: an SFX resolves to its embedded archive, a plain executable to the PE or ELF wrapper.
    struct WrongExtensionExe {
        tstring filename;
        const BitInFormat& format;
    };
    const auto test = GENERATE(
        WrongExtensionExe{ BIT7Z_STRING( "wrong_extension_sfx.gz" ), BitFormat::SevenZip }, // embedded archive
        WrongExtensionExe{ BIT7Z_STRING( "wrong_extension.7z" ), BitFormat::Pe },           // no archive -> wrapper
        WrongExtensionExe{ BIT7Z_STRING( "wrong_extension_elf.7z" ), BitFormat::Elf }       // no archive -> wrapper
    );

    DYNAMIC_SECTION( Catch::StringMaker< tstring >::convert( test.filename ) ) {
        const BitArchiveReader reader{ test::sevenzipLib(), test.filename };
        REQUIRE( reader.detectedFormat() == test.format );
        REQUIRE( reader.itemsCount() > 0 );
    }
}
#endif

TEST_CASE( "formatdetect: Format detection of an archive file without an extension", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" };

#ifdef BIT7Z_DETECT_FROM_EXTENSION
    REQUIRE( detectFormatFromExtension( "noextension" ) == BitFormat::Auto );
#endif

    const BitArchiveReader reader{ test::sevenzipLib(), BIT7Z_STRING( "noextension" ) };
    REQUIRE( reader.detectedFormat() == BitFormat::SevenZip );
    REQUIRE_NOTHROW( reader.test() );
}

TEST_CASE( "formatdetect: Format detection of PE SFX archives", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "sfx" / "exe" };

    const auto test = GENERATE(
        TestInputFormat{ "7z.exe",  BitFormat::SevenZip },
        TestInputFormat{ "rar.exe", BitFormat::Rar5 },
        TestInputFormat{ "cab.exe", BitFormat::Cab },
        TestInputFormat{ "zip.exe", BitFormat::Zip },
        TestInputFormat{ "rar.zip.exe", BitFormat::Zip },
        TestInputFormat{ "nsis.exe", BitFormat::Nsis },
        // The installer is signed. The signature removes the tail of the PE file, but bit7z must still detect Nsis.
        TestInputFormat{ "nsis_signed.exe", BitFormat::Nsis },
        // The installer stores a ZIP archive without compression: bit7z must detect Nsis, not Zip.
        TestInputFormat{ "nsis_stored_zip.exe", BitFormat::Nsis },
        // The search for SFX archives does not include Xz: bit7z finds the archive only in the main subfile.
        TestInputFormat{ "xz_signed.exe", BitFormat::Xz }
    );

    DYNAMIC_SECTION( test.extension ) {
        REQUIRE_LOAD_FILE( sfxBuffer, "sfx." + test.extension );
        const BitArchiveReader reader{ test::sevenzipLib(), sfxBuffer };
        REQUIRE( reader.detectedFormat() == test.format );
        REQUIRE( reader.itemsCount() > 0 );
        if ( test::sevenzipLib().isFormatExtractable( test.format ) ) {
            REQUIRE_NOTHROW( reader.test() );
        }
    }
}

TEST_CASE( "formatdetect: A PE executable with a main subfile that bit7z does not open", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "sfx" / "exe" };

    const auto filename = GENERATE(
        as< std::string >(),
        // 7-Zip opens the ELF executable in the main subfile. bit7z does not open an executable in the main subfile.
        "sfx.elf_signed.exe",
        // The main subfile is a JPEG image.
        "sfx.data_signed.exe"
    );

    DYNAMIC_SECTION( filename ) {
        REQUIRE_LOAD_FILE( fileBuffer, filename );
        const BitArchiveReader reader{ test::sevenzipLib(), fileBuffer };
        REQUIRE( reader.detectedFormat() == BitFormat::Pe );
        REQUIRE( reader.itemsCount() > 0 );
    }
}

TEST_CASE( "formatdetect: Format detection of encrypted SFX archives", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "sfx" / "exe" };

    const auto test = GENERATE(
        TestInputFormat{ "7z.exe",  BitFormat::SevenZip },
        TestInputFormat{ "rar.exe", BitFormat::Rar5 },
        // The archive starts after the first 8 MiB of the file, where the search for SFX archives stops:
        // bit7z finds the archive only in the main subfile.
        TestInputFormat{ "7z_signed_large.exe", BitFormat::SevenZip }
    );

    DYNAMIC_SECTION( test.extension ) {
        REQUIRE_LOAD_FILE( sfxBuffer, "encrypted_sfx." + test.extension );

        SECTION( "Without a password, opening reports an encrypted-archive error" ) {
            // bit7z finds the embedded header-encrypted archive; its handler asks for a password
            // during Open, so bit7z stops and surfaces an encrypted-open error.
            REQUIRE_THROWS_CODE(
                BitArchiveReader( test::sevenzipLib(), sfxBuffer ),
                make_error_code( OperationResult::OpenErrorEncrypted )
            );
        }

        SECTION( "With the correct password, the embedded archive is detected" ) {
            const BitArchiveReader reader{
                test::sevenzipLib(),
                sfxBuffer,
                BitFormat::Auto,
                BIT7Z_STRING( "password" )
            };
            REQUIRE( reader.detectedFormat() == test.format );
            REQUIRE( reader.itemsCount() > 0 );
            if ( test::sevenzipLib().isFormatExtractable( test.format ) ) {
                REQUIRE_NOTHROW( reader.test() );
            }
        }
    }
}

namespace {
/**
 * Opens an encrypted archive without a password.
 * Returns the path in the exception, or an empty string if the archive opens.
 */
auto encryptedArchivePath( const tstring& file ) -> tstring {
    try {
        const BitArchiveReader reader{ test::sevenzipLib(), file };
    } catch ( const BitException& exception ) {
        REQUIRE( exception.code() == make_error_code( OperationResult::OpenErrorEncrypted ) );
        REQUIRE( exception.failedFiles().size() == 1 );
        return exception.failedFiles().front().first;
    }
    return {};
}
} // namespace

TEST_CASE( "formatdetect: Path in the exception for an encrypted archive in an executable", "[formatdetect]" ) {
    const auto filename = GENERATE(
        as< std::string >(),
        "encrypted_sfx.7z.exe",             // The search for SFX archives finds the archive.
        "encrypted_sfx.7z_signed_large.exe" // The archive is in the main subfile.
    );

    DYNAMIC_SECTION( filename ) {
        const fs::path path = fs::path{ test_archives_dir } / "detection" / "sfx" / "exe" / filename;
        const tstring file = to_tstring( path.native() );
        REQUIRE( encryptedArchivePath( file ) == file );
    }
}

TEST_CASE( "formatdetect: SFX detection is suppressed with the FileStart offset", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "sfx" / "exe" };

    const auto filename = GENERATE(
        as< std::string >(),
        "sfx.7z.exe",
        "sfx.rar.exe",
        "sfx.cab.exe",
        "sfx.zip.exe",
        "sfx.rar.zip.exe"
    );

    DYNAMIC_SECTION( filename ) {
        REQUIRE_LOAD_FILE( sfxBuffer, filename );
        // With the FileStart offset, bit7z must not scan for an embedded archive, so the executable
        // wrapper is detected instead of the SFX payload (the opposite of the default None behavior).
        const BitArchiveReader reader{ test::sevenzipLib(), sfxBuffer, ArchiveStartOffset::FileStart };
        REQUIRE( reader.detectedFormat() == BitFormat::Pe );
        REQUIRE( reader.itemsCount() > 0 );
    }
}

TEST_CASE( "formatdetect: Format detection of ELF SFX archives", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "sfx" / "elf" };

    const auto test = GENERATE(
        TestInputFormat{ "7z.elf", BitFormat::SevenZip },
        TestInputFormat{ "p7zip.7z.elf", BitFormat::SevenZip },
        TestInputFormat{ "peazip.7z.elf", BitFormat::SevenZip },
        // An ELF executable without the AppImage magic bytes, with a SquashFS image after the executable.
        TestInputFormat{ "squashfs.elf", BitFormat::SquashFS },
        TestInputFormat{ "zip.elf", BitFormat::Zip },
        // The same file after the command "zip -A": the positions in the ZIP archive are relative to the start
        // of the file, not to the start of the archive.
        TestInputFormat{ "zip_adjusted.elf", BitFormat::Zip }
    );

    DYNAMIC_SECTION( test.extension ) {
        REQUIRE_LOAD_FILE( sfxBuffer, "sfx." + test.extension );
        const BitArchiveReader reader{ test::sevenzipLib(), sfxBuffer };
        REQUIRE( reader.detectedFormat() == test.format );
        REQUIRE( reader.itemsCount() > 0 );
        REQUIRE_NOTHROW( reader.test() );
    }
}

TEST_CASE( "formatdetect: An ELF executable with an executable after it", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "valid" };

    // bit7z does not open an executable as the payload of an ELF executable.
    // Thus, bit7z continues as for an ELF executable without a payload, and it opens the ELF executable.
    REQUIRE_LOAD_FILE( elfBuffer, "valid.elf" );
    REQUIRE_LOAD_FILE( peBuffer, "valid.exe" );
    buffer_t fileBuffer = elfBuffer;
    fileBuffer.insert( fileBuffer.end(), peBuffer.cbegin(), peBuffer.cend() );

    const BitArchiveReader reader{ test::sevenzipLib(), fileBuffer };
    REQUIRE( reader.detectedFormat() == BitFormat::Elf );
}

TEST_CASE( "formatdetect: An ELF executable with an archive in its data", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } };

    const auto test = GENERATE(
        TestInputFormat{ "zip", BitFormat::Zip },
        TestInputFormat{ "7z", BitFormat::SevenZip }
    );

    DYNAMIC_SECTION( test.extension ) {
        // The archive is in the code of the executable (the .text section of valid.elf starts at 0x7C0,
        // and its size is 0x9204F). The executable has no data after it (no tail).
        constexpr std::size_t kArchiveOffset = 0x10000;

        // The test changes this buffer. Thus, it cannot use REQUIRE_LOAD_FILE, which declares a const buffer.
        buffer_t elfBuffer = loadFile( "detection/valid/valid.elf" );
        REQUIRE_FALSE( elfBuffer.empty() );

        REQUIRE_LOAD_FILE( archiveBuffer, "extraction/overwrite/overwrite." + test.extension );
        REQUIRE( kArchiveOffset + archiveBuffer.size() < elfBuffer.size() );
        std::copy( archiveBuffer.cbegin(), archiveBuffer.cend(), elfBuffer.begin() + kArchiveOffset );

        SECTION( "ELF executable" ) {
            // Like 7-Zip, bit7z opens the executable, and it does not examine the executable for an SFX archive.
            const BitArchiveReader reader{ test::sevenzipLib(), elfBuffer };
            REQUIRE( reader.detectedFormat() == BitFormat::Elf );
        }

        SECTION( "ELF file with a byte that is not zero in the padding of the ELF identification" ) {
            // 7-Zip does not open this file as an ELF executable. Thus, 7-Zip examines the file, and it opens
            // the archive. bit7z must do the same.
            elfBuffer[ 9 ] = static_cast< byte_t >( 1 );
            const BitArchiveReader reader{ test::sevenzipLib(), elfBuffer };
            REQUIRE( reader.detectedFormat() == test.format );
        }
    }
}

TEST_CASE( "formatdetect: Format detection of AppImage files", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "appimage" };

    struct AppImageFile {
        tstring name;
        const BitInFormat& format;
        bool storesZip;
        bool usesZstd;
    };
    // Type 1: ISO 9660 image, with the runtime in its system area.
    // Type 2: SquashFS image after the runtime.
    // The *_stored_zip files contain a ZIP archive without compression:
    // bit7z must find the payload of the AppImage, not the ZIP archive.
    const auto test = GENERATE(
        AppImageFile{ BIT7Z_STRING( "type1.AppImage" ), BitFormat::Iso, false, false },
        AppImageFile{ BIT7Z_STRING( "type2_gzip.AppImage" ), BitFormat::SquashFS, false, false },
        AppImageFile{ BIT7Z_STRING( "type2_xz.AppImage" ), BitFormat::SquashFS, false, false },
        AppImageFile{ BIT7Z_STRING( "type2_stored.AppImage" ), BitFormat::SquashFS, false, false },
        AppImageFile{ BIT7Z_STRING( "type1_stored_zip.AppImage" ), BitFormat::Iso, true, false },
        AppImageFile{ BIT7Z_STRING( "type2_stored_zip.AppImage" ), BitFormat::SquashFS, true, false },
        AppImageFile{ BIT7Z_STRING( "type2_zstd.AppImage" ), BitFormat::SquashFS, false, true }
    );

    // The SquashFS format handler can decode zstd data from 7-Zip 24.05.
    // The Zstd format handler is also new in 7-Zip 24.05, and the two format handlers use the same zstd decoder.
    // Thus, if the loaded 7-Zip library does not have the Zstd format handler, we do not test the zstd image.
    if ( test.usesZstd && !test::sevenzipLib().isFormatReadable( BitFormat::Zstd ) ) {
        WARN( "Skipped " << Catch::StringMaker< tstring >::convert( test.name )
              << ": the loaded 7-Zip library has no Zstd format handler." );
        return;
    }

    const auto requireAppImageContent = [ &test ]( const BitArchiveReader& reader ) -> void {
        REQUIRE( reader.detectedFormat() == test.format );
        REQUIRE_NOTHROW( reader.test() );

        const auto payloadItem = reader.find( BIT7Z_STRING( "italy.svg" ) );
        REQUIRE( payloadItem != reader.cend() );
        buffer_t payload;
        REQUIRE_NOTHROW( reader.extractTo( payload, payloadItem->index() ) );
        REQUIRE( crc32( payload ) == italy.crc32 );

        REQUIRE( reader.contains( BIT7Z_STRING( "valid.zip" ) ) == test.storesZip );
    };

    DYNAMIC_SECTION( Catch::StringMaker< tstring >::convert( test.name ) ) {
        SECTION( "From buffer" ) {
            REQUIRE_LOAD_FILE( appImageBuffer, test.name );
            const BitArchiveReader reader{ test::sevenzipLib(), appImageBuffer };
            requireAppImageContent( reader );
        }

        SECTION( "From file" ) {
            const BitArchiveReader reader{ test::sevenzipLib(), test.name };
            requireAppImageContent( reader );
        }
    }
}

TEST_CASE( "formatdetect: AppImage type 2 without an image at the end of the runtime", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "appimage" };

    // The size of the runtime in type2_gzip.AppImage. The SquashFS image starts at the end of the runtime.
    constexpr std::size_t kRuntimeSize = 11320;
    REQUIRE_LOAD_FILE( fixtureBuffer, "type2_gzip.AppImage" );
    REQUIRE( fixtureBuffer.size() > kRuntimeSize );
    REQUIRE( fixtureBuffer[ kRuntimeSize ] == static_cast< byte_t >( 'h' ) );

    // bit7z does not examine other positions to find the image: if the image does not open at the end of the runtime,
    // bit7z continues as for other executables. The ELF format handler of 7-Zip does not open an AppImage.
    SECTION( "Damaged image" ) {
        buffer_t appImageBuffer = fixtureBuffer;
        std::fill( appImageBuffer.begin() + kRuntimeSize, appImageBuffer.end(), static_cast< byte_t >( 0 ) );
        REQUIRE_THROWS_CODE(
            BitArchiveReader( test::sevenzipLib(), appImageBuffer ),
            make_error_code( OpenError::IsNotArc )
        );
    }

    SECTION( "Image after other data" ) {
        // 7-Zip examines the data after the runtime to find a SquashFS signature, and it opens this image.
        // But the runtime of the AppImage cannot find this image: the file is not a correct AppImage.
        buffer_t appImageBuffer( fixtureBuffer.cbegin(), fixtureBuffer.cbegin() + kRuntimeSize );
        appImageBuffer.insert( appImageBuffer.end(), 32, static_cast< byte_t >( 0 ) );
        appImageBuffer.insert( appImageBuffer.end(), fixtureBuffer.cbegin() + kRuntimeSize, fixtureBuffer.cend() );
        REQUIRE_THROWS_CODE(
            BitArchiveReader( test::sevenzipLib(), appImageBuffer ),
            make_error_code( OpenError::IsNotArc )
        );
    }
}

TEST_CASE( "formatdetect: Offset of the archive in an executable", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" };

    // The expected values are the offsets that 7-Zip shows for these files (7z l -slt).
    // A value of 0 means that 7-Zip shows no offset.
    struct ArchiveOffset {
        std::string path;
        const BitInFormat& format;
        std::uint64_t offset;
    };
    const auto test = GENERATE(
        ArchiveOffset{ "appimage/type1.AppImage", BitFormat::Iso, 0 },
        ArchiveOffset{ "appimage/type2_gzip.AppImage", BitFormat::SquashFS, 11320 },
        ArchiveOffset{ "appimage/type2_stored_zip.AppImage", BitFormat::SquashFS, 11320 },
        ArchiveOffset{ "sfx/elf/sfx.7z.elf", BitFormat::SevenZip, 416344 },
        ArchiveOffset{ "sfx/elf/sfx.p7zip.7z.elf", BitFormat::SevenZip, 469320 },
        ArchiveOffset{ "sfx/elf/sfx.peazip.7z.elf", BitFormat::SevenZip, 489936 },
        ArchiveOffset{ "sfx/elf/sfx.squashfs.elf", BitFormat::SquashFS, 803416 },
        ArchiveOffset{ "sfx/elf/sfx.zip.elf", BitFormat::Zip, 76208 },
        // For 7-Zip, this archive starts at the start of the file, because the positions in the archive are relative
        // to the start of the file.
        ArchiveOffset{ "sfx/elf/sfx.zip_adjusted.elf", BitFormat::Zip, 0 },
        ArchiveOffset{ "sfx/exe/sfx.7z.exe", BitFormat::SevenZip, 214528 },
        ArchiveOffset{ "sfx/exe/sfx.zip.exe", BitFormat::Zip, 64000 },
        // The archive is at the start of the main subfile, and its offset is relative to the main subfile.
        ArchiveOffset{ "sfx/exe/sfx.xz_signed.exe", BitFormat::Xz, 0 },
        ArchiveOffset{ "valid/valid.7z", BitFormat::SevenZip, 0 }
    );

    DYNAMIC_SECTION( test.path ) {
        REQUIRE_LOAD_FILE( fileBuffer, test.path );
        const BitArchiveReader reader{ test::sevenzipLib(), fileBuffer };
        REQUIRE( reader.detectedFormat() == test.format );

        const auto offset = reader.archiveProperty( BitProperty::Offset );
        const auto properties = reader.archiveProperties();
        const auto listedOffset = properties.find( BitProperty::Offset );
        if ( test.offset == 0 ) {
            REQUIRE( ( offset.isEmpty() || offset.getUInt64() == 0 ) );
            REQUIRE( ( listedOffset == properties.end() || listedOffset->second.getUInt64() == 0 ) );
        } else {
            REQUIRE( offset.getUInt64() == test.offset );
            REQUIRE( listedOffset != properties.end() );
            REQUIRE( listedOffset->second.getUInt64() == test.offset );
        }
    }
}

TEST_CASE( "formatdetect: ELF padding type detection", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" };

    struct ElfPaddingFile {
        std::string path;
        ElfPaddingType type;
    };
    const auto test = GENERATE(
        ElfPaddingFile{ "appimage/type1.AppImage", ElfPaddingType::AppImage1 },
        ElfPaddingFile{ "appimage/type1_stored_zip.AppImage", ElfPaddingType::AppImage1 },
        ElfPaddingFile{ "appimage/type2_gzip.AppImage", ElfPaddingType::Other },
        ElfPaddingFile{ "sfx/elf/sfx.7z.elf", ElfPaddingType::None }
    );

    DYNAMIC_SECTION( test.path ) {
        REQUIRE_LOAD_FILE( fileBuffer, test.path );
        CBufferInStream inStream{ fileBuffer };
        REQUIRE( detectElfPaddingType( &inStream ) == test.type );

        // The function must set the stream position to the start of the stream.
        UInt64 position = 1;
        REQUIRE( inStream.Seek( 0, STREAM_SEEK_CUR, &position ) == S_OK );
        REQUIRE( position == 0 );
    }
}

TEST_CASE( "formatdetect: ELF padding type detection of single bytes", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "sfx" / "elf" };

    struct ElfPaddingByte {
        std::string name;
        std::size_t offset;
        ElfPaddingType type;
    };
    const auto test = GENERATE(
        ElfPaddingByte{ "OS/ABI", 7, ElfPaddingType::None },
        // The ABI version is not part of the padding.
        ElfPaddingByte{ "ABI version", 8, ElfPaddingType::None },
        ElfPaddingByte{ "First byte of the padding", 9, ElfPaddingType::Other },
        ElfPaddingByte{ "Last byte of the padding", 15, ElfPaddingType::Other },
        ElfPaddingByte{ "First byte after the padding", 16, ElfPaddingType::None }
    );

    DYNAMIC_SECTION( test.name ) {
        REQUIRE_LOAD_FILE( fixtureBuffer, "sfx.7z.elf" );
        buffer_t elfBuffer = fixtureBuffer;
        elfBuffer[ test.offset ] = static_cast< byte_t >( 0x03 );
        CBufferInStream inStream{ elfBuffer };
        REQUIRE( detectElfPaddingType( &inStream ) == test.type );
    }
}

TEST_CASE( "formatdetect: ELF padding type detection of truncated data", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "appimage" };
    REQUIRE_LOAD_FILE( fileBuffer, "type1.AppImage" );

    SECTION( "The stream has \"AI\" at offset 8, but not the AppImage type" ) {
        const buffer_t truncatedBuffer( fileBuffer.cbegin(), fileBuffer.cbegin() + 10 );
        CBufferInStream inStream{ truncatedBuffer };
        REQUIRE( detectElfPaddingType( &inStream ) == ElfPaddingType::Other );
    }

    SECTION( "The stream has no padding" ) {
        const buffer_t truncatedBuffer( fileBuffer.cbegin(), fileBuffer.cbegin() + 4 );
        CBufferInStream inStream{ truncatedBuffer };
        REQUIRE( detectElfPaddingType( &inStream ) == ElfPaddingType::None );
    }
}

TEST_CASE( "formatdetect: Format detection of an AppBundle with a SquashFS image", "[formatdetect]" ) {
    const TestDirectory testDir{ fs::path{ test_archives_dir } / "detection" / "appimage" };

    // An AppBundle has the same structure as a type 2 AppImage, but its magic bytes are "AB" 0x02.
    constexpr std::size_t kSecondMagicByte = 9;
    REQUIRE_LOAD_FILE( fixtureBuffer, "type2_gzip.AppImage" );
    REQUIRE( fixtureBuffer.size() > kSecondMagicByte );
    buffer_t appBundle = fixtureBuffer;
    appBundle[ kSecondMagicByte ] = static_cast< byte_t >( 'B' );

    const BitArchiveReader reader{ test::sevenzipLib(), appBundle };
    REQUIRE( reader.detectedFormat() == BitFormat::SquashFS );
    REQUIRE( reader.contains( BIT7Z_STRING( "italy.svg" ) ) );
    REQUIRE_NOTHROW( reader.test() );
}

#endif // BIT7Z_TESTS_FILESYSTEM

#endif // BIT7Z_AUTO_FORMAT
