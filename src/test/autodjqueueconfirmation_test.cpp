#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDataStream>
#include <QFile>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <functional>
#include <gsl/pointers>
#include <memory>

#include "control/controlindicatortimer.h"
#include "control/controlobject.h"
#include "controllers/keyboard/keyboardeventfilter.h"
#include "database/mixxxdb.h"
#include "effects/effectsmanager.h"
#include "engine/enginemixer.h"
#include "library/coverartcache.h"
#include "library/dao/trackschema.h"
#include "library/itunes/itunesfeature.h"
#include "library/library.h"
#include "library/playlisttablemodel.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "library/trackset/playlistfeature.h"
#include "library/treeitem.h"
#include "library/treeitemmodel.h"
#include "mixer/playerinfo.h"
#include "mixer/playermanager.h"
#include "recording/recordingmanager.h"
#include "soundio/soundmanager.h"
#include "test/mixxxdbtest.h"
#include "test/soundsourceproviderregistration.h"
#include "track/track.h"
#include "widget/wlibrary.h"
#include "widget/wtrackmenu.h"
#include "widget/wtracktableview.h"
#ifdef __RUBBERBAND__
#include "engine/bufferscalers/rubberbandworkerpool.h"
#endif

namespace {

const QString kReplaceActionText = QStringLiteral("Add to Auto DJ Queue (replace)");

void deleteTrack(Track* pTrack) {
    delete pTrack;
}

} // namespace

// This does not inherit from LibraryTest, because Library creates the same
// key notation control object.
class AutoDJQueueConfirmationTest : public MixxxDbTest, SoundSourceProviderRegistration {
  protected:
    using Location = PlaylistDAO::AutoDJSendLoc;
    using Respond = std::function<void(QMessageBox*)>;

    AutoDJQueueConfirmationTest()
            : MixxxDbTest(true) {
    }

    void SetUp() override {
        WTrackMenu::s_confirmForAutoDjReplace = true;

        auto pChannelHandleFactory = std::make_shared<ChannelHandleFactory>();
        m_pEffectsManager = std::make_shared<EffectsManager>(m_pConfig, pChannelHandleFactory);
        m_pEngine = std::make_shared<EngineMixer>(m_pConfig,
                "[Master]",
                m_pEffectsManager.get(),
                pChannelHandleFactory,
                true);
        m_pSoundManager = std::make_shared<SoundManager>(m_pConfig, m_pEngine.get());
        m_pControlIndicatorTimer = std::make_shared<mixxx::ControlIndicatorTimer>(nullptr);
        m_pEngine->registerNonEngineChannelSoundIO(
                gsl::make_not_null(m_pSoundManager.get()));
        CoverArtCache::createInstance();
        m_pPlayerManager = std::make_shared<PlayerManager>(m_pConfig,
                m_pSoundManager.get(),
                m_pEffectsManager.get(),
                m_pEngine.get());
        m_pPlayerManager->addConfiguredDecks();
        PlayerInfo::create();
        m_pEffectsManager->setup();

        ASSERT_TRUE(MixxxDb::initDatabaseSchema(
                mixxx::DbConnectionPooled(dbConnectionPooler())));
        m_pTrackCollectionManager = std::make_unique<TrackCollectionManager>(
                nullptr, m_pConfig, dbConnectionPooler(), deleteTrack);
        m_pRecordingManager = std::make_shared<RecordingManager>(m_pConfig, m_pEngine.get());
        m_pLibrary = std::make_shared<Library>(nullptr,
                m_pConfig,
                dbConnectionPooler(),
                m_pTrackCollectionManager.get(),
                m_pPlayerManager.get(),
                m_pRecordingManager.get());
        m_pPlayerManager->bindToLibrary(m_pLibrary.get());
#ifdef __RUBBERBAND__
        RubberBandWorkerPool::createInstance();
#endif

        for (int i = 0; i < 4; ++i) {
            const auto pTrack = m_pTrackCollectionManager->getOrAddTrack(
                    TrackRef::fromFilePath(createSilentFile(i)));
            ASSERT_TRUE(pTrack);
            m_trackIds.append(pTrack->getId());
        }
        m_originalQueue = {m_trackIds[0], m_trackIds[1]};
        m_replacement = {m_trackIds[2], m_trackIds[3]};
        if (playlistDao().getPlaylistIdFromName(AUTODJ_TABLE) == kInvalidPlaylistId) {
            ASSERT_NE(kInvalidPlaylistId,
                    playlistDao().createPlaylist(AUTODJ_TABLE, PlaylistDAO::PLHT_AUTO_DJ));
        }
        playlistDao().addTracksToAutoDJQueue(m_originalQueue, Location::BOTTOM);
        ASSERT_EQ(m_originalQueue, queue());

        m_sourcePlaylist = playlistDao().createPlaylist(QStringLiteral("source"));
        playlistDao().appendTracksToPlaylist(m_replacement, m_sourcePlaylist);
    }

    void TearDown() override {
        WTrackMenu::s_confirmForAutoDjReplace = true;
        CoverArtCache::destroy();
#ifdef __RUBBERBAND__
        RubberBandWorkerPool::destroy();
#endif
    }

    ~AutoDJQueueConfirmationTest() override {
        m_pSoundManager.reset();
        m_pPlayerManager.reset();
        PlayerInfo::destroy();
        m_pLibrary.reset();
        m_pRecordingManager.reset();
        m_pEngine.reset();
        m_pEffectsManager.reset();
        m_pTrackCollectionManager.reset();
        m_pControlIndicatorTimer.reset();
    }

    QString createSilentFile(int number) {
        const QString path = m_directory.filePath(QStringLiteral("%1.wav").arg(number));
        QFile file(path);
        EXPECT_TRUE(file.open(QIODevice::WriteOnly));
        QDataStream stream(&file);
        stream.setByteOrder(QDataStream::LittleEndian);
        constexpr quint32 kBytes = 8820;
        stream.writeRawData("RIFF", 4);
        stream << quint32(36 + kBytes);
        stream.writeRawData("WAVEfmt ", 8);
        stream << quint32(16) << quint16(1) << quint16(1) << quint32(44100)
               << quint32(88200) << quint16(2) << quint16(16);
        stream.writeRawData("data", 4);
        stream << kBytes;
        file.write(QByteArray(kBytes, 0));
        return path;
    }

    PlaylistDAO& playlistDao() {
        return m_pTrackCollectionManager->internalCollection()->getPlaylistDAO();
    }

    QList<TrackId> queue() {
        return playlistDao().getTrackIdsInPlaylistOrder(
                playlistDao().getPlaylistIdFromName(AUTODJ_TABLE));
    }

    int queryInt(const QString& statement) {
        QSqlQuery query(m_pTrackCollectionManager->internalCollection()->database());
        EXPECT_TRUE(query.exec(statement));
        return query.next() ? query.value(0).toInt() : -1;
    }

    // Run an action, answer its confirmation dialogs, and count them.
    int runAndAnswer(const std::function<void()>& action, const Respond& respond) {
        int dialogs = 0;
        // Answer each dialog only once. A key press clicks its button after a
        // delay on macOS, and repeating the key would restart that delay.
        QPointer<QMessageBox> pAnswered;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&] {
            auto* pDialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!pDialog || pDialog == pAnswered) {
                return;
            }
            ++dialogs;
            pAnswered = pDialog;
            EXPECT_EQ(QMessageBox::Cancel,
                    pDialog->standardButton(pDialog->defaultButton()));
            EXPECT_FALSE(pDialog->checkBox()->isChecked());
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
            EXPECT_TRUE(pDialog->testOption(QMessageBox::Option::DontUseNativeDialog));
#endif
            respond(pDialog);
        });
        QTimer watchdog;
        watchdog.setSingleShot(true);
        QObject::connect(&watchdog, &QTimer::timeout, [] {
            ADD_FAILURE() << "Confirmation dialog did not finish";
            if (auto* pDialog = qobject_cast<QMessageBox*>(
                        QApplication::activeModalWidget())) {
                pDialog->reject();
            }
        });
        watchdog.start(5000);
        timer.start(5);
        action();
        return dialogs;
    }

    static void clickCancel(QMessageBox* pDialog) {
        pDialog->button(QMessageBox::Cancel)->click();
    }

    static void clickOk(QMessageBox* pDialog) {
        pDialog->button(QMessageBox::Ok)->click();
    }

    bool confirm(Location location) {
        return WTrackMenu::confirmAutoDJReplace(playlistDao(), location);
    }

    void replaceFromSidebar(LibraryFeature* pFeature, const QModelIndex& index) {
        bool triggered = false;
        QTimer::singleShot(0, [&] {
            auto* pMenu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            ASSERT_NE(nullptr, pMenu);
            pMenu->close();
            for (QAction* pAction : pMenu->actions()) {
                if (pAction->text() == kReplaceActionText) {
                    triggered = true;
                    pAction->trigger();
                    return;
                }
            }
        });
        pFeature->onRightClickChild(QPoint(), index);
        EXPECT_TRUE(triggered);
    }

    QModelIndex playlistIndex(PlaylistFeature* pFeature, const QString& name) {
        const auto* pModel = pFeature->sidebarModel();
        for (int row = 0; row < pModel->rowCount(); ++row) {
            const QModelIndex index = pModel->index(row, 0);
            if (index.data().toString().startsWith(name)) {
                return index;
            }
        }
        ADD_FAILURE() << "No playlist " << name.toStdString();
        return {};
    }

    std::shared_ptr<EffectsManager> m_pEffectsManager;
    std::shared_ptr<mixxx::ControlIndicatorTimer> m_pControlIndicatorTimer;
    std::shared_ptr<EngineMixer> m_pEngine;
    std::shared_ptr<SoundManager> m_pSoundManager;
    std::shared_ptr<PlayerManager> m_pPlayerManager;
    std::unique_ptr<TrackCollectionManager> m_pTrackCollectionManager;
    std::shared_ptr<RecordingManager> m_pRecordingManager;
    std::shared_ptr<Library> m_pLibrary;

    QTemporaryDir m_directory;
    QList<TrackId> m_trackIds;
    QList<TrackId> m_originalQueue;
    QList<TrackId> m_replacement;
    int m_sourcePlaylist = kInvalidPlaylistId;
};

TEST_F(AutoDJQueueConfirmationTest, CancelButtonDoesNotSaveTheOptOut) {
    bool confirmed = true;
    EXPECT_EQ(1, runAndAnswer([&] { confirmed = confirm(Location::REPLACE); }, [](auto* pDialog) {
        pDialog->checkBox()->setChecked(true);
        clickCancel(pDialog); }));
    EXPECT_FALSE(confirmed);
    EXPECT_EQ(1, runAndAnswer([&] { confirmed = confirm(Location::REPLACE); }, clickCancel));
    EXPECT_FALSE(confirmed);
}

TEST_F(AutoDJQueueConfirmationTest, KeysAndRejectionDoNotConfirm) {
    const QList<Respond> responses{
            [](auto* pDialog) { QTest::keyClick(pDialog, Qt::Key_Escape); },
            [](auto* pDialog) { QTest::keyClick(pDialog, Qt::Key_Return); },
            [](auto* pDialog) { pDialog->close(); },
            [](auto* pDialog) { pDialog->reject(); }};
    int number = 0;
    for (const auto& respond : responses) {
        SCOPED_TRACE(++number);
        bool confirmed = true;
        EXPECT_EQ(1, runAndAnswer([&] { confirmed = confirm(Location::REPLACE); }, respond));
        EXPECT_FALSE(confirmed);
    }
}

TEST_F(AutoDJQueueConfirmationTest, AcceptedOptOutSkipsLaterDialogs) {
    bool confirmed = false;
    EXPECT_EQ(1, runAndAnswer([&] { confirmed = confirm(Location::REPLACE); }, [](auto* pDialog) {
        pDialog->checkBox()->setChecked(true);
        clickOk(pDialog); }));
    EXPECT_TRUE(confirmed);
    EXPECT_EQ(0, runAndAnswer([&] { confirmed = confirm(Location::REPLACE); }, clickCancel));
    EXPECT_TRUE(confirmed);
}

TEST_F(AutoDJQueueConfirmationTest, EmptyQueueDoesNotPrompt) {
    playlistDao().clearAutoDJQueue();
    bool confirmed = false;
    EXPECT_EQ(0, runAndAnswer([&] { confirmed = confirm(Location::REPLACE); }, clickCancel));
    EXPECT_TRUE(confirmed);
}

TEST_F(AutoDJQueueConfirmationTest, TrackMenu) {
    PlaylistTableModel model(nullptr, m_pTrackCollectionManager.get(), "mixxx.db.model.test");
    model.selectPlaylist(m_sourcePlaylist);
    model.select();
    WTrackMenu menu(nullptr, m_pConfig, m_pLibrary.get(), WTrackMenu::Feature::All, &model);
    menu.loadTrackModelIndices({model.index(0, 0), model.index(1, 0)});
    QAction* pReplace = nullptr;
    for (QAction* pAction : menu.findChildren<QAction*>()) {
        if (pAction->text() == kReplaceActionText) {
            pReplace = pAction;
        }
    }
    ASSERT_NE(nullptr, pReplace);

    const QString isHidden = QStringLiteral("SELECT mixxx_deleted FROM library WHERE id=%1")
                                     .arg(m_trackIds[2].toString());
    // Mark the track as hidden without removing it from the source playlist.
    queryInt(QStringLiteral("UPDATE library SET mixxx_deleted=1 WHERE id=%1")
                    .arg(m_trackIds[2].toString()));
    ASSERT_EQ(1, queryInt(isHidden));

    EXPECT_EQ(1, runAndAnswer([&] { pReplace->trigger(); }, clickCancel));
    EXPECT_EQ(m_originalQueue, queue());
    EXPECT_EQ(1, queryInt(isHidden));

    EXPECT_EQ(1, runAndAnswer([&] { pReplace->trigger(); }, clickOk));
    EXPECT_EQ(m_replacement, queue());
    EXPECT_EQ(0, queryInt(isHidden));
}

TEST_F(AutoDJQueueConfirmationTest, ControllerAndTrackTable) {
    WLibrary widget(nullptr);
    ConfigObject<ConfigValueKbd> keyboardConfig{QString()};
    KeyboardEventFilter keyboard(&keyboardConfig);
    m_pLibrary->bindLibraryWidget(&widget, &keyboard);
    auto* pView = widget.findChild<WTrackTableView*>();
    ASSERT_NE(nullptr, pView);
    widget.setCurrentWidget(pView);
    PlaylistTableModel model(nullptr, m_pTrackCollectionManager.get(), "mixxx.db.model.test");
    model.selectPlaylist(m_sourcePlaylist);
    model.select();
    pView->loadTrackModel(&model);

    const ConfigKey key("[Library]", "AutoDjAddReplace");
    const auto pressButton = [&] {
        ControlObject::set(key, 1);
        QApplication::processEvents();
        ControlObject::set(key, 0);
    };

    pView->clearSelection();
    EXPECT_EQ(0, runAndAnswer(pressButton, clickOk));
    EXPECT_EQ(m_originalQueue, queue());

    pView->selectAll();
    EXPECT_EQ(1, runAndAnswer(pressButton, clickCancel));
    EXPECT_EQ(m_originalQueue, queue());

    pView->selectAll();
    EXPECT_EQ(1, runAndAnswer(pressButton, clickOk));
    EXPECT_EQ(m_replacement, queue());

    playlistDao().clearAutoDJQueue();
    playlistDao().addTracksToAutoDJQueue({m_trackIds[0]}, Location::BOTTOM);
    pView->selectAll();
    EXPECT_EQ(0, runAndAnswer([&] { pView->addToAutoDJTop(); }, clickCancel));
    EXPECT_EQ((QList<TrackId>{m_trackIds[2], m_trackIds[3], m_trackIds[0]}), queue());
    pView->selectAll();
    EXPECT_EQ(0, runAndAnswer([&] { pView->addToAutoDJBottom(); }, clickCancel));
    EXPECT_EQ((QList<TrackId>{m_trackIds[2],
                      m_trackIds[3],
                      m_trackIds[0],
                      m_trackIds[2],
                      m_trackIds[3]}),
            queue());
}

TEST_F(AutoDJQueueConfirmationTest, PlaylistSidebar) {
    PlaylistFeature feature(m_pLibrary.get(), m_pConfig);
    const auto replace = [&](const QString& name) {
        replaceFromSidebar(&feature, playlistIndex(&feature, name));
    };

    EXPECT_EQ(1, runAndAnswer([&] { replace("source"); }, clickCancel));
    EXPECT_EQ(m_originalQueue, queue());

    EXPECT_EQ(1, runAndAnswer([&] { replace("source"); }, clickOk));
    EXPECT_EQ(m_replacement, queue());
}

TEST_F(AutoDJQueueConfirmationTest, ExternalPlaylistSidebar) {
    // The external file is not yet part of the Mixxx library.
    QSqlQuery query(m_pTrackCollectionManager->internalCollection()->database());
    ASSERT_TRUE(query.exec(
            QStringLiteral("INSERT INTO itunes_library (id,title,location) "
                           "VALUES (1,'external','%1')")
                    .arg(createSilentFile(9))));
    ASSERT_TRUE(query.exec("INSERT INTO itunes_playlists (id,name) VALUES (1,'p'),(2,'empty')"));
    ASSERT_TRUE(query.exec(
            "INSERT INTO itunes_playlist_tracks (playlist_id,track_id,position) "
            "VALUES (1,1,1)"));

    ITunesFeature feature(m_pLibrary.get(), m_pConfig);
    TreeItemModel sidebarModel;
    auto pRoot = TreeItem::newRoot(&feature);
    pRoot->appendChild("p", 1);
    pRoot->appendChild("empty", 2);
    sidebarModel.setRootItem(std::move(pRoot));

    const QString countTracks = QStringLiteral("SELECT count(*) FROM library");
    const int tracks = queryInt(countTracks);
    const auto replace = [&](int row) {
        replaceFromSidebar(&feature, sidebarModel.index(row, 0));
    };

    EXPECT_EQ(1, runAndAnswer([&] { replace(0); }, clickCancel));
    EXPECT_EQ(m_originalQueue, queue());

    EXPECT_EQ(0, runAndAnswer([&] { replace(1); }, clickOk));
    EXPECT_EQ(m_originalQueue, queue());

    EXPECT_EQ(1, runAndAnswer([&] { replace(0); }, clickOk));
    EXPECT_EQ(tracks + 1, queryInt(countTracks));
    ASSERT_EQ(1, queue().size());
    EXPECT_FALSE(m_trackIds.contains(queue().first()));
}
