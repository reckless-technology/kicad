/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a schematic document and the record vocabulary of
 * its sheet, wire, port and power port records, re-implemented here from reading its SchDoc writer.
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

#include "altium_schdoc_writer.h"

#include <set>

#include <magic_enum.hpp>
#include <wx/filename.h>

#include <lib_id.h>
#include <page_info.h>
#include <schematic.h>
#include <schematic_settings.h>
#include <sch_bus_entry.h>
#include <sch_junction.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_no_connect.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <sch_textbox.h>
#include <title_block.h>

#include "altium_parser_sch.h"
#include "altium_writer_common.h"

using namespace ALTIUM_WRITING;

namespace
{

constexpr int RECORD_SHEET_SYMBOL = 15;
constexpr int RECORD_SHEET_ENTRY = 16;
constexpr int RECORD_POWER_PORT = 17;
constexpr int RECORD_PORT = 18;
constexpr int RECORD_NO_ERC = 22;
constexpr int RECORD_NET_LABEL = 25;
constexpr int RECORD_BUS = 26;
constexpr int RECORD_WIRE = 27;
constexpr int RECORD_TEXT_FRAME = 28;
constexpr int RECORD_JUNCTION = 29;
constexpr int RECORD_SHEET = 31;
constexpr int RECORD_SHEET_NAME = 32;
constexpr int RECORD_FILE_NAME = 33;
constexpr int RECORD_BUS_ENTRY = 37;

constexpr int WIRE_COLOR = 0x800000; // Altium's dark blue, the importer's default for a wire

/// Altium's default width of a port, in internal units: the importer takes the port's far end from it
int portWidthFor( const wxString& aName )
{
    int units = std::max( 30, 10 + 8 * static_cast<int>( aName.length() ) );
    return ( ( units + 9 ) / 10 ) * 10 * UNIT;
}


/// Builds the records of one sheet in the order the importer reads them: its index is the owner others name
class SHEET_BUILDER
{
public:
    SHEET_BUILDER( const SCH_SCREEN& aScreen, const SCH_SHEET_PATH& aPath, const SCHEMATIC& aSchematic,
                   const std::map<const SCH_SCREEN*, wxString>& aSheetFiles, const wxString& aFontFace,
                   ALTIUM_SCHDOC_WRITER::OMISSIONS& aOmissions, bool aIsShared, bool aIsFlat ) :
            m_screen( aScreen ),
            m_path( aPath ),
            m_sheetFiles( aSheetFiles ),
            m_fonts( aFontFace ),
            m_omissions( aOmissions ),
            m_isShared( aIsShared ),
            m_isFlat( aIsFlat )
    {
        // The importer puts Altium's origin at the page's bottom edge, to a step of the connection grid
        int gridPitch = std::max( 1, aSchematic.Settings().m_ConnectionGridSize );
        int pageHeight = aScreen.GetPageSettings().GetHeightIU( schIUScale.IU_PER_MILS );
        m_sheetHeight = ( pageHeight / gridPitch ) * gridPitch;
    }

    std::vector<uint8_t> Build()
    {
        addSheet();
        addTitleBlock();
        addWires();
        addBuses();
        addBusEntries();
        addJunctions();
        addNoConnects();
        addLabels();
        addSymbols();
        addSheetSymbols();
        addTexts();
        addGraphics();
        addOmissions();

        return m_data;
    }

    size_t RecordCount() const { return m_recordCount; }

    const FONT_TABLE& Fonts() const { return m_fonts; }

private:
    void omit( const std::string& aKind, int aCount = 1 ) { m_omissions[aKind] += aCount; }

    /// Adds the record and returns its index
    int addRecord( const TEXT_RECORD& aRecord )
    {
        std::vector<uint8_t> block = aRecord.ToBlock();
        m_data.insert( m_data.end(), block.begin(), block.end() );
        return static_cast<int>( m_recordCount++ );
    }

    void addBytes( const std::vector<uint8_t>& aBytes, size_t aRecords )
    {
        m_data.insert( m_data.end(), aBytes.begin(), aBytes.end() );
        m_recordCount += aRecords;
    }

    /// A point of the sheet, in KiCad's coordinates, as Altium states it
    void addPoint( TEXT_RECORD& aRecord, const std::string& aKeyX, const std::string& aKeyY,
                   const VECTOR2I& aPoint ) const
    {
        aRecord.AddPoint( aKeyX, aKeyY, VECTOR2I( aPoint.x, aPoint.y - m_sheetHeight ) );
    }

    void addVertices( TEXT_RECORD& aRecord, const std::vector<VECTOR2I>& aPoints ) const
    {
        aRecord.AddInt( "LocationCount", static_cast<int>( aPoints.size() ) );

        for( size_t i = 0; i < aPoints.size(); i++ )
        {
            std::string number = std::to_string( i + 1 );
            addPoint( aRecord, "X" + number, "Y" + number, aPoints[i] );
        }
    }

    /// The sheet record is the first, index 0: it is made last, with the font table the other records fill
    void addSheet() { m_recordCount++; }

    std::vector<uint8_t> sheetRecord() const
    {
        const PAGE_INFO& page = m_screen.GetPageSettings();

        TEXT_RECORD record( RECORD_SHEET );
        record.AddInt( "FontIdCount", static_cast<int>( m_fonts.Fonts().size() ) );

        for( size_t i = 0; i < m_fonts.Fonts().size(); i++ )
        {
            std::string              number = std::to_string( i + 1 );
            const ALTIUM_TEXT_STYLE& font = m_fonts.Fonts()[i];

            record.AddCoordinate( "Size" + number, font.m_cellHeight );

            if( !font.m_face.IsEmpty() )
                record.AddString( "FontName" + number, font.m_face );

            record.AddBool( "Italic" + number, font.m_isItalic );
            record.AddBool( "Bold" + number, font.m_isBold );
        }

        record.AddInt( "SystemFont", 1 );
        record.AddRaw( "UseMBCS", "T" );
        record.AddRaw( "IsBOC", "T" );
        record.AddRaw( "SnapGridOn", "T" );
        record.AddRaw( "SnapGridSize", "10" );
        record.AddRaw( "VisibleGridOn", "T" );
        record.AddRaw( "VisibleGridSize", "10" );
        record.AddRaw( "AreaColor", "16317695" );

        // Altium's sheet styles are sizes of its own, so every page is a custom one of exactly its size
        record.AddRaw( "UseCustomSheet", "T" );
        record.AddCoordinate( "CustomX", page.GetWidthIU( schIUScale.IU_PER_MILS ) );
        record.AddCoordinate( "CustomY", page.GetHeightIU( schIUScale.IU_PER_MILS ) );
        record.AddInt( "WorkspaceOrientation", 0 );

        return record.ToBlock();
    }

    void addSheetParameter( const std::string& aName, const wxString& aText )
    {
        if( aText.IsEmpty() )
            return;

        TEXT_RECORD record( RECORD_PARAMETER );
        record.AddInt( "OwnerIndex", 0 );
        record.AddInt( "IndexInSheet", -1 );
        addPoint( record, "Location.X", "Location.Y", VECTOR2I( 0, 0 ) );
        record.AddBool( "IsHidden", true );
        record.AddString( "Name", wxString::FromUTF8( aName.c_str() ) );
        record.AddString( "Text", aText );
        record.AddInt( "FontID", 1 );
        addRecord( record );
    }

    void addTitleBlock()
    {
        const TITLE_BLOCK& titleBlock = m_screen.GetTitleBlock();

        addSheetParameter( "Title", titleBlock.GetTitle() );
        addSheetParameter( "Revision", titleBlock.GetRevision() );
        addSheetParameter( "Date", titleBlock.GetDate() );
        addSheetParameter( "CompanyName", titleBlock.GetCompany() );
        addSheetParameter( "SheetNumber", m_path.GetPageNumber() );

        for( int comment = 0; comment < 9; comment++ )
        {
            if( !titleBlock.GetComment( comment ).IsEmpty() )
            {
                omit( "titleBlock.comment" );
                break;
            }
        }
    }

    void addWires()
    {
        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_LINE_T ) )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( !line->IsWire() )
                continue;

            TEXT_RECORD record( RECORD_WIRE );
            record.AddInt( "IndexInSheet", -1 );
            record.AddInt( "OwnerPartId", -1 );
            record.AddInt( "LineWidth", lineWidthIndex( line->GetLineWidth() ) );
            record.AddInt( "Color", WIRE_COLOR );
            addVertices( record, { line->GetStartPoint(), line->GetEndPoint() } );
            addRecord( record );
        }
    }

    void addBuses()
    {
        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_LINE_T ) )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( !line->IsBus() )
                continue;

            TEXT_RECORD record( RECORD_BUS );
            record.AddInt( "IndexInSheet", -1 );
            record.AddInt( "OwnerPartId", -1 );

            if( line->GetLineWidth() > 0 )
                record.AddCoordinate( "LineWidth", line->GetLineWidth() );

            record.AddInt( "Color", 0x800000 );
            addVertices( record, { line->GetStartPoint(), line->GetEndPoint() } );
            addRecord( record );
        }
    }

    void addBusEntries()
    {
        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_BUS_WIRE_ENTRY_T ) )
        {
            const SCH_BUS_WIRE_ENTRY* entry = static_cast<const SCH_BUS_WIRE_ENTRY*>( item );

            TEXT_RECORD record( RECORD_BUS_ENTRY );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", entry->GetPosition() );
            addPoint( record, "Corner.X", "Corner.Y", entry->GetPosition() + entry->GetSize() );
            addRecord( record );
        }
    }

    void addJunctions()
    {
        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_JUNCTION_T ) )
        {
            TEXT_RECORD record( RECORD_JUNCTION );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", item->GetPosition() );
            record.AddBool( "Locked", false );
            addRecord( record );
        }
    }

    void addNoConnects()
    {
        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_NO_CONNECT_T ) )
        {
            TEXT_RECORD record( RECORD_NO_ERC );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", item->GetPosition() );
            record.AddRaw( "IsActive", "T" );
            record.AddRaw( "SuppressAll", "T" );
            record.AddInt( "Symbol", 0 );
            addRecord( record );
        }
    }

    int ioTypeOf( LABEL_FLAG_SHAPE aShape ) const
    {
        switch( aShape )
        {
        case LABEL_FLAG_SHAPE::L_OUTPUT: return 1;
        case LABEL_FLAG_SHAPE::L_INPUT: return 2;
        case LABEL_FLAG_SHAPE::L_BIDI:
        case LABEL_FLAG_SHAPE::L_TRISTATE: return 3;
        default: return 0;
        }
    }

    /// 0 to 3: a label reads towards the right, up, left or down of its anchor
    int turnsOfSpin( SPIN_STYLE aSpin ) const
    {
        switch( aSpin )
        {
        case SPIN_STYLE::UP: return 1;
        case SPIN_STYLE::LEFT: return 2;
        case SPIN_STYLE::BOTTOM: return 3;
        default: return 0;
        }
    }

    void addLabels()
    {
        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_LABEL_T ) )
            addNetLabel( *static_cast<const SCH_LABEL_BASE*>( item ) );

        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_GLOBAL_LABEL_T ) )
        {
            // Where nothing but labels joins the sheets, Altium's own scope rule makes the net labels that share a name
            // global; where sheet symbols have entries, a port is what joins: the importer makes a global label of
            // it on a project's top-level sheets, and a hierarchical label where a sheet symbol leads to the sheet
            if( m_isFlat )
                addNetLabel( *static_cast<const SCH_LABEL_BASE*>( item ) );
            else
                addPort( *static_cast<const SCH_LABEL_BASE*>( item ) );
        }

        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_HIER_LABEL_T ) )
            addPort( *static_cast<const SCH_LABEL_BASE*>( item ) );

        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_DIRECTIVE_LABEL_T ) )
        {
            (void) item;
            omit( "directiveLabel" );
        }
    }

    void addNetLabel( const SCH_LABEL_BASE& aLabel )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aLabel, m_fonts.DefaultFace() );

        TEXT_RECORD record( RECORD_NET_LABEL );
        record.AddInt( "OwnerPartId", -1 );
        addPoint( record, "Location.X", "Location.Y", aLabel.GetPosition() );

        if( int turns = turnsOfSpin( aLabel.GetSpinStyle() ) )
            record.AddInt( "Orientation", turns );

        record.AddInt( "Color", colorToAltium( aLabel.GetTextColor() ) );
        record.AddInt( "FontID", m_fonts.IdFor( style ) );
        record.AddSpecialText( "Text", overbarToAltium( aLabel.GetText() ) );
        addRecord( record );
    }

    void addPort( const SCH_LABEL_BASE& aLabel )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aLabel, m_fonts.DefaultFace() );
        VECTOR2I          anchor = aLabel.GetPosition();
        VECTOR2I          start = anchor;
        int               portStyle = 0;

        // The importer reads a port by the wire that meets it, at either end. A far end that lands on another
        // wire, pin or bus would be taken for a second connection, so the port is as long as it takes to be clear
        VECTOR2I direction( 1, 0 );

        switch( aLabel.GetSpinStyle() )
        {
        case SPIN_STYLE::LEFT: direction = VECTOR2I( -1, 0 ); break;
        case SPIN_STYLE::UP: direction = VECTOR2I( 0, -1 ); break;
        case SPIN_STYLE::BOTTOM: direction = VECTOR2I( 0, 1 ); break;
        default: break;
        }

        int width = portWidthFor( aLabel.GetText() );

        for( int extra = 0; extra <= 40; extra++ )
        {
            VECTOR2I farEnd = anchor + direction * ( width + extra * 10 * UNIT );

            if( !m_screen.IsTerminalPoint( farEnd, LAYER_WIRE ) && !m_screen.IsTerminalPoint( farEnd, LAYER_BUS ) )
            {
                width += extra * 10 * UNIT;
                break;
            }
        }

        // The importer puts the label at the end of the port that meets a wire, else at the far end, and turns
        // it away from the port's body, so the body lies on the side the label reads towards
        switch( aLabel.GetSpinStyle() )
        {
        case SPIN_STYLE::LEFT:
            start.x -= width;
            portStyle = static_cast<int>( ASCH_PORT_STYLE::NONE_HORIZONTAL );
            break;

        case SPIN_STYLE::UP: portStyle = static_cast<int>( ASCH_PORT_STYLE::NONE_VERTICAL ); break;

        case SPIN_STYLE::BOTTOM:
            start.y += width;
            portStyle = static_cast<int>( ASCH_PORT_STYLE::NONE_VERTICAL );
            break;

        default: portStyle = static_cast<int>( ASCH_PORT_STYLE::NONE_HORIZONTAL ); break;
        }

        TEXT_RECORD record( RECORD_PORT );
        record.AddInt( "OwnerPartId", -1 );
        record.AddInt( "Style", portStyle );
        record.AddInt( "IOType", ioTypeOf( aLabel.GetShape() ) );
        record.AddInt( "Alignment", 2 );
        record.AddCoordinate( "Width", width );
        record.AddCoordinate( "Height", 10 * UNIT );
        addPoint( record, "Location.X", "Location.Y", start );
        record.AddInt( "Color", 0x800000 );
        record.AddInt( "AreaColor", 0xFFFFFF );
        record.AddInt( "TextColor", colorToAltium( aLabel.GetTextColor() ) );
        record.AddInt( "FontID", m_fonts.IdFor( style ) );
        record.AddString( "Name", overbarToAltium( aLabel.GetText() ) );
        addRecord( record );
    }

    static bool isPowerPort( const SCH_SYMBOL& aSymbol )
    {
        if( !aSymbol.IsPower() || !aSymbol.GetLibSymbolRef() )
            return false;

        // A power flag is a power symbol too, but names no net
        std::vector<SCH_PIN*> pins = aSymbol.GetLibPins();
        return pins.size() == 1 && pins[0]->GetType() == ELECTRICAL_PINTYPE::PT_POWER_IN;
    }

    /// The style a power symbol's library name asks for ("VCC_BAR"), else one chosen by what the net looks like
    static int powerStyleOf( const SCH_SYMBOL& aSymbol, const wxString& aNet )
    {
        wxString name = aSymbol.GetLibId().GetLibItemName();
        int      underscore = name.Find( '_', true );

        if( underscore != wxNOT_FOUND )
        {
            std::string suffix( name.Mid( underscore + 1 ).utf8_str() );

            if( auto style = magic_enum::enum_cast<ASCH_POWER_PORT_STYLE>( suffix ); style.has_value() )
                return static_cast<int>( *style );
        }

        wxString upper = aNet.Upper();

        if( upper.Contains( wxS( "GND" ) ) || upper.Contains( wxS( "VSS" ) ) || upper.Contains( wxS( "GROUND" ) ) )
            return static_cast<int>( ASCH_POWER_PORT_STYLE::POWER_GROUND );

        return static_cast<int>( ASCH_POWER_PORT_STYLE::BAR );
    }

    void addPowerPort( const SCH_SYMBOL& aSymbol )
    {
        const SCH_FIELD&  value = *aSymbol.GetField( FIELD_T::VALUE );
        ALTIUM_TEXT_STYLE style = styleOf( value, m_fonts.DefaultFace() );

        int  turns = 0;
        bool isMirrored = false;
        quarterTurnsOf( aSymbol, turns, isMirrored );

        // The importer turns Altium's rightwards, upwards, leftwards, downwards into 90, 180, 270 and 0 degrees
        int orientation = ( turns + 3 ) % 4;

        TEXT_RECORD record( RECORD_POWER_PORT );
        record.AddInt( "OwnerPartId", -1 );
        record.AddInt( "Style", powerStyleOf( aSymbol, value.GetText() ) );
        record.AddBool( "ShowNetName", value.IsVisible() );

        if( orientation )
            record.AddInt( "Orientation", orientation );

        addPoint( record, "Location.X", "Location.Y", aSymbol.GetPosition() );
        record.AddInt( "Color", 0x000080 );
        record.AddInt( "FontID", m_fonts.IdFor( style ) );
        record.AddSpecialText( "Text", overbarToAltium( value.GetText() ) );
        addRecord( record );
    }

    void addSymbols()
    {
        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_SYMBOL_T ) )
        {
            const SCH_SYMBOL& symbol = static_cast<const SCH_SYMBOL&>( *item );

            if( !symbol.GetLibSymbolRef() )
            {
                omit( "symbol.withoutLibrarySymbol" );
                continue;
            }

            if( isPowerPort( symbol ) )
            {
                addPowerPort( symbol );
                continue;
            }

            PLACEMENT placement;
            placement.m_symbol = &symbol;
            // A sheet shared by several sheet symbols has a designator for each; the importer makes those from
            // the one the file has, so it is the sheet's own text that is written
            placement.m_reference =
                    m_isShared ? symbol.GetField( FIELD_T::REFERENCE )->GetText() : symbol.GetRef( &m_path, false );
            placement.m_componentIndex = static_cast<int>( m_recordCount );
            placement.m_sheetHeight = m_sheetHeight;
            placement.m_libraryNickname = symbol.GetLibId().GetLibNickname();
            placement.m_libraryReference = symbol.GetLibId().GetLibItemName();

            if( placement.m_libraryReference.IsEmpty() )
                placement.m_libraryReference = symbol.GetLibSymbolRef()->GetName();

            SYMBOL_WRITER writer( *symbol.GetLibSymbolRef(), m_fonts, placement.m_libraryReference, &placement );
            writer.Build();

            addBytes( writer.Data(), writer.RecordCount() - static_cast<size_t>( placement.m_componentIndex ) );
        }
    }

    void addSheetSymbols()
    {
        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_SHEET_T ) )
        {
            const SCH_SHEET& sheet = static_cast<const SCH_SHEET&>( *item );

            TEXT_RECORD record( RECORD_SHEET_SYMBOL );
            record.AddInt( "IndexInSheet", -1 );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", sheet.GetPosition() );
            record.AddCoordinate( "XSize", sheet.GetSize().x );
            record.AddCoordinate( "YSize", sheet.GetSize().y );
            record.AddInt( "Color", colorToAltium( sheet.GetBorderColor() ) );

            if( sheet.GetBackgroundColor() != KIGFX::COLOR4D::UNSPECIFIED )
            {
                record.AddInt( "AreaColor", colorToAltium( sheet.GetBackgroundColor() ) );
                record.AddRaw( "IsSolid", "T" );
            }

            int symbolIndex = addRecord( record );

            const SCH_FIELD* nameField = sheet.GetField( FIELD_T::SHEET_NAME );
            addSheetField( RECORD_SHEET_NAME, symbolIndex, *nameField, nameField->GetText(), true );

            wxString fileName = sheet.GetFileName();

            if( auto found = m_sheetFiles.find( sheet.GetScreen() ); found != m_sheetFiles.end() )
                fileName = found->second;

            addSheetField( RECORD_FILE_NAME, symbolIndex, *sheet.GetField( FIELD_T::SHEET_FILENAME ), fileName );

            for( const SCH_SHEET_PIN* pin : sheet.GetPins() )
                addSheetEntry( sheet, symbolIndex, *pin );
        }
    }

    void addSheetField( int aRecordId, int aOwnerIndex, const SCH_FIELD& aField, const wxString& aText,
                        bool aIsSpecial = false )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aField, m_fonts.DefaultFace() );

        TEXT_RECORD record( aRecordId );
        record.AddInt( "OwnerIndex", aOwnerIndex );
        record.AddInt( "IndexInSheet", -1 );
        record.AddInt( "OwnerPartId", -1 );
        addPoint( record, "Location.X", "Location.Y", aField.GetPosition() );

        if( altiumOrientation( aField ) )
            record.AddInt( "Orientation", altiumOrientation( aField ) );

        record.AddInt( "Color", colorToAltium( aField.GetTextColor() ) );
        record.AddInt( "FontID", m_fonts.IdFor( style ) );
        record.AddBool( "IsHidden", !aField.IsVisible() );

        if( aIsSpecial )
            record.AddSpecialText( "Text", aText );
        else
            record.AddString( "Text", aText );

        addRecord( record );
    }

    void addSheetEntry( const SCH_SHEET& aSheet, int aSheetIndex, const SCH_SHEET_PIN& aPin )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aPin, m_fonts.DefaultFace() );
        VECTOR2I          offset = aPin.GetPosition() - aSheet.GetPosition();
        int               side = 0;
        int               distance = offset.y;

        switch( aPin.GetSide() )
        {
        case SHEET_SIDE::RIGHT: side = 1; break;
        case SHEET_SIDE::TOP:
            side = 2;
            distance = offset.x;
            break;
        case SHEET_SIDE::BOTTOM:
            side = 3;
            distance = offset.x;
            break;
        default: break;
        }

        // The distance is in units of 100 mil and a fraction of 10 mil: the importer reads it as ten times the whole
        int hundredMil = distance / ( 10 * UNIT );
        int fraction = static_cast<int>(
                std::lround( ( distance - hundredMil * 10 * UNIT ) * static_cast<double>( FRACTION_DIVISOR ) / UNIT ) );

        TEXT_RECORD record( RECORD_SHEET_ENTRY );
        record.AddInt( "OwnerIndex", aSheetIndex );
        record.AddInt( "IndexInSheet", -1 );
        record.AddInt( "OwnerPartId", -1 );
        record.AddInt( "Side", side );
        record.AddInt( "DistanceFromTop", hundredMil );

        if( fraction )
            record.AddInt( "DistanceFromTop_Frac1", fraction );

        record.AddInt( "IOType", ioTypeOf( aPin.GetShape() ) );
        record.AddInt( "Style", 0 );
        record.AddInt( "TextColor", colorToAltium( aPin.GetTextColor() ) );
        record.AddInt( "TextFontID", m_fonts.IdFor( style ) );
        record.AddString( "Name", overbarToAltium( aPin.GetText() ) );
        addRecord( record );
    }

    void addTexts()
    {
        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_TEXT_T ) )
        {
            const SCH_TEXT&   text = static_cast<const SCH_TEXT&>( *item );
            ALTIUM_TEXT_STYLE style = styleOf( text, m_fonts.DefaultFace() );

            VECTOR2I anchor = text.GetTextPos();

            if( !style.m_face.IsEmpty() )
            {
                VECTOR2I offset;

                if( SCH_IO_ALTIUM::AltiumTextPosition(
                            SCH_IO_ALTIUM::TEXT_KIND::FREE_TEXT, VECTOR2I( 0, 0 ), style.m_face, style.m_cellHeight,
                            style.m_isBold, style.m_isItalic,
                            static_cast<ASCH_LABEL_JUSTIFICATION>( altiumJustification( text ) ),
                            static_cast<ASCH_RECORD_ORIENTATION>( altiumOrientation( text ) ), offset ) )
                {
                    anchor -= offset;
                }
            }

            TEXT_RECORD record( RECORD_LABEL );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", anchor );

            if( altiumOrientation( text ) )
                record.AddInt( "Orientation", altiumOrientation( text ) );

            if( altiumJustification( text ) )
                record.AddInt( "Justification", altiumJustification( text ) );

            record.AddInt( "Color", colorToAltium( text.GetTextColor() ) );
            record.AddInt( "FontID", m_fonts.IdFor( style ) );
            record.AddSpecialText( "Text", text.GetText() );
            addRecord( record );
        }

        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_TEXTBOX_T ) )
            addTextBox( static_cast<const SCH_TEXTBOX&>( *item ) );
    }

    void addTextBox( const SCH_TEXTBOX& aBox )
    {
        ALTIUM_TEXT_STYLE style = styleOf( aBox, m_fonts.DefaultFace() );

        VECTOR2I topLeft = aBox.GetStart();
        VECTOR2I bottomRight = aBox.GetEnd();

        wxString text = aBox.GetText();
        text.Replace( wxS( "\r\n" ), wxS( "\n" ) );
        text.Replace( wxS( "\n" ), wxS( "~1" ) );

        int alignment = 1;

        if( aBox.GetHorizJustify() == GR_TEXT_H_ALIGN_CENTER )
            alignment = 2;
        else if( aBox.GetHorizJustify() == GR_TEXT_H_ALIGN_RIGHT )
            alignment = 3;

        TEXT_RECORD record( RECORD_TEXT_FRAME );
        record.AddInt( "OwnerPartId", -1 );
        addPoint( record, "Location.X", "Location.Y", VECTOR2I( topLeft.x, bottomRight.y ) );
        addPoint( record, "Corner.X", "Corner.Y", VECTOR2I( bottomRight.x, topLeft.y ) );
        record.AddInt( "FontID", m_fonts.IdFor( style ) );
        record.AddInt( "Alignment", alignment );
        record.AddInt( "TextColor", colorToAltium( aBox.GetTextColor() ) );
        record.AddRaw( "WordWrap", "T" );
        record.AddCoordinate( "TextMargin", aBox.GetMarginLeft() );

        STROKE_PARAMS stroke = aBox.GetStroke();

        if( stroke.GetWidth() >= 0 && stroke.GetLineStyle() != LINE_STYLE::DEFAULT )
        {
            record.AddRaw( "ShowBorder", "T" );
            record.AddInt( "LineWidth", lineWidthIndex( stroke.GetWidth() ) );
        }

        record.AddInt( "Color", colorToAltium( stroke.GetColor() ) );

        if( aBox.IsSolidFill() )
        {
            record.AddRaw( "IsSolid", "T" );
            record.AddInt( "AreaColor", colorToAltium( aBox.GetFillColor() ) );
        }

        record.AddString( "Text", text );
        addRecord( record );
    }

    void addGraphics()
    {
        LIB_SYMBOL scratch( wxS( "sheet" ) );

        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_SHAPE_T ) )
        {
            SYMBOL_WRITER writer( scratch, m_fonts, wxS( "sheet" ) );
            writer.SetSheetHeight( m_sheetHeight );
            writer.AddSheetShape( static_cast<const SCH_SHAPE&>( *item ) );
            addBytes( writer.Data(), writer.RecordCount() );
        }

        for( const SCH_ITEM* item : m_screen.Items().OfType( SCH_LINE_T ) )
        {
            const SCH_LINE* line = static_cast<const SCH_LINE*>( item );

            if( !line->IsGraphicLine() )
                continue;

            TEXT_RECORD record( RECORD_LINE );
            record.AddInt( "OwnerPartId", -1 );
            addPoint( record, "Location.X", "Location.Y", line->GetStartPoint() );
            addPoint( record, "Corner.X", "Corner.Y", line->GetEndPoint() );
            record.AddInt( "LineWidth", lineWidthIndex( line->GetLineWidth() ) );
            record.AddInt( "Color", colorToAltium( line->GetStroke().GetColor() ) );

            if( int style = lineStyleIndex( line->GetStroke().GetLineStyle() ) )
            {
                record.AddInt( "LineStyle", style );
                record.AddInt( "LineStyleExt", style );
            }

            addRecord( record );
        }
    }

    void addOmissions()
    {
        static const std::pair<KICAD_T, const char*> kinds[] = {
            { SCH_BITMAP_T, "image" },
            { SCH_TABLE_T, "table" },
            { SCH_GROUP_T, "group" },
            { SCH_RULE_AREA_T, "ruleArea" },
            { SCH_BUS_BUS_ENTRY_T, "busToBusEntry" },
        };

        for( const auto& [type, name] : kinds )
        {
            int count = 0;

            for( const SCH_ITEM* item : m_screen.Items().OfType( type ) )
            {
                (void) item;
                count++;
            }

            if( count )
                omit( name, count );
        }
    }

public:
    /// The sheet record is the first record, whose font table is only known once every other record is built
    std::vector<uint8_t> Finish()
    {
        std::vector<uint8_t> built = Build();
        std::vector<uint8_t> sheet = sheetRecord();
        built.insert( built.begin(), sheet.begin(), sheet.end() );
        return built;
    }

private:
    const SCH_SCREEN&                            m_screen;
    const SCH_SHEET_PATH&                        m_path;
    const std::map<const SCH_SCREEN*, wxString>& m_sheetFiles;
    FONT_TABLE                                   m_fonts;
    ALTIUM_SCHDOC_WRITER::OMISSIONS&             m_omissions;
    bool                                         m_isShared;
    bool                                         m_isFlat;

    int                  m_sheetHeight = 0;
    size_t               m_recordCount = 0;
    std::vector<uint8_t> m_data;
};


} // namespace


std::vector<uint8_t> ALTIUM_SCHDOC_WRITER::Serialize( const SCH_SCREEN& aScreen, const SCH_SHEET_PATH& aPath,
                                                      const SCHEMATIC&                             aSchematic,
                                                      const std::map<const SCH_SCREEN*, wxString>& aSheetFiles,
                                                      bool aIsFlat, OMISSIONS* aOmissions ) const
{
    OMISSIONS  localOmissions;
    OMISSIONS& omissions = aOmissions ? *aOmissions : localOmissions;

    int sharing = 0;

    for( const SCH_SHEET_PATH& path : aSchematic.Hierarchy() )
    {
        if( path.LastScreen() == &aScreen )
            sharing++;
    }

    SHEET_BUILDER        builder( aScreen, aPath, aSchematic, aSheetFiles, m_options.m_fontFace, omissions, sharing > 1,
                                  aIsFlat );
    std::vector<uint8_t> records = builder.Finish();

    TEXT_RECORD header( 0 );
    header.AddRaw( "HEADER", "Protel for Windows - Schematic Capture Binary File Version 5.0" );
    header.AddInt( "Weight", static_cast<int>( builder.RecordCount() ) );
    header.AddInt( "MinorVersion", 2 );
    header.AddRaw( "UniqueID", uniqueIdFor( "sheet" + std::string( aScreen.GetFileName().utf8_str() ) ) );

    std::vector<uint8_t> stream = header.ToBlock();
    stream.insert( stream.end(), records.begin(), records.end() );

    TEXT_RECORD additional( 0 );
    additional.AddRaw( "HEADER", "Protel for Windows - Schematic Capture Binary File Version 5.0" );
    additional.AddInt( "Weight", 0 );

    TEXT_RECORD storage( 0 );
    storage.AddRaw( "HEADER", "Icon storage" );

    COMPOUND_FILE_WRITER file;

    try
    {
        file.AddStream( "FileHeader", stream );
        file.AddStream( "Storage", storage.ToBlock() );
        file.AddStream( "Additional", additional.ToBlock() );
        return file.ToBuffer();
    }
    catch( const std::invalid_argument& error )
    {
        THROW_IO_ERROR( error.what() );
    }

    return {};
}


std::string ALTIUM_SCHDOC_WRITER::ProjectText( const std::vector<wxString>& aDocuments )
{
    std::string text;

    auto line = [&text]( const std::string& aLine )
    {
        text += aLine;
        text += "\r\n";
    };

    line( "[Design]" );
    line( "Version=1.0" );
    line( "HierarchyMode=0" );
    line( "ChannelRoomNamingStyle=0" );
    line( "OpenOutputs=1" );
    line( "ArchiveProject=0" );
    line( "TimestampOutput=0" );
    line( "SeparateFolders=0" );
    line( "AllowPortNetNames=0" );
    line( "AllowSheetEntryNetNames=1" );
    line( "AppendSheetNumberToLocalNets=0" );
    line( "NetlistSinglePinNets=0" );
    line( "DefaultConfiguration=Default Configuration" );
    line( "UserID=0xFFFFFFFF" );
    line( "DefaultPcbProtel=1" );
    line( "ReorderDocumentsOnCompile=1" );
    line( "NameNetsHierarchically=0" );
    line( "PowerPortNamesTakePriority=0" );
    line( "" );
    line( "[Preferences]" );
    line( "PrefsVaultGUID=" );
    line( "PrefsRevisionGUID=" );
    line( "" );

    for( size_t i = 0; i < aDocuments.size(); i++ )
    {
        std::string path( aDocuments[i].utf8_str() );

        line( "[Document" + std::to_string( i + 1 ) + "]" );
        line( "DocumentPath=" + path );
        line( "AnnotationEnabled=1" );
        line( "AnnotateStartValue=1" );
        line( "AnnotationIndexControlEnabled=0" );
        line( "AnnotateSuffix=" );
        line( "AnnotateScope=All" );
        line( "AnnotateOrder=-1" );
        line( "DoLibraryUpdate=1" );
        line( "DoDatabaseUpdate=1" );
        line( "ClassGenCCAutoEnabled=1" );
        line( "ClassGenCCAutoRoomEnabled=1" );
        line( "ClassGenNCAutoScope=None" );
        line( "DItemRevisionGUID=" );
        line( "GenerateClassCluster=0" );
        line( "DocumentUniqueId=" + uniqueIdFor( path ) );
        line( "" );
    }

    return text;
}


std::vector<wxString> ALTIUM_SCHDOC_WRITER::WriteHierarchy( const wxString& aRootFile, SCH_SHEET* aRootSheet,
                                                            const SCHEMATIC& aSchematic, OMISSIONS* aOmissions ) const
{
    wxFileName root( aRootFile );
    root.SetExt( wxS( "SchDoc" ) );

    SCH_SHEET_LIST hierarchy( aRootSheet );

    // Every screen once, under the first path that reaches it; the root takes the name it was given
    std::vector<const SCH_SHEET_PATH*>    paths;
    std::map<const SCH_SCREEN*, wxString> fileOfScreen;
    std::set<wxString>                    usedNames;

    fileOfScreen[aRootSheet->GetScreen()] = root.GetFullName();
    usedNames.insert( root.GetFullName().Lower() );

    for( const SCH_SHEET_PATH& path : hierarchy )
    {
        SCH_SCREEN* screen = path.LastScreen();

        if( !screen || fileOfScreen.count( screen ) )
        {
            if( screen && screen == aRootSheet->GetScreen() && path.size() == 1 )
                paths.insert( paths.begin(), &path );

            continue;
        }

        wxFileName name( path.Last()->GetFileName() );
        wxString   stem = name.GetName().IsEmpty() ? wxString( wxS( "sheet" ) ) : name.GetName();
        wxString   candidate = stem + wxS( ".SchDoc" );

        for( int suffix = 1; usedNames.count( candidate.Lower() ); suffix++ )
            candidate = wxString::Format( wxS( "%s_%d.SchDoc" ), stem, suffix );

        usedNames.insert( candidate.Lower() );
        fileOfScreen[screen] = candidate;
        paths.push_back( &path );
    }

    if( paths.empty() || paths.front()->LastScreen() != aRootSheet->GetScreen() )
        THROW_IO_ERROR( wxS( "The root sheet has no screen" ) );

    // No sheet entry and no hierarchical label anywhere: nothing joins the sheets but labels
    bool isFlat = true;

    for( const SCH_SHEET_PATH& path : hierarchy )
    {
        for( const SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_HIER_LABEL_T ) )
        {
            (void) item;
            isFlat = false;
        }

        for( const SCH_ITEM* item : path.LastScreen()->Items().OfType( SCH_SHEET_T ) )
        {
            if( !static_cast<const SCH_SHEET*>( item )->GetPins().empty() )
                isFlat = false;
        }
    }

    std::vector<wxString> written;
    std::vector<wxString> documentNames;

    for( const SCH_SHEET_PATH* path : paths )
    {
        const SCH_SCREEN*    screen = path->LastScreen();
        const wxString&      name = fileOfScreen.at( screen );
        std::vector<uint8_t> bytes = Serialize( *screen, *path, aSchematic, fileOfScreen, isFlat, aOmissions );

        wxFileName target( root );
        target.SetFullName( name );

        FILE* output = wxFopen( target.GetFullPath(), wxS( "wb" ) );

        if( !output )
            THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), target.GetFullPath() ) );

        size_t count = fwrite( bytes.data(), 1, bytes.size(), output );

        if( fclose( output ) != 0 || count != bytes.size() )
            THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), target.GetFullPath() ) );

        written.push_back( target.GetFullPath() );
        documentNames.push_back( name );
    }

    wxFileName project( root );
    project.SetExt( wxS( "PrjPcb" ) );

    std::string text = ProjectText( documentNames );
    FILE*       output = wxFopen( project.GetFullPath(), wxS( "wb" ) );

    if( !output )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), project.GetFullPath() ) );

    size_t count = fwrite( text.data(), 1, text.size(), output );

    if( fclose( output ) != 0 || count != text.size() )
        THROW_IO_ERROR( wxString::Format( wxS( "Cannot write %s" ), project.GetFullPath() ) );

    written.push_back( project.GetFullPath() );
    return written;
}
