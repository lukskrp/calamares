/* === This file is part of Calamares - <https://calamares.io> ===
 *
 *   SPDX-FileCopyrightText: 2019 Adriaan de Groot <groot@kde.org>
 *   SPDX-License-Identifier: GPL-3.0-or-later
 *
 *   Calamares is Free Software: see the License-Identifier above.
 *
 */

#ifndef PACKAGEMODEL_H
#define PACKAGEMODEL_H

#include "locale/TranslatableConfiguration.h"
#include "utils/NamedEnum.h"

#include <QAbstractListModel>
#include <QFont>
#include <QIcon>
#include <QObject>
#include <QPixmap>
#include <QVector>


struct PackageItem
{
    QString id;
    Calamares::Locale::TranslatedString name;
    Calamares::Locale::TranslatedString description;
    QPixmap screenshot;
    QIcon icon;
    /// @brief Checked state, only used in checkable (*Multiple) modes
    bool checked = false;
    /// @brief Exclusive group name (TulsiOS addition); empty = independent.
    /// Checking one item unchecks the other items in the same group.
    QString exclusiveGroup;
    /// @brief Unavailable under the "GTK only" choice (TulsiOS addition).
    /// See PackageListModel::setNotGtkOnlyAvailable().
    bool notGtkOnly = false;
    /// @brief GTK-only guard state (TulsiOS addition): false while the
    /// "GTK only" choice forbids this item. See setNotGtkOnlyAvailable().
    bool gtkAvailable = true;
    /// @brief Cache-availability state (TulsiOS addition): false while
    /// this item's packages are not reachable in any configured cache.
    /// See PackageListModel::setCacheAvailable().
    bool cacheAvailable = true;
    /// @brief Why the item is unavailable (tooltip), per guard.
    QString gtkUnavailableReason;
    QString cacheUnavailableReason;
    /// @brief Optional per-item cache-unavailable reason from config
    /// (*unavailable-reason*, with [lang] variants like *name*); when
    /// set, it replaces the page's default cache-reason text.
    Calamares::Locale::TranslatedString unavailableReasonText;
    /// @brief Effectively available (both guards allow it)
    bool isAvailable() const { return gtkAvailable && cacheAvailable; }
    QStringList packageNames;
    QVariantMap netinstallData;

    /// @brief Create blank PackageItem
    PackageItem();
    /** @brief Creates a PackageItem from given strings
     *
     * This constructor sets all the text members,
     * but leaves the screenshot blank. Set that separately.
     */
    PackageItem( const QString& id, const QString& name, const QString& description );

    /** @brief Creates a PackageItem from given strings.
     *
     * Set all the text members and load the screenshot from the given
     * @p screenshotPath, which may be a QRC path (:/path/in/qrc) or
     * a filesystem path, whatever QPixmap understands.
     */
    PackageItem( const QString& id, const QString& name, const QString& description, const QString& screenshotPath );

    /** @brief Creates a PackageItem from a QVariantMap
     *
     * This is intended for use when loading PackageItems from a
     * configuration map. It will look up the various keys in the map
     * and handle translation strings as well.
     *
     * The following keys are used:
     *  - *id*: the identifier for this item; if it is the empty string
     *    then this is the special "no-package".
     *  - *name* (and *name[lang]*): for the name and its translations
     *  - *description* (and *description[lang]*)
     *  - *screenshot*: a path to a screenshot for this package
     *  - *icon*: a path to an icon for this package, shown next to its
     *    name (a filesystem path, a QRC path, or relative to the
     *    branding directory, like *screenshot*)
     *  - *exclusive-group*: checking this item unchecks the other
     *    items with the same group name (checkable modes)
     *  - *not-gtk-only*: true marks the item unavailable when the
     *    TulsiOS "GTK only" toolkit choice is in effect
     *  - *unavailable-reason* (and *[lang]* variants): tooltip shown
     *    when the item is unavailable because its packages are not
     *    reachable in any configured cache (see *availability* in
     *    Config::setConfigurationMap())
     *  - *packages*: a list of package names
     */
    PackageItem( const QVariantMap& map );

    /** @brief Is this item valid?
     *
     * A valid item has an untranslated name available.
     */
    bool isValid() const { return !name.isEmpty(); }

    /** @brief Is this a (the) No-Package package?
     *
     * There should be at most one No-Package item in a collection
     * of PackageItems. That one will be used to describe a
     * "no package" situation.
     */
    bool isNonePackage() const { return id.isEmpty(); }
};

using PackageList = QVector< PackageItem >;

class PackageListModel : public QAbstractListModel
{
    // TulsiOS addition: upstream omitted Q_OBJECT; the checkable-mode
    // page code needs qobject_cast< PackageListModel* >().
    Q_OBJECT
public:
    PackageListModel( PackageList&& items, QObject* parent );
    PackageListModel( QObject* parent );
    ~PackageListModel() override;

    /** @brief Add a package @p to the model
     *
     * Only valid packages are added -- that is, they must have a name.
     */
    void addPackage( PackageItem&& p );

    int rowCount( const QModelIndex& index ) const override;
    QVariant data( const QModelIndex& index, int role ) const override;
    bool setData( const QModelIndex& index, const QVariant& value, int role ) override;
    Qt::ItemFlags flags( const QModelIndex& index ) const override;

    /** @brief Sets whether items carry checkboxes (multiple-choice modes)
     *
     * TulsiOS addition: in checkable mode the selection is the set of
     * checked items, toggled visibly in the list, instead of upstream's
     * ExtendedSelection (Ctrl-click), which looks like single-selection.
     */
    void setCheckable( bool checkable ) { m_checkable = checkable; }
    bool isCheckable() const { return m_checkable; }
    /// @brief Set the checked state of row @p row; returns true if it changed
    bool setChecked( int row, bool checked );
    bool isChecked( int row ) const;
    /// @brief Is any (available) item checked?
    bool hasCheckedSelection() const;
    /// @brief Ids of the checked items, in list order (empty ids skipped)
    QStringList checkedPackageIds() const;

    /** @brief Allow or forbid the items tagged @c notGtkOnly
     *
     * TulsiOS addition: forbidding unchecks and disables (greyed out,
     * not checkable) those items. The choice comes from another
     * packagechooser page ("GTK only" on the Toolkit page), which the
     * page applies from GlobalStorage when this page is shown; without
     * the guard the items stay tickable and are silently dropped at
     * install time instead.
     */
    void setNotGtkOnlyAvailable( bool available, const QString& reason = QString() );
    bool isAvailable( int row ) const;

    /** @brief Mark one item cache-available or not (TulsiOS addition)
     *
     * Unavailable items are greyed out, struck through, cannot be
     * checked, and carry @p reason as their tooltip (or the item's
     * *unavailable-reason* config text when it has one). Re-allowing
     * an item clears its checked state only if it was checked.
     */
    void setCacheAvailable( int row, bool available, const QString& reason = QString() );
    bool isCacheAvailable( int row ) const;

    /// @brief Direct (non-abstract) access to package data
    const PackageItem& packageData( int r ) const { return m_packages[ r ]; }
    /// @brief Direct (non-abstract) count of package data
    int packageCount() const { return m_packages.count(); }

    /** @brief Does a name lookup (based on id) and returns the packages member
     *
     * If there is a package with the given @p id, returns its packages
     * (e.g. the names of underlying packages to install for it); returns
     * an empty list if the id is not found.
     */
    QStringList getInstallPackagesForName( const QString& id ) const;
    /** @brief Name-lookup all the @p ids and returns the packages members
     *
     * Concatenates installPackagesForName() for each id in @p ids.
     */
    QStringList getInstallPackagesForNames( const QStringList& ids ) const;

    /** @brief Does a name lookup (based on id) and returns the netinstall data
     *
     * If there is a package with an id in @p ids, returns their netinstall data
     *
     * returns a list of netinstall data or an emply list if none is found
     */
    QVariantList getNetinstallDataForNames( const QStringList& ids ) const;

    enum Roles : int
    {
        NameRole = Qt::DisplayRole,
        DescriptionRole = Qt::UserRole,
        ScreenshotRole,
        IdRole,
        IconRole
    };

private:
    PackageList m_packages;
    bool m_checkable = false;
};

#endif
