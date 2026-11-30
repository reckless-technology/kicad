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

/**
 * @file test_altium_schdoc_writer.cpp
 *
 * Schematics read with SCH_IO_ALTIUM, written as schematic documents with ALTIUM_SCHDOC_WRITER, and read back, sheet
 * by sheet and net by net.
 *
 * Nothing here opens the files in Altium Designer: that the importer reads back what the writer wrote shows the
 * writer and the reader agree, not that Altium agrees with either.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <eeschema/sch_io/altium/altium_schdoc_writer.h>
#include <eeschema/sch_io/altium/sch_io_altium.h>

#include <connection_graph.h>
#include <lib_id.h>
#include <lib_symbol.h>
#include <project.h>
#include <reporter.h>
#include <sch_bus_entry.h>
#include <sch_field.h>
#include <sch_junction.h>
#include <sch_label.h>
#include <sch_line.h>
#include <sch_no_connect.h>
#include <sch_pin.h>
#include <sch_screen.h>
#include <sch_shape.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <sch_sheet_pin.h>
#include <sch_symbol.h>
#include <sch_text.h>
#include <sch_textbox.h>
#include <schematic.h>
#include <settings/settings_manager.h>
#include <title_block.h>

#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/fileconf.h>
#include <wx/filename.h>

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <sstream>


namespace
{

/// What a comparison of two schematics found, by kind, so a run over many files reports counts and never names
struct SCH_COMPARISON
{
    int                        m_files = 0;
    int                        m_sheets = 0;
    int                        m_components = 0;
    int                        m_wires = 0;
    int                        m_labels = 0;
    int                        m_pinsOnNets = 0;
    int                        m_netsCompared = 0;
    int                        m_netlistsEqual = 0;
    int                        m_netlistsDiffer = 0;
    std::map<std::string, int> m_differences;

    void Differ( const std::string& aKind, int aCount = 1 ) { m_differences[aKind] += aCount; }

    int DifferenceCount() const
    {
        int total = 0;

        for( const auto& [kind, count] : m_differences )
            total += count;

        return total;
    }

    void Add( const SCH_COMPARISON& aOther )
    {
        m_files += aOther.m_files;
        m_sheets += aOther.m_sheets;
        m_components += aOther.m_components;
        m_wires += aOther.m_wires;
        m_labels += aOther.m_labels;
        m_pinsOnNets += aOther.m_pinsOnNets;
        m_netsCompared += aOther.m_netsCompared;
        m_netlistsEqual += aOther.m_netlistsEqual;
        m_netlistsDiffer += aOther.m_netlistsDiffer;

        for( const auto& [kind, count] : aOther.m_differences )
            m_differences[kind] += count;
    }
};


/// A position to the micrometre: the importer reads Altium's units rounded to ten of its own
std::string pointText( const VECTOR2I& aPoint )
{
    auto rounded = []( int aValue )
    {
        return static_cast<int>( std::lround( aValue / 10.0 ) ) * 10;
    };

    return std::to_string( rounded( aPoint.x ) ) + "," + std::to_string( rounded( aPoint.y ) );
}


std::string textPointText( const VECTOR2I& aPoint )
{
    return pointText( aPoint );
}


std::string transformText( const TRANSFORM& aTransform )
{
    return std::to_string( aTransform.x1 ) + "," + std::to_string( aTransform.y1 ) + ","
           + std::to_string( aTransform.x2 ) + "," + std::to_string( aTransform.y2 );
}


std::string utf8( const wxString& aText )
{
    return std::string( aText.utf8_str() );
}


/// Facts about every sheet of a schematic, one text per fact, grouped by category so a difference has a kind
struct SNAPSHOT
{
    /// category -> key -> value; a category's keys with differing values are differences of that kind
    std::map<std::string, std::map<std::string, std::string>> m_facts;

    /// category -> the items of the category, as text, each counted
    std::map<std::string, std::multiset<std::string>> m_items;

    std::map<std::string, std::string> m_pinNets;
    int                                m_components = 0;
    int                                m_sheets = 0;
    int                                m_wires = 0;
    int                                m_labels = 0;
};


std::string stripLeadingSlash( const wxString& aNet )
{
    wxString net = aNet;

    if( net.StartsWith( wxS( "/" ) ) )
        net = net.Mid( 1 );

    return utf8( net );
}


/// A name of a sheet that does not depend on how the sheet's file came to be called
std::string sheetKeyOf( const SCH_SHEET_PATH& aPath )
{
    std::string key;

    for( size_t i = 1; i < aPath.size(); i++ )
        key += "/" + utf8( aPath.at( i )->GetName() );

    return key;
}


SNAPSHOT takeSnapshot( SCHEMATIC& aSchematic )
{
    SNAPSHOT snapshot;

    SCH_SHEET_LIST hierarchy = aSchematic.BuildSheetListSortedByPageNumbers();

    CONNECTION_GRAPH graph;
    graph.SetSchematic( &aSchematic );
    graph.Recalculate( hierarchy, true );

    std::set<const SCH_SCREEN*> seenScreens;

    for( const SCH_SHEET_PATH& path : hierarchy )
    {
        SCH_SCREEN* screen = path.LastScreen();
        std::string sheet = sheetKeyOf( path );

        snapshot.m_sheets++;

        const PAGE_INFO& page = screen->GetPageSettings();
        snapshot.m_facts["page.size"][sheet] =
                std::to_string( page.GetWidthMils() ) + "x" + std::to_string( page.GetHeightMils() );

        const TITLE_BLOCK& titleBlock = screen->GetTitleBlock();
        snapshot.m_facts["titleBlock.title"][sheet] = utf8( titleBlock.GetTitle() );
        snapshot.m_facts["titleBlock.revision"][sheet] = utf8( titleBlock.GetRevision() );
        snapshot.m_facts["titleBlock.date"][sheet] = utf8( titleBlock.GetDate() );
        snapshot.m_facts["titleBlock.company"][sheet] = utf8( titleBlock.GetCompany() );
        // An unnumbered sheet is "#" to the importer
        snapshot.m_facts["sheet.pageNumber"][sheet] =
                path.GetPageNumber() == wxS( "#" ) ? "" : utf8( path.GetPageNumber() );

        // A screen shared by several sheets is described once
        if( !seenScreens.insert( screen ).second )
            continue;

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SYMBOL_T ) )
        {
            SCH_SYMBOL* symbol = static_cast<SCH_SYMBOL*>( item );

            if( symbol->IsPower() )
            {
                snapshot.m_items["power"].insert( sheet + "|" + utf8( symbol->GetField( FIELD_T::VALUE )->GetText() )
                                                  + "|" + pointText( symbol->GetPosition() ) + "|"
                                                  + transformText( symbol->GetTransform() ) );
                continue;
            }

            snapshot.m_components++;

            std::string key = sheet + "|" + utf8( symbol->GetRef( &path, false ) ) + "|"
                              + std::to_string( symbol->GetUnit() ) + "|" + pointText( symbol->GetPosition() );

            snapshot.m_facts["component.libId"][key] = utf8( symbol->GetLibId().Format() );
            snapshot.m_facts["component.orientation"][key] = transformText( symbol->GetTransform() );
            snapshot.m_facts["component.bodyStyle"][key] = std::to_string( std::max( 1, symbol->GetBodyStyle() ) );

            for( const SCH_FIELD& field : symbol->GetFields() )
            {
                if( field.GetId() == FIELD_T::REFERENCE )
                    continue;

                std::string name = utf8( field.GetName().Upper() );

                // Altium has no datasheet field of its own: it is a parameter like the others
                if( field.GetId() == FIELD_T::DATASHEET )
                    name = "DATASHEET";

                if( field.GetText().IsEmpty() && !field.IsVisible() )
                    continue;

                snapshot.m_facts["component.field.text"][key + "|" + name] = utf8( field.GetText() );
                snapshot.m_facts["component.field.position"][key + "|" + name] = textPointText( field.GetPosition() );
                snapshot.m_facts["component.field.visible"][key + "|" + name] = field.IsVisible() ? "1" : "0";
            }

            const SCH_FIELD* reference = symbol->GetField( FIELD_T::REFERENCE );
            snapshot.m_facts["component.reference.position"][key] = textPointText( reference->GetPosition() );
            snapshot.m_facts["component.reference.visible"][key] = reference->IsVisible() ? "1" : "0";

            std::multiset<std::string> pins;

            for( SCH_PIN* pin : symbol->GetPins( &path ) )
            {
                std::string pinText = utf8( pin->GetNumber() ) + "|" + utf8( pin->GetName() ) + "|"
                                      + std::to_string( static_cast<int>( pin->GetType() ) ) + "|"
                                      + std::to_string( static_cast<int>( pin->GetShape() ) ) + "|"
                                      + pointText( pin->GetPosition() ) + "|" + std::to_string( pin->GetLength() );

                if( !pin->IsVisible() )
                    pinText += "|hidden";

                pins.insert( pinText );

                if( CONNECTION_SUBGRAPH* subgraph = graph.GetSubgraphForItem( pin ) )
                {
                    snapshot.m_pinNets[key + "|" + utf8( pin->GetNumber() )] =
                            stripLeadingSlash( subgraph->GetNetName() );
                }
            }

            std::string pinList;

            for( const std::string& pin : pins )
                pinList += pin + ";";

            snapshot.m_facts["component.pins"][key] = pinList;

            std::multiset<std::string> graphics;

            if( const std::unique_ptr<LIB_SYMBOL>& library = symbol->GetLibSymbolRef() )
            {
                for( const SCH_ITEM& drawn : library->GetDrawItems()[SCH_SHAPE_T] )
                {
                    const SCH_SHAPE& shape = static_cast<const SCH_SHAPE&>( drawn );

                    std::string text = std::to_string( static_cast<int>( shape.GetShape() ) ) + "|"
                                       + std::to_string( shape.GetUnit() ) + "|" + pointText( shape.GetStart() ) + "|"
                                       + pointText( shape.GetEnd() );

                    // An arc that ends where it starts is a whole circle, which the importer reads as a circle
                    if( shape.GetShape() == SHAPE_T::ARC && shape.GetStart() == shape.GetEnd() )
                        text = std::to_string( static_cast<int>( SHAPE_T::CIRCLE ) ) + "|"
                               + std::to_string( shape.GetUnit() );
                    else if( shape.GetShape() == SHAPE_T::CIRCLE )
                        text = std::to_string( static_cast<int>( SHAPE_T::CIRCLE ) ) + "|"
                               + std::to_string( shape.GetUnit() );

                    graphics.insert( text );
                }

                for( const SCH_ITEM& drawn : library->GetDrawItems()[SCH_TEXT_T] )
                {
                    const SCH_TEXT& text = static_cast<const SCH_TEXT&>( drawn );
                    graphics.insert( "text|" + utf8( text.GetText() ) + "|" + textPointText( text.GetPosition() ) );
                }
            }

            std::string graphicList;

            for( const std::string& graphic : graphics )
                graphicList += graphic + ";";

            snapshot.m_facts["component.graphics"][key] = graphicList;
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_LINE_T ) )
        {
            SCH_LINE* line = static_cast<SCH_LINE*>( item );
            VECTOR2I  start = line->GetStartPoint();
            VECTOR2I  end = line->GetEndPoint();

            if( end.x < start.x || ( end.x == start.x && end.y < start.y ) )
                std::swap( start, end );

            std::string kind = line->IsWire() ? "wire" : line->IsBus() ? "bus" : "graphicLine";

            if( line->IsWire() )
                snapshot.m_wires++;

            snapshot.m_items[kind].insert( sheet + "|" + pointText( start ) + "|" + pointText( end ) );
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_JUNCTION_T ) )
            snapshot.m_items["junction"].insert( sheet + "|" + pointText( item->GetPosition() ) );

        for( SCH_ITEM* item : screen->Items().OfType( SCH_NO_CONNECT_T ) )
            snapshot.m_items["noConnect"].insert( sheet + "|" + pointText( item->GetPosition() ) );

        for( SCH_ITEM* item : screen->Items().OfType( SCH_BUS_WIRE_ENTRY_T ) )
        {
            SCH_BUS_WIRE_ENTRY* entry = static_cast<SCH_BUS_WIRE_ENTRY*>( item );
            snapshot.m_items["busEntry"].insert( sheet + "|" + pointText( entry->GetPosition() ) + "|"
                                                 + pointText( entry->GetSize() ) );
        }

        // Altium's port is one record for what KiCad calls a global label and a hierarchical label: what the
        // importer makes of it depends on the sheet's place in the project
        for( KICAD_T type : { SCH_LABEL_T, SCH_GLOBAL_LABEL_T, SCH_HIER_LABEL_T } )
        {
            for( SCH_ITEM* item : screen->Items().OfType( type ) )
            {
                SCH_LABEL_BASE* label = static_cast<SCH_LABEL_BASE*>( item );
                std::string     kind = type == SCH_LABEL_T ? "label.local" : "label.port";

                snapshot.m_labels++;
                // A net label has no shape; the importer leaves it at its default
                std::string shape = type == SCH_LABEL_T ? "" : std::to_string( static_cast<int>( label->GetShape() ) );

                snapshot.m_items[kind].insert(
                        sheet + "|" + utf8( label->GetText() ) + "|" + pointText( label->GetPosition() ) + "|"
                        + std::to_string( static_cast<int>( label->GetSpinStyle() ) ) + "|" + shape );
                snapshot.m_items["label.kind"].insert( sheet + "|" + utf8( label->GetText() ) + "|"
                                                       + pointText( label->GetPosition() ) + "|"
                                                       + std::to_string( static_cast<int>( type ) ) );
            }
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHEET_T ) )
        {
            SCH_SHEET*  subsheet = static_cast<SCH_SHEET*>( item );
            std::string key = sheet + "|" + utf8( subsheet->GetName() );

            snapshot.m_facts["sheetSymbol.position"][key] = pointText( subsheet->GetPosition() );
            snapshot.m_facts["sheetSymbol.size"][key] = pointText( subsheet->GetSize() );
            snapshot.m_facts["sheetSymbol.file"][key] = utf8( wxFileName( subsheet->GetFileName() ).GetName().Lower() );

            std::multiset<std::string> pins;

            for( SCH_SHEET_PIN* pin : subsheet->GetPins() )
            {
                pins.insert( utf8( pin->GetText() ) + "|" + pointText( pin->GetPosition() ) + "|"
                             + std::to_string( static_cast<int>( pin->GetSide() ) ) + "|"
                             + std::to_string( static_cast<int>( pin->GetShape() ) ) );
            }

            std::string pinList;

            for( const std::string& pin : pins )
                pinList += pin + ";";

            snapshot.m_facts["sheetSymbol.pins"][key] = pinList;
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_TEXT_T ) )
        {
            SCH_TEXT* text = static_cast<SCH_TEXT*>( item );
            snapshot.m_items["text"].insert( sheet + "|" + utf8( text->GetText() ) + "|"
                                             + textPointText( text->GetPosition() ) + "|"
                                             + ( text->GetTextAngle().IsVertical() ? "v" : "h" ) );
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_TEXTBOX_T ) )
        {
            SCH_TEXTBOX* box = static_cast<SCH_TEXTBOX*>( item );
            snapshot.m_items["textBox"].insert( sheet + "|" + utf8( box->GetText() ) + "|"
                                                + pointText( box->GetStart() ) + "|" + pointText( box->GetEnd() ) );
        }

        for( SCH_ITEM* item : screen->Items().OfType( SCH_SHAPE_T ) )
        {
            SCH_SHAPE* shape = static_cast<SCH_SHAPE*>( item );
            snapshot.m_items["shape"].insert( sheet + "|" + std::to_string( static_cast<int>( shape->GetShape() ) )
                                              + "|" + pointText( shape->GetStart() ) + "|"
                                              + pointText( shape->GetEnd() ) );
        }
    }

    return snapshot;
}


/// Only these differences are known losses of the writer or the reader, each with its reason
const std::map<std::string, std::string> KNOWN_LOSSES = {
    // Altium's port is one record for both: a global label is written as a port, which the importer makes a global
    // label on a project's top-level sheets and a hierarchical label on a sheet below a sheet symbol
    { "label.kind", "global and hierarchical labels are both Altium ports" },

    // The importer decides which end of a port is its anchor, and which way it reads, by the wire that ends on it; a
    // port with no wire has no side to keep
    { "label.port", "an unconnected port reads back from its other end" },

    // A net label the importer made global (it joins the sheets of a flat project) is written as a port; the importer
    // gives a port on the middle of a wire a junction and splits the wire there, as it would for any port
    { "junction", "a global label on a wire's middle is a port, which the importer puts a junction at" },
    { "wire", "the wire a port's junction splits" },

    // A curve on a sheet is a Bezier record; the importer draws it as line segments, and draws an ellipse of four
    // Beziers the same way
    { "shape", "the importer draws a sheet's Bezier curves as line segments" },
    { "graphicLine", "the line segments of a sheet's Bezier curves" },

    // A project's documents are numbered by their order in the project, which the writer chooses
    { "sheet.pageNumber", "the importer numbers a project's top-level sheets by their place in the project" },
};

/// The test data whose nets are named otherwise, and joined otherwise, once written: its signal harnesses are read as
/// buses with aliases made from the harness's entries, and nothing is written for an alias
const std::set<std::string> NETLISTS_KNOWN_TO_DIFFER = { "3_mpcie.SchDoc" };


/// KICTIUM_SCHDOC_VERBOSE=1 prints every difference in full: for the repository's own files, never for private ones
bool isVerbose()
{
    return std::getenv( "KICTIUM_SCHDOC_VERBOSE" ) != nullptr;
}


void compareSnapshots( const SNAPSHOT& aBefore, const SNAPSHOT& aAfter, SCH_COMPARISON& aResult )
{
    aResult.m_sheets += aBefore.m_sheets;
    aResult.m_components += aBefore.m_components;
    aResult.m_wires += aBefore.m_wires;
    aResult.m_labels += aBefore.m_labels;

    for( const auto& [category, before] : aBefore.m_facts )
    {
        auto afterCategory = aAfter.m_facts.find( category );

        for( const auto& [key, value] : before )
        {
            if( afterCategory == aAfter.m_facts.end() )
            {
                aResult.Differ( category + ".missing" );
                continue;
            }

            auto found = afterCategory->second.find( key );

            if( found == afterCategory->second.end() )
            {
                aResult.Differ( category + ".missing" );

                if( isVerbose() )
                    std::cout << "  " << category << " missing " << key << std::endl;
            }
            else if( found->second != value )
            {
                aResult.Differ( category );

                if( isVerbose() )
                    std::cout << "  " << category << " " << key << "\n    before " << value << "\n    after  "
                              << found->second << std::endl;
            }
        }

        if( afterCategory != aAfter.m_facts.end() )
        {
            for( const auto& [key, value] : afterCategory->second )
            {
                if( !before.count( key ) )
                {
                    aResult.Differ( category + ".extra" );

                    if( isVerbose() )
                        std::cout << "  " << category << " extra " << key << std::endl;
                }
            }
        }
    }

    for( const auto& [category, after] : aAfter.m_facts )
    {
        if( !aBefore.m_facts.count( category ) )
            aResult.Differ( category + ".extra", static_cast<int>( after.size() ) );
    }

    std::set<std::string> categories;

    for( const auto& [category, items] : aBefore.m_items )
        categories.insert( category );

    for( const auto& [category, items] : aAfter.m_items )
        categories.insert( category );

    for( const std::string& category : categories )
    {
        static const std::multiset<std::string> none;

        auto                              beforeIt = aBefore.m_items.find( category );
        auto                              afterIt = aAfter.m_items.find( category );
        const std::multiset<std::string>& before = beforeIt == aBefore.m_items.end() ? none : beforeIt->second;
        const std::multiset<std::string>& after = afterIt == aAfter.m_items.end() ? none : afterIt->second;

        std::multiset<std::string> onlyBefore;
        std::multiset<std::string> onlyAfter;
        std::set_difference( before.begin(), before.end(), after.begin(), after.end(),
                             std::inserter( onlyBefore, onlyBefore.end() ) );
        std::set_difference( after.begin(), after.end(), before.begin(), before.end(),
                             std::inserter( onlyAfter, onlyAfter.end() ) );

        if( isVerbose() )
        {
            for( const std::string& item : onlyBefore )
                std::cout << "  " << category << " lost  " << item << std::endl;

            for( const std::string& item : onlyAfter )
                std::cout << "  " << category << " extra " << item << std::endl;
        }

        if( !onlyBefore.empty() )
            aResult.Differ( category + ".lost", static_cast<int>( onlyBefore.size() ) );

        if( !onlyAfter.empty() )
            aResult.Differ( category + ".extra", static_cast<int>( onlyAfter.size() ) );
    }

    // The netlist: the pins the schematic had, joined as they were joined. The names of nets are compared too, except
    // those the importer makes from a symbol's identity, which a written file cannot keep
    aResult.m_pinsOnNets += static_cast<int>( aBefore.m_pinNets.size() );

    auto isMade = []( const std::string& aNet )
    {
        // "unconnected-(R?-1a2b3c4d-Pad1)", "Net-(C?-1a2b3c4d-Pad2)": made from a symbol with no designator and the
        // symbol's identity, which a written file does not keep
        return ( aNet.rfind( "unconnected-(", 0 ) == 0 || aNet.rfind( "Net-(", 0 ) == 0 )
               && aNet.find( "?-" ) != std::string::npos;
    };

    auto groups = []( const std::map<std::string, std::string>& aPinNets )
    {
        std::map<std::string, std::set<std::string>> byNet;

        for( const auto& [pin, net] : aPinNets )
            byNet[net].insert( pin );

        std::set<std::set<std::string>> partition;

        for( const auto& [net, pins] : byNet )
            partition.insert( pins );

        return partition;
    };

    std::set<std::string> netNames;
    int                   netlistDifferences = 0;

    for( const auto& [pin, net] : aBefore.m_pinNets )
    {
        netNames.insert( net );

        auto found = aAfter.m_pinNets.find( pin );

        if( found == aAfter.m_pinNets.end() )
        {
            aResult.Differ( "netlist.pinMissing" );
            netlistDifferences++;

            if( isVerbose() )
                std::cout << "  pin missing " << pin << " on " << net << std::endl;
        }
        else if( found->second != net && !( isMade( net ) && isMade( found->second ) ) )
        {
            aResult.Differ( "netlist.netName" );

            if( isVerbose() )
                std::cout << "  pin " << pin << " on " << net << " then " << found->second << std::endl;
        }
    }

    for( const auto& [pin, net] : aAfter.m_pinNets )
    {
        if( !aBefore.m_pinNets.count( pin ) )
        {
            aResult.Differ( "netlist.pinExtra" );
            netlistDifferences++;
        }
    }

    if( groups( aBefore.m_pinNets ) != groups( aAfter.m_pinNets ) )
    {
        aResult.Differ( "netlist.joinsDiffer" );
        netlistDifferences++;
    }

    aResult.m_netsCompared += static_cast<int>( netNames.size() );

    if( netlistDifferences == 0 )
        aResult.m_netlistsEqual++;
    else
        aResult.m_netlistsDiffer++;
}


void report( const std::string& aLabel, const SCH_COMPARISON& aResult )
{
    std::ostringstream text;
    text << aLabel << ": " << aResult.m_files << " files, " << aResult.m_sheets << " sheets, " << aResult.m_components
         << " components, " << aResult.m_wires << " wires, " << aResult.m_labels << " labels, " << aResult.m_pinsOnNets
         << " pins on " << aResult.m_netsCompared << " nets; netlists equal " << aResult.m_netlistsEqual << ", differ "
         << aResult.m_netlistsDiffer << "; " << aResult.DifferenceCount() << " differences";

    for( const auto& [kind, count] : aResult.m_differences )
        text << "\n    " << kind << " x" << count;

    std::cout << text.str() << std::endl;
}


/// The synthetic design loses nothing but what the labels' kinds say
void checkNothingLost( const SCH_COMPARISON& aResult )
{
    for( const auto& [kind, count] : aResult.m_differences )
        BOOST_CHECK_MESSAGE( false, "difference " << kind << " x" << count );

    BOOST_CHECK_EQUAL( aResult.m_netlistsDiffer, 0 );
}


struct SCHDOC_FIXTURE
{
    SCHDOC_FIXTURE() :
            m_loadInfoScope( &NULL_REPORTER::GetInstance() )
    {
    }

    /// Altium's project text read for the documents it lists
    static std::vector<wxString> documentsOf( const wxString& aProjectFile )
    {
        wxFileConfig config( wxEmptyString, wxEmptyString, wxEmptyString, aProjectFile,
                             wxCONFIG_USE_NO_ESCAPE_CHARACTERS );

        std::vector<std::pair<long, wxString>> found;
        wxString                               group;
        long                                   index;

        for( bool more = config.GetFirstGroup( group, index ); more; more = config.GetNextGroup( group, index ) )
        {
            long number;

            if( !group.StartsWith( wxS( "Document" ) ) || !group.Mid( 8 ).ToLong( &number ) )
                continue;

            wxFileName path( config.Read( group + wxS( "/DocumentPath" ), wxEmptyString ), wxPATH_WIN );
            path.MakeAbsolute( wxFileName( aProjectFile ).GetPath() );

            if( !path.GetExt().CmpNoCase( wxS( "SchDoc" ) ) )
                found.push_back( { number, path.GetFullPath() } );
        }

        std::sort( found.begin(), found.end() );

        std::vector<wxString> files;

        for( const auto& [number, path] : found )
            files.push_back( path );

        return files;
    }

    /// Read the schematic of one document, or the documents of a project
    std::unique_ptr<SCHEMATIC> load( const wxString& aFile, SETTINGS_MANAGER& aSettings, bool aIsProject )
    {
        aSettings.LoadProject( "" );

        auto schematic = std::make_unique<SCHEMATIC>( nullptr );
        schematic->SetProject( &aSettings.Prj() );
        schematic->Reset();

        SCH_IO_ALTIUM reader;

        if( aIsProject )
        {
            std::map<std::string, UTF8> properties;
            properties["project_file"] = aFile.ToStdString();

            int index = 0;

            for( const wxString& document : documentsOf( aFile ) )
                properties["sch" + std::to_string( index++ )] = document.ToStdString();

            reader.LoadSchematicFile( wxEmptyString, schematic.get(), nullptr, &properties );
        }
        else
        {
            reader.LoadSchematicFile( aFile, schematic.get() );
        }

        return schematic;
    }

    /// Read, write, read back and compare
    SCH_COMPARISON roundTrip( const wxString& aFile, bool aIsProject,
                              const ALTIUM_SCHDOC_WRITER::OPTIONS& aOptions = {},
                              ALTIUM_SCHDOC_WRITER::OMISSIONS*     aOmissions = nullptr )
    {
        SCH_COMPARISON result;
        result.m_files = 1;

        SETTINGS_MANAGER           firstSettings;
        std::unique_ptr<SCHEMATIC> first = load( aFile, firstSettings, aIsProject );
        SNAPSHOT                   before = takeSnapshot( *first );

        wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc" ) );
        wxRemoveFile( directory );
        wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

        wxFileName root( directory, wxS( "written.SchDoc" ) );

        // A project's top-level sheets are written one project at a time: each is a root of its own
        std::vector<SCH_SHEET*> roots;

        for( SCH_SHEET* sheet : first->GetTopLevelSheets() )
            roots.push_back( sheet );

        std::vector<wxString> documents;

        for( size_t i = 0; i < roots.size(); i++ )
        {
            // A top-level sheet is named after its document, and its nets after the sheet
            wxFileName target( directory, wxFileName( roots[i]->GetFileName() ).GetName() + wxS( ".SchDoc" ) );

            if( !aIsProject )
                target.SetName( wxS( "top0" ) );

            std::vector<wxString> written =
                    ALTIUM_SCHDOC_WRITER( aOptions )
                            .WriteHierarchy( target.GetFullPath(), roots[i], *first, aOmissions );

            for( const wxString& file : written )
            {
                if( !wxFileName( file ).GetExt().CmpNoCase( wxS( "SchDoc" ) ) )
                    documents.push_back( file );
            }

            // One project file for all roots: the first is kept and the others' documents added to it
            if( i > 0 )
                wxRemoveFile( wxFileName( target.GetFullPath() ).GetPath() + wxFileName::GetPathSeparator()
                              + target.GetName() + wxS( ".PrjPcb" ) );
        }

        wxFileName  project( directory, wxS( "written.PrjPcb" ) );
        std::string text;

        {
            std::vector<wxString> names;

            for( const wxString& document : documents )
                names.push_back( wxFileName( document ).GetFullName() );

            text = ALTIUM_SCHDOC_WRITER::ProjectText( names );
        }

        wxFFile projectFile( project.GetFullPath(), wxS( "wb" ) );
        projectFile.Write( text.data(), text.size() );
        projectFile.Close();

        SETTINGS_MANAGER           secondSettings;
        std::unique_ptr<SCHEMATIC> second =
                load( aIsProject ? project.GetFullPath() : wxFileName( directory, wxS( "top0.SchDoc" ) ).GetFullPath(),
                      secondSettings, aIsProject );
        SNAPSHOT after = takeSnapshot( *second );

        // KICTIUM_SCHDOC_KEEP=<directory> keeps the files written, to look at them
        if( const char* keep = std::getenv( "KICTIUM_SCHDOC_KEEP" ) )
        {
            wxString target = wxString::FromUTF8( keep ) + wxS( "/" ) + wxFileName( directory ).GetName();
            wxFileName::Mkdir( target, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

            wxArrayString written;
            wxDir::GetAllFiles( directory, &written, wxEmptyString, wxDIR_FILES );

            for( const wxString& file : written )
                wxCopyFile( file, target + wxS( "/" ) + wxFileName( file ).GetFullName() );
        }

        wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );

        compareSnapshots( before, after, result );
        return result;
    }

    /// Write a schematic that is already built, read it back and compare the two
    SCH_COMPARISON roundTripBuilt( SCHEMATIC& aSchematic, const wxString& aDirectory,
                                   const ALTIUM_SCHDOC_WRITER::OPTIONS& aOptions = {} )
    {
        SCH_COMPARISON result;
        result.m_files = 1;

        SNAPSHOT before = takeSnapshot( aSchematic );

        wxFileName root( aDirectory, wxS( "synthetic.SchDoc" ) );
        ALTIUM_SCHDOC_WRITER( aOptions )
                .WriteHierarchy( root.GetFullPath(), aSchematic.GetTopLevelSheets()[0], aSchematic );

        // The project the writer made, read as an import reads a project
        wxFileName project( root );
        project.SetExt( wxS( "PrjPcb" ) );

        SETTINGS_MANAGER           settings;
        std::unique_ptr<SCHEMATIC> second = load( project.GetFullPath(), settings, true );
        SNAPSHOT                   after = takeSnapshot( *second );

        compareSnapshots( before, after, result );
        return result;
    }

    LOAD_INFO_REPORTER_SCOPE m_loadInfoScope;
};


/// Builds the synthetic design: one of every element the writer carries, in a hierarchy of three sheets
class SYNTHETIC_DESIGN
{
public:
    static constexpr int GRID = 12700; // 50 mil

    SYNTHETIC_DESIGN( SETTINGS_MANAGER& aSettings, const wxString& aDirectory )
    {
        aSettings.LoadProject( "" );
        m_schematic = std::make_unique<SCHEMATIC>( nullptr );
        m_schematic->SetProject( &aSettings.Prj() );
        m_schematic->Reset();

        m_integratedCircuit = makeIntegratedCircuit();
        m_resistor = makeResistor();
        m_vcc = makePower( wxS( "VCC" ) );
        m_ground = makePower( wxS( "GND" ) );

        SCH_SHEET* root = m_schematic->GetTopLevelSheets()[0];
        root->GetScreen()->SetFileName( aDirectory + wxS( "/root.kicad_sch" ) );
        root->SetFileName( wxS( "root.kicad_sch" ) );

        SCH_SHEET_PATH rootPath;
        rootPath.push_back( root );

        SCH_SHEET* sub = makeSheet( root, wxS( "Sub" ), wxS( "sub.kicad_sch" ), aDirectory, VECTOR2I( 1524000, 838200 ),
                                    VECTOR2I( 254000, 190500 ) );
        SCH_SHEET_PATH subPath = rootPath;
        subPath.push_back( sub );

        SCH_SHEET*     leaf = makeSheet( sub, wxS( "Leaf" ), wxS( "leaf.kicad_sch" ), aDirectory,
                                         VECTOR2I( 1016000, 1016000 ), VECTOR2I( 254000, 127000 ) );
        SCH_SHEET_PATH leafPath = subPath;
        leafPath.push_back( leaf );

        rootPath.SetPageNumber( wxS( "1" ) );
        subPath.SetPageNumber( wxS( "2" ) );
        leafPath.SetPageNumber( wxS( "3" ) );

        fillRoot( root, rootPath, sub );
        fillSub( sub, subPath, leaf );
        fillLeaf( leaf, leafPath );

        m_schematic->RefreshHierarchy();
    }

    SCHEMATIC& Schematic() { return *m_schematic; }

private:
    static SCH_SHAPE* makeShape( SHAPE_T aKind, LIB_SYMBOL* aSymbol, int aUnit )
    {
        SCH_SHAPE* shape = new SCH_SHAPE( aKind, LAYER_DEVICE );
        shape->SetUnit( aUnit );
        shape->SetStroke( STROKE_PARAMS( 2540, LINE_STYLE::SOLID, KIGFX::COLOR4D( 0.5, 0, 0, 1 ) ) );
        aSymbol->AddDrawItem( shape, false );
        return shape;
    }

    static void addPin( LIB_SYMBOL* aSymbol, const wxString& aNumber, const wxString& aName, const VECTOR2I& aPosition,
                        PIN_ORIENTATION aOrientation, ELECTRICAL_PINTYPE aType, int aUnit,
                        GRAPHIC_PINSHAPE aShape = GRAPHIC_PINSHAPE::LINE )
    {
        SCH_PIN* pin = new SCH_PIN( aSymbol );
        pin->SetNumber( aNumber );
        pin->SetName( aName );
        pin->SetPosition( aPosition );
        pin->SetOrientation( aOrientation );
        pin->SetType( aType );
        pin->SetShape( aShape );
        pin->SetLength( 2 * GRID );
        pin->SetUnit( aUnit );
        aSymbol->AddDrawItem( pin, false );
    }

    static std::unique_ptr<LIB_SYMBOL> makeIntegratedCircuit()
    {
        auto symbol = std::make_unique<LIB_SYMBOL>( wxS( "IC" ) );
        symbol->SetUnitCount( 2, true );
        symbol->SetDescription( wxS( "A two unit part" ) );
        symbol->GetReferenceField().SetText( wxS( "U" ) );
        symbol->GetValueField().SetText( wxS( "IC" ) );
        symbol->GetFootprintField().SetText( wxS( "Package:SOIC-8" ) );
        symbol->GetDatasheetField().SetText( wxS( "http://example.invalid/ic.pdf" ) );

        SCH_FIELD* manufacturerPart = new SCH_FIELD( symbol.get(), FIELD_T::USER, wxS( "MPN" ) );
        manufacturerPart->SetText( wxS( "X-1" ) );
        symbol->AddField( manufacturerPart );

        addPin( symbol.get(), wxS( "1" ), wxS( "IN" ), VECTOR2I( -5 * GRID, -GRID ), PIN_ORIENTATION::PIN_RIGHT,
                ELECTRICAL_PINTYPE::PT_INPUT, 1 );
        addPin( symbol.get(), wxS( "2" ), wxS( "~{OUT}" ), VECTOR2I( -5 * GRID, GRID ), PIN_ORIENTATION::PIN_RIGHT,
                ELECTRICAL_PINTYPE::PT_OUTPUT, 1, GRAPHIC_PINSHAPE::INVERTED );
        addPin( symbol.get(), wxS( "3" ), wxS( "IO" ), VECTOR2I( 5 * GRID, -GRID ), PIN_ORIENTATION::PIN_LEFT,
                ELECTRICAL_PINTYPE::PT_BIDI, 1 );
        addPin( symbol.get(), wxS( "4" ), wxS( "PASS" ), VECTOR2I( 5 * GRID, GRID ), PIN_ORIENTATION::PIN_LEFT,
                ELECTRICAL_PINTYPE::PT_PASSIVE, 1 );
        addPin( symbol.get(), wxS( "5" ), wxS( "VDD" ), VECTOR2I( 0, -5 * GRID ), PIN_ORIENTATION::PIN_DOWN,
                ELECTRICAL_PINTYPE::PT_POWER_IN, 2 );
        addPin( symbol.get(), wxS( "6" ), wxS( "VSS" ), VECTOR2I( 0, 5 * GRID ), PIN_ORIENTATION::PIN_UP,
                ELECTRICAL_PINTYPE::PT_POWER_IN, 2 );

        SCH_SHAPE* body = makeShape( SHAPE_T::RECTANGLE, symbol.get(), 1 );
        body->SetPosition( VECTOR2I( -3 * GRID, -3 * GRID ) );
        body->SetEnd( VECTOR2I( 3 * GRID, 3 * GRID ) );

        SCH_SHAPE* body2 = makeShape( SHAPE_T::RECTANGLE, symbol.get(), 2 );
        body2->SetPosition( VECTOR2I( -3 * GRID, -3 * GRID ) );
        body2->SetEnd( VECTOR2I( 3 * GRID, 3 * GRID ) );

        SCH_SHAPE* circle = makeShape( SHAPE_T::CIRCLE, symbol.get(), 1 );
        circle->SetPosition( VECTOR2I( 0, 0 ) );
        circle->SetEnd( VECTOR2I( GRID, 0 ) );

        SCH_SHAPE* arc = makeShape( SHAPE_T::ARC, symbol.get(), 1 );
        arc->SetArcGeometry( VECTOR2I( 2 * GRID, 0 ), VECTOR2I( 0, -2 * GRID ), VECTOR2I( -2 * GRID, 0 ) );

        SCH_SHAPE* polyline = makeShape( SHAPE_T::POLY, symbol.get(), 0 );
        polyline->AddPoint( VECTOR2I( -3 * GRID, 4 * GRID ) );
        polyline->AddPoint( VECTOR2I( 0, 3 * GRID ) );
        polyline->AddPoint( VECTOR2I( 3 * GRID, 4 * GRID ) );

        SCH_TEXT* text = new SCH_TEXT( VECTOR2I( -2 * GRID, 2 * GRID ), wxS( "IC" ), LAYER_DEVICE );
        text->SetUnit( 1 );
        symbol->AddDrawItem( text, false );

        return symbol;
    }

    static std::unique_ptr<LIB_SYMBOL> makeResistor()
    {
        auto symbol = std::make_unique<LIB_SYMBOL>( wxS( "R" ) );
        symbol->GetReferenceField().SetText( wxS( "R" ) );
        symbol->GetValueField().SetText( wxS( "R" ) );

        addPin( symbol.get(), wxS( "1" ), wxS( "~" ), VECTOR2I( 0, -4 * GRID ), PIN_ORIENTATION::PIN_DOWN,
                ELECTRICAL_PINTYPE::PT_PASSIVE, 0 );
        addPin( symbol.get(), wxS( "2" ), wxS( "~" ), VECTOR2I( 0, 4 * GRID ), PIN_ORIENTATION::PIN_UP,
                ELECTRICAL_PINTYPE::PT_PASSIVE, 0 );

        SCH_SHAPE* body = makeShape( SHAPE_T::RECTANGLE, symbol.get(), 0 );
        body->SetPosition( VECTOR2I( -GRID, -2 * GRID ) );
        body->SetEnd( VECTOR2I( GRID, 2 * GRID ) );

        return symbol;
    }

    static std::unique_ptr<LIB_SYMBOL> makePower( const wxString& aName )
    {
        auto symbol = std::make_unique<LIB_SYMBOL>( aName );
        symbol->SetGlobalPower();
        symbol->GetReferenceField().SetText( wxS( "#PWR" ) );
        symbol->GetReferenceField().SetVisible( false );
        symbol->GetValueField().SetText( aName );

        SCH_PIN* pin = new SCH_PIN( symbol.get() );
        pin->SetNumber( wxS( "1" ) );
        pin->SetName( aName );
        pin->SetPosition( VECTOR2I( 0, 0 ) );
        pin->SetOrientation( PIN_ORIENTATION::PIN_UP );
        pin->SetType( ELECTRICAL_PINTYPE::PT_POWER_IN );
        pin->SetLength( 0 );
        pin->SetVisible( false );
        symbol->AddDrawItem( pin, false );

        return symbol;
    }

    SCH_SHEET* makeSheet( SCH_SHEET* aParent, const wxString& aName, const wxString& aFile, const wxString& aDirectory,
                          const VECTOR2I& aPosition, const VECTOR2I& aSize )
    {
        SCH_SHEET*  sheet = new SCH_SHEET( aParent, aPosition, aSize );
        SCH_SCREEN* screen = new SCH_SCREEN( m_schematic.get() );
        sheet->SetScreen( screen );
        sheet->GetField( FIELD_T::SHEET_NAME )->SetText( aName );
        sheet->GetField( FIELD_T::SHEET_FILENAME )->SetText( aFile );
        screen->SetFileName( aDirectory + wxS( "/" ) + aFile );
        aParent->GetScreen()->Append( sheet );
        return sheet;
    }

    SCH_SYMBOL* place( SCH_SCREEN* aScreen, const SCH_SHEET_PATH& aPath, LIB_SYMBOL& aLibrary,
                       const wxString& aReference, int aUnit, const VECTOR2I& aPosition,
                       int aOrientation = SYM_ORIENT_0 )
    {
        LIB_ID      libId( wxS( "synthetic" ), aLibrary.GetName() );
        SCH_SYMBOL* symbol = new SCH_SYMBOL( aLibrary, libId, &aPath, aUnit );
        symbol->SetPosition( aPosition );
        symbol->SetOrientation( aOrientation );
        symbol->SetRef( &aPath, aReference );
        symbol->SetUnit( aUnit );
        aScreen->Append( symbol );
        return symbol;
    }

    static VECTOR2I pinAt( SCH_SYMBOL* aSymbol, const SCH_SHEET_PATH& aPath, const wxString& aNumber )
    {
        for( SCH_PIN* pin : aSymbol->GetPins( &aPath ) )
        {
            if( pin->GetNumber() == aNumber )
                return pin->GetPosition();
        }

        BOOST_FAIL( "no pin " << aNumber );
        return {};
    }

    static void wire( SCH_SCREEN* aScreen, const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        SCH_LINE* line = new SCH_LINE( aStart, LAYER_WIRE );
        line->SetEndPoint( aEnd );
        aScreen->Append( line );
    }

    static void label( SCH_SCREEN* aScreen, SCH_LABEL_BASE* aLabel, SPIN_STYLE aSpin, LABEL_FLAG_SHAPE aShape )
    {
        aLabel->SetSpinStyle( aSpin );
        aLabel->SetShape( aShape );
        aScreen->Append( aLabel );
    }

    void fillRoot( SCH_SHEET* aRoot, const SCH_SHEET_PATH& aPath, SCH_SHEET* aSub )
    {
        SCH_SCREEN* screen = aRoot->GetScreen();

        TITLE_BLOCK titleBlock;
        titleBlock.SetTitle( wxS( "Synthetic" ) );
        titleBlock.SetRevision( wxS( "B" ) );
        titleBlock.SetCompany( wxS( "Example Co" ) );
        titleBlock.SetDate( wxS( "2026-11-30" ) );
        screen->SetTitleBlock( titleBlock );

        SCH_SYMBOL* ic1 = place( screen, aPath, *m_integratedCircuit, wxS( "U1" ), 1, VECTOR2I( 1016000, 889000 ) );
        SCH_SYMBOL* ic2 = place( screen, aPath, *m_integratedCircuit, wxS( "U1" ), 2, VECTOR2I( 1016000, 1397000 ) );
        SCH_SYMBOL* r1 = place( screen, aPath, *m_resistor, wxS( "R1" ), 1, VECTOR2I( 508000, 889000 ), SYM_ORIENT_90 );
        SCH_SYMBOL* r2 = place( screen, aPath, *m_resistor, wxS( "R2" ), 1, VECTOR2I( 381000, 1397000 ),
                                SYM_ORIENT_270 + SYM_MIRROR_Y );
        SCH_SYMBOL* r3 = place( screen, aPath, *m_resistor, wxS( "R3" ), 1, VECTOR2I( 1905000, 508000 ) );

        ic1->GetField( FIELD_T::VALUE )->SetText( wxS( "IC-A" ) );

        VECTOR2I u1In = pinAt( ic1, aPath, wxS( "1" ) );
        VECTOR2I u1Out = pinAt( ic1, aPath, wxS( "2" ) );
        VECTOR2I u1Io = pinAt( ic1, aPath, wxS( "3" ) );
        VECTOR2I u1Pass = pinAt( ic1, aPath, wxS( "4" ) );
        VECTOR2I u1Vdd = pinAt( ic2, aPath, wxS( "5" ) );
        VECTOR2I u1Vss = pinAt( ic2, aPath, wxS( "6" ) );

        // R1 across the input, with a junction where a stub leaves the run, and a local label
        VECTOR2I r1Left = pinAt( r1, aPath, wxS( "1" ) );
        VECTOR2I r1Right = pinAt( r1, aPath, wxS( "2" ) );
        wire( screen, r1Right, VECTOR2I( u1In.x, r1Right.y ) );
        wire( screen, VECTOR2I( u1In.x, r1Right.y ), u1In );
        wire( screen, VECTOR2I( r1Right.x + 4 * GRID, r1Right.y ),
              VECTOR2I( r1Right.x + 4 * GRID, r1Right.y - 4 * GRID ) );
        screen->Append( new SCH_JUNCTION( VECTOR2I( r1Right.x + 4 * GRID, r1Right.y ) ) );
        label( screen, new SCH_LABEL( VECTOR2I( r1Right.x + 4 * GRID, r1Right.y - 4 * GRID ), wxS( "SIG" ) ),
               SPIN_STYLE::UP, LABEL_FLAG_SHAPE::L_UNSPECIFIED );
        label( screen, new SCH_LABEL( r1Left, wxS( "SIG" ) ), SPIN_STYLE::LEFT, LABEL_FLAG_SHAPE::L_UNSPECIFIED );

        // The inverted output leaves through a global label, as does R3
        wire( screen, u1Out, VECTOR2I( u1Out.x - 2 * GRID, u1Out.y ) );
        label( screen, new SCH_GLOBALLABEL( VECTOR2I( u1Out.x - 2 * GRID, u1Out.y ), wxS( "GLOBAL1" ) ),
               SPIN_STYLE::LEFT, LABEL_FLAG_SHAPE::L_OUTPUT );
        VECTOR2I r3Top = pinAt( r3, aPath, wxS( "1" ) );
        label( screen, new SCH_GLOBALLABEL( r3Top, wxS( "GLOBAL1" ) ), SPIN_STYLE::RIGHT, LABEL_FLAG_SHAPE::L_INPUT );

        // The bidirectional pin goes to the sub sheet; a no-connect marks the passive one
        wire( screen, u1Io, VECTOR2I( 1524000, u1Io.y ) );
        screen->Append( new SCH_NO_CONNECT( u1Pass ) );

        // Supplies: VCC on the second unit's top pin, ground on its bottom
        wire( screen, u1Vdd, VECTOR2I( u1Vdd.x, u1Vdd.y - 2 * GRID ) );
        place( screen, aPath, *m_vcc, wxS( "#PWR01" ), 1, VECTOR2I( u1Vdd.x, u1Vdd.y - 2 * GRID ) );
        wire( screen, u1Vss, VECTOR2I( u1Vss.x, u1Vss.y + 2 * GRID ) );
        place( screen, aPath, *m_ground, wxS( "#PWR02" ), 1, VECTOR2I( u1Vss.x, u1Vss.y + 2 * GRID ), SYM_ORIENT_180 );

        // R2 on a bus member
        VECTOR2I  r2Top = pinAt( r2, aPath, wxS( "1" ) );
        SCH_LINE* bus = new SCH_LINE( VECTOR2I( 127000, 1143000 ), LAYER_BUS );
        bus->SetEndPoint( VECTOR2I( 635000, 1143000 ) );
        screen->Append( bus );
        label( screen, new SCH_LABEL( VECTOR2I( 127000, 1143000 ), wxS( "D[0..1]" ) ), SPIN_STYLE::UP,
               LABEL_FLAG_SHAPE::L_UNSPECIFIED );
        SCH_BUS_WIRE_ENTRY* entry = new SCH_BUS_WIRE_ENTRY( VECTOR2I( 254000, 1143000 ) );
        entry->SetSize( VECTOR2I( 2 * GRID, 2 * GRID ) );
        screen->Append( entry );
        wire( screen, VECTOR2I( 254000 + 2 * GRID, 1143000 + 2 * GRID ), VECTOR2I( r2Top.x, 1143000 + 2 * GRID ) );
        wire( screen, VECTOR2I( r2Top.x, 1143000 + 2 * GRID ), r2Top );
        label( screen, new SCH_LABEL( VECTOR2I( 254000 + 2 * GRID, 1143000 + 2 * GRID ), wxS( "D0" ) ),
               SPIN_STYLE::RIGHT, LABEL_FLAG_SHAPE::L_UNSPECIFIED );

        // Annotations
        SCH_TEXT* note = new SCH_TEXT( VECTOR2I( 127000, 254000 ), wxS( "A note" ) );
        screen->Append( note );

        SCH_TEXTBOX* box = new SCH_TEXTBOX( SCH_LAYER_ID::LAYER_NOTES );
        box->SetStart( VECTOR2I( 127000, 381000 ) );
        box->SetEnd( VECTOR2I( 635000, 508000 ) );
        box->SetText( wxS( "A text box\nof two lines" ) );
        screen->Append( box );

        SCH_SHAPE* frame = new SCH_SHAPE( SHAPE_T::RECTANGLE, LAYER_NOTES );
        frame->SetPosition( VECTOR2I( 2286000, 254000 ) );
        frame->SetEnd( VECTOR2I( 2667000, 635000 ) );
        screen->Append( frame );

        SCH_SHAPE* circle = new SCH_SHAPE( SHAPE_T::CIRCLE, LAYER_NOTES );
        circle->SetPosition( VECTOR2I( 2540000, 889000 ) );
        circle->SetEnd( VECTOR2I( 2540000 + 127000, 889000 ) );
        screen->Append( circle );

        SCH_LINE* graphicLine = new SCH_LINE( VECTOR2I( 2286000, 1016000 ), LAYER_NOTES );
        graphicLine->SetEndPoint( VECTOR2I( 2667000, 1143000 ) );
        screen->Append( graphicLine );

        // The sub sheet: IN comes from U1's bidirectional pin, OUT leaves to a label
        SCH_SHEET_PIN* in = new SCH_SHEET_PIN( aSub, VECTOR2I( 1524000, u1Io.y ), wxS( "IN" ) );
        in->SetSide( SHEET_SIDE::LEFT );
        in->SetShape( LABEL_FLAG_SHAPE::L_INPUT );
        aSub->AddPin( in );

        VECTOR2I       outPosition( 1524000 + 254000, u1Io.y - 12700 * 2 );
        SCH_SHEET_PIN* out = new SCH_SHEET_PIN( aSub, outPosition, wxS( "OUT" ) );
        out->SetSide( SHEET_SIDE::RIGHT );
        out->SetShape( LABEL_FLAG_SHAPE::L_OUTPUT );
        aSub->AddPin( out );

        wire( screen, outPosition, VECTOR2I( outPosition.x + 4 * GRID, outPosition.y ) );
        label( screen, new SCH_LABEL( VECTOR2I( outPosition.x + 4 * GRID, outPosition.y ), wxS( "FROM_SUB" ) ),
               SPIN_STYLE::RIGHT, LABEL_FLAG_SHAPE::L_UNSPECIFIED );
    }

    void fillSub( SCH_SHEET* aSub, const SCH_SHEET_PATH& aPath, SCH_SHEET* aLeaf )
    {
        SCH_SCREEN* screen = aSub->GetScreen();

        SCH_SYMBOL* r4 = place( screen, aPath, *m_resistor, wxS( "R4" ), 1, VECTOR2I( 508000, 508000 ) );
        VECTOR2I    top = pinAt( r4, aPath, wxS( "1" ) );
        VECTOR2I    bottom = pinAt( r4, aPath, wxS( "2" ) );

        label( screen, new SCH_HIERLABEL( VECTOR2I( top.x, top.y - 2 * GRID ), wxS( "IN" ) ), SPIN_STYLE::UP,
               LABEL_FLAG_SHAPE::L_INPUT );
        wire( screen, VECTOR2I( top.x, top.y - 2 * GRID ), top );
        label( screen, new SCH_HIERLABEL( VECTOR2I( bottom.x, bottom.y + 2 * GRID ), wxS( "OUT" ) ), SPIN_STYLE::BOTTOM,
               LABEL_FLAG_SHAPE::L_OUTPUT );
        wire( screen, bottom, VECTOR2I( bottom.x, bottom.y + 2 * GRID ) );

        // The leaf's pin X is the sub sheet's IN
        SCH_SHEET_PIN* pin = new SCH_SHEET_PIN( aLeaf, VECTOR2I( 1016000, 1016000 + 63500 ), wxS( "X" ) );
        pin->SetSide( SHEET_SIDE::LEFT );
        pin->SetShape( LABEL_FLAG_SHAPE::L_BIDI );
        aLeaf->AddPin( pin );

        VECTOR2I inLabel( top.x, top.y - 2 * GRID );
        wire( screen, inLabel, VECTOR2I( 203200, inLabel.y ) );
        wire( screen, VECTOR2I( 203200, inLabel.y ), VECTOR2I( 203200, pin->GetPosition().y ) );
        wire( screen, VECTOR2I( 203200, pin->GetPosition().y ), pin->GetPosition() );
        screen->Append( new SCH_JUNCTION( inLabel ) );
    }

    void fillLeaf( SCH_SHEET* aLeaf, const SCH_SHEET_PATH& aPath )
    {
        SCH_SCREEN* screen = aLeaf->GetScreen();

        SCH_SYMBOL* r5 = place( screen, aPath, *m_resistor, wxS( "R5" ), 1, VECTOR2I( 508000, 508000 ) );
        VECTOR2I    top = pinAt( r5, aPath, wxS( "1" ) );

        wire( screen, VECTOR2I( top.x, top.y - 2 * GRID ), top );
        label( screen, new SCH_HIERLABEL( VECTOR2I( top.x, top.y - 2 * GRID ), wxS( "X" ) ), SPIN_STYLE::UP,
               LABEL_FLAG_SHAPE::L_BIDI );
    }

    std::unique_ptr<SCHEMATIC>  m_schematic;
    std::unique_ptr<LIB_SYMBOL> m_integratedCircuit;
    std::unique_ptr<LIB_SYMBOL> m_resistor;
    std::unique_ptr<LIB_SYMBOL> m_vcc;
    std::unique_ptr<LIB_SYMBOL> m_ground;
};


/// Every project in \a aDirectory read together, then each document no project lists on its own; prints the totals
SCH_COMPARISON roundTripDirectory( SCHDOC_FIXTURE& aFixture, const wxString& aDirectory, const std::string& aLabel )
{
    wxArrayString projects;
    wxDir::GetAllFiles( aDirectory, &projects, wxS( "*.PrjPcb" ), wxDIR_FILES | wxDIR_DIRS );
    projects.Sort();

    wxArrayString documents;
    wxDir::GetAllFiles( aDirectory, &documents, wxS( "*.SchDoc" ), wxDIR_FILES | wxDIR_DIRS );
    documents.Sort();

    std::set<wxString> listed;

    SCH_COMPARISON                  total;
    int                             projectsRead = 0;
    int                             loneDocuments = 0;
    int                             unreadable = 0;
    int                             unwritable = 0;
    std::string                     countsByProject;
    ALTIUM_SCHDOC_WRITER::OMISSIONS omissions;

    for( const wxString& project : projects )
    {
        for( const wxString& document : SCHDOC_FIXTURE::documentsOf( project ) )
            listed.insert( wxFileName( document ).GetFullPath().Lower() );

        try
        {
            SCH_COMPARISON result = aFixture.roundTrip( project, true, {}, &omissions );
            projectsRead++;
            total.Add( result );
            countsByProject += std::to_string( projectsRead ) + ":" + std::to_string( result.DifferenceCount() ) + " ";
        }
        catch( const IO_ERROR& )
        {
            unreadable++;
        }
        catch( const std::exception& )
        {
            unwritable++;
        }
    }

    for( const wxString& document : documents )
    {
        if( listed.count( wxFileName( document ).GetFullPath().Lower() ) )
            continue;

        try
        {
            total.Add( aFixture.roundTrip( document, false, {}, &omissions ) );
            loneDocuments++;
        }
        catch( const IO_ERROR& )
        {
            unreadable++;
        }
        catch( const std::exception& )
        {
            unwritable++;
        }
    }

    std::cout << aLabel << ": " << projects.size() << " projects, " << projectsRead << " round-tripped, "
              << loneDocuments << " lone documents, " << unreadable << " not read, " << unwritable << " not written"
              << std::endl;
    std::cout << "differences per project: " << countsByProject << std::endl;
    report( aLabel + " total", total );

    for( const auto& [kind, count] : omissions )
        std::cout << "    omitted " << kind << " x" << count << std::endl;

    BOOST_CHECK_EQUAL( unwritable, 0 );
    BOOST_CHECK_EQUAL( unreadable, 0 );
    return total;
}

} // namespace


BOOST_FIXTURE_TEST_SUITE( AltiumSchDocWriter, SCHDOC_FIXTURE )


BOOST_AUTO_TEST_CASE( ProjectTextListsTheDocuments )
{
    std::string text = ALTIUM_SCHDOC_WRITER::ProjectText( { wxS( "a.SchDoc" ), wxS( "b.SchDoc" ) } );

    BOOST_CHECK( text.find( "[Document1]\r\nDocumentPath=a.SchDoc" ) != std::string::npos );
    BOOST_CHECK( text.find( "[Document2]\r\nDocumentPath=b.SchDoc" ) != std::string::npos );
    BOOST_CHECK( text.find( "[Design]" ) == 0 );
}


BOOST_AUTO_TEST_CASE( SyntheticSheetsWithEveryElementKind )
{
    wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc_syn" ) );
    wxRemoveFile( directory );
    wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

    SETTINGS_MANAGER settings;
    SYNTHETIC_DESIGN design( settings, directory );

    SCH_COMPARISON result = roundTripBuilt( design.Schematic(), directory );
    report( "synthetic design", result );

    // The files the writer made: one document per sheet and a project
    BOOST_CHECK( wxFileExists( directory + wxS( "/synthetic.SchDoc" ) ) );
    BOOST_CHECK( wxFileExists( directory + wxS( "/synthetic.PrjPcb" ) ) );
    BOOST_CHECK( wxFileExists( directory + wxS( "/sub.SchDoc" ) ) );
    BOOST_CHECK( wxFileExists( directory + wxS( "/leaf.SchDoc" ) ) );

    std::vector<wxString> listed = documentsOf( directory + wxS( "/synthetic.PrjPcb" ) );
    BOOST_CHECK_EQUAL( listed.size(), 3u );

    BOOST_CHECK_GT( result.m_components, 5 );
    BOOST_CHECK_GT( result.m_netsCompared, 4 );
    BOOST_CHECK_EQUAL( result.m_sheets, 3 );
    checkNothingLost( result );

    wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );
}


BOOST_AUTO_TEST_CASE( SyntheticSheetsWithANamedFont )
{
    // With a face named for the document's fonts the importer places text by the face's metrics, and the writer has
    // to undo them
    wxString directory = wxFileName::CreateTempFileName( wxS( "kictium_schdoc_font" ) );
    wxRemoveFile( directory );
    wxFileName::Mkdir( directory, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

    SETTINGS_MANAGER settings;
    SYNTHETIC_DESIGN design( settings, directory );

    ALTIUM_SCHDOC_WRITER::OPTIONS options;
    options.m_fontFace = wxS( "Times New Roman" );

    SCH_COMPARISON result = roundTripBuilt( design.Schematic(), directory, options );
    report( "synthetic design, font face named", result );

    checkNothingLost( result );
    wxFileName::Rmdir( directory, wxPATH_RMDIR_RECURSIVE );
}


/**
 * Every .SchDoc the repository's test data holds: read, written, read back and compared. Sheets that lead to others
 * are read with the sheets they name.
 */
BOOST_AUTO_TEST_CASE( EverySchDocInTheTestData )
{
    wxArrayString files;
    wxDir::GetAllFiles( wxString::FromUTF8( KI_TEST::GetTestDataRootDir() ), &files, wxS( "*.SchDoc" ),
                        wxDIR_FILES | wxDIR_DIRS );
    files.Sort();

    SCH_COMPARISON                  total;
    int                             unreadable = 0;
    ALTIUM_SCHDOC_WRITER::OMISSIONS omissions;
    std::set<std::string>           differingNetlists;

    for( const wxString& file : files )
    {
        try
        {
            if( isVerbose() )
                std::cout << "FILE " << file.AfterLast( '/' ) << std::endl;

            SCH_COMPARISON result = roundTrip( file, false, {}, &omissions );

            if( result.m_netlistsDiffer )
                differingNetlists.insert( utf8( file.AfterLast( '/' ) ) );

            total.Add( result );
        }
        catch( const IO_ERROR& error )
        {
            unreadable++;
            std::cout << "not read: " << file.AfterLast( '/' ) << ": " << error.What() << std::endl;
        }
    }

    report( "test data SchDocs", total );

    for( const auto& [kind, count] : omissions )
        std::cout << "    omitted " << kind << " x" << count << std::endl;

    BOOST_CHECK_GT( total.m_files, 20 );
    BOOST_CHECK_EQUAL( unreadable, 0 );

    for( const std::string& name : differingNetlists )
        BOOST_CHECK_MESSAGE( NETLISTS_KNOWN_TO_DIFFER.count( name ), "netlist differs in " << name );

    for( const auto& [kind, count] : total.m_differences )
    {
        bool isNetlist = kind.rfind( "netlist.", 0 ) == 0;
        BOOST_CHECK_MESSAGE( isNetlist || KNOWN_LOSSES.count( kind )
                                     || KNOWN_LOSSES.count( kind.substr( 0, kind.rfind( '.' ) ) ),
                             "difference " << kind << " x" << count );
    }
}


/**
 * The projects (.PrjPcb) the repository's test data holds: a project's documents are read together, as an import reads
 * them, and the documents no project lists are read on their own.
 */
BOOST_AUTO_TEST_CASE( ProjectsInTheTestData )
{
    SCH_COMPARISON result =
            roundTripDirectory( *this, wxString::FromUTF8( KI_TEST::GetTestDataRootDir() ), "test data" );

    BOOST_CHECK_GE( result.m_files, 3 );

    for( const auto& [kind, count] : result.m_differences )
    {
        bool isNetlist = kind.rfind( "netlist.", 0 ) == 0;
        BOOST_CHECK_MESSAGE( isNetlist || KNOWN_LOSSES.count( kind )
                                     || KNOWN_LOSSES.count( kind.substr( 0, kind.rfind( '.' ) ) ),
                             "difference " << kind << " x" << count );
    }
}


/**
 * The same over every project in the directory named by KICTIUM_SCHDOC_ROUNDTRIP_DIR, for schematics that are not in
 * the repository. Prints totals and the differences by kind, and no names.
 */
BOOST_AUTO_TEST_CASE( ProjectsInADirectory )
{
    const char* directory = std::getenv( "KICTIUM_SCHDOC_ROUNDTRIP_DIR" );

    if( !directory )
        return;

    roundTripDirectory( *this, wxString::FromUTF8( directory ), "private run" );
}


BOOST_AUTO_TEST_SUITE_END()
