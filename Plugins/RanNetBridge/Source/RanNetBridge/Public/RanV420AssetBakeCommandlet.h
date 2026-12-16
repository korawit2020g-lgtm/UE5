#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "RanV420AssetBakeCommandlet.generated.h"

/**
 * Offline UE 5.8.4 Editor Asset Baker for UEZEST v4.2.0 ("Style #3" Full AAA Visual Upgrade).
 * Usage:
 *   UnrealEditor-Cmd.exe UEZEST.uproject -run=RanV420AssetBake -Step=M1 -nop4 -unattended -nosplash
 *   Steps: ExportPbrSources | ImportPbrMaps | M1 | M2 | M3 | DumpBossRefSkel | DumpBossRefSkels | All (with optional -DryRun)
 */
UCLASS()
class RANNETBRIDGE_API URanV420AssetBakeCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	URanV420AssetBakeCommandlet();

	virtual int32 Main(const FString& Params) override;
};
