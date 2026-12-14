#include "RanNetTestActor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"

ARanNetTestActor::ARanNetTestActor()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARanNetTestActor::BeginPlay()
{
	Super::BeginPlay();
	// Handled by ARanPlayerController Login UI when ARanGameMode is active
}

void ARanNetTestActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bJoinedWorld || !bSyncPlayerMovementToServer)
	{
		return;
	}

	MoveSyncAccumulator += DeltaTime;
	if (MoveSyncAccumulator < 0.30f)
	{
		return;
	}
	MoveSyncAccumulator = 0.0f;

	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!PlayerPawn)
	{
		return;
	}

	const FVector CurrentUEPos = PlayerPawn->GetActorLocation();
	if (FVector::Dist2D(CurrentUEPos, LastSyncedUnrealPos) > 60.0)
	{
		LastSyncedUnrealPos = CurrentUEPos;
		const FVector TargetRanPos = URanNetBridgeSubsystem::UnrealPosToRanPos(CurrentUEPos, MapOrigin, MapScale);
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->SendMoveTo(TargetRanPos, 0);
			}
		}
	}
}

void ARanNetTestActor::HandleStatusChanged(const FString& StatusMessage)
{
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 20.0f, FColor::Cyan, FString::Printf(TEXT("[UEZEST RanNet] %s"), *StatusMessage));
	}
}

void ARanNetTestActor::HandleServerListReceived(const TArray<FRanGameServerInfo>& Servers)
{
	if (Servers.Num() > 0 && bAutoLoginToFirstAgent)
	{
		const FRanGameServerInfo& First = Servers[0];
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->ConnectAgentAndLogin(First.ServerIP, First.ServicePort, TestUserId, TestPassword, First.ServerNumber);
			}
		}
	}
}

void ARanNetTestActor::HandleCharacterIdsReceived(const TArray<int32>& CharacterIds)
{
	if (CharacterIds.Num() > 0 && bAutoJoinFirstCharacter)
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
			{
				Net->JoinGameWithCharacter(CharacterIds[0]);
			}
		}
	}
}

void ARanNetTestActor::HandleJoinedWorld(int32 GaeaID, int32 MapMainID, int32 MapSubID, FVector RanWorldPos)
{
	bJoinedWorld = true;

	const FVector SpawnUEPos = URanNetBridgeSubsystem::RanPosToUnrealPos(RanWorldPos, MapOrigin, MapScale) + FVector(0.0, 0.0, 120.0);
	LastSyncedUnrealPos = SpawnUEPos;

	if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
	{
		PlayerPawn->SetActorLocation(SpawnUEPos, false, nullptr, ETeleportType::TeleportPhysics);
	}

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 30.0f, FColor::Green,
			FString::Printf(TEXT("[UEZEST RanNet] SPAWNED IN WORLD! GaeaID=%d Map=(%d,%d) UEPos=(%.0f,%.0f,%.0f) — Use WASD to walk & sync!"),
				GaeaID, MapMainID, MapSubID, SpawnUEPos.X, SpawnUEPos.Y, SpawnUEPos.Z));
	}
}

void ARanNetTestActor::HandleCrowSpawned(const FRanCrowInfo& CrowInfo)
{
	if (!GetWorld() || SpawnedCrowMarkers.Contains(CrowInfo.GlobID))
	{
		return;
	}

	const FVector CrowUEPos = URanNetBridgeSubsystem::RanPosToUnrealPos(CrowInfo.RanPos, MapOrigin, MapScale) + FVector(0.0, 0.0, 90.0);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Marker = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), CrowUEPos, FRotator::ZeroRotator, SpawnParams);
	if (Marker)
	{
		UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(Marker, TEXT("CrowMesh"));
		if (UStaticMesh* CylMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
		{
			MeshComp->SetStaticMesh(CylMesh);
		}
		MeshComp->SetWorldScale3D(FVector(0.8f, 0.8f, 1.8f));
		MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Marker->SetRootComponent(MeshComp);
		MeshComp->RegisterComponent();

		UTextRenderComponent* Label = NewObject<UTextRenderComponent>(Marker, TEXT("CrowLabel"));
		Label->SetupAttachment(MeshComp);
		Label->SetRelativeLocation(FVector(0.0, 0.0, 120.0));
		Label->SetText(FText::FromString(FString::Printf(TEXT("NPC/Mob (%d,%d)\n#%d"),
			CrowInfo.NativeMainID, CrowInfo.NativeSubID, CrowInfo.GlobID)));
		Label->SetTextRenderColor(FColor::Yellow);
		Label->SetHorizontalAlignment(EHTA_Center);
		Label->SetWorldSize(36.0f);
		Label->RegisterComponent();

		SpawnedCrowMarkers.Add(CrowInfo.GlobID, Marker);
	}
}

void ARanNetTestActor::HandlePlayerSpawned(const FString& PlayerName)
{
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 20.0f, FColor::Yellow,
			FString::Printf(TEXT("[UEZEST RanNet] Player Nearby: %s"), *PlayerName));
	}
}
