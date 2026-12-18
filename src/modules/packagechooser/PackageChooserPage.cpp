/* === This file is part of Calamares - <https://calamares.io> ===
 *
 *   SPDX-FileCopyrightText: 2019 Adriaan de Groot <groot@kde.org>
 *   SPDX-License-Identifier: GPL-3.0-or-later
 *
 *   Calamares is Free Software: see the License-Identifier above.
 *
 */

#include "PackageChooserPage.h"

#include "ui_page_package.h"

#include "GlobalStorage.h"
#include "JobQueue.h"
#include "utils/Gui.h"
#include "utils/Logger.h"
#include "utils/Retranslator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QTimer>
#include <QUrl>

PackageChooserPage::PackageChooserPage( PackageChooserMode mode, QWidget* parent )
    : QWidget( parent )
    , ui( new Ui::PackageChooserPage )
    , m_introduction( QString(),
                      QString(),
                      tr( "Package Selection" ),
                      tr( "Please pick a product from the list. The selected product will be installed." ) )
    , m_mode( mode )
{
    // TulsiOS addition: no generic screenshot by default -- the pane is
    // hidden unless an item brings a real screenshot, instead of showing
    // the stock no-selection image for every item.
    ui->setupUi( this );
    CALAMARES_RETRANSLATE( updateLabels(); );

    // TulsiOS addition: the multiple modes are checkable (the model
    // carries checkboxes, see PackageListModel::setCheckable()), so the
    // list selection only moves the focus -- and with it the description
    // pane -- in every mode. Upstream's ExtendedSelection for the
    // multiple modes looks like single-selection (Ctrl-click to add
    // more) and is undiscoverable with a mouse or the keyboard.
    ui->products->setSelectionMode( QAbstractItemView::SingleSelection );
    ui->products->setIconSize( QSize( 48, 48 ) );

    ui->products->setMinimumWidth( 10 * Calamares::defaultFontHeight() );
}

void
PackageChooserPage::showScreenshot( const QPixmap& pixmap )
{
    // TulsiOS addition: hide the pane entirely when there is no real
    // screenshot, instead of showing a generic placeholder image.
    if ( pixmap.isNull() )
    {
        ui->productScreenshot->clear();
        ui->productScreenshot->setVisible( false );
    }
    else
    {
        ui->productScreenshot->setPixmap( pixmap );
        ui->productScreenshot->setVisible( true );
    }
}

void
PackageChooserPage::currentChanged( const QModelIndex& index )
{
    if ( !index.isValid() || !ui->products->selectionModel()->hasSelection() )
    {
        ui->productName->setText( m_introduction.name.get() );
        showScreenshot( m_introduction.screenshot );
        ui->productDescription->setText( m_introduction.description.get() );
    }
    else
    {
        const auto* model = ui->products->model();

        ui->productName->setText( model->data( index, PackageListModel::NameRole ).toString() );
        ui->productDescription->setText( model->data( index, PackageListModel::DescriptionRole ).toString() );

        QPixmap currentScreenshot = model->data( index, PackageListModel::ScreenshotRole ).value< QPixmap >();
        showScreenshot( currentScreenshot );
    }
}

void
PackageChooserPage::updateLabels()
{
    if ( ui && ui->products && ui->products->selectionModel() )
    {
        currentChanged( ui->products->selectionModel()->currentIndex() );
    }
    else
    {
        currentChanged( QModelIndex() );
    }
    emit selectionChanged();
}

PackageListModel*
PackageChooserPage::packageModel() const
{
    return qobject_cast< PackageListModel* >( ui->products->model() );
}

void
PackageChooserPage::setModel( QAbstractItemModel* model )
{
    ui->products->setModel( model );
    currentChanged( QModelIndex() );
    connect( ui->products->selectionModel(),
             &QItemSelectionModel::selectionChanged,
             this,
             &PackageChooserPage::updateLabels );
    // TulsiOS addition: checkbox toggles in checkable modes do not change
    // the list selection, so refresh the labels (and with them the
    // Next-button state via selectionChanged()) on model changes too.
    if ( auto* listModel = packageModel() )
    {
        connect( listModel,
                 &QAbstractItemModel::dataChanged,
                 this,
                 [ this ]( const QModelIndex&, const QModelIndex& ) { updateLabels(); } );
    }
}

void
PackageChooserPage::applyToolkitGuard()
{
    auto* listModel = packageModel();
    if ( !listModel )
    {
        return;
    }
    const auto* jobQueue = Calamares::JobQueue::instance();
    if ( !jobQueue )
    {
        return;
    }
    const auto* gs = jobQueue->globalStorage();
    if ( !gs )
    {
        return;
    }
    const QString toolkit = gs->value( QStringLiteral( "packagechooser_toolkit" ) ).toString();
    const QString desktop = gs->value( QStringLiteral( "packagechooser_packagechooser" ) ).toString();
    const bool gtkOnly = toolkit == QStringLiteral( "one" ) && desktop != QStringLiteral( "kde" )
        && desktop != QStringLiteral( "sonic" );
    listModel->setNotGtkOnlyAvailable( !gtkOnly, tr( "Not available with \"GTK only\"" ) );
}

void
PackageChooserPage::setAvailabilityConfig( const QStringList& caches, const QString& manifests )
{
    m_availabilityCaches = caches;
    m_availabilityManifests = manifests;
}

void
PackageChooserPage::applyAvailabilityGuard()
{
    auto* listModel = packageModel();
    if ( !listModel || m_availabilityCaches.isEmpty() || m_availabilityManifests.isEmpty() )
    {
        return;
    }

    // Manifests live under an XDG_DATA_DIRS entry (the wrapper sets it
    // to the extensions share dir, which carries tulsios/extra-closures).
    QString manifestsDir;
    const QStringList dataDirs = QString::fromLocal8Bit( qgetenv( "XDG_DATA_DIRS" ) ).split( ':', Qt::SkipEmptyParts );
    for ( const auto& d : dataDirs )
    {
        const QString cand = QDir( d ).filePath( m_availabilityManifests );
        if ( QFileInfo( cand ).isDir() )
        {
            manifestsDir = cand;
            break;
        }
    }
    if ( manifestsDir.isEmpty() )
    {
        return;
    }

    if ( !m_availNam )
    {
        m_availNam = new QNetworkAccessManager( this );
    }
    if ( !m_availTimer )
    {
        m_availTimer = new QTimer( this );
        m_availTimer->setSingleShot( true );
        connect( m_availTimer, &QTimer::timeout, this, [ this ]() {
            const auto replies = m_availReplyHash.keys();
            for ( auto* reply : replies )
            {
                if ( m_availReplyHash.contains( reply ) )
                {
                    reply->abort();
                }
            }
        } );
    }

    m_availReplyHash.clear();
    m_availHashPending.clear();
    m_availHashFound.clear();
    m_availHashRows.clear();
    m_availItemPending.clear();
    m_availItemMissing.clear();

    for ( int row = 0; row < listModel->packageCount(); ++row )
    {
        const QString& id = listModel->packageData( row ).id;
        QFile manifest( QDir( manifestsDir ).filePath( id + QStringLiteral( ".txt" ) ) );
        if ( id.isEmpty() || !manifest.open( QIODevice::ReadOnly ) )
        {
            continue;
        }
        QSet< QString > hashes;
        while ( !manifest.atEnd() )
        {
            const QString line = QString::fromUtf8( manifest.readLine() ).trimmed();
            if ( line.startsWith( QStringLiteral( "/nix/store/" ) ) )
            {
                hashes.insert( QFileInfo( line ).fileName().section( '-', 0, 0 ) );
            }
        }
        if ( hashes.isEmpty() )
        {
            continue;
        }
        // Optimistic while probing; a missing hash greys the item out.
        listModel->setCacheAvailable( row, true );
        m_availItemPending[ row ] = hashes.size();
        m_availItemMissing[ row ] = false;
        for ( const QString& hash : hashes )
        {
            m_availHashPending[ hash ] = m_availabilityCaches.size();
            m_availHashRows[ hash ].append( row );
            for ( const QString& cache : m_availabilityCaches )
            {
                const QUrl url( QDir( cache ).filePath( hash + QStringLiteral( ".narinfo" ) ) );
                auto* reply = m_availNam->head( QNetworkRequest( url ) );
                m_availReplyHash[ reply ] = hash;
                connect( reply, &QNetworkReply::finished, this, &PackageChooserPage::onAvailabilityReply );
            }
        }
    }

    if ( !m_availItemPending.isEmpty() )
    {
        m_availTimer->start( 20000 );
    }
}

void
PackageChooserPage::onAvailabilityReply()
{
    auto* reply = qobject_cast< QNetworkReply* >( sender() );
    if ( !reply )
    {
        return;
    }
    const QString hash = m_availReplyHash.take( reply );
    const bool ok = reply->error() == QNetworkReply::NoError
        && reply->attribute( QNetworkRequest::HttpStatusCodeAttribute ).toInt() == 200;
    reply->deleteLater();
    if ( hash.isEmpty() )
    {
        return;
    }
    if ( ok )
    {
        m_availHashFound[ hash ] = true;
    }
    if ( --m_availHashPending[ hash ] > 0 )
    {
        return;
    }
    const bool found = m_availHashFound.value( hash, false );
    const QList< int > rows = m_availHashRows.take( hash );
    for ( int row : rows )
    {
        if ( !found )
        {
            m_availItemMissing[ row ] = true;
        }
        if ( --m_availItemPending[ row ] == 0 )
        {
            m_availItemPending.remove( row );
            finishAvailabilityItem( row );
        }
    }
    if ( m_availItemPending.isEmpty() && m_availTimer )
    {
        m_availTimer->stop();
    }
}

void
PackageChooserPage::finishAvailabilityItem( int row )
{
    auto* listModel = packageModel();
    if ( !listModel )
    {
        return;
    }
    const bool missing = m_availItemMissing.take( row );
    if ( missing )
    {
        // The model prefers the item's *unavailable-reason* config text
        // over this default when it has one.
        listModel->setCacheAvailable( row, false, tr( "Unavailable in the package caches right now" ) );
    }
}

void
PackageChooserPage::setSelection( const QModelIndex& index )
{
    if ( index.isValid() )
    {
        // TulsiOS addition: in checkable modes "selecting" (used for the
        // configured default) means checking the item.
        if ( isMultiple() )
        {
            if ( auto* listModel = packageModel() )
            {
                listModel->setChecked( index.row(), true );
            }
        }
        ui->products->selectionModel()->select( index, QItemSelectionModel::Select );
    }
    currentChanged( index );
}

bool
PackageChooserPage::hasSelection() const
{
    if ( !( ui && ui->products ) )
    {
        return false;
    }
    // TulsiOS addition: in checkable modes the selection is the checked set.
    if ( isMultiple() )
    {
        const auto* listModel = packageModel();
        return listModel && listModel->hasCheckedSelection();
    }
    return ui->products->selectionModel() && ui->products->selectionModel()->hasSelection();
}

QStringList
PackageChooserPage::selectedPackageIds() const
{
    if ( !( ui && ui->products && ui->products->selectionModel() ) )
    {
        return QStringList();
    }

    // TulsiOS addition: in checkable modes, the checked ids (list order).
    if ( isMultiple() )
    {
        const auto* listModel = packageModel();
        return listModel ? listModel->checkedPackageIds() : QStringList();
    }

    const auto* model = ui->products->model();
    QStringList ids;
    for ( const auto& index : ui->products->selectionModel()->selectedIndexes() )
    {
        QString pid = model->data( index, PackageListModel::IdRole ).toString();
        if ( !pid.isEmpty() )
        {
            ids.append( pid );
        }
    }
    return ids;
}

void
PackageChooserPage::setIntroduction( const PackageItem& item )
{
    m_introduction.name = item.name;
    m_introduction.description = item.description;
    m_introduction.screenshot = item.screenshot;
}
