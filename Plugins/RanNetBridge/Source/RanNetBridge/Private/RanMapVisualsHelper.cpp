#include "RanMapVisualsHelper.h"
#include "RanGameMode.h"
#include "RanGraphicsOptimizer.h"
#include "RanNetBridgeSubsystem.h"
#include "RanRemotePlayerManager.h"
#include "RanStyle3VisualsManager.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Engine/SkyLight.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SphereReflectionCapture.h"
#include "Components/ReflectionCaptureComponent.h"
#include "Components/SphereReflectionCaptureComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/HitResult.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
	bool IsMapSkySphereActor(const AActor* A)
	{
		if (!A) return false;
		if (A->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase))
		{
			return true;
		}
		if (const UStaticMeshComponent* SMC = A->FindComponentByClass<UStaticMeshComponent>())
		{
			if (SMC->GetStaticMesh() && SMC->GetStaticMesh()->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	bool IsIgnoredLampTraceActor(const AActor* HitActor, const AActor* ExtraIgnoreActor)
	{
		if (!HitActor) return false;
		if (HitActor == ExtraIgnoreActor) return true;
		if (IsMapSkySphereActor(HitActor)) return true;
		for (const FName& T : HitActor->Tags)
		{
			const FString TS = T.ToString();
			if (TS.StartsWith(TEXT("PC_"))
				|| TS.StartsWith(TEXT("CROW_"))
				|| TS.StartsWith(TEXT("ITEM_"))
				|| TS.StartsWith(TEXT("MONEY_"))
				|| TS.StartsWith(TEXT("GATE_"))
				|| TS == TEXT("RAN_NIGHT_LAMP")
				|| TS == TEXT("RAN_NIGHT_POLE")
				|| TS == TEXT("RanStyle3FoliageActor")
				|| TS == TEXT("RanStyle3MagicCircle")
				|| TS == TEXT("RanPhaseDMapPropsActor")
				|| TS == TEXT("RanAutoReflectionCapture"))
			{
				return true;
			}
		}
		return false;
	}

	bool IsNegScaleComp(const UPrimitiveComponent* Comp)
	{
		if (!Comp) return false;
		const FVector S = Comp->GetComponentScale();
		return (S.X * S.Y * S.Z) < 0.0;
	}

	bool IsDisallowedSurfaceMaterial(const FHitResult& Hit)
	{
		const UPrimitiveComponent* Comp = Hit.GetComponent();
		if (!Comp) return false;
		int32 SectionIdx = 0;
		UMaterialInterface* Mat = Comp->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, SectionIdx);
		if (!Mat)
		{
			Mat = Comp->GetMaterial(0);
		}
		if (!Mat) return false;
		const FString Name = Mat->GetName().ToLower();
		return Name.Contains(TEXT("water"))
			|| Name.Contains(TEXT("river"))
			|| Name.Contains(TEXT("sea"))
			|| Name.Contains(TEXT("pool"))
			|| Name.Contains(TEXT("glass"))
			|| Name.Contains(TEXT("window"))
			|| Name.Contains(TEXT("stair"))
			|| Name.Contains(TEXT("step"))
			|| Name.Contains(TEXT("invis"))
			|| Name.Contains(TEXT("trap_a"));
	}

	bool FindFlatWalkableHit(
		UWorld* World,
		double X,
		double Y,
		double SearchTopZ,
		double SearchBotZ,
		double RefFloorZ,
		const AActor* IgnoreActor,
		bool bCheckMaterialAndSlope,
		double& OutFloorZ)
	{
		if (!World || SearchTopZ <= SearchBotZ) return false;

		struct FFloorHitCand
		{
			double Z = 0.0;
			bool bExtraMap = false;
			bool bValidSlopeAndSurface = true;
		};
		TArray<FFloorHitCand> Candidates;

		FCollisionQueryParams Params(SCENE_QUERY_STAT(RanLampFloorTrace), bCheckMaterialAndSlope);
		if (IgnoreActor)
		{
			Params.AddIgnoredActor(IgnoreActor);
		}
		Params.bReturnFaceIndex = bCheckMaterialAndSlope;

		auto CollectDir = [&](bool bDownward, ECollisionChannel Channel)
		{
			double CurZ = bDownward ? SearchTopZ : SearchBotZ;
			const double EndZ = bDownward ? SearchBotZ : SearchTopZ;
			constexpr int32 MaxSteps = 10;

			for (int32 Step = 0; Step < MaxSteps; ++Step)
			{
				if (bDownward ? (CurZ <= EndZ + 1.0) : (CurZ >= EndZ - 1.0)) break;

				TArray<FHitResult> StepHits;
				World->LineTraceMultiByChannel(StepHits, FVector(X, Y, CurZ), FVector(X, Y, EndZ), Channel, Params);
				if (StepHits.Num() == 0) break;

				bool bHadBlocking = false;
				double NextZ = CurZ;
				for (const FHitResult& H : StepHits)
				{
					if (!H.bBlockingHit) continue;
					const double HZ = H.ImpactPoint.Z;
					if (!bHadBlocking)
					{
						bHadBlocking = true;
						NextZ = HZ;
					}
					else
					{
						NextZ = bDownward ? FMath::Min(NextZ, HZ) : FMath::Max(NextZ, HZ);
					}

					const AActor* HitActor = H.GetActor();
					if (IsIgnoredLampTraceActor(HitActor, IgnoreActor)) continue;

					const bool bNegComp = IsNegScaleComp(H.GetComponent());
					const bool bValidDir = bDownward
						? (!bNegComp && H.ImpactNormal.Z > 0.35f)
						: (bNegComp && H.ImpactNormal.Z < -0.35f);
					if (!bValidDir) continue;

					const bool bExtra = HitActor && HitActor->Tags.Contains(TEXT("RAN_EXTRA_MAP"));
					bool bSurfaceOk = true;
					if (bCheckMaterialAndSlope)
					{
						if (FMath::Abs(H.ImpactNormal.Z) < 0.92f || IsDisallowedSurfaceMaterial(H))
						{
							bSurfaceOk = false;
						}
					}
					Candidates.Add({ HZ, bExtra, bSurfaceOk });
				}

				if (!bHadBlocking) break;
				CurZ = bDownward ? FMath::Min(CurZ - 2.0, NextZ - 2.0) : FMath::Max(CurZ + 2.0, NextZ + 2.0);
			}
		};

		CollectDir(true, ECC_WorldStatic);
		CollectDir(false, ECC_WorldStatic);
		CollectDir(true, ECC_Visibility);
		CollectDir(false, ECC_Visibility);

		if (Candidates.Num() == 0) return false;

		bool bAnyExtra = false;
		for (const FFloorHitCand& C : Candidates)
		{
			if (C.bExtraMap) { bAnyExtra = true; break; }
		}

		bool bFound = false;
		double BestZ = 0.0;
		double BestDist = 1e12;
		bool BestSurfaceOk = false;
		for (const FFloorHitCand& C : Candidates)
		{
			if (bAnyExtra && !C.bExtraMap) continue;
			const double Dist = FMath::Abs(C.Z - RefFloorZ);
			if (!bFound || Dist < BestDist - 0.5 || (FMath::Abs(Dist - BestDist) <= 0.5 && C.Z > BestZ))
			{
				BestZ = C.Z;
				BestDist = Dist;
				BestSurfaceOk = C.bValidSlopeAndSurface;
				bFound = true;
			}
		}

		if (!bFound || (bCheckMaterialAndSlope && !BestSurfaceOk))
		{
			return false;
		}
		OutFloorZ = BestZ;
		return true;
	}

	bool HasLampCeilingAbove(UWorld* World, double X, double Y, double FloorZ, const AActor* IgnoreActor, bool bNegScaleMap)
	{
		if (!World) return false;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RanLampCeilingProbe), false);
		if (IgnoreActor) Params.AddIgnoredActor(IgnoreActor);

		auto TraceSegment = [&](const FVector& Start, const FVector& End) -> bool
		{
			TArray<FHitResult> Hits;
			World->LineTraceMultiByChannel(Hits, Start, End, ECC_WorldStatic, Params);
			for (const FHitResult& H : Hits)
			{
				if (!H.bBlockingHit) continue;
				if (IsIgnoredLampTraceActor(H.GetActor(), IgnoreActor)) continue;
				if (H.ImpactPoint.Z >= FloorZ + 250.0 && H.ImpactPoint.Z <= FloorZ + 2500.0)
				{
					return true;
				}
			}
			Hits.Reset();
			World->LineTraceMultiByChannel(Hits, Start, End, ECC_Visibility, Params);
			for (const FHitResult& H : Hits)
			{
				if (!H.bBlockingHit) continue;
				if (IsIgnoredLampTraceActor(H.GetActor(), IgnoreActor)) continue;
				if (H.ImpactPoint.Z >= FloorZ + 250.0 && H.ImpactPoint.Z <= FloorZ + 2500.0)
				{
					return true;
				}
			}
			return false;
		};

		if (TraceSegment(FVector(X, Y, FloorZ + 250.0), FVector(X, Y, FloorZ + 2500.0)))
		{
			return true;
		}
		if (bNegScaleMap && TraceSegment(FVector(X, Y, FloorZ + 2500.0), FVector(X, Y, FloorZ + 250.0)))
		{
			return true;
		}
		return false;
	}

	double MeasureWallClearance(UWorld* World, const FVector& Origin, const FVector& Dir, double MaxDist, const AActor* IgnoreActor, bool bNegScaleMap)
	{
		if (!World) return MaxDist;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RanLampWallProbe), false);
		if (IgnoreActor) Params.AddIgnoredActor(IgnoreActor);

		double BestDist = MaxDist;
		TArray<FHitResult> Hits;
		World->LineTraceMultiByChannel(Hits, Origin, Origin + Dir * MaxDist, ECC_WorldStatic, Params);
		for (const FHitResult& H : Hits)
		{
			if (!H.bBlockingHit) continue;
			if (IsIgnoredLampTraceActor(H.GetActor(), IgnoreActor)) continue;
			if (H.Distance >= 0.0 && H.Distance < BestDist)
			{
				BestDist = H.Distance;
			}
		}

		// Negative-Y-scaled streamed maps invert triangle winding; step outward in 60u segments
		// and trace inward (D -> D - 60) so we always find the TRUE NEAREST blocking wall.
		if (bNegScaleMap)
		{
			constexpr double SegLen = 60.0;
			for (double D = SegLen; D <= MaxDist && (D - SegLen) < BestDist; D += SegLen)
			{
				const FVector SegFar = Origin + Dir * D;
				const FVector SegNear = Origin + Dir * (D - SegLen);
				TArray<FHitResult> SegHits;
				World->LineTraceMultiByChannel(SegHits, SegFar, SegNear, ECC_WorldStatic, Params);
				double NearestInSeg = BestDist;
				for (const FHitResult& H : SegHits)
				{
					if (!H.bBlockingHit) continue;
					if (IsIgnoredLampTraceActor(H.GetActor(), IgnoreActor)) continue;
					const double HitDistFromOrigin = D - H.Distance;
					if (HitDistFromOrigin >= 0.0 && HitDistFromOrigin < NearestInSeg)
					{
						NearestInSeg = HitDistFromOrigin;
					}
				}
				if (NearestInSeg < BestDist)
				{
					BestDist = NearestInSeg;
					break;
				}
			}
		}

		return BestDist;
	}
}

double FRanMapVisualsHelper::GetActiveOpaqueMapScaleY(ARanPlayerController* Controller, const FString& ActiveKey, bool bIsNativeSchool)
{
	if (!Controller || bIsNativeSchool) return 1.0;

	if (const TArray<TWeakObjectPtr<AActor>>* ActiveActors = Controller->SpawnedDynamicMapActors.Find(ActiveKey))
	{
		for (const TWeakObjectPtr<AActor>& Ptr : *ActiveActors)
		{
			if (AActor* A = Ptr.Get(); A && !A->IsHidden() && !IsMapSkySphereActor(A))
			{
				return A->GetActorScale3D().Y;
			}
		}
	}

	UWorld* World = Controller->GetWorld();
	if (!World) return -1.0;

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (!A || A->IsHidden() || IsMapSkySphereActor(A)) continue;
		if (A->Tags.Contains(TEXT("RAN_NIGHT_LAMP")) || A->Tags.Contains(TEXT("RAN_NIGHT_POLE"))
			|| A->Tags.Contains(TEXT("RanStyle3FoliageActor")) || A->Tags.Contains(TEXT("RanStyle3MagicCircle"))
			|| A->Tags.Contains(TEXT("RanPhaseDMapPropsActor"))
			|| A->Tags.Contains(AutoReflectionCaptureTag)) continue;
		if (UStaticMeshComponent* SMC = A->FindComponentByClass<UStaticMeshComponent>())
		{
			const FString MeshName = SMC->GetStaticMesh() ? SMC->GetStaticMesh()->GetName() : FString();
			if (A->Tags.Contains(TEXT("RAN_MARKET_MAP"))
				|| A->Tags.Contains(TEXT("RAN_EXTRA_MAP"))
				|| A->GetName().Contains(TEXT("Opaque"), ESearchCase::IgnoreCase)
				|| MeshName.Contains(TEXT("Opaque"), ESearchCase::IgnoreCase))
			{
				return A->GetActorScale3D().Y;
			}
		}
	}

	return -1.0;
}

bool FRanMapVisualsHelper::ShouldFlipActiveMapY(ARanPlayerController* Controller)
{
	if (!Controller) return false;
	const FString ActiveKey = Controller->ActiveStreamedMapKey.IsEmpty()
		? TEXT("w_school_01")
		: Controller->ActiveStreamedMapKey.TrimStartAndEnd().ToLower();
	const bool bIsNativeSchool = ActiveKey.Equals(TEXT("w_school_01"), ESearchCase::IgnoreCase);
	return (!bIsNativeSchool && GetActiveOpaqueMapScaleY(Controller, ActiveKey, bIsNativeSchool) > 0.0);
}

FRanMapVisualsHelper::FMapMeshResolution FRanMapVisualsHelper::ResolveMapMeshPaths(const FString& InWldStem, int32 MapMainID, int32 MapSubID)
{
	FMapMeshResolution Out;
	const FString Stem = InWldStem.TrimStartAndEnd();

	auto MatchDedicated = [&](const FString& Key) -> bool
	{
		if (Key.Equals(TEXT("w_school_01"), ESearchCase::IgnoreCase))
		{
			Out.TargetKey = TEXT("w_school_01");
			Out.bIsNativeSchool = true;
			Out.OpaquePath = TEXT("/Game/Maps/RanTest/w_school_01_tex/SM_w_school_01_Tex.SM_w_school_01_Tex");
			return true;
		}
		if (Key.Equals(TEXT("mrm_tradezone_new"), ESearchCase::IgnoreCase))
		{
			Out.TargetKey = TEXT("mrm_tradezone_new");
			Out.OpaquePath = TEXT("/Game/Maps/RanMarket/SM_RanMarket_Opaque.SM_RanMarket_Opaque");
			Out.AlphaPath  = TEXT("/Game/Maps/RanMarket/SM_RanMarket_Alpha.SM_RanMarket_Alpha");
			return true;
		}
		if (Key.Equals(TEXT("w_school_02"), ESearchCase::IgnoreCase))
		{
			Out.TargetKey = TEXT("w_school_02");
			Out.OpaquePath = TEXT("/Game/Maps/RanMysticPeak/SM_RanMystic_Opaque.SM_RanMystic_Opaque");
			Out.AlphaPath  = TEXT("/Game/Maps/RanMysticPeak/SM_RanMystic_Alpha.SM_RanMystic_Alpha");
			return true;
		}
		if (Key.Equals(TEXT("w_school_03"), ESearchCase::IgnoreCase))
		{
			Out.TargetKey = TEXT("w_school_03");
			Out.OpaquePath = TEXT("/Game/Maps/RanPhoenix/SM_RanPhoenix_Opaque.SM_RanPhoenix_Opaque");
			Out.AlphaPath  = TEXT("/Game/Maps/RanPhoenix/SM_RanPhoenix_Alpha.SM_RanPhoenix_Alpha");
			return true;
		}
		if (Key.Equals(TEXT("w_city_01"), ESearchCase::IgnoreCase))
		{
			Out.TargetKey = TEXT("w_city_01");
			Out.OpaquePath = TEXT("/Game/Maps/RanFieldSG/SM_RanFieldSG_Opaque.SM_RanFieldSG_Opaque");
			Out.AlphaPath  = TEXT("/Game/Maps/RanFieldSG/SM_RanFieldSG_Alpha.SM_RanFieldSG_Alpha");
			return true;
		}
		if (Key.Equals(TEXT("w_city_02"), ESearchCase::IgnoreCase))
		{
			Out.TargetKey = TEXT("w_city_02");
			Out.OpaquePath = TEXT("/Game/Maps/RanFieldMP/SM_RanFieldMP_Opaque.SM_RanFieldMP_Opaque");
			Out.AlphaPath  = TEXT("/Game/Maps/RanFieldMP/SM_RanFieldMP_Alpha.SM_RanFieldMP_Alpha");
			return true;
		}
		if (Key.Equals(TEXT("w_city_03"), ESearchCase::IgnoreCase))
		{
			Out.TargetKey = TEXT("w_city_03");
			Out.OpaquePath = TEXT("/Game/Maps/RanFieldPH/SM_RanFieldPH_Opaque.SM_RanFieldPH_Opaque");
			Out.AlphaPath  = TEXT("/Game/Maps/RanFieldPH/SM_RanFieldPH_Alpha.SM_RanFieldPH_Alpha");
			return true;
		}
		if (Key.Equals(TEXT("prison_undercave_bossroom"), ESearchCase::IgnoreCase))
		{
			Out.TargetKey = TEXT("prison_undercave_bossroom");
			Out.OpaquePath = TEXT("/Game/Maps/RanPrisonBoss/SM_RanPrisonBoss_Opaque.SM_RanPrisonBoss_Opaque");
			Out.AlphaPath  = TEXT("");
			return true;
		}
		return false;
	};

	if (!Stem.IsEmpty())
	{
		if (MatchDedicated(Stem))
		{
			return Out;
		}
		Out.TargetKey = Stem.ToLower();
		Out.OpaquePath = FString::Printf(TEXT("/Game/Maps/RanWorld/%s/SM_%s_Opaque.SM_%s_Opaque"), *Stem, *Stem, *Stem);
		Out.AlphaPath  = FString::Printf(TEXT("/Game/Maps/RanWorld/%s/SM_%s_Alpha.SM_%s_Alpha"), *Stem, *Stem, *Stem);

		const FString LowerStem = Stem.ToLower();
		const FString UpperStem = Stem.ToUpper();
		const FString& AltStem = (LowerStem != Stem) ? LowerStem : UpperStem;
		if (AltStem != Stem)
		{
			Out.AltOpaquePath = FString::Printf(TEXT("/Game/Maps/RanWorld/%s/SM_%s_Opaque.SM_%s_Opaque"), *AltStem, *AltStem, *AltStem);
			Out.AltAlphaPath  = FString::Printf(TEXT("/Game/Maps/RanWorld/%s/SM_%s_Alpha.SM_%s_Alpha"), *AltStem, *AltStem, *AltStem);
		}
		return Out;
	}

	// Fallback by MapMainID when WldStem was omitted
	if (MapMainID == 2 && MapSubID == 0) { MatchDedicated(TEXT("w_school_01")); return Out; }
	if (MapMainID == 22) { MatchDedicated(TEXT("mrm_tradezone_new")); return Out; }
	if (MapMainID == 5)  { MatchDedicated(TEXT("w_school_02")); return Out; }
	if (MapMainID == 8)  { MatchDedicated(TEXT("w_school_03")); return Out; }
	if (MapMainID == 3)  { MatchDedicated(TEXT("w_city_01")); return Out; }
	if (MapMainID == 6)  { MatchDedicated(TEXT("w_city_02")); return Out; }
	if (MapMainID == 9)  { MatchDedicated(TEXT("w_city_03")); return Out; }
	if (MapMainID == 33) { MatchDedicated(TEXT("prison_undercave_bossroom")); return Out; }

	Out.TargetKey = TEXT("w_school_01");
	Out.bIsNativeSchool = true;
	return Out;
}

FBox FRanMapVisualsHelper::ComputeActiveMapBounds(ARanPlayerController* Controller)
{
	FBox MapBounds(EForceInit::ForceInit);
	if (!Controller) return MapBounds;

	UWorld* World = Controller->GetWorld();
	if (!World) return MapBounds;

	if (!Controller->ActiveStreamedMapKey.IsEmpty() && !Controller->ActiveStreamedMapKey.Equals(TEXT("w_school_01"), ESearchCase::IgnoreCase))
	{
		if (const TArray<TWeakObjectPtr<AActor>>* ActiveActors = Controller->SpawnedDynamicMapActors.Find(Controller->ActiveStreamedMapKey))
		{
			for (const TWeakObjectPtr<AActor>& Ptr : *ActiveActors)
			{
				if (AActor* A = Ptr.Get(); A && !IsMapSkySphereActor(A))
				{
					if (UStaticMeshComponent* SMC = A->FindComponentByClass<UStaticMeshComponent>())
					{
						if (SMC->GetStaticMesh())
						{
							MapBounds += SMC->Bounds.GetBox();
						}
					}
				}
			}
		}
	}

	if (!MapBounds.IsValid)
	{
		for (const TWeakObjectPtr<AActor>& Ptr : Controller->CachedSchoolMapActors)
		{
			if (AActor* A = Ptr.Get(); A && !A->IsHidden() && !IsMapSkySphereActor(A))
			{
				if (UStaticMeshComponent* SMC = A->FindComponentByClass<UStaticMeshComponent>())
				{
					if (SMC->GetStaticMesh())
					{
						MapBounds += SMC->Bounds.GetBox();
					}
				}
			}
		}
	}

	if (!MapBounds.IsValid)
	{
		APawn* LocalPawn = Controller->GetPawn();
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* A = *It;
			if (!A || A == LocalPawn || A->IsHidden() || IsMapSkySphereActor(A)) continue;
			if (A->Tags.Contains(TEXT("RAN_NIGHT_LAMP")) || A->Tags.Contains(TEXT("RAN_NIGHT_POLE"))
			|| A->Tags.Contains(TEXT("RanStyle3FoliageActor")) || A->Tags.Contains(TEXT("RanStyle3MagicCircle"))
			|| A->Tags.Contains(TEXT("RanPhaseDMapPropsActor"))
			|| A->Tags.Contains(AutoReflectionCaptureTag)) continue;
			if (A->Tags.Num() > 0 && !A->Tags.Contains(TEXT("RAN_EXTRA_MAP")) && !A->Tags.Contains(TEXT("RAN_MARKET_MAP")))
			{
				continue;
			}
			if (UStaticMeshComponent* SMC = A->FindComponentByClass<UStaticMeshComponent>())
			{
				if (SMC->GetStaticMesh())
				{
					MapBounds += SMC->Bounds.GetBox();
				}
			}
		}
	}

	return MapBounds;
}

void FRanMapVisualsHelper::ClearNightLamps(ARanPlayerController* Controller)
{
	if (!Controller) return;
	for (TWeakObjectPtr<AActor>& Ptr : Controller->NightLampActors)
	{
		if (AActor* A = Ptr.Get())
		{
			A->Destroy();
		}
	}
	Controller->NightLampActors.Reset();
	Controller->NightLampLightComps.Reset();
	Controller->NightLanternMats.Reset();
	Controller->LastNightLampMapKey.Empty();
	Controller->LastNightFixtureCount = 0;
	Controller->LastNightPoleCount = 0;
	Controller->bLastNightMapIndoor = false;
}

int32 FRanMapVisualsHelper::SpawnNightLampsForActiveMap(ARanPlayerController* Controller, bool bNightActive)
{
	if (!Controller) return 0;

	if (!bNightActive)
	{
		ClearNightLamps(Controller);
		return 0;
	}

	const FString ActiveKey = Controller->ActiveStreamedMapKey.IsEmpty()
		? TEXT("w_school_01")
		: Controller->ActiveStreamedMapKey.TrimStartAndEnd().ToLower();

	if (Controller->NightLampActors.Num() > 0)
	{
		if (Controller->LastNightLampMapKey.Equals(ActiveKey, ESearchCase::IgnoreCase))
		{
			return Controller->NightLampActors.Num();
		}
		ClearNightLamps(Controller);
	}

	UWorld* World = Controller->GetWorld();
	if (!World) return 0;

	URanNetBridgeSubsystem* Net = Controller->GetGameInstance()
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;

	APawn* LocalPawn = Controller->GetPawn();
	FBox MapBounds = ComputeActiveMapBounds(Controller);
	FVector SpawnPos = LocalPawn
		? LocalPawn->GetActorLocation()
		: URanNetBridgeSubsystem::RanPosToUnrealPos(FVector(-25.0f, -150.0f, 1130.0f));
	if (!MapBounds.IsValid)
	{
		MapBounds = FBox(SpawnPos - FVector(8000.0, 8000.0, 1000.0), SpawnPos + FVector(8000.0, 8000.0, 1000.0));
	}
	else if (!MapBounds.IsInsideOrOn(SpawnPos))
	{
		SpawnPos = MapBounds.GetCenter();
	}

	const double TraceTopZ = MapBounds.Max.Z + 800.0;
	const double TraceBotZ = MapBounds.Min.Z - 800.0;
	const double RefFloorZ = (LocalPawn && MapBounds.IsInsideOrOn(LocalPawn->GetActorLocation()))
		? (LocalPawn->GetActorLocation().Z - 52.0)
		: MapBounds.GetCenter().Z;

	const bool bIsNativeSchool = ActiveKey.Equals(TEXT("w_school_01"), ESearchCase::IgnoreCase);
	const double ActiveMapActorScaleY = GetActiveOpaqueMapScaleY(Controller, ActiveKey, bIsNativeSchool);
	const bool bFlipY = (!bIsNativeSchool && ActiveMapActorScaleY > 0.0);
	const bool bNegScaleMap = (!bIsNativeSchool && ActiveMapActorScaleY < 0.0);

	// Determine Indoor vs Outdoor from MapLightsRegistry.tsv, with 5-point upward ceiling trace fallback
	bool bIsIndoor = false;
	const bool bHasRegistryFlag = (Net != nullptr) && Net->IsMapIndoor(ActiveKey, bIsIndoor);
	if (!bHasRegistryFlag)
	{
		UE_LOG(LogTemp, Warning, TEXT("[RanNightLights] MapLightsRegistry missing stem '%s'; running 5-point ceiling trace fallback."), *ActiveKey);
		const FVector ProbeBase = MapBounds.IsInsideOrOn(SpawnPos) ? SpawnPos : MapBounds.GetCenter();
		const FVector2D ProbeOffsets[5] = {
			FVector2D(0.0, 0.0),
			FVector2D(420.0, 0.0),
			FVector2D(-420.0, 0.0),
			FVector2D(0.0, 420.0),
			FVector2D(0.0, -420.0)
		};
		int32 CeilingHits = 0;
		for (const FVector2D& Off : ProbeOffsets)
		{
			const double PX = ProbeBase.X + Off.X;
			const double PY = ProbeBase.Y + Off.Y;
			double FZ = RefFloorZ;
			FindFlatWalkableHit(World, PX, PY, TraceTopZ, TraceBotZ, RefFloorZ, LocalPawn, false, FZ);
			if (HasLampCeilingAbove(World, PX, PY, FZ, LocalPawn, bNegScaleMap))
			{
				CeilingHits++;
			}
		}
		bIsIndoor = (CeilingHits >= 3); // >= 60% of 5 points
	}

	// Collect Gate & NPC positions for prioritization and clearances
	TArray<FVector> GatePositions;
	for (const ARanPlayerController::FWarpGatePortal& G : Controller->SpawnedWarpGates)
	{
		if (AActor* GA = G.Actor.Get())
		{
			GatePositions.Add(GA->GetActorLocation());
		}
	}
	if (Net)
	{
		const TArray<FRanGateRegistryEntry> RegGates = Net->GetMapGates(Controller->CurrentMapMain, Controller->CurrentMapSub);
		for (const FRanGateRegistryEntry& RG : RegGates)
		{
			FVector GUE = URanNetBridgeSubsystem::RanPosToUnrealPos(RG.RanPos);
			if (bFlipY) GUE.Y = -GUE.Y;
			GatePositions.Add(GUE);
		}
	}

	TArray<FVector> NpcPositions;
	for (const auto& Pair : Controller->SpawnedCrows)
	{
		if (Pair.Value.CrowType == 1)
		{
			if (AActor* NA = Pair.Value.Actor.Get())
			{
				NpcPositions.Add(NA->GetActorLocation());
			}
		}
	}

	TArray<FVector> AnchorPoints;
	AnchorPoints.Add(SpawnPos);
	AnchorPoints.Add(MapBounds.GetCenter());
	for (const FVector& GP : GatePositions)
	{
		AnchorPoints.Add(GP);
	}

	constexpr int32 MaxNightLightsPerMap = 48;
	int32 FixtureLightsSpawned = 0;
	int32 SupplementalPolesSpawned = 0;
	TArray<FVector> PlacedFixtureLocations;

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	auto SpawnWarmFixtureLight = [&](const FVector& Pos, const FLinearColor& LightColor, float Intensity, float Radius)
	{
		if (APointLight* PL = World->SpawnActor<APointLight>(APointLight::StaticClass(), Pos, FRotator::ZeroRotator, SP))
		{
			// Fixture-only lights get RAN_NIGHT_LAMP only (never RAN_NIGHT_POLE)
			PL->Tags.Add(TEXT("RAN_NIGHT_LAMP"));
			if (UPointLightComponent* PLC = PL->PointLightComponent)
			{
				PLC->SetMobility(EComponentMobility::Movable);
				PLC->bUseInverseSquaredFalloff = false;
				PLC->SetLightFalloffExponent(2.0f);
				PLC->SetLightColor(LightColor);
				PLC->SetIntensity(Intensity);
				PLC->SetAttenuationRadius(Radius);
				PLC->SetSourceRadius(24.0f);
				PLC->MaxDrawDistance = 9500.0f;
				PLC->MaxDistanceFadeRange = 2000.0f;
				PLC->SetCastShadows(false);
				PLC->SetVisibility(true);
				Controller->NightLampLightComps.Add(PLC);
			}
			Controller->NightLampActors.Add(PL);
			PlacedFixtureLocations.Add(Pos);
			FixtureLightsSpawned++;
		}
	};

	// 1. Existing Architectural Fixtures First (MapLightsRegistry.tsv: DxLight / MeshFixture)
	if (Net)
	{
		const TArray<FRanMapLightFixtureEntry> RawFixtures = Net->GetMapLightFixtures(ActiveKey);
		struct FScoredFixture
		{
			FVector Pos;
			FLinearColor Color;
			float Intensity;
			float Radius;
			double PriorityScore;
		};
		TArray<FScoredFixture> Scored;
		Scored.Reserve(RawFixtures.Num());

		const FLinearColor WarmFixtureBase(1.0f, 0.76f, 0.42f);
		for (const FRanMapLightFixtureEntry& F : RawFixtures)
		{
			const FVector Pos(F.UEX, bFlipY ? -F.UEY : F.UEY, F.UEZ);
			double MinAnchorDist = 1e12;
			for (const FVector& AP : AnchorPoints)
			{
				MinAnchorDist = FMath::Min(MinAnchorDist, FVector::Dist(Pos, AP));
			}
			if (F.Source.Equals(TEXT("DxLight"), ESearchCase::IgnoreCase))
			{
				MinAnchorDist -= 50.0;
			}

			FLinearColor FinalColor = WarmFixtureBase;
			if (FMath::Max3(F.R, F.G, F.B) > 0.05f)
			{
				const FLinearColor FixTint(FMath::Clamp(F.R, 0.0f, 1.0f), FMath::Clamp(F.G, 0.0f, 1.0f), FMath::Clamp(F.B, 0.0f, 1.0f));
				FinalColor = FMath::Lerp(WarmFixtureBase, FixTint, 0.25f);
			}
			const float Radius = FMath::Clamp(F.RangeUE > 10.0f ? F.RangeUE : 1300.0f, 1100.0f, 1600.0f);
			const float Intensity = FMath::GetMappedRangeValueClamped(FVector2D(1100.0f, 1600.0f), FVector2D(8.5f, 12.0f), Radius);
			Scored.Add({ Pos, FinalColor, Intensity, Radius, MinAnchorDist });
		}

		Scored.Sort([](const FScoredFixture& A, const FScoredFixture& B) {
			return A.PriorityScore < B.PriorityScore;
		});

		// Deduplicate within >= 350u
		TArray<FScoredFixture> Deduped;
		Deduped.Reserve(Scored.Num());
		for (const FScoredFixture& Cand : Scored)
		{
			bool bTooClose = false;
			for (const FScoredFixture& Kept : Deduped)
			{
				if (FVector::Dist(Cand.Pos, Kept.Pos) < 350.0)
				{
					bTooClose = true;
					break;
				}
			}
			if (!bTooClose)
			{
				Deduped.Add(Cand);
			}
		}

		TArray<FScoredFixture> Selected;
		Selected.Reserve(MaxNightLightsPerMap);
		if (Deduped.Num() <= MaxNightLightsPerMap)
		{
			Selected = MoveTemp(Deduped);
		}
		else
		{
			// First 24 nearest spawn/plaza/gates, then 24 farthest-point sampled for wide map path coverage
			constexpr int32 NearQuota = 24;
			TArray<bool> Used;
			Used.Init(false, Deduped.Num());
			for (int32 i = 0; i < Deduped.Num() && Selected.Num() < NearQuota; ++i)
			{
				Selected.Add(Deduped[i]);
				Used[i] = true;
			}
			while (Selected.Num() < MaxNightLightsPerMap)
			{
				int32 BestIdx = INDEX_NONE;
				double BestMinDist = -1.0;
				for (int32 i = 0; i < Deduped.Num(); ++i)
				{
					if (Used[i]) continue;
					double MinD = 1e12;
					for (const FScoredFixture& S : Selected)
					{
						MinD = FMath::Min(MinD, FVector::Dist(Deduped[i].Pos, S.Pos));
					}
					if (MinD > BestMinDist)
					{
						BestMinDist = MinD;
						BestIdx = i;
					}
				}
				if (BestIdx == INDEX_NONE) break;
				Used[BestIdx] = true;
				Selected.Add(Deduped[BestIdx]);
			}
		}

		for (const FScoredFixture& S : Selected)
		{
			SpawnWarmFixtureLight(S.Pos, S.Color, S.Intensity, S.Radius);
		}
	}

	// 2. Indoor maps with 0 fixtures: sparse warm overhead ceiling fill (0 poles!)
	if (bIsIndoor && FixtureLightsSpawned == 0)
	{
		const double MinX = FMath::Max(MapBounds.Min.X + 250.0, SpawnPos.X - 12000.0);
		const double MaxX = FMath::Min(MapBounds.Max.X - 250.0, SpawnPos.X + 12000.0);
		const double MinY = FMath::Max(MapBounds.Min.Y + 250.0, SpawnPos.Y - 12000.0);
		const double MaxY = FMath::Min(MapBounds.Max.Y - 250.0, SpawnPos.Y + 12000.0);
		const double Span = FMath::Max(MaxX - MinX, MaxY - MinY);
		const double FillStep = FMath::Clamp(Span / 4.0, 1400.0, 2400.0);

		for (double X = MinX; X <= MaxX && FixtureLightsSpawned < 12; X += FillStep)
		{
			for (double Y = MinY; Y <= MaxY && FixtureLightsSpawned < 12; Y += FillStep)
			{
				double FZ = 0.0;
				if (!FindFlatWalkableHit(World, X, Y, TraceTopZ, TraceBotZ, RefFloorZ, LocalPawn, false, FZ))
				{
					continue;
				}
				const FVector LightPos(X, Y, FZ + 320.0);
				bool bTooClose = false;
				for (const FVector& Existing : PlacedFixtureLocations)
				{
					if (FVector::Dist2D(LightPos, Existing) < 1200.0)
					{
						bTooClose = true;
						break;
					}
				}
				if (!bTooClose)
				{
					SpawnWarmFixtureLight(LightPos, FLinearColor(1.0f, 0.78f, 0.46f), 9.5f, 1500.0f);
				}
			}
		}
	}

	// 3. Supplemental Sleek Streetlamps (Outdoor Only when < 6 fixture lights)
	if (!bIsIndoor && FixtureLightsSpawned < 6)
	{
		UStaticMesh* StreetLampMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RanEffects/SM_RanStreetLamp.SM_RanStreetLamp"));
		if (!StreetLampMesh)
		{
			UE_LOG(LogTemp, Warning, TEXT("[RanNightLights] Missing /Game/RanEffects/SM_RanStreetLamp; skipping supplemental poles."));
		}
		else
		{
			const int32 MaxSupplementalPoles = FMath::Min(24, MaxNightLightsPerMap - FixtureLightsSpawned);
			const FBox LampBox = StreetLampMesh->GetBoundingBox();
			const double PivotOffsetZ = -LampBox.Min.Z;
			const double LanternHeadX = (LampBox.Max.X > 15.0) ? (LampBox.Max.X - 11.5) : LampBox.GetCenter().X;
			const double LanternHeadZ = FMath::Clamp(LampBox.Max.Z - 22.0, 350.0, 385.0);
			const FVector LightRelOffset(LanternHeadX, LampBox.GetCenter().Y, LanternHeadZ);
			UMaterialInterface* FallbackBaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			UMaterialInterface* FallbackGlassMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanStreetLamp_Glass.M_RanStreetLamp_Glass"));

			const bool bIsMarketMap = ActiveKey.Equals(TEXT("mrm_tradezone_new"), ESearchCase::IgnoreCase) || Controller->bShowingMarketGeometry;
			const FVector MapCenter = MapBounds.GetCenter();
			const double MinX = FMath::Max(MapBounds.Min.X + 250.0, MapCenter.X - 18000.0);
			const double MaxX = FMath::Min(MapBounds.Max.X - 250.0, MapCenter.X + 18000.0);
			const double MinY = FMath::Max(MapBounds.Min.Y + 250.0, MapCenter.Y - 18000.0);
			const double MaxY = FMath::Min(MapBounds.Max.Y - 250.0, MapCenter.Y + 18000.0);

			auto PassesStaticClearance = [&](const FVector2D& XY) -> bool
			{
				const FVector P(XY.X, XY.Y, RefFloorZ);
				if (FVector::Dist2D(P, SpawnPos) < 300.0) return false;
				for (const FVector& GP : GatePositions)
				{
					if (FVector::Dist2D(P, GP) < 250.0) return false;
				}
				for (const FVector& NP : NpcPositions)
				{
					if (FVector::Dist2D(P, NP) < 250.0) return false;
				}
				// Market Place central stalls/parasols/carts exclusion (>= 450u clear even though SM_RanMarket_Alpha has NoCollision)
				if (bIsMarketMap)
				{
					const double CanonicalY = bFlipY ? -XY.Y : XY.Y;
					if (FMath::Abs(XY.X) < 1850.0 && CanonicalY > -5400.0 && CanonicalY < 1850.0) return false;
					if (FVector::Dist2D(P, SpawnPos) < 1200.0) return false;
				}
				return true;
			};

			auto EvaluatePoleCandidate = [&](const FVector2D& XY, FVector& OutGroundPos, FRotator& OutRot) -> bool
			{
				if (!PassesStaticClearance(XY)) return false;

				double CenterZ = 0.0;
				if (!FindFlatWalkableHit(World, XY.X, XY.Y, TraceTopZ, TraceBotZ, RefFloorZ, LocalPawn, true, CenterZ))
				{
					return false;
				}
				if (CenterZ < MapBounds.Min.Z - 200.0 || CenterZ > MapBounds.Max.Z + 200.0)
				{
					return false;
				}
				// Prevent supplemental poles from spawning on elevated rooftops above the playable plaza
				if (FMath::Abs(CenterZ - RefFloorZ) > 280.0)
				{
					return false;
				}

				// Footprint flatness: <= 25u Z variance across +-120u
				static const FVector2D FootOffsets[4] = {
					FVector2D(120.0, 0.0), FVector2D(-120.0, 0.0),
					FVector2D(0.0, 120.0), FVector2D(0.0, -120.0)
				};
				for (const FVector2D& FO : FootOffsets)
				{
					double SampleZ = 0.0;
					if (!FindFlatWalkableHit(World, XY.X + FO.X, XY.Y + FO.Y, CenterZ + 180.0, CenterZ - 180.0, CenterZ, LocalPawn, true, SampleZ))
					{
						return false;
					}
					if (FMath::Abs(SampleZ - CenterZ) > 25.0)
					{
						return false;
					}
				}

				// Corridor/doorway width >= 600u and perimeter/road-edge + >= 450u inward walkable check
				static const FVector AxisDirs[4] = {
					FVector(1.0, 0.0, 0.0),
					FVector(0.0, 1.0, 0.0),
					FVector(0.70710678, 0.70710678, 0.0),
					FVector(0.70710678, -0.70710678, 0.0)
				};
				const FVector WaistOrigin(XY.X, XY.Y, CenterZ + 110.0);
				bool bFoundPerimeterEdge = false;
				bool bFoundOpenInward = false;
				FVector BestInwardDir = FVector::ForwardVector;

				for (const FVector& D : AxisDirs)
				{
					const double ClearPos = MeasureWallClearance(World, WaistOrigin, D, 1200.0, LocalPawn, bNegScaleMap);
					const double ClearNeg = MeasureWallClearance(World, WaistOrigin, -D, 1200.0, LocalPawn, bNegScaleMap);

					// Reject narrow corridors/doorways (< 600u wide)
					if (ClearPos + ClearNeg < 600.0)
					{
						return false;
					}

					auto CheckInwardSide = [&](const FVector& OutDir, double ClearOut, const FVector& InDir, double ClearIn)
					{
						if (ClearIn < 450.0) return;

						// Verify >= 450u unobstructed walkable space on the inward side
						double InZ1 = 0.0, InZ2 = 0.0;
						const bool bWalk1 = FindFlatWalkableHit(World, XY.X + InDir.X * 260.0, XY.Y + InDir.Y * 260.0, CenterZ + 220.0, CenterZ - 220.0, CenterZ, LocalPawn, true, InZ1);
						const bool bWalk2 = FindFlatWalkableHit(World, XY.X + InDir.X * 460.0, XY.Y + InDir.Y * 460.0, CenterZ + 220.0, CenterZ - 220.0, CenterZ, LocalPawn, true, InZ2);
						if (!bWalk1 || !bWalk2 || FMath::Abs(InZ1 - CenterZ) > 35.0 || FMath::Abs(InZ2 - CenterZ) > 35.0)
						{
							return;
						}

						bFoundOpenInward = true;

						// Edge/wall/curb on outward side: wall within 180..420u OR walkable floor ends/drops at 280..380u
						bool bHasEdge = (ClearOut >= 150.0 && ClearOut <= 420.0);
						if (!bHasEdge)
						{
							double OutZ = 0.0;
							if (!FindFlatWalkableHit(World, XY.X + OutDir.X * 320.0, XY.Y + OutDir.Y * 320.0, CenterZ + 200.0, CenterZ - 200.0, CenterZ, LocalPawn, true, OutZ)
								|| FMath::Abs(OutZ - CenterZ) > 40.0)
							{
								bHasEdge = true;
							}
						}
						if (bHasEdge)
						{
							bFoundPerimeterEdge = true;
							BestInwardDir = InDir;
						}
					};

					CheckInwardSide(D, ClearPos, -D, ClearNeg);
					CheckInwardSide(-D, ClearNeg, D, ClearPos);
				}

				if (!bFoundOpenInward || !bFoundPerimeterEdge) return false;

				OutGroundPos = FVector(XY.X, XY.Y, CenterZ);
				OutRot = FRotator(0.0f, BestInwardDir.Rotation().Yaw, 0.0f);
				return true;
			};

			struct FPoleCandidate
			{
				FVector GroundPos;
				FRotator Rot;
				double SortScore;
			};
			TArray<FPoleCandidate> PoleCandidates;

			// Priority A: Gate-flanking spots
			for (const FVector& GP : GatePositions)
			{
				for (int32 Ring = 0; Ring < 2; ++Ring)
				{
					const double R = (Ring == 0) ? 380.0 : 500.0;
					for (int32 Ang = 0; Ang < 8; ++Ang)
					{
						const double Rad = FMath::DegreesToRadians(45.0 * Ang);
						const FVector2D XY(GP.X + FMath::Cos(Rad) * R, GP.Y + FMath::Sin(Rad) * R);
						FVector GPos;
						FRotator GRot;
						if (EvaluatePoleCandidate(XY, GPos, GRot))
						{
							PoleCandidates.Add({ GPos, GRot, FVector::Dist2D(GPos, SpawnPos) * 0.25 });
						}
					}
				}
			}

			// Priority B: Perimeter / road-edge scan
			const double MaxSpan = FMath::Max(MaxX - MinX, MaxY - MinY);
			const double ScanStep = (MaxSpan > 100.0) ? FMath::Clamp(MaxSpan / 26.0, 380.0, 680.0) : 500.0;
			for (double X = MinX; X <= MaxX; X += ScanStep)
			{
				for (double Y = MinY; Y <= MaxY; Y += ScanStep)
				{
					FVector GPos;
					FRotator GRot;
					if (EvaluatePoleCandidate(FVector2D(X, Y), GPos, GRot))
					{
						PoleCandidates.Add({ GPos, GRot, 5000.0 + FVector::Dist2D(GPos, SpawnPos) });
					}
				}
			}

			PoleCandidates.Sort([](const FPoleCandidate& A, const FPoleCandidate& B) {
				return A.SortScore < B.SortScore;
			});

			TArray<FVector> PlacedPoleLocations;
			for (const FPoleCandidate& Cand : PoleCandidates)
			{
				if (SupplementalPolesSpawned >= MaxSupplementalPoles) break;

				bool bTooClose = false;
				for (const FVector& ExistingPole : PlacedPoleLocations)
				{
					if (FVector::Dist2D(Cand.GroundPos, ExistingPole) < 1400.0)
					{
						bTooClose = true;
						break;
					}
				}
				if (bTooClose) continue;

				for (const FVector& ExistingFix : PlacedFixtureLocations)
				{
					if (FVector::Dist2D(Cand.GroundPos, ExistingFix) < 700.0)
					{
						bTooClose = true;
						break;
					}
				}
				if (bTooClose) continue;

				const FVector ActorLoc(Cand.GroundPos.X, Cand.GroundPos.Y, Cand.GroundPos.Z + PivotOffsetZ);
				AActor* LampActor = World->SpawnActor<AActor>(AActor::StaticClass(), ActorLoc, Cand.Rot, SP);
				if (!LampActor) continue;

				LampActor->Tags.Add(TEXT("RAN_NIGHT_LAMP"));
				LampActor->Tags.Add(TEXT("RAN_NIGHT_POLE"));

				UStaticMeshComponent* LampComp = NewObject<UStaticMeshComponent>(LampActor, TEXT("StreetLampMesh"));
				LampComp->SetStaticMesh(StreetLampMesh);
				LampComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				LampComp->SetCastShadow(false);
				LampActor->SetRootComponent(LampComp);
				LampComp->RegisterComponent();
				LampActor->SetActorLocationAndRotation(ActorLoc, Cand.Rot);

				// Slot 0: dark cast iron (keep authored material, or fallback if null)
				if (!LampComp->GetMaterial(0) && FallbackBaseMat)
				{
					if (UMaterialInstanceDynamic* IronMat = UMaterialInstanceDynamic::Create(FallbackBaseMat, LampActor))
					{
						IronMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.06f, 0.07f, 0.09f));
						LampComp->SetMaterial(0, IronMat);
					}
				}
				// Slot 1: lantern glass wired to NightLanternMats
				UMaterialInterface* GlassBase = LampComp->GetMaterial(1) ? LampComp->GetMaterial(1) : (FallbackGlassMat ? FallbackGlassMat : FallbackBaseMat);
				if (GlassBase)
				{
					if (UMaterialInstanceDynamic* LanternMat = UMaterialInstanceDynamic::Create(GlassBase, LampActor))
					{
						const FLinearColor LanternGlow(6.0f, 4.2f, 1.8f);
						LanternMat->SetVectorParameterValue(TEXT("Color"), LanternGlow);
						LanternMat->SetVectorParameterValue(TEXT("EmissiveColor"), LanternGlow);
						LampComp->SetMaterial(1, LanternMat);
						Controller->NightLanternMats.Add(LanternMat);
					}
				}

				UPointLightComponent* LightComp = NewObject<UPointLightComponent>(LampActor, TEXT("LampLight"));
				LightComp->SetupAttachment(LampComp);
				LightComp->SetRelativeLocation(LightRelOffset);
				LightComp->SetMobility(EComponentMobility::Movable);
				LightComp->bUseInverseSquaredFalloff = false;
				LightComp->SetLightFalloffExponent(2.0f);
				LightComp->SetLightColor(FLinearColor(1.0f, 0.76f, 0.42f));
				LightComp->SetIntensity(10.0f);
				LightComp->SetAttenuationRadius(1350.0f);
				LightComp->SetSourceRadius(24.0f);
				LightComp->MaxDrawDistance = 9500.0f;
				LightComp->MaxDistanceFadeRange = 2000.0f;
				LightComp->SetCastShadows(false);
				LightComp->SetVisibility(true);
				LightComp->RegisterComponent();

				if (Controller->ActiveGraphicsQuality >= 2)
				{
					if (UNiagaraSystem* FireflySys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/RanEffects/Niagara/NS_Ran_Fireflies.NS_Ran_Fireflies")))
					{
						if (UNiagaraComponent* FireflyComp = NewObject<UNiagaraComponent>(LampActor, TEXT("LampFireflies")))
						{
							FireflyComp->SetupAttachment(LampComp);
							FireflyComp->SetRelativeLocation(LightRelOffset);
							FireflyComp->SetAutoActivate(true);
							FireflyComp->SetAsset(FireflySys);
							FireflyComp->SetVisibility(true);
							FireflyComp->SetHiddenInGame(false);
							FireflyComp->RegisterComponent();
						}
					}
				}

				Controller->NightLampActors.Add(LampActor);
				Controller->NightLampLightComps.Add(LightComp);
				PlacedPoleLocations.Add(Cand.GroundPos);
				SupplementalPolesSpawned++;
			}
		}
	}

	Controller->LastNightLampMapKey = ActiveKey;
	Controller->LastNightFixtureCount = FixtureLightsSpawned;
	Controller->LastNightPoleCount = SupplementalPolesSpawned;
	Controller->bLastNightMapIndoor = bIsIndoor;

	UE_LOG(LogTemp, Display, TEXT("[RanNightLights] Map='%s' Type=%s ScaleY=%.2f FlipY=%d FixtureLights=%d SupplementalPoles=%d Total=%d"),
		*ActiveKey, bIsIndoor ? TEXT("Indoor") : TEXT("Outdoor"), ActiveMapActorScaleY, bFlipY ? 1 : 0,
		FixtureLightsSpawned, SupplementalPolesSpawned, Controller->NightLampActors.Num());

	return Controller->NightLampActors.Num();
}

void FRanMapVisualsHelper::ClearReflectionCaptures(UWorld* World)
{
	if (!World) return;
	TArray<ASphereReflectionCapture*> ToDestroy;
	for (TActorIterator<ASphereReflectionCapture> It(World); It; ++It)
	{
		ASphereReflectionCapture* Cap = *It;
		if (Cap && IsValid(Cap) && Cap->Tags.Contains(AutoReflectionCaptureTag))
		{
			ToDestroy.Add(Cap);
		}
	}
	for (ASphereReflectionCapture* Cap : ToDestroy)
	{
		Cap->Destroy();
	}
}

int32 FRanMapVisualsHelper::SpawnReflectionCapturesForActiveMap(ARanPlayerController* Controller)
{
	if (!Controller) return 0;
	UWorld* World = Controller->GetWorld();
	if (!World || World->bIsTearingDown) return 0;

	const FString ActiveKey = Controller->ActiveStreamedMapKey.IsEmpty()
		? TEXT("w_school_01")
		: Controller->ActiveStreamedMapKey.TrimStartAndEnd().ToLower();
	const FName MapReflTag(*FString::Printf(TEXT("RanReflMap_%s"), *ActiveKey));

	bool bNeedRebuild = false;
	int32 ExistingCount = 0;
	for (TActorIterator<ASphereReflectionCapture> It(World); It; ++It)
	{
		ASphereReflectionCapture* Cap = *It;
		if (Cap && IsValid(Cap) && Cap->Tags.Contains(AutoReflectionCaptureTag))
		{
			if (!Cap->Tags.Contains(MapReflTag))
			{
				bNeedRebuild = true;
				break;
			}
			ExistingCount++;
		}
	}
	if (!bNeedRebuild && ExistingCount > 0)
	{
		return ExistingCount;
	}

	ClearReflectionCaptures(World);

	APawn* LocalPawn = Controller->GetPawn();
	FBox MapBounds = ComputeActiveMapBounds(Controller);
	FVector SpawnPos = LocalPawn
		? LocalPawn->GetActorLocation()
		: URanNetBridgeSubsystem::RanPosToUnrealPos(FVector(-25.0f, -150.0f, 1130.0f));
	if (!MapBounds.IsValid)
	{
		MapBounds = FBox(SpawnPos - FVector(8000.0, 8000.0, 1000.0), SpawnPos + FVector(8000.0, 8000.0, 1000.0));
	}

	const FVector PlayCenter = MapBounds.IsInsideOrOn(SpawnPos) ? SpawnPos : MapBounds.GetCenter();
	const double RefFloorZ = (LocalPawn && MapBounds.IsInsideOrOn(LocalPawn->GetActorLocation()))
		? (LocalPawn->GetActorLocation().Z - 52.0)
		: PlayCenter.Z;
	const double TraceTopZ = MapBounds.Max.Z + 800.0;
	const double TraceBotZ = MapBounds.Min.Z - 800.0;

	double EffMinX = FMath::Max(MapBounds.Min.X + 300.0, PlayCenter.X - 9500.0);
	double EffMaxX = FMath::Min(MapBounds.Max.X - 300.0, PlayCenter.X + 9500.0);
	if (EffMinX > EffMaxX) { EffMinX = EffMaxX = PlayCenter.X; }

	double EffMinY = FMath::Max(MapBounds.Min.Y + 300.0, PlayCenter.Y - 9500.0);
	double EffMaxY = FMath::Min(MapBounds.Max.Y - 300.0, PlayCenter.Y + 9500.0);
	if (EffMinY > EffMaxY) { EffMinY = EffMaxY = PlayCenter.Y; }

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.ObjectFlags |= RF_Transient;

	TArray<FVector> SpawnedPositions;
	int32 GridSpawned = 0;
	int32 WaterSpawned = 0;

	auto TrySpawnCapture = [&](const FVector& Pos, float Radius, float Brightness, double DedupDist) -> bool
	{
		for (const FVector& Existing : SpawnedPositions)
		{
			if (FVector::Dist(Pos, Existing) < DedupDist)
			{
				return false;
			}
		}
		if (ASphereReflectionCapture* Cap = World->SpawnActor<ASphereReflectionCapture>(ASphereReflectionCapture::StaticClass(), Pos, FRotator::ZeroRotator, SP))
		{
			Cap->Tags.AddUnique(AutoReflectionCaptureTag);
			Cap->Tags.AddUnique(MapReflTag);
			if (USphereReflectionCaptureComponent* SRCC = Cast<USphereReflectionCaptureComponent>(Cap->GetCaptureComponent()))
			{
				SRCC->ReflectionSourceType = EReflectionSourceType::CapturedScene;
				SRCC->InfluenceRadius = Radius;
				SRCC->Brightness = Brightness;
				SRCC->MarkDirtyForRecapture();
			}
			SpawnedPositions.Add(Pos);
			return true;
		}
		return false;
	};

	// 1. 3x3 grid across playable MapBounds
	static constexpr double GridFrac[3] = { 0.2, 0.5, 0.8 };
	for (int32 ix = 0; ix < 3; ++ix)
	{
		const double X = FMath::Lerp(EffMinX, EffMaxX, GridFrac[ix]);
		for (int32 iy = 0; iy < 3; ++iy)
		{
			const double Y = FMath::Lerp(EffMinY, EffMaxY, GridFrac[iy]);
			double GroundZ = RefFloorZ;
			FindFlatWalkableHit(World, X, Y, TraceTopZ, TraceBotZ, RefFloorZ, LocalPawn, false, GroundZ);
			if (TrySpawnCapture(FVector(X, Y, GroundZ + 350.0), 4500.0f, 1.15f, 1400.0))
			{
				GridSpawned++;
			}
		}
	}

	// 2. Dedicated captures over detected water/fountain/market mirror coordinates (MI_waterfloor_0, MI_RanWorld_water*)
	auto IsWaterMaterial = [](const UMaterialInterface* Mat) -> bool
	{
		if (!Mat) return false;
		const FString Lower = Mat->GetName().ToLower();
		if (Lower.Contains(TEXT("waterproofcover")) || Lower.Contains(TEXT("watertank")) || Lower.Contains(TEXT("watermelon")))
		{
			return false;
		}
		if (Lower.Contains(TEXT("mi_waterfloor"))
			|| Lower.Contains(TEXT("mi_ranworld_water"))
			|| Lower.Contains(TEXT("m_ranwater"))
			|| Lower.Contains(TEXT("waterpool"))
			|| Lower.Contains(TEXT("waterfall"))
			|| Lower.Contains(TEXT("water")))
		{
			return true;
		}
		if (const UMaterial* BaseMat = Mat->GetMaterial())
		{
			if (BaseMat->GetName().ToLower().Contains(TEXT("m_ranwater")))
			{
				return true;
			}
		}
		return false;
	};

	TArray<FVector> WaterCandidates;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (!A || A->IsHidden() || IsMapSkySphereActor(A)) continue;
		if (A->Tags.Contains(TEXT("RAN_NIGHT_LAMP")) || A->Tags.Contains(TEXT("RAN_NIGHT_POLE"))
			|| A->Tags.Contains(TEXT("RanStyle3FoliageActor")) || A->Tags.Contains(TEXT("RanStyle3MagicCircle"))
			|| A->Tags.Contains(TEXT("RanPhaseDMapPropsActor"))
			|| A->Tags.Contains(AutoReflectionCaptureTag))
		{
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> SMCs;
		A->GetComponents(SMCs);
		for (const UStaticMeshComponent* SMC : SMCs)
		{
			if (!SMC || SMC->bHiddenInGame || SMC->Bounds.SphereRadius >= 5500.0f) continue;
			const int32 NumMats = SMC->GetNumMaterials();
			for (int32 i = 0; i < NumMats; ++i)
			{
				if (IsWaterMaterial(SMC->GetMaterial(i)))
				{
					WaterCandidates.Add(SMC->Bounds.Origin + FVector(0.0, 0.0, 220.0));
					break;
				}
			}
		}
	}

	// Trace 13x13 grid for water sections inside monolithic map meshes
	FCollisionQueryParams WaterParams(SCENE_QUERY_STAT(RanWaterCaptureTrace), true);
	if (LocalPawn) WaterParams.AddIgnoredActor(LocalPawn);
	WaterParams.bReturnFaceIndex = true;

	constexpr int32 WaterGridN = 13;
	for (int32 ix = 0; ix < WaterGridN; ++ix)
	{
		const double FracX = static_cast<double>(ix) / static_cast<double>(WaterGridN - 1);
		const double X = FMath::Lerp(EffMinX, EffMaxX, FracX);
		for (int32 iy = 0; iy < WaterGridN; ++iy)
		{
			const double FracY = static_cast<double>(iy) / static_cast<double>(WaterGridN - 1);
			const double Y = FMath::Lerp(EffMinY, EffMaxY, FracY);

			auto ScanWaterTrace = [&](bool bDownward, ECollisionChannel Channel)
			{
				TArray<FHitResult> Hits;
				const FVector Start(X, Y, bDownward ? TraceTopZ : TraceBotZ);
				const FVector End(X, Y, bDownward ? TraceBotZ : TraceTopZ);
				World->LineTraceMultiByChannel(Hits, Start, End, Channel, WaterParams);
				for (const FHitResult& H : Hits)
				{
					if (!H.bBlockingHit) continue;
					if (IsIgnoredLampTraceActor(H.GetActor(), LocalPawn)) continue;
					const UPrimitiveComponent* Comp = H.GetComponent();
					if (!Comp) continue;
					int32 SecIdx = 0;
					UMaterialInterface* Mat = Comp->GetMaterialFromCollisionFaceIndex(H.FaceIndex, SecIdx);
					if (!Mat) Mat = Comp->GetMaterial(0);
					if (IsWaterMaterial(Mat))
					{
						WaterCandidates.Add(H.ImpactPoint + FVector(0.0, 0.0, 220.0));
					}
				}
			};
			ScanWaterTrace(true, ECC_WorldStatic);
			ScanWaterTrace(false, ECC_WorldStatic);
			ScanWaterTrace(true, ECC_Visibility);
			ScanWaterTrace(false, ECC_Visibility);
		}
	}

	constexpr int32 MaxWaterCaptures = 6;
	for (const FVector& WC : WaterCandidates)
	{
		if (WaterSpawned >= MaxWaterCaptures) break;
		bool bTooCloseToWater = false;
		for (int32 i = GridSpawned; i < SpawnedPositions.Num(); ++i)
		{
			if (FVector::Dist(WC, SpawnedPositions[i]) < 2200.0)
			{
				bTooCloseToWater = true;
				break;
			}
		}
		if (!bTooCloseToWater && TrySpawnCapture(WC, 3200.0f, 1.20f, 600.0))
		{
			WaterSpawned++;
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[RanReflectionCaptures] Map='%s' Spawned=%d (Grid=%d Water=%d)"),
		*ActiveKey, SpawnedPositions.Num(), GridSpawned, WaterSpawned);
	return SpawnedPositions.Num();
}

void FRanMapVisualsHelper::ApplyLightingMoodState(ARanPlayerController* Controller, int32 Mood)
{
	if (!Controller) return;
	const int32 ClampedMood = FMath::Clamp(Mood, 0, 2);
	const bool bNight = (ClampedMood == 2);
	const bool bGoldenHour = (ClampedMood == 1);

	Controller->LightingMood = ClampedMood;
	Controller->bNightMode = bNight;

	UWorld* World = Controller->GetWorld();
	if (!World) return;

	// 0. Spawn deduplicated transient ASphereReflectionCapture grid + water captures for the active map
	SpawnReflectionCapturesForActiveMap(Controller);

	// 0b. Apply DX12 Lumen DiffuseIndirect workaround for negative-Y-scaled streamed maps (e.g. mrm_tradezone_new, w_city_01)
	const FString ActiveKey = Controller->ActiveStreamedMapKey.IsEmpty()
		? TEXT("w_school_01")
		: Controller->ActiveStreamedMapKey.TrimStartAndEnd().ToLower();
	const bool bIsGroundZero = ActiveKey.Equals(TEXT("ground_zero"), ESearchCase::IgnoreCase);
	const bool bIsNativeSchool = ActiveKey.Equals(TEXT("w_school_01"), ESearchCase::IgnoreCase);
	const double ActiveMapActorScaleY = GetActiveOpaqueMapScaleY(Controller, ActiveKey, bIsNativeSchool);
	const bool bNegScaleMap = (!bIsNativeSchool && ActiveMapActorScaleY < 0.0);
	FRanGraphicsOptimizer::ApplyStreamedMapLumenWorkaround(bNegScaleMap);

	// 1. Directional Light (Day 5800K -38deg vs Golden Hour 3600K -20deg vs Moonlit Night -34deg)
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			if (bNight)
			{
				It->SetActorRotation(FRotator(-34.0f, 135.0f, 0.0f));
				DLC->SetAtmosphereSunLight(true);
				DLC->SetUseTemperature(false);
				DLC->SetLightColor(FLinearColor(0.22f, 0.40f, 0.96f));
				DLC->SetIntensity(bIsGroundZero ? 0.42f : 0.28f);
			}
			else if (bGoldenHour)
			{
				It->SetActorRotation(FRotator(bIsGroundZero ? -24.0f : -20.0f, bIsGroundZero ? -55.0f : -62.0f, 0.0f));
				DLC->SetAtmosphereSunLight(true);
				DLC->SetUseTemperature(false);
				DLC->SetLightColor(FLinearColor(1.0f, 0.50f, 0.18f));
				DLC->SetIntensity(bIsGroundZero ? 3.9f : 5.2f);
			}
			else
			{
				It->SetActorRotation(FRotator(bIsGroundZero ? -42.0f : -38.0f, bIsGroundZero ? -38.0f : -45.0f, 0.0f));
				DLC->SetAtmosphereSunLight(true);
				DLC->SetUseTemperature(true);
				DLC->SetTemperature(bIsGroundZero ? 5600.0f : 5800.0f);
				DLC->SetLightColor(FLinearColor::White);
				DLC->SetIntensity(bIsGroundZero ? 4.2f : 5.8f);
			}
			FRanStyle3VisualsManager::ApplyDX11DirectionalLightCSM(DLC);
			DLC->MarkRenderStateDirty();
		}
	}

	// 1b. SkyAtmosphere luminance & scattering per mood (Night uses dim moonlight + deep indigo sky)
	if (!Controller->IsCurrentMapIndoor())
	{
		for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
		{
			if (USkyAtmosphereComponent* SAC = It->FindComponentByClass<USkyAtmosphereComponent>())
			{
				if (bNight)
				{
					SAC->SetSkyLuminanceFactor(FLinearColor(0.005f, 0.011f, 0.038f));
					SAC->SetRayleighScatteringScale(0.025f);
					SAC->SetMieScatteringScale(0.003f);
					SAC->SetMultiScatteringFactor(0.18f);
				}
				else if (bGoldenHour)
				{
					SAC->SetSkyLuminanceFactor(FLinearColor(1.15f, 0.78f, 0.50f));
					SAC->SetRayleighScatteringScale(0.036f);
					SAC->SetMieScatteringScale(0.008f);
					SAC->SetMultiScatteringFactor(1.0f);
				}
				else
				{
					SAC->SetSkyLuminanceFactor(FLinearColor(1.0f, 1.0f, 1.0f));
					SAC->SetRayleighScatteringScale(0.0331f);
					SAC->SetMieScatteringScale(0.004f);
					SAC->SetMultiScatteringFactor(1.0f);
				}
				SAC->MarkRenderStateDirty();
			}
		}
	}

	// 2. SkyLight (Unified DX11 SM5 ground-bounce fill & DX12 Lumen real-time capture)
	const bool bIndoorMap = Controller->IsCurrentMapIndoor();
	const bool bRainActive = Controller->bWeatherRainEnabled && !bIndoorMap && (Controller->ActiveGraphicsQuality >= 1);
	FRanStyle3VisualsManager::ApplyDX11SkyLightFill(World, ClampedMood, bRainActive, bIndoorMap);

	// 3. Atmospheric Fog (Moonlit Midnight Mist vs Warm Golden Haze vs Crisp Daylight Haze)
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		if (UExponentialHeightFogComponent* FC = It->GetComponent())
		{
			if (bNight)
			{
				FC->SetFogDensity(bIsGroundZero ? 0.0072f : 0.011f);
				FC->SetFogInscatteringColor(bIsGroundZero ? FLinearColor(0.07f, 0.12f, 0.26f) : FLinearColor(0.04f, 0.08f, 0.20f));
				FC->SetStartDistance(bIsGroundZero ? 1600.0f : 1200.0f);
			}
			else if (bGoldenHour)
			{
				FC->SetFogDensity(bIsGroundZero ? 0.0048f : 0.0075f);
				FC->SetFogInscatteringColor(FLinearColor(0.74f, 0.50f, 0.32f));
				FC->SetStartDistance(bIsGroundZero ? 2100.0f : 1650.0f);
			}
			else
			{
				FC->SetFogDensity(bIsGroundZero ? 0.0038f : 0.006f);
				FC->SetFogInscatteringColor(bIsGroundZero ? FLinearColor(0.42f, 0.52f, 0.68f) : FLinearColor(0.45f, 0.58f, 0.78f));
				FC->SetStartDistance(bIsGroundZero ? 2600.0f : 2200.0f);
			}
		}
	}

	// 4. Post-Process ACES Filmic, Exposure & Bloom tuning
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		FPostProcessSettings& S = It->Settings;
		S.bOverride_FilmSlope = true;
		S.FilmSlope = bIsGroundZero ? 0.90f : 0.88f;
		S.bOverride_FilmToe = true;
		S.FilmToe = bIsGroundZero ? 0.48f : 0.55f;
		S.bOverride_FilmShoulder = true;
		S.FilmShoulder = 0.26f;

		S.bOverride_AutoExposureMethod = true;
		S.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		S.bOverride_AutoExposureMinBrightness = true;
		S.bOverride_AutoExposureMaxBrightness = true;
		S.bOverride_AutoExposureBias = true;
		S.bOverride_BloomIntensity = true;
		S.bOverride_BloomThreshold = true;
		S.bOverride_VignetteIntensity = true;
		S.bOverride_ColorSaturation = true;

		if (bIndoorMap)
		{
			S.AutoExposureMinBrightness = 1.0f;
			S.AutoExposureMaxBrightness = 1.0f;
			S.AutoExposureBias = bNight ? 0.0f : 0.15f;
			S.BloomIntensity = 0.28f;
			S.BloomThreshold = 1.25f;
			S.VignetteIntensity = 0.22f;
			S.ColorSaturation = FVector4(1.06, 1.06, 1.06, 1.0);
		}
		else if (bIsGroundZero)
		{
			if (bNight)
			{
				S.AutoExposureMinBrightness = 1.85f;
				S.AutoExposureMaxBrightness = 1.85f;
				S.AutoExposureBias = -0.05f;
				S.BloomIntensity = 0.40f;
				S.BloomThreshold = 1.15f;
				S.VignetteIntensity = 0.28f;
				S.ColorSaturation = FVector4(1.06, 1.08, 1.15, 1.0);
			}
			else if (bGoldenHour)
			{
				S.AutoExposureMinBrightness = 1.65f;
				S.AutoExposureMaxBrightness = 1.65f;
				S.AutoExposureBias = -0.18f;
				S.BloomIntensity = 0.38f;
				S.BloomThreshold = 1.26f;
				S.VignetteIntensity = 0.22f;
				S.ColorSaturation = FVector4(1.16, 1.08, 0.96, 1.0);
			}
			else
			{
				S.AutoExposureMinBrightness = 1.65f;
				S.AutoExposureMaxBrightness = 1.65f;
				S.AutoExposureBias = -0.18f;
				S.BloomIntensity = 0.30f;
				S.BloomThreshold = 1.32f;
				S.VignetteIntensity = 0.18f;
				S.ColorSaturation = FVector4(1.10, 1.10, 1.10, 1.0);
			}
		}
		else if (bNight)
		{
			S.AutoExposureMinBrightness = 2.30f;
			S.AutoExposureMaxBrightness = 2.30f;
			S.AutoExposureBias = -0.15f;
			S.BloomIntensity = 0.45f;
			S.BloomThreshold = 1.10f;
			S.VignetteIntensity = 0.34f;
			S.ColorSaturation = FVector4(1.06, 1.08, 1.18, 1.0);
		}
		else if (bGoldenHour)
		{
			S.AutoExposureMinBrightness = 2.00f;
			S.AutoExposureMaxBrightness = 2.00f;
			S.AutoExposureBias = -0.15f;
			S.BloomIntensity = 0.44f;
			S.BloomThreshold = 1.24f;
			S.VignetteIntensity = 0.24f;
			S.ColorSaturation = FVector4(1.18, 1.08, 0.92, 1.0);
		}
		else
		{
			S.AutoExposureMinBrightness = 2.00f;
			S.AutoExposureMaxBrightness = 2.00f;
			S.AutoExposureBias = -0.15f;
			S.BloomIntensity = 0.35f;
			S.BloomThreshold = 1.32f;
			S.VignetteIntensity = 0.20f;
			S.ColorSaturation = FVector4(1.06, 1.06, 1.06, 1.0);
		}

		FRanStyle3VisualsManager::ApplyDX11PostProcessLookdev(S, bRainActive, bIndoorMap);
	}

	// 5. Auto Night Streetlamps & Fireflies (spawn ONLY when Mood == 2, clear cleanly in Day/GoldenHour)
	SpawnNightLampsForActiveMap(Controller, bNight);

	// 6. Refresh reflection capture contents for current map mood/lighting
	FRanStyle3VisualsManager::RefreshWorldReflectionCaptures(World);
}

void FRanMapVisualsHelper::ApplyDayNightLightingState(ARanPlayerController* Controller, bool bNight)
{
	if (Controller)
	{
		Controller->ApplyLightingMood(bNight ? 2 : 0);
	}
}
