/* === This file is part of Calamares - <https://calamares.io> ===
 *
 *   SPDX-FileCopyrightText: 2020 Corentin Noël <corentin.noel@collabora.com>
 *   SPDX-License-Identifier: GPL-3.0-or-later
 *
 *   Calamares is Free Software: see the License-Identifier above.
 *
 */

#include "CreateLayoutsTests.h"

#include "core/KPMHelpers.h"
#include "core/PartUtils.h"
#include "core/PartitionInfo.h"
#include "core/PartitionLayout.h"

#include "GlobalStorage.h"
#include "JobQueue.h"
#include "partition/KPMManager.h"
#include "utils/Logger.h"

#include <memory>

#include <QtTest/QtTest>

using namespace Calamares::Units;

class PartitionTable;
class SmartStatus;

QTEST_GUILESS_MAIN( CreateLayoutsTests )

static Calamares::Partition::KPMManager* kpmcore = nullptr;
static Calamares::JobQueue* jobqueue = nullptr;

#define LOGICAL_SIZE 512

CreateLayoutsTests::CreateLayoutsTests()
{
    Logger::setupLogLevel( Logger::LOGDEBUG );
}

void
CreateLayoutsTests::init()
{
    jobqueue = new Calamares::JobQueue( nullptr );
    kpmcore = new Calamares::Partition::KPMManager();
}

void
CreateLayoutsTests::cleanup()
{
    delete kpmcore;
    delete jobqueue;
}

void
CreateLayoutsTests::testUsableEfiSystemPartition_data()
{
    QTest::addColumn< qint64 >( "size" );
    QTest::addColumn< int >( "fileSystem" );
    QTest::addColumn< bool >( "efiFlag" );
    QTest::addColumn< bool >( "usable" );
    QTest::newRow( "undersized Windows ESP" ) << qint64( 100_MiB ) << int( FileSystem::Fat32 ) << true << false;
    QTest::newRow( "at minimum" ) << qint64( 500_MiB ) << int( FileSystem::Fat32 ) << true << true;
    QTest::newRow( "large data partition" ) << qint64( 1_GiB ) << int( FileSystem::Fat32 ) << false << false;
    QTest::newRow( "wrong filesystem" ) << qint64( 1_GiB ) << int( FileSystem::Ext4 ) << true << false;
}

void
CreateLayoutsTests::testUsableEfiSystemPartition()
{
    QFETCH( qint64, size );
    QFETCH( int, fileSystem );
    QFETCH( bool, efiFlag );
    QFETCH( bool, usable );

    auto* gs = jobqueue->globalStorage();
    gs->insert( PartUtils::efiFilesystemMinimumSizeGSKey(), 500_MiB );
    gs->insert( PartUtils::efiFilesystemRecommendedSizeGSKey(), 2_GiB );
    TestDevice device( QStringLiteral( "test" ), LOGICAL_SIZE, 5_GiB / LOGICAL_SIZE );
    PartitionTable table( PartitionTable::gpt, 0, device.totalLogical() - 1 );
    const qint64 firstSector = 1_MiB / LOGICAL_SIZE;
    std::unique_ptr< Partition > partition( KPMHelpers::createNewPartition( &table,
                                                                            device,
                                                                            PartitionRole( PartitionRole::Primary ),
                                                                            FileSystem::Type( fileSystem ),
                                                                            QString(),
                                                                            firstSector,
                                                                            firstSector + size / LOGICAL_SIZE - 1,
                                                                            KPM_PARTITION_FLAG( None ) ) );
    if ( efiFlag )
    {
        PartitionInfo::setFlags( partition.get(), KPM_PARTITION_FLAG_ESP );
    }
    QCOMPARE( PartUtils::isUsableEfiSystemPartition( partition.get() ), usable );
}

void
CreateLayoutsTests::testNewEfiPartitionRange_data()
{
    QTest::addColumn< qint64 >( "remainingBytes" );
    QTest::addColumn< qint64 >( "expectedBytes" );
    QTest::newRow( "recommended fits" ) << qint64( 3_GiB ) << qint64( 2_GiB );
    QTest::newRow( "only minimum fits" ) << qint64( 500_MiB ) << qint64( 500_MiB );
    QTest::newRow( "too little space" ) << qint64( 499_MiB ) << qint64( 0 );
}

void
CreateLayoutsTests::testNewEfiPartitionRange()
{
    QFETCH( qint64, remainingBytes );
    QFETCH( qint64, expectedBytes );

    auto* gs = jobqueue->globalStorage();
    gs->insert( PartUtils::efiFilesystemMinimumSizeGSKey(), 500_MiB );
    gs->insert( PartUtils::efiFilesystemRecommendedSizeGSKey(), 2_GiB );
    const qint64 firstAlignedSector = 1_MiB / LOGICAL_SIZE;
    const qint64 requiredRoot = 6_GiB;
    const qint64 lastSector = firstAlignedSector + ( requiredRoot + remainingBytes ) / LOGICAL_SIZE - 1;
    const auto range = PartUtils::efiPartitionRange( firstAlignedSector - 1, lastSector, LOGICAL_SIZE, requiredRoot );
    QCOMPARE( range.has_value(), expectedBytes > 0 );
    if ( range )
    {
        QCOMPARE( range->firstSector, firstAlignedSector );
        QCOMPARE( ( range->lastSector - range->firstSector + 1 ) * LOGICAL_SIZE, expectedBytes );
    }
}

void
CreateLayoutsTests::testFixedSizePartition()
{
    const PartitionRole role( PartitionRole::Role::Any );

    PartitionLayout layout = PartitionLayout();
    TestDevice dev( QString( "test" ), LOGICAL_SIZE, 5_GiB / LOGICAL_SIZE );
    PartitionTable table( PartitionTable::TableType::msdos, 0, 5_GiB );

    if ( !layout.addEntry( { FileSystem::Type::Ext4, QString( "/" ), QString( "5MiB" ) } ) )
    {
        QFAIL( qPrintable( "Unable to create / partition" ) );
    }

    const auto partitions = layout.createPartitions(
        static_cast< Device* >( &dev ), 0, dev.totalLogical(), Config::LuksGeneration::Luks1, nullptr, &table, role );

    QCOMPARE( partitions.count(), 1 );

    QCOMPARE( partitions[ 0 ]->length(), 5_MiB / LOGICAL_SIZE );
}

void
CreateLayoutsTests::testPercentSizePartition()
{
    const PartitionRole role( PartitionRole::Role::Any );

    PartitionLayout layout = PartitionLayout();
    TestDevice dev( QString( "test" ), LOGICAL_SIZE, 5_GiB / LOGICAL_SIZE );
    PartitionTable table( PartitionTable::TableType::msdos, 0, 5_GiB );

    if ( !layout.addEntry( { FileSystem::Type::Ext4, QString( "/" ), QString( "50%" ) } ) )
    {
        QFAIL( qPrintable( "Unable to create / partition" ) );
    }

    const auto partitions = layout.createPartitions(
        static_cast< Device* >( &dev ), 0, dev.totalLogical(), Config::LuksGeneration::Luks1, nullptr, &table, role );

    QCOMPARE( partitions.count(), 1 );

    QCOMPARE( partitions[ 0 ]->length(), ( 5_GiB / 2 ) / LOGICAL_SIZE );
}

void
CreateLayoutsTests::testMixedSizePartition()
{
    const PartitionRole role( PartitionRole::Role::Any );

    PartitionLayout layout = PartitionLayout();
    TestDevice dev( QString( "test" ), LOGICAL_SIZE, 5_GiB / LOGICAL_SIZE );
    PartitionTable table( PartitionTable::TableType::msdos, 0, 5_GiB );

    if ( !layout.addEntry( { FileSystem::Type::Ext4, QString( "/" ), QString( "5MiB" ) } ) )
    {
        QFAIL( qPrintable( "Unable to create / partition" ) );
    }

    if ( !layout.addEntry( { FileSystem::Type::Ext4, QString( "/home" ), QString( "50%" ) } ) )
    {
        QFAIL( qPrintable( "Unable to create /home partition" ) );
    }

    if ( !layout.addEntry( { FileSystem::Type::Ext4, QString( "/bkup" ), QString( "50%" ) } ) )
    {
        QFAIL( qPrintable( "Unable to create /bkup partition" ) );
    }

    const auto partitions = layout.createPartitions(
        static_cast< Device* >( &dev ), 0, dev.totalLogical(), Config::LuksGeneration::Luks1, nullptr, &table, role );

    QCOMPARE( partitions.count(), 3 );

    QCOMPARE( partitions[ 0 ]->length(), 5_MiB / LOGICAL_SIZE );
    QCOMPARE( partitions[ 1 ]->length(), ( ( 5_GiB - 5_MiB ) / 2 ) / LOGICAL_SIZE );
    QCOMPARE( partitions[ 2 ]->length(), ( ( 5_GiB - 5_MiB ) / 2 ) / LOGICAL_SIZE );
}

// TODO: Get a clean way to instantiate a test Device from KPMCore
class DevicePrivate
{
public:
    QString m_Name;
    QString m_DeviceNode;
    qint64 m_LogicalSectorSize;
    qint64 m_TotalLogical;
    PartitionTable* m_PartitionTable;
    QString m_IconName;
    std::shared_ptr< SmartStatus > m_SmartStatus;
    Device::Type m_Type;
};

TestDevice::TestDevice( const QString& name, const qint64 logicalSectorSize, const qint64 totalLogicalSectors )
    : Device( std::make_shared< DevicePrivate >(),
              name,
              QString( "node" ),
              logicalSectorSize,
              totalLogicalSectors,
              QString(),
              Device::Type::Unknown_Device )
{
}

TestDevice::~TestDevice() {}
