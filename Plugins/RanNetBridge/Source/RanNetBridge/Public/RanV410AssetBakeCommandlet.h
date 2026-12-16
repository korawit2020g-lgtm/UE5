#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "RanV410AssetBakeCommandlet.generated.h"

/**
 * Offline UE5.8 Editor Asset Baker for UEZEST v4.1.0 (Style #3 & R1 Visual Parity).
 * Usage:
 *   UnrealEditor-Cmd.exe UEZEST.uproject -run=RanV410AssetBake -Step=All -nop4 -unattended -nosplash
 *   (-Step=R1 | R2 | R3 | R4 | All, optional -DryRun)
 */
UCLASS()
class RANNETBRIDGE_API URanV410AssetBakeCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	URanV410AssetBakeCommandlet();

	virtual int32 Main(const FString& Params) override;
};
