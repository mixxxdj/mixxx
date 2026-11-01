#include "controllers/controllermappinginfo.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QXmlStreamReader>

Q_LOGGING_CATEGORY(kLogger, "controllers.mappinginfo")

namespace {
// Sanitize a string to a version number, often extracted from the XML property,
// which aims to contain a Mixxx version, from which a given mapping is
// supported. In the current official mapping included in the code base, we have
// a variety of format such as "1.0.0" (correct semver), "2.4" (partial semver),
// "1.7.0+", "1.10.0-beta1+" or ""  (invalid semver)
QVersionNumber sanitizeVersion(QString rawVersion) {
    return !rawVersion.isEmpty()
            ? QVersionNumber::fromString(rawVersion.remove(QChar('+')))
            : QVersionNumber();
}
} // namespace

bool operator==(const BulkEndpointInfo& a, const BulkEndpointInfo& b) {
    return a.direction == b.direction &&
            a.address == b.address &&
            a.length == b.length;
}

size_t qHash(const BulkEndpointInfo& endpoint) {
    return qHash(endpoint.direction) +
            qHash(endpoint.address) +
            qHash(endpoint.length);
}

bool operator==(const BulkInterfaceInfo& a, const BulkInterfaceInfo& b) {
    return a.number == b.number &&
            a.endpoints == b.endpoints;
}

size_t qHash(const BulkInterfaceInfo& bulkInterface) {
    size_t hash = qHash(bulkInterface.number);

    for (const auto& endpoint : bulkInterface.endpoints) {
        hash += qHash(endpoint);
    }

    return hash;
}

bool operator==(const ProductInfo& a, const ProductInfo& b) {
    return a.protocol == b.protocol &&
            a.vendor_id == b.vendor_id &&
            a.product_id == b.product_id &&
            a.interface_number == b.interface_number &&
            a.usage_page == b.usage_page &&
            a.usage == b.usage &&
            a.in_epaddr == b.in_epaddr &&
            a.in_length == b.in_length &&
            a.out_epaddr == b.out_epaddr &&
            a.bulkInterfaces == b.bulkInterfaces;
}

size_t qHash(const ProductInfo& product) {
    size_t hash = qHash(product.protocol) +
            qHash(product.vendor_id) +
            qHash(product.product_id) +
            qHash(product.interface_number) +
            qHash(product.usage_page) +
            qHash(product.usage) +
            qHash(product.in_epaddr) +
            qHash(product.in_length) +
            qHash(product.out_epaddr);
    for (const auto& bulkInterface : product.bulkInterfaces) {
        hash += qHash(bulkInterface);
    }

    return hash;
}

QDebug operator<<(QDebug dbg, const ProductInfo& product) {
    dbg << QStringLiteral(
            "ProductInfo<protocol=%1, friendlyName=%2, vendor_id=%3, "
            "product_id=%4, interface_number=%5>")
                    .arg(product.protocol,
                            product.friendlyName,
                            product.vendor_id,
                            product.product_id,
                            product.interface_number);
    return dbg;
}

MappingInfo::MappingInfo(const QFileInfo& fileInfo) {
    // Parse only the <info> header section from a controller description XML file
    // using a streaming parser to avoid loading/parsing the entire (potentially
    // very large) XML file.
    // Contents parsed by xml path:
    // MixxxControllerPreset The minimum supported Mixxx version
    // info.name             Mapping name, used for drop down menus in dialogs
    // info.author           Mapping author
    // info.description      Mapping description
    // info.forums           Link to mixxx forum discussion for the mapping
    // info.wiki             Link to mixxx wiki for the mapping
    // info.devices.product  List of device matches, specific to device type
    m_path = fileInfo.absoluteFilePath();
    m_dirPath = fileInfo.dir().absolutePath();

    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qCWarning(kLogger) << "ERROR opening" << m_path;
        return;
    }

    QXmlStreamReader xml(&file);
    bool inInfo = false;
    bool inInfoDevices = false;
    int xmlHierachyDepth = 0;

    while (!xml.atEnd()) {
        QXmlStreamReader::TokenType token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            ++xmlHierachyDepth;
            const QStringView xmlElementName = xml.name();

            // Accept info block only as a top-level child of the document root
            // root element will have depth == 1, so its direct children have depth == 2
            if (!inInfo && xmlElementName == QStringLiteral("info") && xmlHierachyDepth == 2) {
                inInfo = true;
                // We've found the info block; set valid now and start parsing children
                m_valid = true;
                continue;
            }

            // Parse simple info children when inside the info block
            if (inInfo) {
                if (!inInfo && xmlElementName == QStringLiteral("info") && xmlHierachyDepth == 2) {
                    m_name = xml.readElementText();
                    continue;
                } else if (xmlElementName == QStringLiteral("author")) {
                    m_author = xml.readElementText();
                    continue;
                } else if (xmlElementName == QStringLiteral("description")) {
                    m_description = xml.readElementText();
                    continue;
                } else if (xmlElementName == QStringLiteral("forums")) {
                    m_forumlink = xml.readElementText();
                    continue;
                } else if (xmlElementName == QStringLiteral("wiki")) {
                    m_wikilink = xml.readElementText();
                    continue;
                } else if (xmlElementName == QStringLiteral("devices")) {
                    // Enter devices block
                    inInfoDevices = true;
                    continue;
                } else if (inInfoDevices && xmlElementName == QStringLiteral("product")) {
                    QXmlStreamAttributes xmlElementAttributes = xml.attributes();
                    ProductInfo product;
                    QStringView protocol = xmlElementAttributes
                                                   .value(QStringLiteral("protocol"));

                    if (protocol == QStringLiteral("hid")) {
                        product = parseHIDProduct(xml.attributes());
                    } else if (protocol == QStringLiteral("bulk")) {
                        // Consumes the whole <product> element including its
                        // end element, which is not seen by this loop then
                        product = parseBulkProduct(xml);
                        --xmlHierachyDepth;
                    } else if (protocol == QStringLiteral("midi")) {
                        qCInfo(kLogger) << "MIDI product info parsing not yet implemented";
                    } else {
                        qCCritical(kLogger)
                                << "Product info element contains missing or "
                                   "invalid protocol attribute";
                    }

                    if (!product.protocol.isEmpty()) {
                        m_products.append(std::move(product));
                    }
                    continue;
                }
            }

            if (xmlElementName == QStringLiteral("MixxxControllerPreset") &&
                    xmlHierachyDepth == 1) {
                QXmlStreamAttributes xmlElementAttributes = xml.attributes();
                auto mixxxVersion =
                        xmlElementAttributes
                                .value(QStringLiteral("mixxxVersion"))
                                .toString();
                m_mixxxVersion = sanitizeVersion(mixxxVersion);
            }

        } else if (token == QXmlStreamReader::EndElement) {
            const QString name = xml.name().toString();

            if (inInfoDevices && name == QStringLiteral("devices")) {
                inInfoDevices = false;
                --xmlHierachyDepth;
                continue;
            }
            if (inInfo && name == QStringLiteral("info")) {
                // End of info block; we stop file-reading/parsing entirely
                // Stopping here saves several hundreds milliseconds of startup time
                break;
            }

            --xmlHierachyDepth;
        }
    }

    if (xml.hasError()) {
        qCWarning(kLogger) << "ERROR parsing" << m_path << ":" << xml.errorString();
    }

    file.close();

    if (m_name.isEmpty()) {
        m_name = fileInfo.baseName();
    }
}

ProductInfo MappingInfo::parseBulkProduct(QXmlStreamReader& xml) {
    // Bulk device <product> element parsing. Example of valid element:
    //   <product protocol="bulk" vendor_id="0x17cc" product_id="0x2305">
    //       <interface number="0x00">
    //           <endpoint direction="in" address="0x81" length="32" />
    //           <endpoint direction="in" address="0x84" length="32" />
    //           <endpoint direction="out" address="0x01" length="32" />
    //       </interface>
    //   </product>
    // The flat in_epaddr, in_length, out_epaddr and interface_number
    // attributes are still accepted.
    // All number strings must be hex prefixed with 0x, except lengths which are decimal.
    const QXmlStreamAttributes xmlElementAttributes = xml.attributes();

    ProductInfo productInfo;
    productInfo.protocol = xmlElementAttributes.value(QStringLiteral("protocol")).toString();
    productInfo.vendor_id = xmlElementAttributes.value(QStringLiteral("vendor_id")).toString();
    productInfo.product_id = xmlElementAttributes.value(QStringLiteral("product_id")).toString();
    // Check for HID-specific attributes which are not allowed for bulk protocol
    if (xmlElementAttributes.hasAttribute(QStringLiteral("usage_page"))) {
        qCCritical(kLogger) << "Product info element for bulk contains "
                               "unallowed UsagePage attribute";
    }
    if (xmlElementAttributes.hasAttribute(QStringLiteral("usage"))) {
        qCCritical(kLogger) << "Product info element for bulk contains unallowed Usage attribute";
    }
    productInfo.in_epaddr = xmlElementAttributes.value(QStringLiteral("in_epaddr")).toString();
    productInfo.in_length = xmlElementAttributes.value(QStringLiteral("in_length")).toString();
    productInfo.out_epaddr = xmlElementAttributes.value(QStringLiteral("out_epaddr")).toString();
    productInfo.interface_number =
            xmlElementAttributes.value(QStringLiteral("interface_number"))
                    .toString();
    productInfo.friendlyName = xmlElementAttributes.value("friendly_name").toString();
    productInfo.visualUrl = QUrl(xmlElementAttributes.value("image").toString());

    while (xml.readNextStartElement()) {
        if (xml.name() != QStringLiteral("interface")) {
            xml.skipCurrentElement();
            continue;
        }

        BulkInterfaceInfo interfaceInfo;
        interfaceInfo.number = xml.attributes().value(QStringLiteral("number")).toString();

        while (xml.readNextStartElement()) {
            if (xml.name() != QStringLiteral("endpoint")) {
                xml.skipCurrentElement();
                continue;
            }

            const QXmlStreamAttributes endpointAttributes = xml.attributes();
            BulkEndpointInfo endpointInfo;

            endpointInfo.direction =
                    endpointAttributes.value(QStringLiteral("direction"))
                            .toString();

            endpointInfo.address = endpointAttributes.value(QStringLiteral("address")).toString();
            endpointInfo.length = endpointAttributes.value(QStringLiteral("length")).toString();

            if (endpointInfo.direction != QStringLiteral("in") &&
                    endpointInfo.direction != QStringLiteral("out")) {
                qCWarning(kLogger) << "Bulk endpoint" << endpointInfo.address
                                   << "has invalid direction" << endpointInfo.direction;
            }

            interfaceInfo.endpoints.append(std::move(endpointInfo));
            xml.skipCurrentElement();
        }

        productInfo.bulkInterfaces.append(std::move(interfaceInfo));
    }

    return productInfo;
}

ProductInfo MappingInfo::parseHIDProduct(const QXmlStreamAttributes& xmlElementAttributes) {
    // HID device <product> element parsing. Example of valid element:
    //   <product protocol="hid" vendor_id="0x1" product_id="0x2" usage_page="0x3" usage="0x4" interface_number="0x3" />
    // All number strings must be hex prefixed with 0x

    ProductInfo productInfo;
    productInfo.protocol = xmlElementAttributes.value(QStringLiteral("protocol")).toString();
    productInfo.vendor_id = xmlElementAttributes.value(QStringLiteral("vendor_id")).toString();
    productInfo.product_id = xmlElementAttributes.value(QStringLiteral("product_id")).toString();
    productInfo.usage_page = xmlElementAttributes.value(QStringLiteral("usage_page")).toString();
    productInfo.usage = xmlElementAttributes.value(QStringLiteral("usage")).toString();
    // Check for bulk-specific attributes which are not allowed for hid protocol
    if (xmlElementAttributes.hasAttribute(QStringLiteral("in_epaddr"))) {
        qCCritical(kLogger) << "Product info element for hid contains "
                               "unallowed in_epaddr attribute";
    }
    if (xmlElementAttributes.hasAttribute(QStringLiteral("out_epaddr"))) {
        qCCritical(kLogger) << "Product info element for hid contains "
                               "unallowed out_epaddr attribute";
    }
    productInfo.interface_number =
            xmlElementAttributes.value(QStringLiteral("interface_number"))
                    .toString();
    return productInfo;
}
