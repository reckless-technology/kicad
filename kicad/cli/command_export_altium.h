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

#ifndef COMMAND_EXPORT_ALTIUM_H
#define COMMAND_EXPORT_ALTIUM_H

#include "command.h"

namespace CLI
{
/// `sch|pcb|project export altium`: the design as Altium Designer files; `sym|fp export altium`: one library as a
/// .SchLib or .PcbLib
class EXPORT_ALTIUM_COMMAND : public COMMAND
{
public:
    enum class SCOPE
    {
        SCHEMATIC,
        BOARD,
        PROJECT,
        SYMBOL_LIBRARY,
        FOOTPRINT_LIBRARY
    };

    explicit EXPORT_ALTIUM_COMMAND( SCOPE aScope );

protected:
    int doPerform( KIWAY& aKiway ) override;

private:
    int exportLibrary( KIWAY& aKiway );

    SCOPE m_scope;
};


struct PROJECT_EXPORT_COMMAND : public COMMAND
{
    PROJECT_EXPORT_COMMAND() :
            COMMAND( "export" )
    {
        m_argParser.add_description( UTF8STDSTR( _( "Export the whole project" ) ) );
    }
};
} // namespace CLI

#endif
