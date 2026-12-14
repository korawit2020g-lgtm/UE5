#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RanNetBridgeSubsystem.h"
#include "RanNetTestActor.generated.h"

/**
 * Live Visual World Sync Controller:
 * - Connects LoginServer -> AgentServer -> FieldServer (jv111)
 * - Teleports the UE5 Player Pawn to the exact live RAN spawn position on w_school_01
 * - Spawns 3D markers + floating labels for nearby Monsters/NPCs (DROP_CROW)
 * - Continuously syncs UE5 Player Pawn movement (WASD) back to FieldServer via NET_MSG_GCTRL_GOTO
 */
UCLASS()
class RANNETBRIDGE_API ARanNetTestActor : public AActor
{
	GENERATED_BODY()

public:
	ARanNetTestActor();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	FString LoginServerIP = TEXT("140.99.98.179");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	int32 LoginServerPort = 7001;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	int32 PatchVersion = 83;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	int32 GameVersion = 1051;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	FString TestUserId = TEXT("jv111");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	FString TestPassword = TEXT("123456");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	FVector MapOrigin = FVector(0.0, 0.0, 2500.0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	float MapScale = 500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	bool bAutoLoginToFirstAgent = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	bool bAutoJoinFirstCharacter = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RanNetTest")
	bool bSyncPlayerMovementToServer = true;

	virtual void Tick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void HandleStatusChanged(const FString& StatusMessage);

	UFUNCTION()
	void HandleServerListReceived(const TArray<FRanGameServerInfo>& Servers);

	UFUNCTION()
	void HandleCharacterIdsReceived(const TArray<int32>& CharacterIds);

	UFUNCTION()
	void HandleJoinedWorld(int32 GaeaID, int32 MapMainID, int32 MapSubID, FVector RanWorldPos);

	UFUNCTION()
	void HandleCrowSpawned(const FRanCrowInfo& CrowInfo);

	UFUNCTION()
	void HandlePlayerSpawned(const FString& PlayerName);

	bool bJoinedWorld = false;
	float MoveSyncAccumulator = 0.0f;
	FVector LastSyncedUnrealPos = FVector::ZeroVector;
	TMap<int32, TWeakObjectPtr<AActor>> SpawnedCrowMarkers;
};
