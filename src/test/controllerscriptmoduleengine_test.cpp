#include "controllers/scripting/controllerscriptmoduleengine.h"

#include <gtest/gtest.h>

#include <QFile>
#include <QJSEngine>
#include <QTemporaryDir>
#include <memory>

#include "control/controlobject.h"
#include "test/mixxxtest.h"

namespace {
const RuntimeLoggingCategory logger(QStringLiteral("test").toLocal8Bit());
} // namespace

class ControllerScriptModuleEngineTest : public MixxxTest {
  protected:
    void SetUp() override {
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
        GTEST_SKIP() << "ES module mappings require Qt 6.5";
#endif
        ASSERT_TRUE(m_dir.isValid());
        m_pEngine = std::make_unique<ControllerScriptModuleEngine>(nullptr, logger);
        m_pCo = std::make_unique<ControlObject>(ConfigKey("[Test]", "co"));
        m_pShutdownCo = std::make_unique<ControlObject>(ConfigKey("[Test]", "shutdown"));
    }

    void writeFile(const QString& name, const QString& code) {
        QFile file(m_dir.filePath(name));
        ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(code.toUtf8());
    }

    bool load(const QString& entry) {
        m_pEngine->setModuleFileInfo(QFileInfo(m_dir.filePath(entry)));
        return m_pEngine->initialize();
    }

    void shutdown() {
        m_pEngine->shutdown();
    }

    void setSetting(const QString& name, const QJSValue& value) {
        m_pEngine->m_settings.insert(name, value);
    }

    QJSValue mappingInstance() const {
        return m_pEngine->m_mappingInstance;
    }

    QTemporaryDir m_dir;
    std::unique_ptr<ControllerScriptModuleEngine> m_pEngine;
    std::unique_ptr<ControlObject> m_pCo;
    std::unique_ptr<ControlObject> m_pShutdownCo;
};

TEST_F(ControllerScriptModuleEngineTest, lifecycleAndImports) {
    writeFile("value.mjs", "export const value = 42;");
    writeFile("mapping.mjs", R"(
import { engine } from "mixxx";
import { value } from "./value.mjs";
export default class Mapping {
    constructor(options) {
        this.options = options;
        this.value = value;
    }
    init() {
        engine.setValue("[Test]", "co", this.value);
    }
    shutdown() {
        engine.setValue("[Test]", "shutdown", 1);
    }
}
)");
    ASSERT_TRUE(load("mapping.mjs"));
    EXPECT_EQ(42.0, m_pCo->get());
    EXPECT_EQ(QString(), mappingInstance().property("options").property("name").toString());

    shutdown();
    EXPECT_EQ(1.0, m_pShutdownCo->get());
}

TEST_F(ControllerScriptModuleEngineTest, settingsArePassedAndReadable) {
    writeFile("mapping.mjs", R"(
import { engine } from "mixxx";
export default class Mapping {
    constructor(options) {
        engine.setValue("[Test]", "co", options.settings.speed + engine.getSetting("speed"));
    }
}
)");
    setSetting("speed", QJSValue(21));
    ASSERT_TRUE(load("mapping.mjs"));
    EXPECT_EQ(42.0, m_pCo->get());
}

TEST_F(ControllerScriptModuleEngineTest, initAndShutdownAreOptional) {
    writeFile("mapping.mjs", "export default class Mapping {}");
    ASSERT_TRUE(load("mapping.mjs"));
    shutdown();
}

TEST_F(ControllerScriptModuleEngineTest, apiIsImportedNotGlobal) {
    writeFile("mapping.mjs", R"(
import { ColorMapper } from "mixxx";
export default class Mapping {
    constructor() {
        // QJSEngine has no globalThis, so check each name directly.
        this.hasGlobals = typeof engine !== "undefined" ||
                typeof controller !== "undefined" ||
                typeof midi !== "undefined";
        this.importedColorMapper = typeof ColorMapper === "function";
    }
}
)");
    ASSERT_TRUE(load("mapping.mjs"));
    EXPECT_FALSE(mappingInstance().property("hasGlobals").toBool());
    EXPECT_TRUE(mappingInstance().property("importedColorMapper").toBool());
}

TEST_F(ControllerScriptModuleEngineTest, incomingDataReceivesBytes) {
    writeFile("mapping.mjs", R"(
import { engine } from "mixxx";
export default class Mapping {
    constructor() { this.offset = 1000; }
    incomingData(data) { engine.setValue("[Test]", "co", data.length * this.offset + data[1]); }
}
)");
    ASSERT_TRUE(load("mapping.mjs"));
    EXPECT_TRUE(m_pEngine->handleIncomingData(QByteArray("\x01\x07\x03", 3)));
    EXPECT_EQ(3007.0, m_pCo->get());
}

TEST_F(ControllerScriptModuleEngineTest, missingDefaultExportFails) {
    writeFile("mapping.mjs", "export class Mapping {}");
    EXPECT_FALSE(load("mapping.mjs"));
}

TEST_F(ControllerScriptModuleEngineTest, throwingInitFails) {
    writeFile("mapping.mjs", R"(
export default class Mapping {
    init() { throw new Error("init failed"); }
}
)");
    EXPECT_FALSE(load("mapping.mjs"));
}

TEST_F(ControllerScriptModuleEngineTest, syntaxErrorFails) {
    writeFile("mapping.mjs", "export default class {");
    EXPECT_FALSE(load("mapping.mjs"));
}
