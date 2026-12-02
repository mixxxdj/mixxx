#include "controllers/bulk/bulkenumerator.h"

#include <libusb.h>
#include <qglobal.h>


#include "controllers/bulk/bulkcontroller.h"
#include "controllers/bulk/bulksupported.h"
#include "moc_bulkenumerator.cpp"
#include "util/assert.h"

BulkEnumerator::BulkEnumerator()
        : ControllerEnumerator(),
          m_pContext(nullptr) {
    int r;
    r = libusb_init(&m_pContext);
    VERIFY_OR_DEBUG_ASSERT(r == 0) {
        qCritical() << "libusb_init failed" << libusb_error_name(r);
        m_pContext = nullptr;
    }
}

BulkEnumerator::~BulkEnumerator() {
    qDebug() << "Deleting USB Bulk devices...";
    while (m_devices.size() > 0) {
        delete m_devices.takeLast();
    }
    if (m_pContext) {
        libusb_exit(m_pContext);
    }
}

static bool is_interesting(const uint16_t idVendor, const uint16_t idProduct) {
    return std::any_of(std::cbegin(bulk_supported),
            std::cend(bulk_supported),
            [&](const auto& dev) {
                return dev.key.vendor_id == idVendor && dev.key.product_id == idProduct;
            });
}

QList<Controller*> BulkEnumerator::queryDevices() {
    qDebug() << "Scanning USB Bulk devices:";
    VERIFY_OR_DEBUG_ASSERT(m_pContext) {
        return {};
    }
    libusb_device** ppList;
    ssize_t cnt = libusb_get_device_list(m_pContext, &ppList);
    ssize_t i = 0;
    int err = 0;

    for (i = 0; i < cnt; i++) {
        libusb_device* pDevice = ppList[i];
        struct libusb_device_descriptor desc;

        libusb_get_device_descriptor(pDevice, &desc);
        if (is_interesting(desc.idVendor, desc.idProduct)) {
            struct libusb_device_handle* pHandle = nullptr;
            err = libusb_open(pDevice, &pHandle);
            if (err) {
                qWarning() << "Error opening a device:" << libusb_error_name(err);
                continue;
            }

            BulkController* pCurrentDevice =
                    new BulkController(m_pContext, pHandle, &desc);
            m_devices.push_back(pCurrentDevice);
        }
    }
    libusb_free_device_list(ppList, 1);
    return m_devices;
}
