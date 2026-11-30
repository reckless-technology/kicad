/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <wx/string.h>


/**
 * Writer for Microsoft compound files (OLE structured storage, [MS-CFB] version 3 with 512-byte
 * sectors), the container every Altium binary document is stored in.
 *
 * Storages and streams are collected in memory and laid out when the file is written: directory
 * sectors, mini FAT and mini stream for streams under 4096 bytes, FAT and DIFAT sectors. The
 * directory tree is written as a balanced red-black tree, children ordered as [MS-CFB] 2.6.4 says.
 * Reading is done by ALTIUM_COMPOUND_FILE.
 */
class COMPOUND_FILE_WRITER
{
public:
    COMPOUND_FILE_WRITER();
    ~COMPOUND_FILE_WRITER();

    COMPOUND_FILE_WRITER( const COMPOUND_FILE_WRITER& ) = delete;
    COMPOUND_FILE_WRITER& operator=( const COMPOUND_FILE_WRITER& ) = delete;

    /**
     * Add a storage (a directory) at \a aPath, "/"-separated and relative to the root. The parents
     * must exist. Adding a storage that exists is not an error.
     *
     * @throw std::invalid_argument for a name over 31 UTF-16 units, a duplicate stream or a missing parent.
     */
    void AddStorage( const std::string& aPath );

    /**
     * Add a stream at \a aPath, whose parent storage must exist.
     */
    void AddStream( const std::string& aPath, const std::vector<uint8_t>& aData );

    /// The whole file as bytes
    std::vector<uint8_t> ToBuffer() const;

    /// Write the file; @throw std::runtime_error if it cannot be written.
    void Write( const wxString& aFilePath ) const;

private:
    struct NODE;

    NODE* findNode( const std::string& aPath ) const;
    NODE* findParent( const std::string& aPath, std::string& aLeafName ) const;

    std::unique_ptr<NODE> m_root;
};
