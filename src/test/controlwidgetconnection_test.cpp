#include "widget/controlwidgetconnection.h"

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QThread>
#include <QWidget>
#include <memory>

#include "control/controlobject.h"
#include "control/controlproxy.h"
#include "util/valuetransformer.h"
#include "widget/wbasewidget.h"

namespace {

class ConnectedWidget : public QWidget, public WBaseWidget {
  public:
    ConnectedWidget()
            : WBaseWidget(this) {
    }

    void onConnectedControlChanged(double dParameter, double) override {
        m_lastParameter = dParameter;
    }

    double m_lastParameter = -1.0;
};

} // namespace

class ControlWidgetConnectionTest : public ::testing::Test {
  public:
    ControlObject control = ConfigKey(QStringLiteral("[Test]"), QStringLiteral("value"));
    ConnectedWidget widget;

    ControlWidgetConnectionTest() {
        widget.addConnection(
                std::make_unique<ControlParameterWidgetConnection>(
                        &widget,
                        control.getKey(),
                        nullptr,
                        ControlParameterWidgetConnection::DIR_FROM_AND_TO_WIDGET,
                        ControlParameterWidgetConnection::EMIT_ON_PRESS_AND_RELEASE),
                WBaseWidget::ConnectionSide::Left);
    }
};

TEST_F(ControlWidgetConnectionTest, ShowsCurrentValueAfterDelayedChange) {
    // A change from another thread, e.g. the engine, is queued for this thread.
    std::unique_ptr<QThread> pThread(QThread::create([this] {
        control.set(0.2);
    }));
    pThread->start();
    pThread->wait();

    // The control is set again here before the queued change is delivered.
    ControlProxy proxy(control.getKey());
    proxy.set(0.5);
    EXPECT_DOUBLE_EQ(0.5, widget.m_lastParameter);

    QCoreApplication::processEvents();
    EXPECT_DOUBLE_EQ(0.5, widget.m_lastParameter);
}
