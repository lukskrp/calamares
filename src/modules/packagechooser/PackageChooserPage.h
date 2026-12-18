/* === This file is part of Calamares - <https://calamares.io> ===
 *
 *   SPDX-FileCopyrightText: 2019 Adriaan de Groot <groot@kde.org>
 *   SPDX-License-Identifier: GPL-3.0-or-later
 *
 *   Calamares is Free Software: see the License-Identifier above.
 *
 */

#ifndef PACKAGECHOOSERPAGE_H
#define PACKAGECHOOSERPAGE_H

#include "Config.h"
#include "PackageModel.h"

#include <QAbstractItemModel>
#include <QHash>
#include <QWidget>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

namespace Ui
{
class PackageChooserPage;
}  // namespace Ui

class PackageChooserPage : public QWidget
{
    Q_OBJECT
public:
    explicit PackageChooserPage( PackageChooserMode mode, QWidget* parent = nullptr );

    /// @brief Sets the data model for the listview
    void setModel( QAbstractItemModel* model );

    /// @brief Sets the introductory (no-package-selected) texts
    void setIntroduction( const PackageItem& item );
    /// @brief Selects a listview item
    void setSelection( const QModelIndex& index );
    /** @brief Applies the TulsiOS "GTK only" guard (see PackageListModel)
     *
     * Reads the Toolkit page's choice and the Desktop page's choice from
     * GlobalStorage: with "GTK only" in effect, items tagged
     * @c not-gtk-only are unavailable -- except on the Qt desktops
     * (kde, sonic), where the choice changes nothing. Called by the
     * view step every time this page is shown. Without a JobQueue
     * (tests) it leaves availability alone.
     */
    void applyToolkitGuard();

    /** @brief Sets the cache-availability probing config (TulsiOS addition)
     *
     * Called by the view step from the module configuration's
     * *availability* section: narinfo base URLs and the manifests
     * subdirectory (under an XDG_DATA_DIRS entry) holding one
     * <item-id>.txt of /nix/store paths per item.
     */
    void setAvailabilityConfig( const QStringList& caches, const QString& manifests );

    /** @brief Probes the caches for every item's manifest paths (async)
     *
     * TulsiOS addition: items whose paths are in no configured cache
     * become unavailable (greyed out, struck through, tooltip says
     * why) instead of failing the whole installation later. Items
     * stay available while the probe runs; called on every activation.
     */
    void applyAvailabilityGuard();
    /// @brief Is anything selected?
    bool hasSelection() const;
    /** @brief Get the list of selected ids
     *
     * This list may be empty (if none is selected).
     */
    QStringList selectedPackageIds() const;

public slots:
    void currentChanged( const QModelIndex& index );
    void updateLabels();

signals:
    void selectionChanged();

private:
    Ui::PackageChooserPage* ui;
    PackageItem m_introduction;
    PackageChooserMode m_mode;
    QStringList m_availabilityCaches;
    QString m_availabilityManifests;
    QNetworkAccessManager* m_availNam = nullptr;
    QTimer* m_availTimer = nullptr;
    QHash< QNetworkReply*, QString > m_availReplyHash;
    QHash< QString, int > m_availHashPending;
    QHash< QString, bool > m_availHashFound;
    QHash< QString, QList< int > > m_availHashRows;
    QHash< int, int > m_availItemPending;
    QHash< int, bool > m_availItemMissing;

    /// @brief The list model as a PackageListModel, or nullptr
    PackageListModel* packageModel() const;
    /// @brief Show pixmap in the screenshot pane, or hide it when null
    void showScreenshot( const QPixmap& pixmap );
    void onAvailabilityReply();
    void finishAvailabilityItem( int row );
    bool isMultiple() const
    {
        return m_mode == PackageChooserMode::OptionalMultiple || m_mode == PackageChooserMode::RequiredMultiple;
    }
};

#endif  // PACKAGECHOOSERPAGE_H
