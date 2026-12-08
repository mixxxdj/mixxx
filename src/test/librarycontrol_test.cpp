#include <gtest/gtest.h>

#include <QModelIndex>
#include <QSignalSpy>
#include <limits>

#include "control/controlobject.h"
#include "library/coverartcache.h"
#include "library/library.h"
#include "library/sidebarmodel.h"
#include "library/trackcollectionmanager.h"
#include "mixer/playerinfo.h"
#include "mixer/playermanager.h"
#include "test/mixxxdbtest.h"
#include "test/soundsourceproviderregistration.h"
#include "track/track.h"

namespace {

const ConfigKey kSidebarSelectRootItem("[Library]", "sidebar_select_root_item");
const QString kTracksViewName = QStringLiteral("WTrackTableView");

} // namespace

class LibraryControlTest : public MixxxDbTest, SoundSourceProviderRegistration {
  public:
    LibraryControlTest()
            : MixxxDbTest(true) {
    }

    void SetUp() override {
        ASSERT_TRUE(MixxxDb::initDatabaseSchema(dbConnection()));
        m_pTrackCollectionManager = std::make_unique<TrackCollectionManager>(
                nullptr,
                m_pConfig,
                dbConnectionPooler(),
                [](Track* pTrack) { delete pTrack; });
        m_pPlayerManager = std::make_unique<PlayerManager>(
                m_pConfig, nullptr, nullptr, nullptr);
        m_pCrossfader = std::make_unique<ControlObject>(
                ConfigKey("[Master]", "crossfader"));
        m_pCrossfaderReverse = std::make_unique<ControlObject>(
                ConfigKey("[Mixer Profile]", "xFaderReverse"));
        PlayerInfo::create();
        CoverArtCache::createInstance();
        m_pLibrary = std::make_unique<Library>(
                nullptr,
                m_pConfig,
                dbConnectionPooler(),
                m_pTrackCollectionManager.get(),
                m_pPlayerManager.get(),
                nullptr);
        m_pSidebarModel = m_pLibrary->findChild<SidebarModel*>();
        ASSERT_NE(nullptr, m_pSidebarModel);
    }

    void TearDown() override {
        m_pSidebarModel = nullptr;
        if (m_pLibrary) {
            m_pLibrary.reset();
            m_pPlayerManager.reset();
            m_pTrackCollectionManager.reset();
            CoverArtCache::destroy();
            PlayerInfo::destroy();
            m_pCrossfaderReverse.reset();
            m_pCrossfader.reset();
        }
    }

  protected:
    void setSidebarSelectRootItem(double value) {
        ControlObject::set(kSidebarSelectRootItem, value);
    }

    std::unique_ptr<TrackCollectionManager> m_pTrackCollectionManager;
    std::unique_ptr<PlayerManager> m_pPlayerManager;
    std::unique_ptr<ControlObject> m_pCrossfader;
    std::unique_ptr<ControlObject> m_pCrossfaderReverse;
    std::unique_ptr<Library> m_pLibrary;
    SidebarModel* m_pSidebarModel = nullptr;
};

TEST_F(LibraryControlTest, SidebarSelectRootItemSwitchesView) {
    QSignalSpy viewSpy(m_pLibrary.get(), &Library::switchToView);
    QSignalSpy sidebarSpy(m_pSidebarModel, &SidebarModel::selectIndex);

    setSidebarSelectRootItem(1);
    ASSERT_EQ(1, viewSpy.count());
    EXPECT_EQ(kTracksViewName, viewSpy.takeFirst().at(0).toString());
    ASSERT_EQ(1, sidebarSpy.count());
    const QModelIndex firstIndex = sidebarSpy.takeFirst().at(0).value<QModelIndex>();
    EXPECT_TRUE(firstIndex.isValid());
    EXPECT_FALSE(firstIndex.parent().isValid());
    EXPECT_EQ(0, firstIndex.row());

    setSidebarSelectRootItem(2);
    ASSERT_EQ(1, viewSpy.count());
    EXPECT_EQ(Library::kAutoDJViewName, viewSpy.takeFirst().at(0).toString());
    ASSERT_EQ(1, sidebarSpy.count());
    const QModelIndex secondIndex = sidebarSpy.takeFirst().at(0).value<QModelIndex>();
    EXPECT_TRUE(secondIndex.isValid());
    EXPECT_FALSE(secondIndex.parent().isValid());
    EXPECT_EQ(1, secondIndex.row());
}

TEST_F(LibraryControlTest, SidebarSelectRootItemSameValueTwice) {
    QSignalSpy viewSpy(m_pLibrary.get(), &Library::switchToView);
    QSignalSpy sidebarSpy(m_pSidebarModel, &SidebarModel::selectIndex);

    setSidebarSelectRootItem(2);
    setSidebarSelectRootItem(2);
    ASSERT_EQ(2, viewSpy.count());
    EXPECT_EQ(Library::kAutoDJViewName, viewSpy.at(0).at(0).toString());
    EXPECT_EQ(Library::kAutoDJViewName, viewSpy.at(1).at(0).toString());
    ASSERT_EQ(2, sidebarSpy.count());
    EXPECT_EQ(1, sidebarSpy.at(0).at(0).value<QModelIndex>().row());
    EXPECT_EQ(1, sidebarSpy.at(1).at(0).value<QModelIndex>().row());
}

TEST_F(LibraryControlTest, SidebarSelectRootItemIgnoresInvalidPositions) {
    QSignalSpy viewSpy(m_pLibrary.get(), &Library::switchToView);
    QSignalSpy sidebarSpy(m_pSidebarModel, &SidebarModel::selectIndex);

    setSidebarSelectRootItem(0);
    setSidebarSelectRootItem(-1);
    setSidebarSelectRootItem(1.5);
    setSidebarSelectRootItem(1000);
    setSidebarSelectRootItem(std::numeric_limits<double>::max());
    setSidebarSelectRootItem(std::numeric_limits<double>::infinity());
    setSidebarSelectRootItem(-std::numeric_limits<double>::infinity());
    setSidebarSelectRootItem(std::numeric_limits<double>::quiet_NaN());
    EXPECT_EQ(0, viewSpy.count());
    EXPECT_EQ(0, sidebarSpy.count());

    EXPECT_FALSE(m_pLibrary->selectAndActivateFeature(-1));
    EXPECT_FALSE(m_pLibrary->selectAndActivateFeature(1000));
    EXPECT_TRUE(m_pLibrary->selectAndActivateFeature(0));
}
