#include "RanFoliageScatterManager.h"

#include "CollisionQueryParams.h"
#include "Components/DecalComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
	const FName TagFoliageActor(TEXT("RanStyle3FoliageActor"));
	const FName TagDecalActor(TEXT("RanStyle3DecalActor"));
	const FName TagAtmosphereActor(TEXT("RanStyle3AtmosphereActor"));

	const TCHAR* GrassMeshAssetPath = TEXT("/Game/RanEffects/Foliage/SM_RanGrassCluster_A.SM_RanGrassCluster_A");
	const TCHAR* ShrubMeshAssetPath = TEXT("/Game/RanEffects/Foliage/SM_RanRoadsideShrub_A.SM_RanRoadsideShrub_A");
	const TCHAR* FlowerMeshAssetPath = TEXT("/Game/RanEffects/Foliage/SM_RanFlowerCluster_A.SM_RanFlowerCluster_A");

	const TCHAR* StreetDecalMatPaths[4] =
	{
		TEXT("/Game/RanEffects/M_RanStreetDecal_Crack.M_RanStreetDecal_Crack"),
		TEXT("/Game/RanEffects/M_RanStreetDecal_Puddle.M_RanStreetDecal_Puddle"),
		TEXT("/Game/RanEffects/M_RanStreetDecal_Leaves.M_RanStreetDecal_Leaves"),
		TEXT("/Game/RanEffects/M_RanStreetDecal_Drain.M_RanStreetDecal_Drain")
	};

	const TCHAR* PetalsNiagaraPath = TEXT("/Game/RanEffects/Niagara/NS_Ran_Petals.NS_Ran_Petals");
	const TCHAR* DustMotesNiagaraPath = TEXT("/Game/RanEffects/Niagara/NS_Ran_DustMotes.NS_Ran_DustMotes");

	struct FFoliagePresetSpec
	{
		float DensityRatio;
		int32 MaxTotalInstances;
		int32 StartCullDistance;
		int32 EndCullDistance;
		bool bCastDynamicShadow;
		int32 MaxDecals;
	};

	const FFoliagePresetSpec GFoliagePresets[4] =
	{
		// Low (0): 0% / 0 instances, Cull 1200 / 1800, Shadow Off, Decals 0
		{ 0.00f,     0, 1200, 1800, false,  0 },
		// Medium (1): 40% / ~5,680, Cull 2000 / 2800, Shadow Off, Decals 16
		{ 0.40f,  5680, 2000, 2800, false, 16 },
		// High (2): 80% / ~11,360, Cull 3200 / 4200, Shadow On, Decals 28
		{ 0.80f, 11360, 3200, 4200, true,  28 },
		// Epic (3): 100% / ~14,200, Cull 4800 / 6000, Shadow On, Decals 40
		{ 1.00f, 14200, 4800, 6000, true,  40 },
	};

	constexpr int32 MaxMasterGrassCandidates = 11400;
	constexpr int32 MaxMasterShrubCandidates = 1600;
	constexpr int32 MaxMasterFlowerCandidates = 1200;
	constexpr int32 MaxMasterDecalCandidates = 48;

	struct FStreetDecalCandidate
	{
		FVector Location = FVector::ZeroVector;
		FVector EffectiveNormal = FVector::UpVector;
		float YawDegrees = 0.0f;
		float HalfExtent = 95.0f;
		int32 TypeIndex = 0; // 0=Crack, 1=Puddle, 2=Leaves, 3=Drain
	};

	struct FFoliageWorldState
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AActor> FoliageActor;
		TWeakObjectPtr<AActor> DecalActor;
		TWeakObjectPtr<AActor> AtmosphereActor;
		TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent> GrassHISM;
		TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent> ShrubHISM;
		TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent> FlowerHISM;
		TArray<TWeakObjectPtr<UDecalComponent>> StreetDecalPool;
		TWeakObjectPtr<UNiagaraComponent> PetalsComp;
		TWeakObjectPtr<UNiagaraComponent> DustMotesComp;
		TArray<FTransform> MasterGrassTransforms;
		TArray<FTransform> MasterShrubTransforms;
		TArray<FTransform> MasterFlowerTransforms;
		TArray<FStreetDecalCandidate> MasterDecals;
		FString WldStem;
		FVector FocusCenter = FVector::ZeroVector;
		bool bIsIndoor = false;
		bool bEnabled = true;
		bool bDecalsEnabled = true;
		bool bAmbientVfxEnabled = true;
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
			if (Tag == TagFoliageActor || Tag == TagDecalActor || Tag == TagAtmosphereActor)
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
				|| TagStr == TEXT("RanStyle3MagicCircle")
				|| TagStr == TEXT("RanStyle3WeatherActor"))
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
			TEXT("light"),
			TEXT("stall"),
			TEXT("parasol"),
			TEXT("tent"),
			TEXT("cart"),
			TEXT("icebox"),
			TEXT("displaystand"),
			TEXT("booth"),
			TEXT("stand"),
			TEXT("banner"),
			TEXT("trap_a"),
			TEXT("invis"),
			TEXT("plaza"),
			TEXT("bench"),
			TEXT("table"),
			TEXT("chair")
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

	bool IsStreetDecalSurfaceAllowed(const FString& LowerMatName)
	{
		if (LowerMatName.IsEmpty())
		{
			return false;
		}
		// Strictly exclude water, stairs, glass, roofs, walls, grass, playgrounds, market stalls/plaza slabs
		static const TCHAR* ExcludedTokens[] =
		{
			TEXT("water"), TEXT("pool"), TEXT("pond"), TEXT("river"), TEXT("sea"), TEXT("lake"), TEXT("lava"),
			TEXT("stair"), TEXT("step"), TEXT("glass"), TEXT("win"), TEXT("roof"), TEXT("wall"),
			TEXT("gazon"), TEXT("grass"), TEXT("gress"), TEXT("lawn"), TEXT("turf"), TEXT("moss"),
			TEXT("playground"), TEXT("ssirum"), TEXT("trap_a"), TEXT("invis"),
			TEXT("stall"), TEXT("parasol"), TEXT("tent"), TEXT("cart"), TEXT("icebox"), TEXT("displaystand"),
			TEXT("booth"), TEXT("banner"), TEXT("bench"), TEXT("table"), TEXT("chair"), TEXT("tree"), TEXT("leaf")
		};
		for (const TCHAR* Tok : ExcludedTokens)
		{
			if (LowerMatName.Contains(Tok, ESearchCase::CaseSensitive))
			{
				return false;
			}
		}

		static const TCHAR* RoadSidewalkTokens[] =
		{
			TEXT("road"), TEXT("asph"), TEXT("street"), TEXT("sidewalk"),
			TEXT("ban"), TEXT("crossban"), TEXT("stonefloor"), TEXT("concfloor"),
			TEXT("mainfloor"), TEXT("pave"), TEXT("brick")
		};
		for (const TCHAR* Tok : RoadSidewalkTokens)
		{
			if (LowerMatName.Contains(Tok, ESearchCase::CaseSensitive))
			{
				return true;
			}
		}
		return false;
	}

	bool IsMarketCentralStallZone(const FString& LowerWldStem, const FVector& WorldPos, bool bNegScaleSurface)
	{
		if (!LowerWldStem.Equals(TEXT("mrm_tradezone_new"), ESearchCase::IgnoreCase))
		{
			return false;
		}
		const double CanonicalY = bNegScaleSurface ? WorldPos.Y : -WorldPos.Y;
		return (FMath::Abs(WorldPos.X) < 1950.0 && CanonicalY > -5500.0 && CanonicalY < 1950.0);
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

	bool HasFoliageCeilingAbove(UWorld* World, double X, double Y, double FloorZ, bool bNegScaleSurface)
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

	bool PassesFourNeighborEdgeCheck(UWorld* World, const FVector& CenterPos, double MaxDropCm = 45.0, double ProbeOffsetCm = 25.0, bool bRequireGrassNeighbors = false)
	{
		const FVector2D Offsets[4] =
		{
			FVector2D( ProbeOffsetCm,   0.0),
			FVector2D(-ProbeOffsetCm,   0.0),
			FVector2D( 0.0,  ProbeOffsetCm),
			FVector2D( 0.0, -ProbeOffsetCm)
		};

		for (const FVector2D& Off : Offsets)
		{
			FSurfaceTraceCandidate NeighborHit;
			if (!FindBestLocalSurfaceZ(World, CenterPos.X + Off.X, CenterPos.Y + Off.Y, CenterPos.Z, NeighborHit))
			{
				return false;
			}
			if (FMath::Abs(CenterPos.Z - NeighborHit.ImpactPoint.Z) > MaxDropCm)
			{
				return false;
			}
			if (bRequireGrassNeighbors && !IsGrassMaterialAllowed(NeighborHit.MaterialLowerName))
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
		UStaticMesh* ShrubMesh,
		UStaticMesh* FlowerMesh)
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

		auto EnsureHISM = [&](TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>& CompPtr, const TCHAR* CompName, UStaticMesh* Mesh, bool bSetRoot, int32 Seed)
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
				HISM->InstancingRandomSeed = Seed;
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

		EnsureHISM(State.GrassHISM, TEXT("RanGrassHISM"), GrassMesh, true, 4103);
		EnsureHISM(State.ShrubHISM, TEXT("RanShrubHISM"), ShrubMesh, false, 4104);
		EnsureHISM(State.FlowerHISM, TEXT("RanFlowerHISM"), FlowerMesh, false, 4205);
		return FoliageActor;
	}

	void ApplyDecalsToState(UWorld* World, FFoliageWorldState& State, int32 QualityLevel, bool bEnableDecals)
	{
		if (!World)
		{
			return;
		}

		const int32 QL = ClampQualityLevel(QualityLevel);
		const FFoliagePresetSpec& Preset = GFoliagePresets[QL];
		State.bDecalsEnabled = bEnableDecals;

		const bool bShowDecals = !State.bIsIndoor && bEnableDecals && Preset.MaxDecals > 0 && State.MasterDecals.Num() > 0;
		if (!bShowDecals)
		{
			if (AActor* DA = State.DecalActor.Get())
			{
				DA->SetActorHiddenInGame(true);
			}
			for (TWeakObjectPtr<UDecalComponent>& Ptr : State.StreetDecalPool)
			{
				if (UDecalComponent* DC = Ptr.Get())
				{
					DC->SetVisibility(false);
					DC->SetHiddenInGame(true);
				}
			}
			return;
		}

		UMaterialInterface* LoadedDecalMats[4] = { nullptr, nullptr, nullptr, nullptr };
		bool bAnyMat = false;
		for (int32 i = 0; i < 4; ++i)
		{
			LoadedDecalMats[i] = LoadObject<UMaterialInterface>(nullptr, StreetDecalMatPaths[i]);
			if (LoadedDecalMats[i])
			{
				bAnyMat = true;
			}
		}
		if (!bAnyMat)
		{
			return;
		}

		AActor* DecalActor = State.DecalActor.Get();
		if (!DecalActor || !IsValid(DecalActor))
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			SP.ObjectFlags |= RF_Transient;
			DecalActor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
			if (!DecalActor)
			{
				return;
			}
			DecalActor->Tags.AddUnique(TagDecalActor);
			USceneComponent* Root = NewObject<USceneComponent>(DecalActor, TEXT("DecalRoot"));
			DecalActor->SetRootComponent(Root);
			Root->RegisterComponent();
			State.DecalActor = DecalActor;
		}
		DecalActor->SetActorHiddenInGame(false);

		const int32 TargetDecalCount = FMath::Min(Preset.MaxDecals, State.MasterDecals.Num());
		while (State.StreetDecalPool.Num() < TargetDecalCount)
		{
			const int32 Idx = State.StreetDecalPool.Num();
			UDecalComponent* DC = NewObject<UDecalComponent>(DecalActor, *FString::Printf(TEXT("RanStreetDecal_%d"), Idx));
			if (!DC)
			{
				break;
			}
			DC->SetupAttachment(DecalActor->GetRootComponent());
			DC->SortOrder = 1;
			DC->FadeScreenSize = 0.002f;
			DC->SetVisibility(false);
			DC->SetHiddenInGame(true);
			DC->RegisterComponent();
			State.StreetDecalPool.Add(DC);
		}

		for (int32 i = 0; i < State.StreetDecalPool.Num(); ++i)
		{
			UDecalComponent* DC = State.StreetDecalPool[i].Get();
			if (!DC) continue;

			if (i >= TargetDecalCount)
			{
				DC->SetVisibility(false);
				DC->SetHiddenInGame(true);
				continue;
			}

			const FStreetDecalCandidate& Cand = State.MasterDecals[i];
			UMaterialInterface* Mat = LoadedDecalMats[FMath::Clamp(Cand.TypeIndex, 0, 3)];
			if (!Mat)
			{
				for (int32 k = 0; k < 4; ++k)
				{
					if (LoadedDecalMats[k])
					{
						Mat = LoadedDecalMats[k];
						break;
					}
				}
			}
			if (!Mat)
			{
				DC->SetVisibility(false);
				DC->SetHiddenInGame(true);
				continue;
			}

			const float YawRad = FMath::DegreesToRadians(Cand.YawDegrees);
			const FVector Fwd(FMath::Cos(YawRad), FMath::Sin(YawRad), 0.0f);
			const FRotator DecalRot = FRotationMatrix::MakeFromXZ(-Cand.EffectiveNormal, Fwd).Rotator();

			DC->SetDecalMaterial(Mat);
			DC->DecalSize = FVector(32.0f, Cand.HalfExtent, Cand.HalfExtent);
			DC->SetWorldLocationAndRotation(Cand.Location, DecalRot);
			DC->SetVisibility(true);
			DC->SetHiddenInGame(false);
		}
	}

	void ApplyAmbientParticlesToState(UWorld* World, FFoliageWorldState& State, int32 QualityLevel, bool bEnableAmbientVfx)
	{
		if (!World)
		{
			return;
		}

		const int32 QL = ClampQualityLevel(QualityLevel);
		State.bAmbientVfxEnabled = bEnableAmbientVfx;
		const bool bShowAmbient = !State.bIsIndoor && bEnableAmbientVfx && (QL >= 2);

		if (!bShowAmbient)
		{
			if (UNiagaraComponent* P = State.PetalsComp.Get())
			{
				if (P->IsActive()) P->Deactivate();
				P->SetVisibility(false);
				P->SetHiddenInGame(true);
			}
			if (UNiagaraComponent* D = State.DustMotesComp.Get())
			{
				if (D->IsActive()) D->Deactivate();
				D->SetVisibility(false);
				D->SetHiddenInGame(true);
			}
			if (AActor* AA = State.AtmosphereActor.Get())
			{
				AA->SetActorHiddenInGame(true);
			}
			return;
		}

		AActor* AtmoActor = State.AtmosphereActor.Get();
		if (!AtmoActor || !IsValid(AtmoActor))
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			SP.ObjectFlags |= RF_Transient;
			AtmoActor = World->SpawnActor<AActor>(AActor::StaticClass(), State.FocusCenter, FRotator::ZeroRotator, SP);
			if (!AtmoActor)
			{
				return;
			}
			AtmoActor->Tags.AddUnique(TagAtmosphereActor);
			USceneComponent* Root = NewObject<USceneComponent>(AtmoActor, TEXT("AtmosphereRoot"));
			AtmoActor->SetRootComponent(Root);
			Root->RegisterComponent();
			AtmoActor->SetActorLocation(State.FocusCenter);
			State.AtmosphereActor = AtmoActor;
		}
		AtmoActor->SetActorHiddenInGame(false);
		AtmoActor->SetActorLocation(State.FocusCenter);

		auto EnsureParticle = [&](TWeakObjectPtr<UNiagaraComponent>& CompPtr, const TCHAR* Name, const TCHAR* AssetPath, const FVector& RelOffset)
		{
			UNiagaraSystem* Sys = LoadObject<UNiagaraSystem>(nullptr, AssetPath);
			if (!Sys)
			{
				return;
			}
			UNiagaraComponent* NC = CompPtr.Get();
			if (!NC || !IsValid(NC))
			{
				NC = NewObject<UNiagaraComponent>(AtmoActor, Name);
				if (!NC) return;
				NC->SetupAttachment(AtmoActor->GetRootComponent());
				NC->SetRelativeLocation(RelOffset);
				NC->SetAutoActivate(false);
				NC->SetAsset(Sys);
				NC->RegisterComponent();
				CompPtr = NC;
			}
			else if (NC->GetAsset() != Sys)
			{
				NC->SetAsset(Sys);
			}
			const float RateScale = (QL >= 3) ? 1.2f : 0.85f;
			NC->SetVariableFloat(TEXT("User.SpawnRateScale"), RateScale);
			NC->SetFloatParameter(TEXT("SpawnRateScale"), RateScale);
			NC->SetVisibility(true);
			NC->SetHiddenInGame(false);
			if (!NC->IsActive())
			{
				NC->Activate(true);
			}
		};

		EnsureParticle(State.PetalsComp, TEXT("RanPetalsVfx"), PetalsNiagaraPath, FVector(0.0, 0.0, 260.0));
		EnsureParticle(State.DustMotesComp, TEXT("RanDustMotesVfx"), DustMotesNiagaraPath, FVector(0.0, 0.0, 140.0));
	}

	void ApplyPresetToState(UWorld* World, FFoliageWorldState& State, int32 QualityLevel, bool bEnabled, bool bEnableDecals, bool bEnableAmbientVfx)
	{
		const int32 QL = ClampQualityLevel(QualityLevel);
		State.QualityLevel = QL;
		State.bEnabled = bEnabled;

		const FFoliagePresetSpec& Preset = GFoliagePresets[QL];
		const bool bShouldRenderFoliage = bEnabled && !State.bIsIndoor && (Preset.MaxTotalInstances > 0) && (Preset.DensityRatio > 0.0f);

		if (AActor* Actor = State.FoliageActor.Get())
		{
			Actor->SetActorHiddenInGame(!bShouldRenderFoliage);
		}

		auto PopulateHISM = [&](UHierarchicalInstancedStaticMeshComponent* HISM, const TArray<FTransform>& Master, int32 TargetCount)
		{
			if (!HISM || !IsValid(HISM))
			{
				return;
			}
			HISM->bAutoRebuildTreeOnInstanceChanges = false;
			HISM->ClearInstances();

			if (bShouldRenderFoliage && HISM->GetStaticMesh() != nullptr && TargetCount > 0 && Master.Num() > 0)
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
			HISM->SetVisibility(bShouldRenderFoliage, false);
			HISM->bAutoRebuildTreeOnInstanceChanges = true;
			if (HISM->GetStaticMesh() != nullptr && HISM->GetInstanceCount() > 0)
			{
				HISM->BuildTreeIfOutdated(false, true);
			}
			HISM->MarkRenderStateDirty();
		};

		if (!bShouldRenderFoliage)
		{
			PopulateHISM(State.GrassHISM.Get(), State.MasterGrassTransforms, 0);
			PopulateHISM(State.ShrubHISM.Get(), State.MasterShrubTransforms, 0);
			PopulateHISM(State.FlowerHISM.Get(), State.MasterFlowerTransforms, 0);
		}
		else
		{
			const int32 TotalMaster = State.MasterGrassTransforms.Num() + State.MasterShrubTransforms.Num() + State.MasterFlowerTransforms.Num();
			const int32 DesiredTotal = FMath::Min(
				Preset.MaxTotalInstances,
				FMath::RoundToInt(static_cast<float>(TotalMaster) * Preset.DensityRatio));

			int32 TargetShrubs = 0;
			int32 TargetFlowers = 0;
			if (TotalMaster > 0)
			{
				if (State.MasterShrubTransforms.Num() > 0)
				{
					const float ShrubShare = static_cast<float>(State.MasterShrubTransforms.Num()) / static_cast<float>(TotalMaster);
					TargetShrubs = FMath::Min(State.MasterShrubTransforms.Num(), FMath::RoundToInt(static_cast<float>(DesiredTotal) * ShrubShare));
				}
				if (State.MasterFlowerTransforms.Num() > 0)
				{
					const float FlowerShare = static_cast<float>(State.MasterFlowerTransforms.Num()) / static_cast<float>(TotalMaster);
					TargetFlowers = FMath::Min(State.MasterFlowerTransforms.Num(), FMath::RoundToInt(static_cast<float>(DesiredTotal) * FlowerShare));
				}
			}
			const int32 TargetGrass = FMath::Min(State.MasterGrassTransforms.Num(), FMath::Max(0, DesiredTotal - TargetShrubs - TargetFlowers));

			PopulateHISM(State.GrassHISM.Get(), State.MasterGrassTransforms, TargetGrass);
			PopulateHISM(State.ShrubHISM.Get(), State.MasterShrubTransforms, TargetShrubs);
			PopulateHISM(State.FlowerHISM.Get(), State.MasterFlowerTransforms, TargetFlowers);
		}

		ApplyDecalsToState(World, State, QL, bEnableDecals);
		ApplyAmbientParticlesToState(World, State, QL, bEnableAmbientVfx);
	}
}

void FRanFoliageScatterManager::RebuildFoliageForMap(
	UWorld* World,
	const FString& WldStem,
	bool bIsIndoor,
	int32 QualityLevel,
	bool bEnabled,
	const FBox& MapBounds,
	const FVector& FocusCenter,
	bool bEnableDecals,
	bool bEnableAmbientVfx)
{
	if (!World)
	{
		return;
	}

	PruneInvalidWorldStates();
	ClearFoliage(World);

	const int32 QL = ClampQualityLevel(QualityLevel);
	if (bIsIndoor)
	{
		UE_LOG(LogTemp, Display, TEXT("[RanFoliage] Skipped scatter for Indoor Map='%s' (IndoorGrassViolations=0)."), *WldStem);
		return;
	}

	if (!bEnabled && !bEnableDecals && !bEnableAmbientVfx)
	{
		UE_LOG(LogTemp, Display, TEXT("[RanFoliage] Skipped scatter for Map='%s' (all scatter toggles OFF)."), *WldStem);
		return;
	}

	UStaticMesh* GrassMesh = LoadObject<UStaticMesh>(nullptr, GrassMeshAssetPath);
	UStaticMesh* ShrubMesh = LoadObject<UStaticMesh>(nullptr, ShrubMeshAssetPath);
	UStaticMesh* FlowerMesh = LoadObject<UStaticMesh>(nullptr, FlowerMeshAssetPath);

	FFoliageWorldState& State = FindOrAddWorldState(World);
	State.WldStem = WldStem;
	State.FocusCenter = FocusCenter;
	State.bIsIndoor = bIsIndoor;
	State.bEnabled = bEnabled;
	State.bDecalsEnabled = bEnableDecals;
	State.bAmbientVfxEnabled = bEnableAmbientVfx;
	State.QualityLevel = QL;
	State.MasterGrassTransforms.Reset();
	State.MasterShrubTransforms.Reset();
	State.MasterFlowerTransforms.Reset();
	State.MasterDecals.Reset();

	if (bEnabled && (GrassMesh || ShrubMesh || FlowerMesh))
	{
		EnsureFoliageActorAndComponents(World, State, GrassMesh, ShrubMesh, FlowerMesh);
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

	TArray<FTransform> NearGrass, WideGrass;
	TArray<FTransform> NearShrubs, WideShrubs;
	TArray<FTransform> NearFlowers, WideFlowers;
	NearGrass.Reserve(3700);
	WideGrass.Reserve(11400);
	NearShrubs.Reserve(550);
	WideShrubs.Reserve(1600);
	NearFlowers.Reserve(400);
	WideFlowers.Reserve(1200);

	TArray<FSurfaceTraceCandidate> SurfaceHits;
	SurfaceHits.Reserve(16);

	const FString LowerStem = WldStem.ToLower();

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
		int32 MaxFlowerOut,
		TArray<FTransform>& OutGrass,
		TArray<FTransform>& OutShrubs,
		TArray<FTransform>& OutFlowers)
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

		for (int32 Pass = 0; Pass < MaxPasses && TraceAttempts < MaxTraceAttempts
			&& (OutGrass.Num() < MaxGrassOut || OutShrubs.Num() < MaxShrubOut || OutFlowers.Num() < MaxFlowerOut || State.MasterDecals.Num() < MaxMasterDecalCandidates); ++Pass)
		{
			for (int32 gx = 0; gx < GridDim && TraceAttempts < MaxTraceAttempts; ++gx)
			{
				for (int32 gy = 0; gy < GridDim && TraceAttempts < MaxTraceAttempts; ++gy)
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
						if (IsMarketCentralStallZone(LowerStem, Cand.ImpactPoint, Cand.bNegScale))
						{
							break;
						}

						// 1. Road / Sidewalk Street Decal Candidate (flat open-sky outdoor road/sidewalk)
						if (bEnableDecals
							&& State.MasterDecals.Num() < MaxMasterDecalCandidates
							&& Cand.EffectiveNormal.Z >= 0.92f
							&& IsStreetDecalSurfaceAllowed(Cand.MaterialLowerName))
						{
							++TraceAttempts;
							if (!HasFoliageCeilingAbove(World, Cand.ImpactPoint.X, Cand.ImpactPoint.Y, Cand.ImpactPoint.Z, Cand.bNegScale)
								&& PassesFourNeighborEdgeCheck(World, Cand.ImpactPoint, 14.0, 55.0))
							{
								bool bTooCloseDecal = false;
								for (const FStreetDecalCandidate& Existing : State.MasterDecals)
								{
									if (FVector::DistSquared(Existing.Location, Cand.ImpactPoint) < (420.0 * 420.0))
									{
										bTooCloseDecal = true;
										break;
									}
								}
								if (!bTooCloseDecal && Rng.FRand() < 0.22f)
								{
									FStreetDecalCandidate DecalCand;
									DecalCand.Location = Cand.ImpactPoint + Cand.EffectiveNormal * 2.0;
									DecalCand.EffectiveNormal = Cand.EffectiveNormal;
									DecalCand.YawDegrees = Rng.FRandRange(0.0f, 360.0f);
									const float Roll = Rng.FRand();
									if (Roll < 0.30f) { DecalCand.TypeIndex = 0; DecalCand.HalfExtent = Rng.FRandRange(75.0f, 120.0f); }       // Crack
									else if (Roll < 0.62f) { DecalCand.TypeIndex = 1; DecalCand.HalfExtent = Rng.FRandRange(95.0f, 150.0f); }  // Puddle
									else if (Roll < 0.88f) { DecalCand.TypeIndex = 2; DecalCand.HalfExtent = Rng.FRandRange(70.0f, 115.0f); }  // Leaves
									else { DecalCand.TypeIndex = 3; DecalCand.HalfExtent = Rng.FRandRange(52.0f, 70.0f); }                     // Drain
									State.MasterDecals.Add(DecalCand);
								}
							}
							break;
						}

						// 2. Grass / Shrub / Flower Scatter Candidate
						if (!bEnabled)
						{
							break;
						}
						if (Cand.EffectiveNormal.Z < 0.45f)
						{
							continue;
						}
						if (!IsGrassMaterialAllowed(Cand.MaterialLowerName))
						{
							continue;
						}
						++TraceAttempts;
						if (HasFoliageCeilingAbove(World, Cand.ImpactPoint.X, Cand.ImpactPoint.Y, Cand.ImpactPoint.Z, Cand.bNegScale))
						{
							continue;
						}
						TraceAttempts += 4;
						if (!PassesFourNeighborEdgeCheck(World, Cand.ImpactPoint, 32.0, 42.0, true))
						{
							continue;
						}

						TraceAttempts += 4;
						const bool bRoadside = IsNearRoadside(World, Cand.ImpactPoint);
						const bool bHillSlope = (Cand.EffectiveNormal.Z < 0.90f);

						// Seed blade (keep grass height realistic and neatly tucked inside lawns/hillsides)
						if (GrassMesh && OutGrass.Num() < MaxGrassOut)
						{
							const float ScaleXY = Rng.FRandRange(0.65f, bRoadside ? 1.02f : 0.96f);
							const float ScaleZ = Rng.FRandRange(0.60f, bRoadside ? 1.05f : 0.98f);
							OutGrass.Add(MakeFoliageInstanceTransform(
								Cand.ImpactPoint,
								Cand.EffectiveNormal,
								Rng.FRandRange(0.0f, 360.0f),
								FVector(ScaleXY, ScaleXY, ScaleZ)));
						}

						// Flower cluster accent on flat/gentle lawns and roadsides
						if (FlowerMesh && OutFlowers.Num() < MaxFlowerOut && Cand.EffectiveNormal.Z >= 0.72f)
						{
							const float FlowerChance = bRoadside ? 0.16f : 0.08f;
							if (Rng.FRand() < FlowerChance)
							{
								const float FScale = Rng.FRandRange(0.80f, 1.25f);
								OutFlowers.Add(MakeFoliageInstanceTransform(
									Cand.ImpactPoint + FVector(Rng.FRandRange(-20.0f, 20.0f), Rng.FRandRange(-20.0f, 20.0f), 0.0f),
									Cand.EffectiveNormal,
									Rng.FRandRange(0.0f, 360.0f),
									FVector(FScale, FScale, FScale)));
							}
						}

						// Shrub placement concentrated on roadside borders and hill embankments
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
									&& !IsMarketCentralStallZone(LowerStem, ShrubHit.ImpactPoint, ShrubHit.bNegScale)
									&& ShrubHit.EffectiveNormal.Z >= 0.45f
									&& IsGrassMaterialAllowed(ShrubHit.MaterialLowerName)
									&& !HasFoliageCeilingAbove(World, ShrubHit.ImpactPoint.X, ShrubHit.ImpactPoint.Y, ShrubHit.ImpactPoint.Z, ShrubHit.bNegScale)
									&& PassesFourNeighborEdgeCheck(World, ShrubHit.ImpactPoint, 32.0, 42.0, true))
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
								if (IsMarketCentralStallZone(LowerStem, BladeHit.ImpactPoint, BladeHit.bNegScale))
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
								if (HasFoliageCeilingAbove(World, BladeHit.ImpactPoint.X, BladeHit.ImpactPoint.Y, BladeHit.ImpactPoint.Z, BladeHit.bNegScale))
								{
									continue;
								}
								TraceAttempts += 4;
								if (!PassesFourNeighborEdgeCheck(World, BladeHit.ImpactPoint, 32.0, 42.0, true))
								{
									continue;
								}

								const float ScaleXY = Rng.FRandRange(0.62f, 1.00f);
								const float ScaleZ = Rng.FRandRange(0.58f, 1.02f);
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
	SampleBand(NearMinX, NearMaxX, NearMinY, NearMaxY, NearRadiusCm, 22000, 3, 64, 4, 7, 3400, 500, 400, NearGrass, NearShrubs, NearFlowers);

	// Band B (~70% budget): wide-map stratified sampling across MapBounds
	const int32 RemainingGrassTarget = FMath::Max(7800, MaxMasterGrassCandidates - NearGrass.Num());
	const int32 RemainingShrubTarget = FMath::Max(1100, MaxMasterShrubCandidates - NearShrubs.Num());
	const int32 RemainingFlowerTarget = FMath::Max(800, MaxMasterFlowerCandidates - NearFlowers.Num());
	SampleBand(WideMinX, WideMaxX, WideMinY, WideMaxY, 0.0, 56000, 4, 96, 4, 8, RemainingGrassTarget, RemainingShrubTarget, RemainingFlowerTarget, WideGrass, WideShrubs, WideFlowers);

	InterleaveStrata(NearGrass, WideGrass, MaxMasterGrassCandidates, Rng, State.MasterGrassTransforms);
	InterleaveStrata(NearShrubs, WideShrubs, MaxMasterShrubCandidates, Rng, State.MasterShrubTransforms);
	InterleaveStrata(NearFlowers, WideFlowers, MaxMasterFlowerCandidates, Rng, State.MasterFlowerTransforms);

	ApplyPresetToState(World, State, QL, bEnabled, bEnableDecals, bEnableAmbientVfx);

	UE_LOG(LogTemp, Display, TEXT("[RanFoliage] Rebuilt Map='%s' Preset=%d MasterGrass=%d MasterShrub=%d MasterFlower=%d MasterDecals=%d ActiveFoliage=%d FlowerInstances=%d ActiveDecals=%d"),
		*WldStem,
		QL,
		State.MasterGrassTransforms.Num(),
		State.MasterShrubTransforms.Num(),
		State.MasterFlowerTransforms.Num(),
		State.MasterDecals.Num(),
		GetActiveGrassInstanceCount(World),
		GetActiveFlowerInstanceCount(World),
		GetActiveDecalCount(World));
}

void FRanFoliageScatterManager::UpdateFoliageVisibilityAndPreset(
	UWorld* World,
	int32 QualityLevel,
	bool bEnabled,
	bool bEnableDecals,
	bool bEnableAmbientVfx)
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

	ApplyPresetToState(World, *State, QualityLevel, bEnabled, bEnableDecals, bEnableAmbientVfx);
}

void FRanFoliageScatterManager::UpdateAmbientParticleAnchor(UWorld* World, const FVector& FocusCenter)
{
	if (!World)
	{
		return;
	}
	if (FFoliageWorldState* State = FindWorldState(World))
	{
		State->FocusCenter = FocusCenter;
		if (AActor* AA = State->AtmosphereActor.Get(); AA && IsValid(AA) && !AA->IsHidden())
		{
			AA->SetActorLocation(FocusCenter);
		}
	}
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
		if (AActor* Actor = State->FoliageActor.Get(); Actor && IsValid(Actor))
		{
			Actor->Destroy();
		}
		if (AActor* DActor = State->DecalActor.Get(); DActor && IsValid(DActor))
		{
			DActor->Destroy();
		}
		if (AActor* AActorPtr = State->AtmosphereActor.Get(); AActorPtr && IsValid(AActorPtr))
		{
			AActorPtr->Destroy();
		}
		RemoveWorldState(World);
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (Actor && IsValid(Actor)
			&& (Actor->Tags.Contains(TagFoliageActor) || Actor->Tags.Contains(TagDecalActor) || Actor->Tags.Contains(TagAtmosphereActor)))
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
		if (const UHierarchicalInstancedStaticMeshComponent* Flower = State->FlowerHISM.Get())
		{
			if (IsValid(Flower) && Flower->IsVisible())
			{
				Total += Flower->GetInstanceCount();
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

int32 FRanFoliageScatterManager::GetActiveFlowerInstanceCount(UWorld* World)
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
		if (const UHierarchicalInstancedStaticMeshComponent* Flower = State->FlowerHISM.Get())
		{
			if (IsValid(Flower) && Flower->IsVisible())
			{
				return Flower->GetInstanceCount();
			}
		}
	}
	return 0;
}

int32 FRanFoliageScatterManager::GetActiveDecalCount(UWorld* World)
{
	if (!World)
	{
		return 0;
	}

	PruneInvalidWorldStates();
	if (const FFoliageWorldState* State = FindWorldState(World))
	{
		if (State->bIsIndoor || !State->bDecalsEnabled)
		{
			return 0;
		}
		int32 Count = 0;
		for (const TWeakObjectPtr<UDecalComponent>& Ptr : State->StreetDecalPool)
		{
			if (const UDecalComponent* DC = Ptr.Get())
			{
				if (IsValid(DC) && DC->IsVisible() && !DC->bHiddenInGame)
				{
					++Count;
				}
			}
		}
		return Count;
	}
	return 0;
}
