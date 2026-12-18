/* === This file is part of Calamares - <https://calamares.io> ===
 *
 *   SPDX-FileCopyrightText: 2019 Adriaan de Groot <groot@kde.org>
 *   SPDX-License-Identifier: GPL-3.0-or-later
 *
 *   Calamares is Free Software: see the License-Identifier above.
 *
 */

#include "PackageModel.h"

#include "Branding.h"
#include "utils/Logger.h"
#include "utils/Variant.h"

#include <QFileInfo>

/** @brief A wrapper for Calamares::getSubMap that excludes the success param
 */
static QVariantMap
getSubMap( const QVariantMap& map, const QString& key )
{
    bool success;

    return Calamares::getSubMap( map, key, success );
}

static QPixmap
loadScreenshot( const QString& path )
{
    if ( QFileInfo::exists( path ) )
    {
        return QPixmap( path );
    }

    const auto* branding = Calamares::Branding::instance();
    if ( !branding )
    {
        return QPixmap();
    }
    return QPixmap( branding->componentDirectory() + QStringLiteral( "/" ) + path );
}

/** @brief Load an item icon like loadScreenshot(), for data() DecorationRole
 *
 * TulsiOS addition: items may name an *icon* (e.g. a desktop-environment
 * logo) that is shown next to the item name in the package list.
 */
static QIcon
loadIcon( const QString& path )
{
    if ( path.isEmpty() )
    {
        return QIcon();
    }
    if ( QFileInfo::exists( path ) )
    {
        return QIcon( path );
    }

    const auto* branding = Calamares::Branding::instance();
    if ( !branding )
    {
        return QIcon();
    }
    return QIcon( branding->componentDirectory() + QStringLiteral( "/" ) + path );
}

PackageItem::PackageItem() {}

PackageItem::PackageItem( const QString& a_id, const QString& a_name, const QString& a_description )
    : id( a_id )
    , name( a_name )
    , description( a_description )
{
}

PackageItem::PackageItem( const QString& a_id,
                          const QString& a_name,
                          const QString& a_description,
                          const QString& screenshotPath )
    : id( a_id )
    , name( a_name )
    , description( a_description )
    , screenshot( screenshotPath )
{
}

PackageItem::PackageItem( const QVariantMap& item_map )
    : id( Calamares::getString( item_map, "id" ) )
    , name( Calamares::Locale::TranslatedString( item_map, "name" ) )
    , description( Calamares::Locale::TranslatedString( item_map, "description" ) )
    , screenshot( loadScreenshot( Calamares::getString( item_map, "screenshot" ) ) )
    , icon( loadIcon( Calamares::getString( item_map, "icon" ) ) )
    , exclusiveGroup( Calamares::getString( item_map, "exclusive-group" ) )
    , notGtkOnly( item_map.value( "not-gtk-only", false ).toBool() )
    , unavailableReasonText( Calamares::Locale::TranslatedString( item_map, "unavailable-reason" ) )
    , packageNames( Calamares::getStringList( item_map, "packages" ) )
    , netinstallData( getSubMap( item_map, "netinstall" ) )
{
    if ( name.isEmpty() && id.isEmpty() )
    {
        name = QObject::tr( "No product" );
    }
    else if ( name.isEmpty() )
    {
        cWarning() << "PackageChooser item" << id << "has an empty name.";
    }
    if ( description.isEmpty() )
    {
        description = QObject::tr( "No description provided." );
    }
}

PackageListModel::PackageListModel( QObject* parent )
    : QAbstractListModel( parent )
{
}

PackageListModel::PackageListModel( PackageList&& items, QObject* parent )
    : QAbstractListModel( parent )
    , m_packages( std::move( items ) )
{
}

PackageListModel::~PackageListModel() {}

void
PackageListModel::addPackage( PackageItem&& p )
{
    // Only add valid packages
    if ( p.isValid() )
    {
        int c = m_packages.count();
        beginInsertRows( QModelIndex(), c, c );
        m_packages.append( p );
        endInsertRows();
    }
}

QStringList
PackageListModel::getInstallPackagesForName( const QString& id ) const
{
    for ( const auto& p : std::as_const( m_packages ) )
    {
        if ( p.id == id )
        {
            return p.packageNames;
        }
    }
    return QStringList();
}

QStringList
PackageListModel::getInstallPackagesForNames( const QStringList& ids ) const
{
    QStringList l;
    for ( const auto& p : std::as_const( m_packages ) )
    {
        if ( ids.contains( p.id ) )
        {
            l.append( p.packageNames );
        }
    }
    return l;
}

QVariantList
PackageListModel::getNetinstallDataForNames( const QStringList& ids ) const
{
    QVariantList l;
    for ( auto& p : m_packages )
    {
        if ( ids.contains( p.id ) )
        {
            if ( !p.netinstallData.isEmpty() )
            {
                QVariantMap newData = p.netinstallData;
                newData[ "source" ] = QStringLiteral( "packageChooser" );
                l.append( newData );
            }
        }
    }
    return l;
}

int
PackageListModel::rowCount( const QModelIndex& index ) const
{
    // For lists, valid indexes have zero children; only the root index has them
    return index.isValid() ? 0 : m_packages.count();
}

QVariant
PackageListModel::data( const QModelIndex& index, int role ) const
{
    if ( !index.isValid() )
    {
        return QVariant();
    }
    int row = index.row();
    if ( row >= m_packages.count() || row < 0 )
    {
        return QVariant();
    }

    if ( role == Qt::DisplayRole /* Also PackageNameRole */ )
    {
        return m_packages[ row ].name.get();
    }
    else if ( role == DescriptionRole )
    {
        return m_packages[ row ].description.get();
    }
    else if ( role == ScreenshotRole )
    {
        return m_packages[ row ].screenshot;
    }
    else if ( role == IdRole )
    {
        return m_packages[ row ].id;
    }
    else if ( role == Qt::DecorationRole || role == IconRole )
    {
        return QVariant::fromValue( m_packages[ row ].icon );
    }
    else if ( role == Qt::CheckStateRole )
    {
        return m_checkable ? QVariant( m_packages[ row ].checked ? Qt::Checked : Qt::Unchecked ) : QVariant();
    }
    else if ( role == Qt::ToolTipRole )
    {
        // TulsiOS addition: why an unavailable item cannot be picked.
        const auto& item = m_packages[ row ];
        if ( !item.isAvailable() )
        {
            if ( !item.cacheAvailable )
            {
                return item.unavailableReasonText.isEmpty() ? item.cacheUnavailableReason
                                                            : item.unavailableReasonText.get();
            }
            return item.gtkUnavailableReason;
        }
        return QVariant();
    }
    else if ( role == Qt::FontRole )
    {
        // TulsiOS addition: struck through while cache-unavailable.
        if ( !m_packages[ row ].cacheAvailable )
        {
            QFont f;
            f.setStrikeOut( true );
            return f;
        }
        return QVariant();
    }

    return QVariant();
}

bool
PackageListModel::setData( const QModelIndex& index, const QVariant& value, int role )
{
    if ( !m_checkable || !index.isValid() || role != Qt::CheckStateRole )
    {
        return false;
    }
    return setChecked( index.row(), value.toInt() == static_cast< int >( Qt::Checked ) );
}

Qt::ItemFlags
PackageListModel::flags( const QModelIndex& index ) const
{
    if ( !index.isValid() )
    {
        return Qt::NoItemFlags;
    }
    Qt::ItemFlags f = QAbstractListModel::flags( index );
    if ( !m_packages[ index.row() ].isAvailable() )
    {
        f &= ~Qt::ItemIsEnabled;
    }
    else if ( m_checkable )
    {
        f |= Qt::ItemIsUserCheckable;
    }
    return f;
}

bool
PackageListModel::setChecked( int row, bool checked )
{
    if ( row < 0 || row >= m_packages.count() )
    {
        return false;
    }
    auto& item = m_packages[ row ];
    if ( !item.isAvailable() || item.checked == checked )
    {
        return false;
    }
    if ( checked && !item.exclusiveGroup.isEmpty() )
    {
        // TulsiOS addition: at most one checked item per exclusive group.
        for ( int r = 0; r < m_packages.count(); ++r )
        {
            if ( r != row && m_packages[ r ].exclusiveGroup == item.exclusiveGroup && m_packages[ r ].checked )
            {
                m_packages[ r ].checked = false;
                emit dataChanged( index( r, 0 ), index( r, 0 ), { Qt::CheckStateRole } );
            }
        }
    }
    item.checked = checked;
    emit dataChanged( index( row, 0 ), index( row, 0 ), { Qt::CheckStateRole } );
    return true;
}

bool
PackageListModel::isChecked( int row ) const
{
    return row >= 0 && row < m_packages.count() && m_packages[ row ].checked;
}

bool
PackageListModel::hasCheckedSelection() const
{
    for ( const auto& p : m_packages )
    {
        if ( p.checked && p.isAvailable() )
        {
            return true;
        }
    }
    return false;
}

QStringList
PackageListModel::checkedPackageIds() const
{
    QStringList ids;
    for ( const auto& p : m_packages )
    {
        if ( p.checked && p.isAvailable() && !p.id.isEmpty() )
        {
            ids.append( p.id );
        }
    }
    return ids;
}

void
PackageListModel::setNotGtkOnlyAvailable( bool available, const QString& reason )
{
    for ( int r = 0; r < m_packages.count(); ++r )
    {
        auto& p = m_packages[ r ];
        if ( !p.notGtkOnly )
        {
            continue;
        }
        const bool wasAvailable = p.isAvailable();
        const bool changed = p.gtkAvailable != available || ( !available && p.gtkUnavailableReason != reason );
        if ( !changed )
        {
            continue;
        }
        p.gtkAvailable = available;
        p.gtkUnavailableReason = available ? QString() : reason;
        if ( !available )
        {
            p.checked = false;
        }
        if ( wasAvailable != p.isAvailable() || !available )
        {
            emit dataChanged( index( r, 0 ), index( r, 0 ) );
        }
    }
}

bool
PackageListModel::isAvailable( int row ) const
{
    return row >= 0 && row < m_packages.count() && m_packages[ row ].isAvailable();
}

void
PackageListModel::setCacheAvailable( int row, bool available, const QString& reason )
{
    if ( row < 0 || row >= m_packages.count() )
    {
        return;
    }
    auto& p = m_packages[ row ];
    if ( p.cacheAvailable == available && ( available || p.cacheUnavailableReason == reason ) )
    {
        return;
    }
    p.cacheAvailable = available;
    p.cacheUnavailableReason = available ? QString() : reason;
    if ( !available )
    {
        p.checked = false;
    }
    emit dataChanged( index( row, 0 ), index( row, 0 ) );
}

bool
PackageListModel::isCacheAvailable( int row ) const
{
    return row >= 0 && row < m_packages.count() && m_packages[ row ].cacheAvailable;
}
