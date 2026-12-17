#include "RanMapPropManager.h"
#include "RanGameMode.h"
#include "RanMapVisualsHelper.h"
#include "RanNetBridgeSubsystem.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "UObject/StrongObjectPtr.h"

ARanMapPropsActor::ARanMapPropsActor()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("MapPropsRoot"));
	SetRootComponent(Root);
	Tags.AddUnique(TEXT("RanPhaseDMapPropsActor"));
}

namespace
{
	struct FRanMapPropWorldState
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<ARanMapPropsActor> HostActor;
		FString ActiveWldStem;
		TArray<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>> HISMComponents;
		TArray<TStrongObjectPtr<UStaticMesh>> PinnedMeshes;
		int32 LastUniqueMeshes = 0;
		int32 LastInstances = 0;
		int32 LastMissingAssets = 0;
	};

	FRanMapPropWorldState& GetMapPropState()
	{
		static FRanMapPropWorldState State;
		return State;
	}

	float GetPropCullDistanceForTier(int32 QualityTier)
	{
		switch (FMath::Clamp(QualityTier, 0, 3))
		{
		case 0:  return 4500.0f;  // Low
		case 1:  return 7500.0f;  // Medium
		case 2:  return 12000.0f; // High
		default: return 0.0f;     // Epic (unlimited)
		}
	}

	void ApplyQualityToPropHISM(UHierarchicalInstancedStaticMeshComponent* HISM, int32 QualityTier)
	{
		if (!HISM || !IsValid(HISM))
		{
			return;
		}
		const int32 ClampedTier = FMath::Clamp(QualityTier, 0, 3);
		const float EndCull = GetPropCullDistanceForTier(ClampedTier);
		if (EndCull <= 0.0f)
		{
			HISM->SetCullDistances(0, 0);
		}
		else
		{
			const int32 EndDist = FMath::RoundToInt(EndCull);
			const int32 StartDist = FMath::RoundToInt(EndCull * 0.85f);
			HISM->SetCullDistances(StartDist, EndDist);
		}

		const bool bCastShadow = (ClampedTier >= 1);
		HISM->SetCastShadow(bCastShadow);
		HISM->bCastDynamicShadow = bCastShadow;
		HISM->MarkRenderStateDirty();
	}

	FString NormalizePropBaseName(const FString& Raw)
	{
		FString S = Raw.TrimStartAndEnd();
		if (S.IsEmpty())
		{
			return S;
		}
		int32 SlashIdx = INDEX_NONE;
		if (S.FindLastChar(TEXT('/'), SlashIdx))
		{
			S.RightChopInline(SlashIdx + 1);
		}
		if (S.FindLastChar(TEXT('\\'), SlashIdx))
		{
			S.RightChopInline(SlashIdx + 1);
		}
		if (S.EndsWith(TEXT(".uasset"), ESearchCase::IgnoreCase))
		{
			S.LeftChopInline(7);
		}
		FString Left, Right;
		if (S.Split(TEXT("."), &Left, &Right) && Left.Equals(Right, ESearchCase::IgnoreCase))
		{
			S = Left;
		}
		return S.TrimStartAndEnd();
	}

	UStaticMesh* ResolveAndLoadPropMesh(
		const FString& PropAssetRaw,
		FRanMapPropWorldState& State,
		TMap<FString, UStaticMesh*>& LocalCache,
		int32& InOutMissingAssets)
	{
		const FString Clean = PropAssetRaw.TrimStartAndEnd();
		if (Clean.IsEmpty())
		{
			return nullptr;
		}
		if (UStaticMesh** Cached = LocalCache.Find(Clean))
		{
			return *Cached;
		}

		TArray<FString> CandidatePackages;
		if (Clean.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
		{
			FString Pkg = Clean;
			int32 DotIdx = INDEX_NONE;
			if (Pkg.FindChar(TEXT('.'), DotIdx))
			{
				Pkg.LeftInline(DotIdx);
			}
			CandidatePackages.Add(Pkg);
		}
		else
		{
			const FString Base = NormalizePropBaseName(Clean);
			if (!Base.IsEmpty())
			{
				CandidatePackages.Add(FString::Printf(TEXT("/Game/RanMaps/Props/%s"), *Base));
				CandidatePackages.Add(FString::Printf(TEXT("/Game/RanMaps/Props/%s/%s"), *Base, *Base));
				if (!Base.StartsWith(TEXT("SM_Piece_"), ESearchCase::IgnoreCase))
				{
					CandidatePackages.Add(FString::Printf(TEXT("/Game/RanMaps/Props/SM_Piece_%s"), *Base.ToLower()));
					CandidatePackages.Add(FString::Printf(TEXT("/Game/RanMaps/Props/SM_Piece_%s"), *Base));
				}
			}
		}

		UStaticMesh* LoadedMesh = nullptr;
		for (const FString& Pkg : CandidatePackages)
		{
			if (Pkg.IsEmpty())
			{
				continue;
			}
			if (FPackageName::DoesPackageExist(Pkg))
			{
				const FString Leaf = FPackageName::GetShortName(Pkg);
				const FString ObjPath = FString::Printf(TEXT("%s.%s"), *Pkg, *Leaf);
				LoadedMesh = LoadObject<UStaticMesh>(nullptr, *ObjPath);
				if (LoadedMesh)
				{
					break;
				}
			}
		}

		if (LoadedMesh)
		{
			State.PinnedMeshes.AddUnique(TStrongObjectPtr<UStaticMesh>(LoadedMesh));
			LocalCache.Add(Clean, LoadedMesh);
		}
		else
		{
			LocalCache.Add(Clean, nullptr);
			++InOutMissingAssets;
			UE_LOG(LogTemp, Warning, TEXT("[PhaseD][MapProps] Missing StaticMesh asset for PropAsset='%s'"), *Clean);
		}
		return LoadedMesh;
	}
}

void FRanMapPropManager::ClearPropsForWorld(UWorld* World)
{
	FRanMapPropWorldState& State = GetMapPropState();
	if (World && State.World.IsValid() && State.World.Get() != World)
	{
		for (TActorIterator<ARanMapPropsActor> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				It->Destroy();
			}
		}
		return;
	}

	if (ARanMapPropsActor* Host = State.HostActor.Get())
	{
		if (IsValid(Host))
		{
			Host->Destroy();
		}
	}
	if (World)
	{
		for (TActorIterator<ARanMapPropsActor> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				It->Destroy();
			}
		}
	}

	State.HostActor.Reset();
	State.World.Reset();
	State.ActiveWldStem.Empty();
	State.HISMComponents.Reset();
	State.PinnedMeshes.Reset();
	State.LastUniqueMeshes = 0;
	State.LastInstances = 0;
	State.LastMissingAssets = 0;
}

void FRanMapPropManager::SpawnPropsForActiveMap(ARanPlayerController* Controller, const FString& WldStem, int32 QualityTier)
{
	if (!Controller)
	{
		return;
	}
	UWorld* World = Controller->GetWorld();
	if (!World)
	{
		return;
	}

	ClearPropsForWorld(nullptr);

	FRanMapPropWorldState& State = GetMapPropState();
	State.World = World;
	State.ActiveWldStem = WldStem.TrimStartAndEnd().ToLower();

	UGameInstance* GI = Controller->GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net || State.ActiveWldStem.IsEmpty())
	{
		return;
	}

	const TArray<FRanMapPropPlacement> Placements = Net->GetMapPropsForStem(State.ActiveWldStem);
	const bool bFlipY = FRanMapVisualsHelper::ShouldFlipActiveMapY(Controller);
	const bool bAuditLog = FParse::Param(FCommandLine::Get(), TEXT("RanTestMapProps"));

	if (Placements.Num() == 0)
	{
		if (bAuditLog)
		{
			UE_LOG(LogTemp, Display,
				TEXT("[PhaseD][MapProps] WldStem=%s UniqueMeshes=0 Instances=0 MissingAssets=0 FlipY=%d Quality=%d"),
				*State.ActiveWldStem, bFlipY ? 1 : 0, FMath::Clamp(QualityTier, 0, 3));
		}
		return;
	}

	// Group placements by PropAsset for 1 HISM draw call per unique mesh
	TMap<FString, TArray<FTransform>> GroupedTransforms;
	TArray<FString> AssetOrder;
	for (const FRanMapPropPlacement& P : Placements)
	{
		if (P.PropAsset.IsEmpty())
		{
			continue;
		}
		FVector UEPos = URanNetBridgeSubsystem::RanPosToUnrealPos(FVector(P.RanX, P.RanY, P.RanZ));
		if (bFlipY)
		{
			UEPos.Y = -UEPos.Y;
		}
		const float EffYaw = bFlipY ? -P.YawDeg : P.YawDeg;
		const float EffRoll = bFlipY ? -P.RollDeg : P.RollDeg;
		const FRotator Rot(P.PitchDeg, EffYaw, EffRoll);
		const FVector PosScale(
			FMath::Max(0.001f, FMath::Abs(P.ScaleX)),
			FMath::Max(0.001f, FMath::Abs(P.ScaleY)),
			FMath::Max(0.001f, FMath::Abs(P.ScaleZ)));

		TArray<FTransform>* Bucket = GroupedTransforms.Find(P.PropAsset);
		if (!Bucket)
		{
			AssetOrder.Add(P.PropAsset);
			Bucket = &GroupedTransforms.Add(P.PropAsset);
		}
		Bucket->Add(FTransform(Rot, UEPos, PosScale));
	}

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.ObjectFlags |= RF_Transient;
	ARanMapPropsActor* HostActor = World->SpawnActor<ARanMapPropsActor>(ARanMapPropsActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
	if (!HostActor)
	{
		return;
	}
	State.HostActor = HostActor;

	TMap<FString, UStaticMesh*> LocalMeshCache;
	int32 UniqueMeshes = 0;
	int32 TotalInstances = 0;
	int32 MissingAssets = 0;
	int32 CompSeq = 0;

	for (const FString& AssetName : AssetOrder)
	{
		const TArray<FTransform>* Transforms = GroupedTransforms.Find(AssetName);
		if (!Transforms || Transforms->Num() == 0)
		{
			continue;
		}

		UStaticMesh* Mesh = ResolveAndLoadPropMesh(AssetName, State, LocalMeshCache, MissingAssets);
		if (!Mesh)
		{
			continue;
		}

		UHierarchicalInstancedStaticMeshComponent* HISM = NewObject<UHierarchicalInstancedStaticMeshComponent>(
			HostActor,
			*FString::Printf(TEXT("MapPropHISM_%d"), CompSeq++));
		if (!HISM)
		{
			continue;
		}

		HISM->SetupAttachment(HostActor->GetRootComponent());
		HISM->SetStaticMesh(Mesh);
		HISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		HISM->SetGenerateOverlapEvents(false);
		HISM->bAutoRebuildTreeOnInstanceChanges = false;
		HISM->PreAllocateInstancesMemory(Transforms->Num());
		HISM->AddInstances(*Transforms, false, true, false);
		HISM->bAutoRebuildTreeOnInstanceChanges = true;
		ApplyQualityToPropHISM(HISM, QualityTier);
		HISM->RegisterComponent();
		HISM->BuildTreeIfOutdated(false, true);
		HISM->MarkRenderStateDirty();

		State.HISMComponents.Add(HISM);
		++UniqueMeshes;
		TotalInstances += Transforms->Num();
	}

	State.LastUniqueMeshes = UniqueMeshes;
	State.LastInstances = TotalInstances;
	State.LastMissingAssets = MissingAssets;

	if (bAuditLog)
	{
		UE_LOG(LogTemp, Display,
			TEXT("[PhaseD][MapProps] WldStem=%s UniqueMeshes=%d Instances=%d MissingAssets=%d FlipY=%d Quality=%d"),
			*State.ActiveWldStem, UniqueMeshes, TotalInstances, MissingAssets, bFlipY ? 1 : 0, FMath::Clamp(QualityTier, 0, 3));
	}
	else
	{
		UE_LOG(LogTemp, Log,
			TEXT("[PhaseD][MapProps] WldStem=%s UniqueMeshes=%d Instances=%d MissingAssets=%d FlipY=%d Quality=%d"),
			*State.ActiveWldStem, UniqueMeshes, TotalInstances, MissingAssets, bFlipY ? 1 : 0, FMath::Clamp(QualityTier, 0, 3));
	}
}

void FRanMapPropManager::UpdatePropQualityBudget(UWorld* World, int32 QualityTier)
{
	FRanMapPropWorldState& State = GetMapPropState();
	if (World && State.World.IsValid() && State.World.Get() != World)
	{
		return;
	}
	for (const TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>& CompPtr : State.HISMComponents)
	{
		if (UHierarchicalInstancedStaticMeshComponent* HISM = CompPtr.Get())
		{
			ApplyQualityToPropHISM(HISM, QualityTier);
		}
	}
}

void FRanMapPropManager::GetLastAuditStats(int32& OutUniqueMeshes, int32& OutInstances, int32& OutMissingAssets)
{
	const FRanMapPropWorldState& State = GetMapPropState();
	OutUniqueMeshes = State.LastUniqueMeshes;
	OutInstances = State.LastInstances;
	OutMissingAssets = State.LastMissingAssets;
}
