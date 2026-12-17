#pragma once

#include "CoreMinimal.h"

class ARanPlayerController;

class RANNETBRIDGE_API FRanPhaseGAudit
{
public:
	static void Tick(ARanPlayerController* PC, float DeltaTime);
	static void RunAudit(ARanPlayerController* PC);
	static bool OpenWindowForAudit(ARanPlayerController* PC, const FString& WindowKey);
	static bool HandleStep10Command(ARanPlayerController* PC, const FString& CmdLine, const FString& QaRole, TFunctionRef<void(const FString&)> AuditFn);
};
