#pragma once
#include <QString>
struct HardwareInfo { qint64 totalMb=0,availableMb=0; int threads=1; };
struct ConfigRecommendation { int memoryMb=2048,maxPlayers=10,viewDistance=8,simulationDistance=6;QString explanation;bool constrained=false;};
class AutoConfig {
public:
    static HardwareInfo hardware();
    static ConfigRecommendation recommend(const HardwareInfo &,const QString &core,const QString &game,int modCount=0);
};
