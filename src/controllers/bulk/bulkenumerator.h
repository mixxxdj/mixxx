#pragma once

#include <QList>
#include <QPair>
#include <QSet>
#include <cstdint>

#include "controllers/controllerenumerator.h"

struct libusb_context;

/// USB vendor id and product id of a bulk device
using BulkDeviceId = QPair<std::uint16_t, std::uint16_t>;

/// Locate supported USB bulk controllers
class BulkEnumerator : public ControllerEnumerator {
    Q_OBJECT
  public:
    explicit BulkEnumerator(QSet<BulkDeviceId> supportedDevices);
    ~BulkEnumerator() override;

    QList<Controller*> queryDevices() override;

  private:
    QList<Controller*> m_devices;
    const QSet<BulkDeviceId> m_supportedDevices;
#ifndef __ANDROID__
    libusb_context* m_pContext;
#endif

    bool is_interesting(std::uint16_t idVendor, std::uint16_t idProduct);
};
