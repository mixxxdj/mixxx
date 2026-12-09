#include "widget/wglwidgetqglwidget.h"

#include <QOpenGLContext>

#include "waveform/waveformwidgetfactory.h"

WOpenGLWidget::WOpenGLWidget(QWidget* parent)
            : QOpenGLWidget(parent) {
    setFormat(WaveformWidgetFactory::getSurfaceFormat());
    setAttribute(Qt::WA_AlwaysStackOnTop);
}

bool WOpenGLWidget::isContextValid() const {
    return context() && context()->isValid();
}
