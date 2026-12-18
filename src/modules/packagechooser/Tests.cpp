/* === This file is part of Calamares - <https://calamares.io> ===
 *
 *   SPDX-FileCopyrightText: 2019 Adriaan de Groot <groot@kde.org>
 *   SPDX-License-Identifier: GPL-3.0-or-later
 *
 *   Calamares is Free Software: see the License-Identifier above.
 *
 */

#include "Tests.h"

#ifdef HAVE_APPDATA
#include "ItemAppData.h"
#endif
#ifdef HAVE_APPSTREAM_VERSION
#include "ItemAppStream.h"
#endif
#include "Config.h"
#include "PackageChooserPage.h"
#include "PackageModel.h"

#include "utils/Logger.h"

#include <QLabel>
#include <QListView>
#include <QtTest/QtTest>

// TulsiOS addition: QTEST_MAIN (not GUILESS) because testPageBehaviour()
// constructs the real page widget.
QTEST_MAIN( PackageChooserTests )

PackageChooserTests::PackageChooserTests() {}

PackageChooserTests::~PackageChooserTests() {}

void
PackageChooserTests::initTestCase()
{
    Logger::setupLogLevel( Logger::LOGDEBUG );
}

void
PackageChooserTests::testBogus()
{
    QVERIFY( true );
}

void
PackageChooserTests::testAppData()
{
    // Path from the build-dir and from the running-the-test varies,
    // for in-source build, for build/, and for tests-in-build/,
    // so look in multiple places.
    //
    // CMake adds SOURCE_DIRECTORY as a compile-time definition.
    const QString appdataBaseName( "io.calamares.calamares.appdata.xml" );
    QString appdataName;
    for ( const auto& prefix : QStringList { SOURCE_DIRECTORY, "", "../", "../../../", "../../../../" } )
    {
        const auto candidate = prefix + appdataBaseName;
        if ( QFile::exists( candidate ) )
        {
            appdataName = candidate;
            break;
        }
    }
    QVERIFY( !appdataName.isEmpty() );
    QVERIFY( QFile::exists( appdataName ) );

    QVariantMap m;
    m.insert( "appdata", appdataName );

#ifdef HAVE_XML
    PackageItem p1 = fromAppData( m );
    QVERIFY( p1.isValid() );
    QCOMPARE( p1.id, QStringLiteral( "io.calamares.calamares.desktop" ) );
    QCOMPARE( p1.name.get(), QStringLiteral( "Calamares" ) );
    // The <description> entry has precedence
    QCOMPARE( p1.description.get(), QStringLiteral( "Calamares is an installer program for Linux distributions." ) );
    // .. but en_GB doesn't have an entry in description, so uses <summary>
    QCOMPARE( p1.description.get( QLocale( "en_GB" ) ), QStringLiteral( "Calamares Linux Installer" ) );
    QCOMPARE( p1.description.get( QLocale( "nl" ) ),
              QStringLiteral( "Calamares is een installatieprogramma voor Linux distributies." ) );
    QVERIFY( p1.screenshot.isNull() );

    m.insert( "id", "calamares" );
    m.insert( "screenshot", ":/images/calamares.png" );
    PackageItem p2 = fromAppData( m );
    QVERIFY( p2.isValid() );
    QCOMPARE( p2.id, QStringLiteral( "calamares" ) );
    QCOMPARE( p2.description.get( QLocale( "nl" ) ),
              QStringLiteral( "Calamares is een installatieprogramma voor Linux distributies." ) );
    QVERIFY( !p2.screenshot.isNull() );
#endif
}

void
PackageChooserTests::testItemIcon()
{
    // TulsiOS addition: an *icon* key loads an icon shown next to the
    // item name (DecorationRole and IconRole).
    QVariantMap m;
    m.insert( "id", "example" );
    m.insert( "name", "Example" );
    m.insert( "icon", ":/images/calamares.png" );

    PackageItem p( m );
    QVERIFY( p.isValid() );
    QVERIFY( !p.icon.isNull() );

    PackageListModel model( nullptr );
    model.addPackage( PackageItem( m ) );
    QCOMPARE( model.packageCount(), 1 );
    const QModelIndex idx = model.index( 0, 0 );
    QVERIFY( !model.data( idx, PackageListModel::IconRole ).value< QIcon >().isNull() );
    QVERIFY( !model.data( idx, Qt::DecorationRole ).value< QIcon >().isNull() );

    // Without an *icon* key the decoration is empty, not a crash.
    QVariantMap bare;
    bare.insert( "id", "bare" );
    bare.insert( "name", "Bare" );
    PackageItem q( bare );
    QVERIFY( q.icon.isNull() );
    PackageListModel bareModel( nullptr );
    bareModel.addPackage( PackageItem( bare ) );
    QVERIFY( bareModel.data( bareModel.index( 0, 0 ), Qt::DecorationRole ).value< QIcon >().isNull() );
}

void
PackageChooserTests::testCheckableSelection()
{
    // TulsiOS addition: in checkable (multiple) modes the selection is
    // the checked set, toggled through Qt::CheckStateRole.
    auto makeItem = []( const QString& id ) {
        QVariantMap m;
        m.insert( "id", id );
        m.insert( "name", id.toUpper() );
        return m;
    };

    PackageListModel model( nullptr );
    model.setCheckable( true );
    for ( const auto& id : QStringList { "a", "b", "c" } )
    {
        model.addPackage( PackageItem( makeItem( id ) ) );
    }
    QCOMPARE( model.packageCount(), 3 );
    QVERIFY( model.flags( model.index( 0, 0 ) ) & Qt::ItemIsUserCheckable );
    QCOMPARE( model.data( model.index( 0, 0 ), Qt::CheckStateRole ).toInt(), static_cast< int >( Qt::Unchecked ) );
    QVERIFY( !model.hasCheckedSelection() );
    QVERIFY( model.checkedPackageIds().isEmpty() );

    // Toggle through setData(), as the view does for checkbox clicks.
    QVERIFY( model.setData( model.index( 1, 0 ), QVariant::fromValue( static_cast< int >( Qt::Checked ) ),
                            Qt::CheckStateRole ) );
    QVERIFY( model.isChecked( 1 ) );
    QCOMPARE( model.checkedPackageIds(), QStringList { "b" } );

    QVERIFY( model.setChecked( 0, true ) );
    QVERIFY( model.setChecked( 2, true ) );
    QVERIFY( model.hasCheckedSelection() );
    QCOMPARE( model.checkedPackageIds(), ( QStringList { "a", "b", "c" } ) );

    QVERIFY( model.setChecked( 1, false ) );
    QCOMPARE( model.checkedPackageIds(), ( QStringList { "a", "c" } ) );
    QVERIFY( !model.setChecked( 1, false ) );

    // Non-checkable models have no checkboxes and no check state.
    PackageListModel plain( nullptr );
    plain.addPackage( PackageItem( makeItem( "x" ) ) );
    QVERIFY( !( plain.flags( plain.index( 0, 0 ) ) & Qt::ItemIsUserCheckable ) );
    QVERIFY( plain.data( plain.index( 0, 0 ), Qt::CheckStateRole ).isNull() );

    // Config: a multiple mode is checkable and a configured default
    // starts checked; without a default, nothing is checked.
    QVariantList items;
    for ( const auto& id : QStringList { "a", "b" } )
    {
        items.append( makeItem( id ) );
    }
    QVariantMap conf;
    conf.insert( "mode", "requiredmultiple" );
    conf.insert( "default", "b" );
    conf.insert( "items", items );
    Config config( nullptr );
    config.setConfigurationMap( conf );
    QVERIFY( config.model()->isCheckable() );
    QCOMPARE( config.model()->checkedPackageIds(), QStringList { "b" } );

    QVariantMap noDefault = conf;
    noDefault.insert( "mode", "optionalmultiple" );
    noDefault.remove( "default" );
    Config noneConfig( nullptr );
    noneConfig.setConfigurationMap( noDefault );
    QVERIFY( noneConfig.model()->isCheckable() );
    QVERIFY( noneConfig.model()->checkedPackageIds().isEmpty() );

    // Config: single modes stay non-checkable, default unselected here
    // (the view selects it on activation, upstream behavior).
    QVariantMap single = conf;
    single.insert( "mode", "required" );
    Config singleConfig( nullptr );
    singleConfig.setConfigurationMap( single );
    QVERIFY( !singleConfig.model()->isCheckable() );
    QVERIFY( singleConfig.model()->checkedPackageIds().isEmpty() );
}

void
PackageChooserTests::testExclusiveAndAvailability()
{
    // TulsiOS additions: exclusive groups (at most one checked) and
    // not-gtk-only availability (greyed out + unchecked while off).
    auto makeItem = []( const QString& id, bool player, bool notGtkOnly ) {
        QVariantMap m;
        m.insert( "id", id );
        m.insert( "name", id.toUpper() );
        if ( player )
        {
            m.insert( "exclusive-group", "player" );
        }
        if ( notGtkOnly )
        {
            m.insert( "not-gtk-only", true );
        }
        return m;
    };

    // Config keys land on the item.
    PackageItem vlcItem( makeItem( "vlc", true, true ) );
    QCOMPARE( vlcItem.exclusiveGroup, QStringLiteral( "player" ) );
    QVERIFY( vlcItem.notGtkOnly );
    QVERIFY( vlcItem.isAvailable() );

    PackageListModel model( nullptr );
    model.setCheckable( true );
    model.addPackage( PackageItem( makeItem( "vlc", true, true ) ) );
    model.addPackage( PackageItem( makeItem( "lunduke-video", true, false ) ) );
    model.addPackage( PackageItem( makeItem( "gimp", false, false ) ) );

    QVERIFY( model.setChecked( 0, true ) );
    QCOMPARE( model.checkedPackageIds(), QStringList { "vlc" } );
    // Checking the other player unchecks VLC.
    QVERIFY( model.setChecked( 1, true ) );
    QVERIFY( !model.isChecked( 0 ) );
    QCOMPARE( model.checkedPackageIds(), QStringList { "lunduke-video" } );
    // Non-group items are independent.
    QVERIFY( model.setChecked( 2, true ) );
    QCOMPARE( model.checkedPackageIds(), ( QStringList { "lunduke-video", "gimp" } ) );

    // Check VLC again (unchecks Lunduke), then forbid not-gtk-only items:
    // VLC is unchecked and disabled, the rest is untouched.
    QVERIFY( model.setChecked( 0, true ) );
    model.setNotGtkOnlyAvailable( false );
    QVERIFY( !model.isAvailable( 0 ) );
    QVERIFY( model.isAvailable( 1 ) );
    QVERIFY( model.isAvailable( 2 ) );
    QVERIFY( !( model.flags( model.index( 0, 0 ) ) & Qt::ItemIsEnabled ) );
    QVERIFY( model.flags( model.index( 2, 0 ) ) & Qt::ItemIsUserCheckable );
    QVERIFY( !model.isChecked( 0 ) );
    QCOMPARE( model.checkedPackageIds(), QStringList { "gimp" } );
    // Unavailable items cannot be (re)checked.
    QVERIFY( !model.setChecked( 0, true ) );
    QCOMPARE( model.checkedPackageIds(), QStringList { "gimp" } );

    // Allowing them again (e.g. back on the Toolkit page, or a Qt
    // desktop) makes them checkable, exclusivity included.
    model.setNotGtkOnlyAvailable( true );
    QVERIFY( model.isAvailable( 0 ) );
    QVERIFY( model.flags( model.index( 0, 0 ) ) & Qt::ItemIsEnabled );
    QVERIFY( model.setChecked( 0, true ) );
    QCOMPARE( model.checkedPackageIds(), ( QStringList { "vlc", "gimp" } ) );
}

void
PackageChooserTests::testPageBehaviour()
{
    // TulsiOS addition: the real page in a checkable mode -- keyboard
    // toggles, exclusive groups through the page, and the GTK-only
    // guard (a no-op without a JobQueue, as in this test).
    auto makeItem = []( const QString& id, const QString& group, bool notGtkOnly ) {
        QVariantMap m;
        m.insert( "id", id );
        m.insert( "name", id );
        if ( !group.isEmpty() )
        {
            m.insert( "exclusive-group", group );
        }
        if ( notGtkOnly )
        {
            m.insert( "not-gtk-only", true );
        }
        return m;
    };

    PackageListModel model( nullptr );
    model.setCheckable( true );
    model.addPackage( PackageItem( makeItem( "vlc", "player", true ) ) );
    model.addPackage( PackageItem( makeItem( "lunduke-video", "player", false ) ) );
    model.addPackage( PackageItem( makeItem( "gimp", QString(), false ) ) );
    model.addPackage( PackageItem( makeItem( "lutris", QString(), true ) ) );

    PackageChooserPage page( PackageChooserMode::OptionalMultiple );
    page.setModel( &model );
    page.show();
    auto* list = page.findChild< QListView* >( QStringLiteral( "products" ) );
    QVERIFY( list );
    list->setFocus();

    // Without a JobQueue the guard must leave availability alone.
    page.applyToolkitGuard();
    QVERIFY( model.isAvailable( 0 ) );
    QVERIFY( model.isAvailable( 3 ) );
    QVERIFY( !page.hasSelection() );

    // Space checks the focused item.
    page.setSelection( model.index( 0, 0 ) );
    QTest::keyClick( list, Qt::Key_Space );
    QCOMPARE( page.selectedPackageIds(), QStringList { "vlc" } );
    QVERIFY( page.hasSelection() );

    // Move to Lunduke and Space: checks it and unchecks VLC (exclusive
    // group). (Arrow-key navigation itself is Qt's; offscreen Qt does
    // not move the current row on a synthetic Key_Down here.)
    list->setCurrentIndex( model.index( 1, 0 ) );
    QCoreApplication::processEvents();
    QCOMPARE( list->currentIndex().row(), 1 );
    QTest::keyClick( list, Qt::Key_Space );
    QCOMPARE( page.selectedPackageIds(), QStringList { "lunduke-video" } );

    // Space again unchecks: nothing selected (allowed in this mode).
    QTest::keyClick( list, Qt::Key_Space );
    QVERIFY( page.selectedPackageIds().isEmpty() );
    QVERIFY( !page.hasSelection() );

    // Unavailable items cannot be checked through the page either:
    // setSelection() is guarded in the model, and the view refuses to
    // make a disabled item current, so Space can never reach it.
    model.setNotGtkOnlyAvailable( false );
    QVERIFY( !model.isAvailable( 3 ) );
    page.setSelection( model.index( 3, 0 ) );
    QVERIFY( !model.isChecked( 3 ) );
    list->setCurrentIndex( model.index( 3, 0 ) );
    QCoreApplication::processEvents();
    QVERIFY( list->currentIndex().row() != 3 );
    QTest::keyClick( list, Qt::Key_Space );
    QVERIFY( !model.isChecked( 3 ) );

    // TulsiOS addition: items without a screenshot hide the screenshot
    // pane entirely (no generic no-selection image).
    auto* shotLabel = page.findChild< QLabel* >( QStringLiteral( "productScreenshot" ) );
    QVERIFY( shotLabel );
    QVERIFY( shotLabel->isHidden() );

    // With a real screenshot, the pane shows it.
    QVariantMap shotMap;
    shotMap.insert( "id", "shot" );
    shotMap.insert( "name", "Shot" );
    shotMap.insert( "screenshot", ":/images/calamares.png" );
    PackageListModel shotModel( nullptr );
    shotModel.addPackage( PackageItem( shotMap ) );
    PackageChooserPage shotPage( PackageChooserMode::Required );
    shotPage.setModel( &shotModel );
    shotPage.show();
    shotPage.setSelection( shotModel.index( 0, 0 ) );
    auto* shotLabel2 = shotPage.findChild< QLabel* >( QStringLiteral( "productScreenshot" ) );
    QVERIFY( shotLabel2 );
    QVERIFY( !shotLabel2->isHidden() );
    QVERIFY( !shotLabel2->pixmap().isNull() );
}

void
PackageChooserTests::testCacheAvailability()
{
    // TulsiOS addition: cache-availability state on the model --
    // disabled + struck through + tooltip reason, and its precedence
    // over the GTK-only guard (and the per-item config override).
    auto makeItem = []( const QString& id, bool notGtkOnly, const QString& customReason ) {
        QVariantMap m;
        m.insert( "id", id );
        m.insert( "name", id.toUpper() );
        if ( notGtkOnly )
        {
            m.insert( "not-gtk-only", true );
        }
        if ( !customReason.isEmpty() )
        {
            m.insert( "unavailable-reason", customReason );
        }
        return m;
    };

    PackageListModel model( nullptr );
    model.setCheckable( true );
    model.addPackage( PackageItem( makeItem( "vlc", true, "custom gone" ) ) );
    model.addPackage( PackageItem( makeItem( "gimp", false, QString() ) ) );
    const QModelIndex vlc = model.index( 0, 0 );
    const QModelIndex gimp = model.index( 1, 0 );

    // Cache says no: disabled, struck through, custom tooltip wins.
    model.setCacheAvailable( 0, false, "default gone" );
    QVERIFY( !model.isAvailable( 0 ) );
    QVERIFY( !model.isCacheAvailable( 0 ) );
    QVERIFY( !( model.flags( vlc ) & Qt::ItemIsEnabled ) );
    QCOMPARE( model.data( vlc, Qt::ToolTipRole ).toString(), QStringLiteral( "custom gone" ) );
    QVERIFY( model.data( vlc, Qt::FontRole ).value< QFont >().strikeOut() );
    QVERIFY( !model.setChecked( 0, true ) );

    // GTK-only on top: still unavailable, cache reason still shown.
    model.setNotGtkOnlyAvailable( false, "gtk gone" );
    QCOMPARE( model.data( vlc, Qt::ToolTipRole ).toString(), QStringLiteral( "custom gone" ) );

    // Cache back, GTK-only still on: gtk reason, no strikeout, still off.
    model.setCacheAvailable( 0, true );
    QVERIFY( !model.isAvailable( 0 ) );
    QCOMPARE( model.data( vlc, Qt::ToolTipRole ).toString(), QStringLiteral( "gtk gone" ) );
    QVERIFY( !model.data( vlc, Qt::FontRole ).value< QFont >().strikeOut() );
    QVERIFY( !model.setChecked( 0, true ) );

    // Both guards off: checkable again.
    model.setNotGtkOnlyAvailable( true );
    QVERIFY( model.isAvailable( 0 ) );
    QVERIFY( model.data( vlc, Qt::ToolTipRole ).isNull() );
    QVERIFY( model.setChecked( 0, true ) );
    QCOMPARE( model.checkedPackageIds(), QStringList { "vlc" } );

    // Without a config override, the page-supplied reason is the tooltip.
    model.setCacheAvailable( 1, false, "default gone" );
    QVERIFY( !model.isAvailable( 1 ) );
    QCOMPARE( model.data( gimp, Qt::ToolTipRole ).toString(), QStringLiteral( "default gone" ) );
    QVERIFY( model.data( gimp, Qt::FontRole ).value< QFont >().strikeOut() );
}
