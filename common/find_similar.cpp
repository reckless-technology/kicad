/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, you may find one here:
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.html
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#include <find_similar.h>

#include <algorithm>

#include <eda_draw_frame.h>
#include <eda_item.h>
#include <i18n_utility.h>
#include <properties/pg_properties.h>
#include <properties/property.h>
#include <properties/property_mgr.h>

#include <set>
#include <wx/intl.h>


namespace
{
const wxString kindPropertyName = wxS( "Type" );


/// A property is a row when the Properties panel would show it, or when it is the kind.
bool isListed( const PROPERTY_BASE* aProperty )
{
    if( aProperty->IgnoreValue() )
        return false;

    if( aProperty->Name() == kindPropertyName )
        return true;

    return !aProperty->IsHiddenFromPropertiesManager() && !aProperty->IsHiddenFromDesignEditors();
}


bool isAvailable( EDA_ITEM* aItem, PROPERTY_BASE* aProperty )
{
    return PROPERTY_MANAGER::Instance().IsAvailableFor( TYPE_HASH( *aItem ), aProperty, aItem );
}
} // namespace


bool FIND_SIMILAR::GetValue( const EDA_ITEM* aItem, PROPERTY_BASE* aProperty, wxVariant& aValue )
{
    const wxAny& any = aItem->Get( aProperty );
    bool         converted = false;

    if( aProperty->HasChoices() )
    {
        // Enums travel as their integers; wxAny has no conversion to a variant for them
        int asInt;
        converted = any.GetAs<int>( &asInt );

        if( converted )
            aValue = wxVariant( asInt );
    }

    if( !converted )
        converted = any.GetAs( &aValue );

    return converted && !aValue.IsNull();
}


FIND_SIMILAR::GROUP FIND_SIMILAR::GroupFor( const PROPERTY_BASE& aProperty )
{
    if( aProperty.Name() == kindPropertyName )
        return GROUP::KIND;

    // The groups KiCad registers that say how an object is drawn or how it is shaped
    static const std::set<wxString> graphicalGroups = {
        _HKI( "Fill Style" ),     _HKI( "Text Properties" ),  _HKI( "Dimension Properties" ),
        _HKI( "Pin Display" ),    _HKI( "Image Properties" ), _HKI( "Barcode Properties" ),
        _HKI( "Pad Primitives" ), _HKI( "Technical Layers" ),
    };

    if( graphicalGroups.count( aProperty.Group() ) )
        return GROUP::GRAPHICAL;

    // The base properties belong to no group.  Where an object is and how big, which way, and whether it is locked are
    // what Altium lists as graphical.
    static const std::set<wxString> graphicalNames = {
        _HKI( "Position X" ), _HKI( "Position Y" ), _HKI( "Start X" ),   _HKI( "Start Y" ),       _HKI( "End X" ),
        _HKI( "End Y" ),      _HKI( "Width" ),      _HKI( "Height" ),    _HKI( "Size" ),          _HKI( "Orientation" ),
        _HKI( "Rotation" ),   _HKI( "Mirrored" ),   _HKI( "Locked" ),    _HKI( "Line Width" ),    _HKI( "Line Style" ),
        _HKI( "Line Color" ), _HKI( "Color" ),      _HKI( "Thickness" ), _HKI( "Corner Radius" ), _HKI( "Scale X" ),
        _HKI( "Scale Y" ),    _HKI( "Text Size" ),  _HKI( "Shape" ),     _HKI( "Filled" ),
    };

    if( graphicalNames.count( aProperty.Name() ) )
        return GROUP::GRAPHICAL;

    return GROUP::OBJECT_SPECIFIC;
}


wxString FIND_SIMILAR::GroupTitle( GROUP aGroup )
{
    switch( aGroup )
    {
    case GROUP::KIND: return _( "Kind" );
    case GROUP::OBJECT_SPECIFIC: return _( "Object Specific" );
    case GROUP::GRAPHICAL: return _( "Graphical" );
    }

    return wxEmptyString;
}


FIND_SIMILAR::FIND_SIMILAR( EDA_ITEM* aTemplate, const VALUE_FORMATTER& aFormatter ) :
        m_template( aTemplate )
{
    wxCHECK( aTemplate, /* void */ );

    PROPERTY_MANAGER& propMgr = PROPERTY_MANAGER::Instance();

    for( PROPERTY_BASE* property : propMgr.GetProperties( aTemplate ) )
    {
        if( !isListed( property ) || !isAvailable( aTemplate, property ) )
            continue;

        ROW row;

        if( !GetValue( aTemplate, property, row.m_templateValue ) )
            continue;

        row.m_property = property;
        row.m_name = property->Name();
        row.m_group = GroupFor( *property );

        if( row.m_group == GROUP::KIND )
        {
            row.m_displayValue = aTemplate->GetFriendlyName();
            row.m_mode = MODE::SAME;
        }
        else if( aFormatter )
        {
            row.m_displayValue = aFormatter( property, row.m_templateValue );
        }
        else
        {
            row.m_displayValue = row.m_templateValue.MakeString();
        }

        m_rows.push_back( std::move( row ) );
    }

    // The property manager hands the properties over in no fixed order, and the dialog is to look the same every time
    std::stable_sort( m_rows.begin(), m_rows.end(),
                      []( const ROW& aLeft, const ROW& aRight )
                      {
                          return aLeft.m_name < aRight.m_name;
                      } );
}


FIND_SIMILAR::ROW* FIND_SIMILAR::FindRow( const wxString& aPropertyName )
{
    for( ROW& row : m_rows )
    {
        if( row.m_name == aPropertyName )
            return &row;
    }

    return nullptr;
}


bool FIND_SIMILAR::HasCriteria() const
{
    for( const ROW& row : m_rows )
    {
        if( row.m_mode != MODE::ANY )
            return true;
    }

    return false;
}


bool FIND_SIMILAR::Matches( const EDA_ITEM* aCandidate ) const
{
    PROPERTY_MANAGER& propMgr = PROPERTY_MANAGER::Instance();
    EDA_ITEM*         candidate = const_cast<EDA_ITEM*>( aCandidate );

    for( const ROW& row : m_rows )
    {
        if( row.m_mode == MODE::ANY )
            continue;

        // An object without the property has no value to be the same as, or different from
        PROPERTY_BASE* property = propMgr.GetProperty( candidate, row.m_name );

        if( !property || !isAvailable( candidate, property ) )
            return false;

        wxVariant value;

        if( !GetValue( candidate, property, value ) )
            return false;

        bool isSame = value == row.m_templateValue;

        if( isSame != ( row.m_mode == MODE::SAME ) )
            return false;
    }

    return true;
}


std::vector<EDA_ITEM*> FIND_SIMILAR::Filter( const std::vector<EDA_ITEM*>& aCandidates ) const
{
    std::vector<EDA_ITEM*> matches;

    for( EDA_ITEM* candidate : aCandidates )
    {
        if( Matches( candidate ) )
            matches.push_back( candidate );
    }

    return matches;
}


FIND_SIMILAR::VALUE_FORMATTER FIND_SIMILAR::FormatterFor( EDA_DRAW_FRAME* aFrame )
{
    return [aFrame]( PROPERTY_BASE* aProperty, const wxVariant& aValue ) -> wxString
    {
        wxVariant     value = aValue;
        wxPGProperty* pgProperty = PGPropertyFactory( aProperty, aFrame );

        if( pgProperty )
        {
            wxString formatted = pgProperty->ValueToString( value );
            delete pgProperty;

            if( !formatted.IsEmpty() )
                return formatted;
        }

        return aValue.MakeString();
    };
}
