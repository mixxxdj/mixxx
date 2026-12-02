#pragma once

#include <gtest/gtest.h>

#include <QDir>
#include <QScopedPointer>
#include <QTemporaryDir>

#include "muxxxapplication.h"
#include "preferences/usersettings.h"

#define EXPECT_QSTRING_EQ(expected, test) EXPECT_STREQ(qPrintable(expected), qPrintable(test))
#define ASSERT_QSTRING_EQ(expected, test) ASSERT_STREQ(qPrintable(expected), qPrintable(test))

namespace {

// We assume that the test folder is a sibling to the src folder
const QString kTestPath = QStringLiteral("../src/test");
const QString kTestFile1 = QStringLiteral("id3-test-data/cover-test-øé~ł€˚-jpg.mp3");
const QString kTestFile2 = QStringLiteral("id3-test-data/cover-test-øé~ł€˚-png.mp3");

} // namespace

class MuxxxTest : public testing::Test {
  public:
    MuxxxTest();
    ~MuxxxTest() override;

    // ApplicationScope creates QApplication as a singleton and keeps
    // it alive during all tests. This prevents issues with creating
    // and destroying the QApplication multiple times in the same process.
    // http://stackoverflow.com/questions/14243858/qapplication-segfaults-in-googletest
    class ApplicationScope final {
      public:
        ApplicationScope(int& argc, char** argv);
        ~ApplicationScope();
    };
    friend class ApplicationScope;

    static const QDir& getOrInitTestDir() {
        if (s_TestDir.path() == ".") {
            s_TestDir.setPath(
                    QDir::cleanPath(ConfigObject<ConfigValue>::computeResourcePath() + kTestPath));
        }
        return s_TestDir;
    }

  protected:
    static QApplication* application() {
        return s_pApplication.data();
    }

    UserSettingsPointer config() const {
        return m_pConfig;
    }

    // Simulate restarting Muxxx by saving and reloading the UserSettings.
    void saveAndReloadConfig();

    QDir getTestDataDir() const {
        return m_testDataDir.path();
    }

    const QDir& getTestDir() const {
        return getOrInitTestDir();
    }

    QString getTestFile(QStringView type) const {
        return getTestDir().filePath(
                QStringLiteral("id3-test-data/cover-test-øé~ł€˚%1").arg(type));
    }

  private:
    static QScopedPointer<MuxxxApplication> s_pApplication;
    static QDir s_TestDir;
    const QTemporaryDir m_testDataDir;

  protected:
    UserSettingsPointer m_pConfig;
};

namespace muxxxtest {

void copyFile(const QString& srcFileName, const QString& dstFileName);

} // namespace muxxxtest
