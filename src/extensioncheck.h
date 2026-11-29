#pragma once
#include "modscanner.h"
#include "servermanager.h"
struct ExtensionCompatibility { bool compatible=true,forceAllowed=true;QString warning; };
class ExtensionCheck {
public:
    static ExtensionCompatibility check(const ModInfo &,const ServerProfile &,const QStringList &availablePlugins={});
};
