#pragma once

#include <QApplication>

#include "util/duration.h"

class ControlProxy;

class MuxxxApplication : public QApplication {
    Q_OBJECT
  public:
    MuxxxApplication(int& argc, char** argv);
    ~MuxxxApplication() override = default;

    bool notify(QObject*, QEvent*) override;

    void setNotifyWarningThreshold(int threshold);

  private:
    bool touchIsRightButton();
    void registerMetaTypes();

    int m_rightPressedButtons;
    ControlProxy* m_pTouchShift;
    bool m_isDeveloper;
    muxxx::Duration m_eventNotifyExecTimeWarningThreshold;
};
