#pragma once
#include <QString>

namespace DesktopSettings {
bool startsAtLogin();
bool setStartsAtLogin(bool enabled);
QString preferredFont(const QString &id);
QString launchCommand();
}
