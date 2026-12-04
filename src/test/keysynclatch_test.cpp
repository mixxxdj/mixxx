#include "control/controlobject.h"
#include "control/controlpushbutton.h"
#include "test/mockedenginebackendtest.h"

class KeySyncLatchTest : public MockedEngineBackendTest {
};

TEST_F(KeySyncLatchTest, SyncKeyUsesTheBeatSyncHoldMode) {
    auto* pButton = qobject_cast<ControlPushButton*>(
            ControlObject::getControl(ConfigKey(m_sGroup1, "sync_key")));
    ASSERT_NE(nullptr, pButton);
    EXPECT_EQ(mixxx::control::ButtonMode::LongPressLatching, pButton->getButtonMode());
}

TEST_F(KeySyncLatchTest, SettingSyncKeyOnLeavesItOn) {
    ControlObject::set(ConfigKey(m_sGroup1, "sync_key"), 1.0);
    EXPECT_DOUBLE_EQ(1.0, ControlObject::get(ConfigKey(m_sGroup1, "sync_key")));

    ControlObject::set(ConfigKey(m_sGroup1, "sync_key"), 0.0);
    EXPECT_DOUBLE_EQ(0.0, ControlObject::get(ConfigKey(m_sGroup1, "sync_key")));
}
