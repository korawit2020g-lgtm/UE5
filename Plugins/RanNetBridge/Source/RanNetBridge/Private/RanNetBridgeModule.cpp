#include "Modules/ModuleManager.h"

class FRanNetBridgeModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FRanNetBridgeModule, RanNetBridge)
