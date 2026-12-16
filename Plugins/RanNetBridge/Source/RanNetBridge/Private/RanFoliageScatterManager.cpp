#include "RanFoliageScatterManager.h"

#include "CollisionQueryParams.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"

namespace
{
	const FName TagFoliageActor(TEXT("RanStyle3FoliageActor"));
	const TCHAR* GrassMeshAssetPath = TEXT("/Game/RanEffects/Foliage/SM_RanGrassCluster_A.SM_RanGrassCluster_A");
	const TCHAR* ShrubMeshAssetPath = TEXT("/Game/RanEffects/Foliage/SM_RanRoadsideShrub_A.SM_RanRoadsideShrub_A");

	struct FFoliagePresetSpec
	{
		float DensityRatio;
		int32 MaxTotalInstances;
		int32 StartCullDistance;
		int32 EndCullDistance;
		bool bCastDynamicShadow;
	};

	const FFoliagePresetSpec GFoliagePresets[4] =
	{
		// Low (0): 25% / ~2,500, Cull 1200 / 1800, Shadow Off
		{ 0.25f,  2500, 1200, 1800, false },
		// Medium (1): 55% / ~6,000, Cull 2000 / 2800, Shadow Off
		{ 0.55f,  6000, 2000, 2800, false },
		// High (2): 85% / ~10,000, Cull 3200 / 4200, Shadow On (close)
		{ 0.85f, 10000, 3200, 4200, true },
		// Epic (3): 100% / ~14,000, Cull 4800 / 6000, Shadow On
		{ 1.00f, 14000, 4800, 6000, true },
	};

	constexpr int32 MaxMasterGrassCandidates = 12200;
	constexpr int32 MaxMasterShrubCandidates = 1800;

	struct FFoliageWorldState
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AActor> FoliageActor;
		TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent> GrassHISM;
		TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent> ShrubHISM;
		TArray<FTransform> MasterGrassTransforms;
		TArray<FTransform> MasterShrubTransforms;
		FString WldStem;
		bool bIsIndoor = false;
		bool bEnabled = true;
		int32 QualityLevel = 2;
	};

	TArray<FFoliageWorldState>& GetWorldStateList()
	{
		static TArray<FFoliageWorldState> StateList;
		return StateList;
	}

	void PruneInvalidWorldStates()
	{
		TArray<FFoliageWorldState>& StateList = GetWorldStateList();
		StateList.RemoveAll([](const FFoliageWorldState& S)
		{
			UWorld* W = S.World.Get();
			return (!W || W->bIsTearingDown);
		});
	}

	FFoliageWorldState* FindWorldState(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		for (FFoliageWorldState& S : GetWorldStateList())
		{
			if (S.World.Get() == World)
			{
				return &S;
			}
		}
		return nullptr;
	}

	FFoliageWorldState& FindOrAddWorldState(UWorld* World)
	{
		if (FFoliageWorldState* Existing = FindWorldState(World))
		{
			return *Existing;
		}
		FFoliageWorldState& Added = GetWorldStateList().AddDefaulted_GetRef();
		Added.World = World;
		return Added;
	}

	void RemoveWorldState(UWorld* World)
	{
		if (!World)
		{
			return;
		}
		GetWorldStateList().RemoveAll([World](const FFoliageWorldState& S)
		{
			return S.World.Get() == World;
		});
	}

	int32 ClampQualityLevel(int32 QualityLevel)
	{
		return FMath::Clamp(QualityLevel, 0, 3);
	}

	bool IsSkySphereActor(const AActor* Actor)
	{
		if (!Actor)
		{
			return false;
		}
		if (Actor->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase))
		{
			return true;
		}
		if (const UStaticMeshComponent* SMC = Actor->FindComponentByClass<UStaticMeshComponent>())
		{
			if (SMC->GetStaticMesh() && SMC->GetStaticMesh()->GetName().Contains(TEXT("SkySphere"), ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	bool IsIgnoredScatterActor(const AActor* HitActor)
	{
		if (!HitActor)
		{
			return true;
		}
		if (IsSkySphereActor(HitActor))
		{
			return true;
		}
		for (const FName& Tag : HitActor->Tags)
		{
			if (Tag == TagFoliageActor)
			{
				return true;
			}
			const FString TagStr = Tag.ToString();
			if (TagStr.StartsWith(TEXT("PC_"))
				|| TagStr.StartsWith(TEXT("CROW_"))
				|| TagStr.StartsWith(TEXT("ITEM_"))
				|| TagStr.StartsWith(TEXT("MONEY_"))
				|| TagStr.StartsWith(TEXT("GATE_"))
				|| TagStr == TEXT("RAN_NIGHT_LAMP")
				|| TagStr == TEXT("RAN_NIGHT_POLE")
				|| TagStr == TEXT("RanStyle3MagicCircle"))
			{
				return true;
			}
		}
		return false;
	}

	FString GetHitMaterialLowerName(const FHitResult& Hit)
	{
		const UPrimitiveComponent* Comp = Hit.GetComponent();
		if (!Comp)
		{
			return FString();
		}
		int32 SectionIdx = 0;
		UMaterialInterface* Mat = Comp->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, SectionIdx);
		if (!Mat)
		{
			Mat = Comp->GetMaterial(0);
		}
		return Mat ? Mat->GetName().ToLower() : FString();
	}

	bool IsBlocklistTokenMatch(const FString& LowerMatName)
	{
		static const TCHAR* BlocklistTokens[] =
		{
			TEXT("road"),
			TEXT("asph"),
			TEXT("street"),
			TEXT("sidewalk"),
			TEXT("ban"),
			TEXT("crossban"),
			TEXT("floor"),
			TEXT("tile"),
			TEXT("water"),
			TEXT("pool"),
			TEXT("pond"),
			TEXT("river"),
			TEXT("sea"),
			TEXT("lake"),
			TEXT("lava"),
			TEXT("bridge"),
			TEXT("bridege"),
			TEXT("brige"),
			TEXT("stair"),
			TEXT("step"),
			TEXT("roof"),
			TEXT("wall"),
			TEXT("billding"),
			TEXT("building"),
			TEXT("brick"),
			TEXT("conc"),
			TEXT("metal"),
			TEXT("wood"),
			TEXT("glass"),
			TEXT("win"),
			TEXT("car"),
			TEXT("bus"),
			TEXT("truck"),
			TEXT("playground"),
			TEXT("ssirum"),
			TEXT("track"),
			TEXT("court"),
			TEXT("gate"),
			TEXT("door"),
			TEXT("sign"),
			TEXT("lamp"),
			TEXT("light")
		};

		for (const TCHAR* Token : BlocklistTokens)
		{
			if (LowerMatName.Contains(Token, ESearchCase::CaseSensitive))
			{
				return true;
			}
		}
		return false;
	}

	bool IsAllowlistTokenMatch(const FString& LowerMatName)
	{
		static const TCHAR* AllowlistTokens[] =
		{
			TEXT("gazon"),
			TEXT("grass"),
			TEXT("gress"),
			TEXT("lawn"),
			TEXT("turf"),
			TEXT("dirtgrass"),
			TEXT("wallgrass"),
			TEXT("terraingrass"),
			TEXT("weed"),
			TEXT("moss"),
			TEXT("clover"),
			TEXT("origrass")
		};

		for (const TCHAR* Token : AllowlistTokens)
		{
			if (LowerMatName.Contains(Token, ESearchCase::CaseSensitive))
			{
				return true;
			}
		}
		return false;
	}

	bool IsGrassMaterialAllowed(const FString& LowerMatName)
	{
		if (LowerMatName.IsEmpty())
		{
			return false;
		}
		// Check explicit allowlist exceptions before blocklist (e.g. "wall" inside "wallgrass")
		if (LowerMatName.Contains(TEXT("wallgrass"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("origrass"), ESearchCase::CaseSensitive))
		{
			return true;
		}
		if (IsBlocklistTokenMatch(LowerMatName))
		{
			return false;
		}
		return IsAllowlistTokenMatch(LowerMatName);
	}

	bool IsRoadsideAdjacentMaterial(const FString& LowerMatName)
	{
		if (LowerMatName.IsEmpty())
		{
			return false;
		}
		return LowerMatName.Contains(TEXT("road"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("asph"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("street"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("sidewalk"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("ban"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("crossban"), ESearchCase::CaseSensitive);
	}

	bool IsCeilingFoliageMaterial(const FString& LowerMatName)
	{
		if (LowerMatName.IsEmpty())
		{
			return false;
		}
		return LowerMatName.Contains(TEXT("leaf"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("foliage"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("branch"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("tree"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("ivy"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("vine"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("bush"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("shrub"), ESearchCase::CaseSensitive)
			|| LowerMatName.Contains(TEXT("flower"), ESearchCase::CaseSensitive);
	}

	struct FSurfaceTraceCandidate
	{
		FVector ImpactPoint = FVector::ZeroVector;
		FVector EffectiveNormal = FVector::UpVector;
		FString MaterialLowerName;
		bool bExtraMap = false;
		bool bNegScale = false;
	};

	void CollectBidirectionalSurfaceHits(
		UWorld* World,
		double X,
		double Y,
		double SearchTopZ,
		double SearchBotZ,
		int32 MaxStepsPerDir,
		TArray<FSurfaceTraceCandidate>& OutCandidates)
	{
		OutCandidates.Reset();
		if (!World || SearchTopZ <= SearchBotZ)
		{
			return;
		}

		FCollisionQueryParams Params(SCENE_QUERY_STAT(RanFoliageScatterTrace), true);
		Params.bReturnFaceIndex = true;

		auto CollectDir = [&](bool bDownward, ECollisionChannel Channel)
		{
			double CurZ = bDownward ? SearchTopZ : SearchBotZ;
			const double EndZ = bDownward ? SearchBotZ : SearchTopZ;

			for (int32 Step = 0; Step < MaxStepsPerDir; ++Step)
			{
				if (bDownward ? (CurZ <= EndZ + 1.0) : (CurZ >= EndZ - 1.0))
				{
					break;
				}

				TArray<FHitResult> StepHits;
				World->LineTraceMultiByChannel(StepHits, FVector(X, Y, CurZ), FVector(X, Y, EndZ), Channel, Params);
				if (StepHits.Num() == 0)
				{
					break;
				}

				bool bHadBlocking = false;
				double NextZ = CurZ;
				for (const FHitResult& H : StepHits)
				{
					if (!H.bBlockingHit)
					{
						continue;
					}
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
					if (IsIgnoredScatterActor(HitActor))
					{
						continue;
					}

					const UPrimitiveComponent* HitComp = H.GetComponent();
					if (!HitComp)
					{
						continue;
					}

					const bool bNegScale = (HitComp->GetComponentToWorld().GetDeterminant() < 0.0);
					const bool bValidDir = bDownward
						? (!bNegScale && H.ImpactNormal.Z > 0.35f)
						: (bNegScale && H.ImpactNormal.Z < -0.35f);
					if (!bValidDir)
					{
						continue;
					}

					const FVector RawNormal(H.ImpactNormal);
					const FVector EffectiveNormal = (bNegScale ? -RawNormal : RawNormal).GetSafeNormal();
					if (EffectiveNormal.Z < 0.35f)
					{
						continue;
					}

					const bool bExtraMap = HitActor && HitActor->Tags.Contains(TEXT("RAN_EXTRA_MAP"));
					OutCandidates.Add({
						H.ImpactPoint,
						EffectiveNormal,
						GetHitMaterialLowerName(H),
						bExtraMap,
						bNegScale
					});
				}

				if (!bHadBlocking)
				{
					break;
				}
				CurZ = bDownward ? FMath::Min(CurZ - 2.0, NextZ - 2.0) : FMath::Max(CurZ + 2.0, NextZ + 2.0);
			}
		};

		CollectDir(true, ECC_WorldStatic);
		CollectDir(false, ECC_WorldStatic);
		CollectDir(true, ECC_Visibility);
		CollectDir(false, ECC_Visibility);

		if (OutCandidates.Num() == 0)
		{
			return;
		}

		bool bAnyExtra = false;
		for (const FSurfaceTraceCandidate& C : OutCandidates)
		{
			if (C.bExtraMap)
			{
				bAnyExtra = true;
				break;
			}
		}
		if (bAnyExtra)
		{
			OutCandidates.RemoveAll([](const FSurfaceTraceCandidate& C) { return !C.bExtraMap; });
		}

		OutCandidates.Sort([](const FSurfaceTraceCandidate& A, const FSurfaceTraceCandidate& B)
		{
			return A.ImpactPoint.Z > B.ImpactPoint.Z;
		});

		// Deduplicate hits within 4cm Z from ECC_WorldStatic + ECC_Visibility overlap
		TArray<FSurfaceTraceCandidate> Deduped;
		Deduped.Reserve(OutCandidates.Num());
		for (const FSurfaceTraceCandidate& C : OutCandidates)
		{
			if (Deduped.Num() == 0 || FMath::Abs(Deduped.Last().ImpactPoint.Z - C.ImpactPoint.Z) > 4.0)
			{
				Deduped.Add(C);
			}
		}
		OutCandidates = MoveTemp(Deduped);
	}

	bool HasCeilingAbove(UWorld* World, double X, double Y, double FloorZ, bool bNegScaleSurface)
	{
		if (!World)
		{
			return false;
		}

		FCollisionQueryParams Params(SCENE_QUERY_STAT(RanFoliageCeilingProbe), true);
		Params.bReturnFaceIndex = true;

		const double MinCeilingZ = FloorZ + 120.0;
		const double MaxCeilingZ = FloorZ + 1400.0;

		auto TraceSegment = [&](const FVector& Start, const FVector& End) -> bool
		{
			const ECollisionChannel Channels[2] = { ECC_WorldStatic, ECC_Visibility };
			for (ECollisionChannel Ch : Channels)
			{
				TArray<FHitResult> Hits;
				World->LineTraceMultiByChannel(Hits, Start, End, Ch, Params);
				for (const FHitResult& H : Hits)
				{
					if (!H.bBlockingHit)
					{
						continue;
					}
					if (IsIgnoredScatterActor(H.GetActor()))
					{
						continue;
					}
					if (H.ImpactPoint.Z >= MinCeilingZ && H.ImpactPoint.Z <= MaxCeilingZ)
					{
						const FString MatLower = GetHitMaterialLowerName(H);
						if (IsCeilingFoliageMaterial(MatLower))
						{
							continue;
						}
						return true;
					}
				}
			}
			return false;
		};

		if (TraceSegment(FVector(X, Y, FloorZ + 120.0), FVector(X, Y, FloorZ + 2500.0)))
		{
			return true;
		}
		if (bNegScaleSurface && TraceSegment(FVector(X, Y, FloorZ + 2500.0), FVector(X, Y, FloorZ + 120.0)))
		{
			return true;
		}
		return false;
	}

	bool FindBestLocalSurfaceZ(
		UWorld* World,
		double X,
		double Y,
		double RefZ,
		FSurfaceTraceCandidate& OutBest)
	{
		TArray<FSurfaceTraceCandidate> Hits;
		CollectBidirectionalSurfaceHits(World, X, Y, RefZ + 120.0, RefZ - 120.0, 4, Hits);
		if (Hits.Num() == 0)
		{
			return false;
		}

		double BestDist = 1e12;
		bool bFound = false;
		for (const FSurfaceTraceCandidate& C : Hits)
		{
			const double Dist = FMath::Abs(C.ImpactPoint.Z - RefZ);
			if (!bFound || Dist < BestDist)
			{
				BestDist = Dist;
				OutBest = C;
				bFound = true;
			}
		}
		return bFound;
	}

	bool PassesFourNeighborEdgeCheck(UWorld* World, const FVector& CenterPos)
	{
		static const FVector2D Offsets[4] =
		{
			FVector2D( 25.0,   0.0),
			FVector2D(-25.0,   0.0),
			FVector2D(  0.0,  25.0),
			FVector2D(  0.0, -25.0)
		};

		for (const FVector2D& Off : Offsets)
		{
			FSurfaceTraceCandidate NeighborHit;
			if (!FindBestLocalSurfaceZ(World, CenterPos.X + Off.X, CenterPos.Y + Off.Y, CenterPos.Z, NeighborHit))
			{
				return false;
			}
			// Prevent cliff/curb/edge overhang
			if ((CenterPos.Z - NeighborHit.ImpactPoint.Z) > 45.0)
			{
				return false;
			}
		}
		return true;
	}

	bool IsNearRoadside(UWorld* World, const FVector& CenterPos)
	{
		static const FVector2D RoadProbeOffsets[4] =
		{
			FVector2D( 110.0,    0.0),
			FVector2D(-110.0,    0.0),
			FVector2D(   0.0,  110.0),
			FVector2D(   0.0, -110.0)
		};

		for (const FVector2D& Off : RoadProbeOffsets)
		{
			FSurfaceTraceCandidate NeighborHit;
			if (FindBestLocalSurfaceZ(World, CenterPos.X + Off.X, CenterPos.Y + Off.Y, CenterPos.Z, NeighborHit))
			{
				if (IsRoadsideAdjacentMaterial(NeighborHit.MaterialLowerName))
				{
					return true;
				}
			}
		}
		return false;
	}

	FTransform MakeFoliageInstanceTransform(
		const FVector& ImpactPoint,
		const FVector& EffectiveNormal,
		float YawDegrees,
		const FVector& Scale3D)
	{
		const FVector AlignedUp = FMath::Lerp(FVector::UpVector, EffectiveNormal, 0.40f).GetSafeNormal();
		const FQuat TiltQuat = FQuat::FindBetweenNormals(FVector::UpVector, AlignedUp);
		const FQuat YawQuat(AlignedUp, FMath::DegreesToRadians(YawDegrees));
		const FQuat FinalRot = YawQuat * TiltQuat;

		// -2.5cm root sink along -Z so tuft roots never float on sloped terrain
		const FVector SinkLoc = ImpactPoint - FVector(0.0, 0.0, 2.5);
		return FTransform(FinalRot, SinkLoc, Scale3D);
	}

	void ShuffleTransforms(TArray<FTransform>& Arr, FRandomStream& Rng)
	{
		for (int32 i = Arr.Num() - 1; i > 0; --i)
		{
			const int32 j = Rng.RandRange(0, i);
			if (i != j)
			{
				Arr.Swap(i, j);
			}
		}
	}

	void InterleaveStrata(
		TArray<FTransform>& NearList,
		TArray<FTransform>& WideList,
		int32 MaxTotal,
		FRandomStream& Rng,
		TArray<FTransform>& OutCombined)
	{
		ShuffleTransforms(NearList, Rng);
		ShuffleTransforms(WideList, Rng);

		OutCombined.Reset();
		OutCombined.Reserve(FMath::Min(MaxTotal, NearList.Num() + WideList.Num()));

		int32 NearIdx = 0;
		int32 WideIdx = 0;
		int32 Step = 0;
		while (OutCombined.Num() < MaxTotal && (NearIdx < NearList.Num() || WideIdx < WideList.Num()))
		{
			// 3:7 near-focus to wide-map interleave so every preset tier covers both immediate view and hills/roadsides
			const bool bPreferNear = (Step % 10) < 3;
			if (bPreferNear && NearIdx < NearList.Num())
			{
				OutCombined.Add(NearList[NearIdx++]);
			}
			else if (WideIdx < WideList.Num())
			{
				OutCombined.Add(WideList[WideIdx++]);
			}
			else if (NearIdx < NearList.Num())
			{
				OutCombined.Add(NearList[NearIdx++]);
			}
			++Step;
		}
	}

	AActor* EnsureFoliageActorAndComponents(
		UWorld* World,
		FFoliageWorldState& State,
		UStaticMesh* GrassMesh,
		UStaticMesh* ShrubMesh)
	{
		if (!World)
		{
			return nullptr;
		}

		AActor* FoliageActor = State.FoliageActor.Get();
		if (!FoliageActor || !IsValid(FoliageActor))
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			SP.ObjectFlags |= RF_Transient;
			FoliageActor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
			if (!FoliageActor)
			{
				return nullptr;
			}
			FoliageActor->Tags.AddUnique(TagFoliageActor);
			State.FoliageActor = FoliageActor;
		}

		auto EnsureHISM = [&](TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>& CompPtr, const TCHAR* CompName, UStaticMesh* Mesh, bool bSetRoot)
		{
			UHierarchicalInstancedStaticMeshComponent* HISM = CompPtr.Get();
			if (!HISM || !IsValid(HISM))
			{
				HISM = NewObject<UHierarchicalInstancedStaticMeshComponent>(FoliageActor, CompName);
				if (!HISM)
				{
					return static_cast<UHierarchicalInstancedStaticMeshComponent*>(nullptr);
				}
				if (bSetRoot)
				{
					FoliageActor->SetRootComponent(HISM);
				}
				else if (USceneComponent* Root = FoliageActor->GetRootComponent())
				{
					HISM->SetupAttachment(Root);
				}
				HISM->SetMobility(EComponentMobility::Movable);
				HISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				HISM->bDisableCollision = true;
				HISM->SetGenerateOverlapEvents(false);
				HISM->SetCanEverAffectNavigation(false);
				HISM->bAllowCullDistanceVolume = false;
				HISM->bAffectDynamicIndirectLighting = false;
				HISM->bAffectDistanceFieldLighting = false;
				HISM->bEnableDensityScaling = false;
				HISM->InstancingRandomSeed = 4103;
				if (Mesh)
				{
					HISM->SetStaticMesh(Mesh);
				}
				HISM->RegisterComponent();
				CompPtr = HISM;
			}
			else if (Mesh && HISM->GetStaticMesh() != Mesh)
			{
				HISM->SetStaticMesh(Mesh);
			}
			return HISM;
		};

		EnsureHISM(State.GrassHISM, TEXT("RanGrassHISM"), GrassMesh, true);
		EnsureHISM(State.ShrubHISM, TEXT("RanShrubHISM"), ShrubMesh, false);
		return FoliageActor;
	}

	void ApplyPresetToState(FFoliageWorldState& State, int32 QualityLevel, bool bEnabled)
	{
		const int32 QL = ClampQualityLevel(QualityLevel);
		State.QualityLevel = QL;
		State.bEnabled = bEnabled;

		const FFoliagePresetSpec& Preset = GFoliagePresets[QL];
		const bool bShouldRender = bEnabled && !State.bIsIndoor;

		if (AActor* Actor = State.FoliageActor.Get())
		{
			Actor->SetActorHiddenInGame(!bShouldRender);
		}

		auto PopulateHISM = [&](UHierarchicalInstancedStaticMeshComponent* HISM, const TArray<FTransform>& Master, int32 TargetCount)
		{
			if (!HISM || !IsValid(HISM))
			{
				return;
			}
			HISM->bAutoRebuildTreeOnInstanceChanges = false;
			HISM->ClearInstances();

			if (bShouldRender && HISM->GetStaticMesh() != nullptr && TargetCount > 0 && Master.Num() > 0)
			{
				const int32 ClampedCount = FMath::Min(TargetCount, Master.Num());
				TArray<FTransform> Subset;
				Subset.Append(Master.GetData(), ClampedCount);
				HISM->PreAllocateInstancesMemory(ClampedCount);
				HISM->AddInstances(Subset, false, true, false);
			}

			HISM->SetCullDistances(Preset.StartCullDistance, Preset.EndCullDistance);
			HISM->SetCastShadow(Preset.bCastDynamicShadow);
			HISM->bCastDynamicShadow = Preset.bCastDynamicShadow;
			HISM->SetVisibility(bShouldRender, false);
			HISM->bAutoRebuildTreeOnInstanceChanges = true;
			if (HISM->GetStaticMesh() != nullptr && HISM->GetInstanceCount() > 0)
			{
				HISM->BuildTreeIfOutdated(false, true);
			}
			HISM->MarkRenderStateDirty();
		};

		if (!bShouldRender)
		{
			PopulateHISM(State.GrassHISM.Get(), State.MasterGrassTransforms, 0);
			PopulateHISM(State.ShrubHISM.Get(), State.MasterShrubTransforms, 0);
			return;
		}

		const int32 TotalMaster = State.MasterGrassTransforms.Num() + State.MasterShrubTransforms.Num();
		const int32 DesiredTotal = FMath::Min(
			Preset.MaxTotalInstances,
			FMath::RoundToInt(static_cast<float>(TotalMaster) * Preset.DensityRatio));

		int32 TargetShrubs = 0;
		if (TotalMaster > 0 && State.MasterShrubTransforms.Num() > 0)
		{
			const float ShrubShare = static_cast<float>(State.MasterShrubTransforms.Num()) / static_cast<float>(TotalMaster);
			TargetShrubs = FMath::Min(State.MasterShrubTransforms.Num(), FMath::RoundToInt(static_cast<float>(DesiredTotal) * ShrubShare));
		}
		const int32 TargetGrass = FMath::Min(State.MasterGrassTransforms.Num(), FMath::Max(0, DesiredTotal - TargetShrubs));

		PopulateHISM(State.GrassHISM.Get(), State.MasterGrassTransforms, TargetGrass);
		PopulateHISM(State.ShrubHISM.Get(), State.MasterShrubTransforms, TargetShrubs);
	}
}

void FRanFoliageScatterManager::RebuildFoliageForMap(
	UWorld* World,
	const FString& WldStem,
	bool bIsIndoor,
	int32 QualityLevel,
	bool bEnabled,
	const FBox& MapBounds,
	const FVector& FocusCenter)
{
	if (!World)
	{
		return;
	}

	PruneInvalidWorldStates();
	ClearFoliage(World);

	const int32 QL = ClampQualityLevel(QualityLevel);
	if (bIsIndoor || !bEnabled)
	{
		UE_LOG(LogTemp, Display, TEXT("[RanFoliage] Skipped scatter for Map='%s' (bIsIndoor=%d bEnabled=%d)."),
			*WldStem, bIsIndoor ? 1 : 0, bEnabled ? 1 : 0);
		return;
	}

	UStaticMesh* GrassMesh = LoadObject<UStaticMesh>(nullptr, GrassMeshAssetPath);
	UStaticMesh* ShrubMesh = LoadObject<UStaticMesh>(nullptr, ShrubMeshAssetPath);
	if (!GrassMesh && !ShrubMesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("[RanFoliage] Foliage meshes missing (%s / %s); skipping scatter for '%s'."),
			GrassMeshAssetPath, ShrubMeshAssetPath, *WldStem);
		return;
	}

	FFoliageWorldState& State = FindOrAddWorldState(World);
	State.WldStem = WldStem;
	State.bIsIndoor = bIsIndoor;
	State.bEnabled = bEnabled;
	State.QualityLevel = QL;
	State.MasterGrassTransforms.Reset();
	State.MasterShrubTransforms.Reset();

	if (!EnsureFoliageActorAndComponents(World, State, GrassMesh, ShrubMesh))
	{
		return;
	}

	FBox EffectiveBounds = MapBounds;
	if (!EffectiveBounds.IsValid || EffectiveBounds.GetSize().X < 100.0 || EffectiveBounds.GetSize().Y < 100.0)
	{
		EffectiveBounds = FBox(
			FocusCenter - FVector(8000.0, 8000.0, 1500.0),
			FocusCenter + FVector(8000.0, 8000.0, 1500.0));
	}

	const double TraceTopZ = EffectiveBounds.Max.Z + 600.0;
	const double TraceBotZ = EffectiveBounds.Min.Z - 600.0;

	const FVector2D FocusXY(FocusCenter.X, FocusCenter.Y);
	const double PadX = FMath::Min(150.0, EffectiveBounds.GetExtent().X * 0.08);
	const double PadY = FMath::Min(150.0, EffectiveBounds.GetExtent().Y * 0.08);
	const double WideMinX = FMath::Max(EffectiveBounds.Min.X + PadX, FocusXY.X - 30000.0);
	const double WideMaxX = FMath::Min(EffectiveBounds.Max.X - PadX, FocusXY.X + 30000.0);
	const double WideMinY = FMath::Max(EffectiveBounds.Min.Y + PadY, FocusXY.Y - 30000.0);
	const double WideMaxY = FMath::Min(EffectiveBounds.Max.Y - PadY, FocusXY.Y + 30000.0);

	constexpr double NearRadiusCm = 6000.0;
	const double NearMinX = FMath::Max(WideMinX, FocusXY.X - NearRadiusCm);
	const double NearMaxX = FMath::Min(WideMaxX, FocusXY.X + NearRadiusCm);
	const double NearMinY = FMath::Max(WideMinY, FocusXY.Y - NearRadiusCm);
	const double NearMaxY = FMath::Min(WideMaxY, FocusXY.Y + NearRadiusCm);

	const int32 Seed = static_cast<int32>(GetTypeHash(WldStem.ToLower()));
	FRandomStream Rng(Seed != 0 ? Seed : 4103);

	TArray<FTransform> NearGrass;
	TArray<FTransform> WideGrass;
	TArray<FTransform> NearShrubs;
	TArray<FTransform> WideShrubs;
	NearGrass.Reserve(4000);
	WideGrass.Reserve(12200);
	NearShrubs.Reserve(600);
	WideShrubs.Reserve(1800);

	TArray<FSurfaceTraceCandidate> SurfaceHits;
	SurfaceHits.Reserve(16);

	auto SampleBand = [&](
		double MinX,
		double MaxX,
		double MinY,
		double MaxY,
		double RadialLimitCm,
		int32 MaxTraceAttempts,
		int32 MaxPasses,
		int32 GridDimPerPass,
		int32 BladesPerTuftMin,
		int32 BladesPerTuftMax,
		int32 MaxGrassOut,
		int32 MaxShrubOut,
		TArray<FTransform>& OutGrass,
		TArray<FTransform>& OutShrubs)
	{
		if (MaxX <= MinX || MaxY <= MinY)
		{
			return;
		}

		const int32 GridDim = FMath::Max(16, GridDimPerPass);
		const double CellW = (MaxX - MinX) / static_cast<double>(GridDim);
		const double CellH = (MaxY - MinY) / static_cast<double>(GridDim);
		const double RadialLimitSq = (RadialLimitCm > 0.0) ? (RadialLimitCm * RadialLimitCm) : 0.0;

		int32 TraceAttempts = 0;

		for (int32 Pass = 0; Pass < MaxPasses && TraceAttempts < MaxTraceAttempts && (OutGrass.Num() < MaxGrassOut || OutShrubs.Num() < MaxShrubOut); ++Pass)
		{
			for (int32 gx = 0; gx < GridDim && TraceAttempts < MaxTraceAttempts && (OutGrass.Num() < MaxGrassOut || OutShrubs.Num() < MaxShrubOut); ++gx)
			{
				for (int32 gy = 0; gy < GridDim && TraceAttempts < MaxTraceAttempts && (OutGrass.Num() < MaxGrassOut || OutShrubs.Num() < MaxShrubOut); ++gy)
				{
					const double SeedX = MinX + (static_cast<double>(gx) + Rng.FRandRange(0.05f, 0.95f)) * CellW;
					const double SeedY = MinY + (static_cast<double>(gy) + Rng.FRandRange(0.05f, 0.95f)) * CellH;

					if (RadialLimitSq > 0.0)
					{
						const double DX = SeedX - FocusXY.X;
						const double DY = SeedY - FocusXY.Y;
						if ((DX * DX + DY * DY) > RadialLimitSq)
						{
							continue;
						}
					}

					++TraceAttempts;
					CollectBidirectionalSurfaceHits(World, SeedX, SeedY, TraceTopZ, TraceBotZ, 8, SurfaceHits);

					for (const FSurfaceTraceCandidate& Cand : SurfaceHits)
					{
						if (Cand.EffectiveNormal.Z < 0.45f)
						{
							continue;
						}
						if (!IsGrassMaterialAllowed(Cand.MaterialLowerName))
						{
							continue;
						}
						++TraceAttempts;
						if (HasCeilingAbove(World, Cand.ImpactPoint.X, Cand.ImpactPoint.Y, Cand.ImpactPoint.Z, Cand.bNegScale))
						{
							continue;
						}
						TraceAttempts += 4;
						if (!PassesFourNeighborEdgeCheck(World, Cand.ImpactPoint))
						{
							continue;
						}

						TraceAttempts += 4;
						const bool bRoadside = IsNearRoadside(World, Cand.ImpactPoint);
						const bool bHillSlope = (Cand.EffectiveNormal.Z < 0.90f);

						// Seed blade
						if (GrassMesh && OutGrass.Num() < MaxGrassOut)
						{
							const float ScaleXY = Rng.FRandRange(0.85f, bRoadside ? 1.40f : 1.30f);
							const float ScaleZ = Rng.FRandRange(0.80f, bRoadside ? 1.45f : 1.35f);
							OutGrass.Add(MakeFoliageInstanceTransform(
								Cand.ImpactPoint,
								Cand.EffectiveNormal,
								Rng.FRandRange(0.0f, 360.0f),
								FVector(ScaleXY, ScaleXY, ScaleZ)));
						}

						// Shrub placement concentrated on roadside borders and hill embankments, sparse on flat lawns
						if (ShrubMesh && OutShrubs.Num() < MaxShrubOut)
						{
							const float ShrubChance = bRoadside ? 0.42f : (bHillSlope ? 0.24f : 0.06f);
							if (Rng.FRand() < ShrubChance)
							{
								const double ShrubRad = Rng.FRandRange(18.0f, 65.0f);
								const double ShrubAng = Rng.FRandRange(0.0f, 2.0f * PI);
								const double SX = Cand.ImpactPoint.X + FMath::Cos(ShrubAng) * ShrubRad;
								const double SY = Cand.ImpactPoint.Y + FMath::Sin(ShrubAng) * ShrubRad;

								TraceAttempts += 6;
								FSurfaceTraceCandidate ShrubHit;
								if (FindBestLocalSurfaceZ(World, SX, SY, Cand.ImpactPoint.Z, ShrubHit)
									&& ShrubHit.EffectiveNormal.Z >= 0.45f
									&& IsGrassMaterialAllowed(ShrubHit.MaterialLowerName)
									&& !HasCeilingAbove(World, ShrubHit.ImpactPoint.X, ShrubHit.ImpactPoint.Y, ShrubHit.ImpactPoint.Z, ShrubHit.bNegScale)
									&& PassesFourNeighborEdgeCheck(World, ShrubHit.ImpactPoint))
								{
									const float SXY = Rng.FRandRange(0.75f, 1.25f);
									const float SZ = Rng.FRandRange(0.75f, 1.30f);
									OutShrubs.Add(MakeFoliageInstanceTransform(
										ShrubHit.ImpactPoint,
										ShrubHit.EffectiveNormal,
										Rng.FRandRange(0.0f, 360.0f),
										FVector(SXY, SXY, SZ)));
								}
							}
						}

						// Clustered tuft blades around valid seed
						if (GrassMesh && OutGrass.Num() < MaxGrassOut)
						{
							const int32 TuftExtra = bRoadside ? 2 : 0;
							const int32 TuftCount = Rng.RandRange(BladesPerTuftMin, BladesPerTuftMax + TuftExtra);
							for (int32 b = 0; b < TuftCount && TraceAttempts < MaxTraceAttempts && OutGrass.Num() < MaxGrassOut; ++b)
							{
								const double Radius = Rng.FRandRange(28.0f, 145.0f);
								const double Angle = Rng.FRandRange(0.0f, 2.0f * PI);
								const double BX = Cand.ImpactPoint.X + FMath::Cos(Angle) * Radius;
								const double BY = Cand.ImpactPoint.Y + FMath::Sin(Angle) * Radius;

								++TraceAttempts;
								FSurfaceTraceCandidate BladeHit;
								if (!FindBestLocalSurfaceZ(World, BX, BY, Cand.ImpactPoint.Z, BladeHit))
								{
									continue;
								}
								if (BladeHit.EffectiveNormal.Z < 0.45f)
								{
									continue;
								}
								if (!IsGrassMaterialAllowed(BladeHit.MaterialLowerName))
								{
									continue;
								}
								++TraceAttempts;
								if (HasCeilingAbove(World, BladeHit.ImpactPoint.X, BladeHit.ImpactPoint.Y, BladeHit.ImpactPoint.Z, BladeHit.bNegScale))
								{
									continue;
								}
								TraceAttempts += 4;
								if (!PassesFourNeighborEdgeCheck(World, BladeHit.ImpactPoint))
								{
									continue;
								}

								const float ScaleXY = Rng.FRandRange(0.78f, 1.32f);
								const float ScaleZ = Rng.FRandRange(0.72f, 1.40f);
								OutGrass.Add(MakeFoliageInstanceTransform(
									BladeHit.ImpactPoint,
									BladeHit.EffectiveNormal,
									Rng.FRandRange(0.0f, 360.0f),
									FVector(ScaleXY, ScaleXY, ScaleZ)));
							}
						}

						// Only populate the highest valid open-sky surface at this seed XY
						break;
					}
				}
			}
		}
	};

	// Band A (~30% budget): near-focus sampling within R <= 6000cm of FocusCenter
	SampleBand(NearMinX, NearMaxX, NearMinY, NearMaxY, NearRadiusCm, 22000, 3, 64, 4, 7, 3700, 550, NearGrass, NearShrubs);

	// Band B (~70% budget): wide-map stratified sampling across MapBounds hills, fields, and roadsides
	const int32 RemainingGrassTarget = FMath::Max(8500, MaxMasterGrassCandidates - NearGrass.Num());
	const int32 RemainingShrubTarget = FMath::Max(1250, MaxMasterShrubCandidates - NearShrubs.Num());
	SampleBand(WideMinX, WideMaxX, WideMinY, WideMaxY, 0.0, 56000, 4, 96, 4, 8, RemainingGrassTarget, RemainingShrubTarget, WideGrass, WideShrubs);

	InterleaveStrata(NearGrass, WideGrass, MaxMasterGrassCandidates, Rng, State.MasterGrassTransforms);
	InterleaveStrata(NearShrubs, WideShrubs, MaxMasterShrubCandidates, Rng, State.MasterShrubTransforms);

	ApplyPresetToState(State, QL, bEnabled);

	UE_LOG(LogTemp, Display, TEXT("[RanFoliage] Rebuilt Map='%s' Preset=%d MasterGrass=%d MasterShrub=%d ActiveInstances=%d"),
		*WldStem,
		QL,
		State.MasterGrassTransforms.Num(),
		State.MasterShrubTransforms.Num(),
		GetActiveGrassInstanceCount(World));
}

void FRanFoliageScatterManager::UpdateFoliageVisibilityAndPreset(UWorld* World, int32 QualityLevel, bool bEnabled)
{
	if (!World)
	{
		return;
	}

	PruneInvalidWorldStates();
	FFoliageWorldState* State = FindWorldState(World);
	if (!State)
	{
		return;
	}

	ApplyPresetToState(*State, QualityLevel, bEnabled);
}

void FRanFoliageScatterManager::ClearFoliage(UWorld* World)
{
	if (!World)
	{
		return;
	}

	PruneInvalidWorldStates();
	if (FFoliageWorldState* State = FindWorldState(World))
	{
		if (AActor* Actor = State->FoliageActor.Get())
		{
			if (IsValid(Actor))
			{
				Actor->Destroy();
			}
		}
		RemoveWorldState(World);
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (Actor && IsValid(Actor) && Actor->Tags.Contains(TagFoliageActor))
		{
			Actor->Destroy();
		}
	}
}

int32 FRanFoliageScatterManager::GetActiveGrassInstanceCount(UWorld* World)
{
	if (!World)
	{
		return 0;
	}

	PruneInvalidWorldStates();
	if (const FFoliageWorldState* State = FindWorldState(World))
	{
		if (!State->bEnabled || State->bIsIndoor)
		{
			return 0;
		}
		int32 Total = 0;
		if (const UHierarchicalInstancedStaticMeshComponent* Grass = State->GrassHISM.Get())
		{
			if (IsValid(Grass) && Grass->IsVisible())
			{
				Total += Grass->GetInstanceCount();
			}
		}
		if (const UHierarchicalInstancedStaticMeshComponent* Shrub = State->ShrubHISM.Get())
		{
			if (IsValid(Shrub) && Shrub->IsVisible())
			{
				Total += Shrub->GetInstanceCount();
			}
		}
		return Total;
	}

	int32 FallbackTotal = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		const AActor* Actor = *It;
		if (!Actor || !IsValid(Actor) || Actor->IsHidden() || !Actor->Tags.Contains(TagFoliageActor))
		{
			continue;
		}
		TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> HISMs;
		Actor->GetComponents(HISMs);
		for (const UHierarchicalInstancedStaticMeshComponent* HISM : HISMs)
		{
			if (HISM && IsValid(HISM) && HISM->IsVisible())
			{
				FallbackTotal += HISM->GetInstanceCount();
			}
		}
	}
	return FallbackTotal;
}
