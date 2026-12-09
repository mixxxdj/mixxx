#pragma once

#include <QOpenGLWidget>

#include "widget/trackdroptarget.h"

class WOpenGLWidget : public QOpenGLWidget {
  public:
    WOpenGLWidget(QWidget* parent);

    inline void setTrackDropTarget(TrackDropTarget* pTarget) {
        m_pTrackDropTarget = pTarget;
    }

    inline TrackDropTarget* trackDropTarget() const {
        return m_pTrackDropTarget;
    }

    bool isContextValid() const;
    inline bool shouldRender() const {
        // isValid() checks if all resources are valid,
        // and if the widget is visible
        return isValid();
    }

    inline QPaintDevice* paintDevice() {
        return this;
    }

  private:
    TrackDropTarget* m_pTrackDropTarget;
};

