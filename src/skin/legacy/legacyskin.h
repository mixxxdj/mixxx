#pragma once

#include <QFileInfo>
#include <QList>
#include <QPixmap>
#include <QString>

#include "skin/skin.h"

class QScreen;
class QDir;

namespace muxxx {
namespace skin {
namespace legacy {

class LegacySkin : public muxxx::skin::Skin {
  public:
    LegacySkin() = default;
    LegacySkin(const QFileInfo& path);

    static SkinPointer fromDirectory(const QDir& dir);

    muxxx::skin::SkinType type() const override {
        return muxxx::skin::SkinType::Legacy;
    };
    bool isValid() const override;
    QFileInfo path() const override;
    QPixmap preview(const QString& schemeName) const override;

    QString name() const override;
    QString description() const override;
    QList<QString> colorschemes() const override;

    bool fitsScreenSize(const QScreen& screen) const override;
    LaunchImage* loadLaunchImage(QWidget* pParent, UserSettingsPointer pConfig) const override;
    QWidget* loadSkin(QWidget* pParent,
            UserSettingsPointer pConfig,
            QSet<ControlObject*>* pSkinCreatedControls,
            muxxx::CoreServices* pCoreServices) const override;

  private:
    QFileInfo skinFile() const;

    QFileInfo m_path;
};

} // namespace legacy
} // namespace skin
} // namespace muxxx
