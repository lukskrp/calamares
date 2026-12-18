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

#include <QLabel>

PackageChooserPage::PackageChooserPage( PackageChooserMode mode, QWidget* parent )
    : QWidget( parent )
    , ui( new Ui::PackageChooserPage )
    , m_introduction( QString(),
                      QString(),
                      tr( "Package Selection" ),
                      tr( "Please pick a product from the list. The selected product will be installed." ) )
    , m_mode( mode )
{
    m_introduction.screenshot = QPixmap( QStringLiteral( ":/images/no-selection.png" ) );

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
PackageChooserPage::currentChanged( const QModelIndex& index )
{
    if ( !index.isValid() || !ui->products->selectionModel()->hasSelection() )
    {
        ui->productName->setText( m_introduction.name.get() );
        ui->productScreenshot->setPixmap( m_introduction.screenshot );
        ui->productDescription->setText( m_introduction.description.get() );
    }
    else
    {
        const auto* model = ui->products->model();

        ui->productName->setText( model->data( index, PackageListModel::NameRole ).toString() );
        ui->productDescription->setText( model->data( index, PackageListModel::DescriptionRole ).toString() );

        QPixmap currentScreenshot = model->data( index, PackageListModel::ScreenshotRole ).value< QPixmap >();
        if ( currentScreenshot.isNull() )
        {
            ui->productScreenshot->setPixmap( m_introduction.screenshot );
        }
        else
        {
            ui->productScreenshot->setPixmap( currentScreenshot );
        }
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
    listModel->setNotGtkOnlyAvailable( !gtkOnly );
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
