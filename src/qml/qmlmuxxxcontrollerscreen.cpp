#include "qml/qmlmuxxxcontrollerscreen.h"

#include <QSGNode>
#include <QSGSimpleRectNode>

#include "moc_qmlmuxxxcontrollerscreen.cpp"

namespace muxxx {
namespace qml {

QmlMuxxxControllerScreen::QmlMuxxxControllerScreen(QQuickItem* parent)
        : QQuickItem(parent) {
}

void QmlMuxxxControllerScreen::setTransform(const QJSValue& value) {
    if (!value.isCallable()) {
        return;
    }
    m_transformFunc = value;
    emit transformChanged();
}

void QmlMuxxxControllerScreen::setInit(const QJSValue& value) {
    if (!value.isCallable()) {
        return;
    }
    m_initFunc = value;
    emit initChanged();
}

void QmlMuxxxControllerScreen::setShutdown(const QJSValue& value) {
    if (!value.isCallable()) {
        return;
    }
    m_shutdownFunc = value;
    emit shutdownChanged();
}

} // namespace qml
} // namespace muxxx
