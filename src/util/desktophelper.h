#pragma once

#include <QUrl>
#include <QtGlobal>

namespace muxxx {

class DesktopHelper {
public:
   static void openInFileBrowser(const QStringList& paths);

   static bool openUrl(const QUrl& url);
};

} // namespace muxxx
