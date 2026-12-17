#include "RanLevelEffectManager.h"
#include "RanGameMode.h"
#include "RanMapVisualsHelper.h"
#include "RanNetBridgeSubsystem.h"
#include "RanVfxAudioManager.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	struct FRanLevelEffTierBudget
	{
		int32 MaxActiveEmitters = 64;
		float MaxDistCm = 7000.0f;
		int32 MaxPointLights = 8;
	};

	FRanLevelEffTierBudget GetLevelEffBudgetForTier(int32 QualityTier)
	{
		switch (FMath::Clamp(QualityTier, 0, 3))
		{
		case 0:  return {  16,  2800.0f,  0 }; // Low
		case 1:  return {  32,  4500.0f,  4 }; // Medium
		case 2:  return {  64,  7000.0f,  8 }; // High
		default: return { 128, 11000.0f, 12 }; // Epic
		}
	}

	struct FRanLevelEffSpawnEntry
	{
		FVector WorldPos = FVector::ZeroVector;
		bool bIsPointLight = false;
		bool bIsNiagara = false;
		TWeakObjectPtr<USceneComponent> Component;
	};

	struct FRanLevelEffWorldState
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AActor> HostActor;
		FString ActiveWldStem;
		TArray<FRanLevelEffSpawnEntry> Entries;
		TArray<TStrongObjectPtr<UTexture2D>> PinnedTextures;
		TArray<TStrongObjectPtr<UMaterialInterface>> PinnedMaterials;
		int32 LastSpawnedCount = 0;
		int32 LastCulledCount = 0;
		int32 LastActiveLights = 0;
		int32 LastMissingTexCount = 0;
		int32 LastMissingMatCount = 0;
	};

	FRanLevelEffWorldState& GetLevelEffState()
	{
		static FRanLevelEffWorldState State;
		return State;
	}

	const TCHAR* GLevelEffAdditiveMatPath = TEXT("/Game/RanEffects/M_RanLevelEff_Additive.M_RanLevelEff_Additive");
	const TCHAR* GLevelEffAlphaMatPath    = TEXT("/Game/RanEffects/M_RanLevelEff_Alpha.M_RanLevelEff_Alpha");
	const TCHAR* GLevelEffFallbackMatPath = TEXT("/Game/RanEffects/M_RanNiagara_Sprite.M_RanNiagara_Sprite");
	const TCHAR* GLevelEffPlaneMeshPath   = TEXT("/Engine/BasicShapes/Plane.Plane");

	UTexture2D* LoadLevelEffTexture(const FString& TextureStem, FRanLevelEffWorldState& State, TMap<FString, UTexture2D*>& TexCache, int32& OutMissingTexCount)
	{
		const FString Clean = TextureStem.TrimStartAndEnd().ToLower();
		if (Clean.IsEmpty())
		{
			return nullptr;
		}
		if (UTexture2D** Found = TexCache.Find(Clean))
		{
			return *Found;
		}

		const FString PrimaryPath = FString::Printf(TEXT("/Game/RanEffects/LevelEditTex/T_Eff_%s.T_Eff_%s"), *Clean, *Clean);
		UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *PrimaryPath);
		if (!Tex)
		{
			const FString AltPath = FString::Printf(TEXT("/Game/RanEffects/T_Eff_%s.T_Eff_%s"), *Clean, *Clean);
			Tex = LoadObject<UTexture2D>(nullptr, *AltPath);
		}
		if (Tex)
		{
			TexCache.Add(Clean, Tex);
			State.PinnedTextures.Add(TStrongObjectPtr<UTexture2D>(Tex));
		}
		else
		{
			TexCache.Add(Clean, nullptr);
			++OutMissingTexCount;
		}
		return Tex;
	}

	UMaterialInterface* LoadLevelEffBaseMaterial(int32 BlendMode, FRanLevelEffWorldState& State, bool& bOutUsedFallback)
	{
		bOutUsedFallback = false;
		// v4.9.3: Match Juver2010 DxEffectDecal/DxEffectLighting m_nBlend exactly:
		// 0, 1, 2, 3 = D3DBLEND_ONE (Additive, 1x/2x/4x); >= 4 = D3DBLEND_INVSRCALPHA (Alpha Translucent)
		const TCHAR* Primary = (BlendMode <= 3) ? GLevelEffAdditiveMatPath : GLevelEffAlphaMatPath;
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, Primary);
		if (!Mat)
		{
			Mat = LoadObject<UMaterialInterface>(nullptr, GLevelEffFallbackMatPath);
			if (!Mat)
			{
				Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			}
			bOutUsedFallback = true;
		}
		if (Mat)
		{
			State.PinnedMaterials.AddUnique(TStrongObjectPtr<UMaterialInterface>(Mat));
		}
		return Mat;
	}

	bool TryMatchNiagaraArchetypeForEgp(const FString& EgpStem, const FString& EffectName, const FString& TextureStem, ERanVfxArchetype& OutArch)
	{
		const FString Combined = (EgpStem + TEXT(" ") + EffectName + TEXT(" ") + TextureStem).ToLower();
		if (Combined.Contains(TEXT("fire")) || Combined.Contains(TEXT("flame")) || Combined.Contains(TEXT("torch")) || Combined.Contains(TEXT("lava")))
		{
			OutArch = ERanVfxArchetype::Fire;
			return true;
		}
		if (Combined.Contains(TEXT("ice")) || Combined.Contains(TEXT("frost")) || Combined.Contains(TEXT("snow")))
		{
			OutArch = ERanVfxArchetype::Ice;
			return true;
		}
		if (Combined.Contains(TEXT("light")) || Combined.Contains(TEXT("elec")) || Combined.Contains(TEXT("thunder")))
		{
			OutArch = ERanVfxArchetype::Lightning;
			return true;
		}
		if (Combined.Contains(TEXT("poison")) || Combined.Contains(TEXT("venom")))
		{
			OutArch = ERanVfxArchetype::Poison;
			return true;
		}
		if (Combined.Contains(TEXT("magic")) || Combined.Contains(TEXT("gate")) || Combined.Contains(TEXT("portal")) || Combined.Contains(TEXT("circle")) || Combined.Contains(TEXT("warp")))
		{
			OutArch = ERanVfxArchetype::Buff;
			return true;
		}
		if (Combined.Contains(TEXT("heal")) || Combined.Contains(TEXT("water")) || Combined.Contains(TEXT("fountain")))
		{
			OutArch = ERanVfxArchetype::Heal;
			return true;
		}
		if (Combined.Contains(TEXT("spark")) || Combined.Contains(TEXT("nova")) || Combined.Contains(TEXT("star")))
		{
			OutArch = ERanVfxArchetype::HitSpark;
			return true;
		}
		return false;
	}

	FVector ComputeLevelEffLayerWorldPos(
		const FRanMapEffectPlacement& Placement,
		const FRanEffectEgpLayer& Layer,
		bool bFlipY,
		float& OutEffectiveYaw)
	{
		FVector BaseUE = URanNetBridgeSubsystem::RanPosToUnrealPos(FVector(Placement.RanX, Placement.RanY, Placement.RanZ));
		if (bFlipY)
		{
			BaseUE.Y = -BaseUE.Y;
		}

		OutEffectiveYaw = bFlipY ? -Placement.YawDeg : Placement.YawDeg;

		if (!FMath::IsNearlyZero(Layer.LocalX) || !FMath::IsNearlyZero(Layer.LocalY) || !FMath::IsNearlyZero(Layer.LocalZ))
		{
			FVector LocalDeltaUE = URanNetBridgeSubsystem::RanPosToUnrealPos(
				FVector(Layer.LocalX, Layer.LocalY, Layer.LocalZ) * Placement.Scale,
				FVector::ZeroVector,
				500.0f);
			if (bFlipY)
			{
				LocalDeltaUE.Y = -LocalDeltaUE.Y;
			}
			BaseUE += FRotator(0.0, static_cast<double>(OutEffectiveYaw), 0.0).RotateVector(LocalDeltaUE);
		}
		return BaseUE;
	}
}

void FRanLevelEffectManager::ClearEffectsForWorld(UWorld* World)
{
	FRanLevelEffWorldState& State = GetLevelEffState();
	if (World && State.World.IsValid() && State.World.Get() != World)
	{
		// Only clear the matching world unless caller passed nullptr
		if (AActor* Existing = State.HostActor.Get())
		{
			if (Existing->GetWorld() == World)
			{
				Existing->Destroy();
			}
		}
		return;
	}

	if (AActor* Host = State.HostActor.Get())
	{
		if (IsValid(Host))
		{
			Host->Destroy();
		}
	}
	State.HostActor.Reset();
	State.World.Reset();
	State.ActiveWldStem.Empty();
	State.Entries.Reset();
	State.PinnedTextures.Reset();
	State.PinnedMaterials.Reset();
	State.LastSpawnedCount = 0;
	State.LastCulledCount = 0;
	State.LastActiveLights = 0;
	State.LastMissingTexCount = 0;
	State.LastMissingMatCount = 0;
}

void FRanLevelEffectManager::SpawnEffectsForActiveMap(ARanPlayerController* Controller, const FString& WldStem, int32 QualityTier)
{
	if (!Controller) return;
	UWorld* World = Controller->GetWorld();
	if (!World) return;

	ClearEffectsForWorld(nullptr);

	FRanLevelEffWorldState& State = GetLevelEffState();
	State.World = World;
	State.ActiveWldStem = WldStem.TrimStartAndEnd().ToLower();

	UGameInstance* GI = Controller->GetGameInstance();
	URanNetBridgeSubsystem* Net = GI ? GI->GetSubsystem<URanNetBridgeSubsystem>() : nullptr;
	if (!Net || State.ActiveWldStem.IsEmpty())
	{
		return;
	}

	const TArray<FRanMapEffectPlacement> Placements = Net->GetMapEffectsForStem(State.ActiveWldStem);
	const bool bFlipY = FRanMapVisualsHelper::ShouldFlipActiveMapY(Controller);
	const bool bAuditLog = FParse::Param(FCommandLine::Get(), TEXT("RanTestLevelEffects"));

	if (Placements.Num() == 0)
	{
		if (bAuditLog)
		{
			UE_LOG(LogTemp, Display, TEXT("[PhaseC][LevelEff] WldStem=%s MapDefs=0 Spawned=0 Culled=0 ActiveLights=0 MissingTex=0 MissingMat=0 FlipY=%d"),
				*State.ActiveWldStem, bFlipY ? 1 : 0);
		}
		return;
	}

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.ObjectFlags |= RF_Transient;
	AActor* HostActor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SP);
	if (!HostActor)
	{
		return;
	}
	HostActor->Tags.AddUnique(TEXT("RanPhaseCLevelEffectHost"));
	USceneComponent* Root = NewObject<USceneComponent>(HostActor, TEXT("LevelEffectRoot"));
	HostActor->SetRootComponent(Root);
	Root->RegisterComponent();
	State.HostActor = HostActor;

	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, GLevelEffPlaneMeshPath);
	TMap<FString, UTexture2D*> TexCache;
	int32 MissingTexCount = 0;
	int32 MissingMatCount = 0;
	int32 CompSeq = 0;

	for (int32 PIdx = 0; PIdx < Placements.Num(); ++PIdx)
	{
		const FRanMapEffectPlacement& Placement = Placements[PIdx];
		TArray<FRanEffectEgpLayer> Layers = Net->GetEffectEgpLayers(Placement.EgpStem);

		// Fallback single billboard entry if EgpStem has no parsed layers
		if (Layers.Num() == 0)
		{
			FRanEffectEgpLayer FallbackLayer;
			FallbackLayer.EgpStem = Placement.EgpStem;
			FallbackLayer.TypeID = 0x0002;
			FallbackLayer.TypeName = TEXT("PARTICLESYS");
			FallbackLayer.BlendMode = 0;
			FallbackLayer.SizeStart = 20.0f;
			FallbackLayer.SizeEnd = 20.0f;
			Layers.Add(FallbackLayer);
		}

		bool bSpawnedNiagaraForPlacement = false;
		int32 SpawnedVisualForPlacement = 0;
		for (int32 LIdx = 0; LIdx < Layers.Num(); ++LIdx)
		{
			const FRanEffectEgpLayer& Layer = Layers[LIdx];
			// v4.9.3: Avoid over-brightening 5 identical stacked MESH layers on the same point (e.g. world_gate)
			if (Layer.TypeID != 0x0013 && SpawnedVisualForPlacement >= 2)
			{
				continue;
			}
			float EffectiveYaw = 0.0f;
			const FVector LayerWorldPos = ComputeLevelEffLayerWorldPos(Placement, Layer, bFlipY, EffectiveYaw);

			// PointLight layer (0x0013)
			if (Layer.TypeID == 0x0013)
			{
				UPointLightComponent* LightComp = NewObject<UPointLightComponent>(
					HostActor,
					*FString::Printf(TEXT("LevelEffLight_%d"), CompSeq++));
				if (!LightComp) continue;
				LightComp->SetupAttachment(Root);
				LightComp->SetWorldLocation(LayerWorldPos);
				LightComp->SetLightColor(FLinearColor(
					FMath::Clamp(Layer.ColorR, 0.05f, 1.0f),
					FMath::Clamp(Layer.ColorG, 0.05f, 1.0f),
					FMath::Clamp(Layer.ColorB, 0.05f, 1.0f)));
				const float LightRadius = FMath::Clamp(FMath::Max(Layer.SizeStart, 20.0f) * Placement.Scale * 8.0f, 180.0f, 1200.0f);
				const float LightIntensity = FMath::Clamp(FMath::Max(Layer.Rate, 15.0f) * 90.0f, 1200.0f, 8000.0f);
				LightComp->SetAttenuationRadius(LightRadius);
				LightComp->SetIntensity(LightIntensity);
				LightComp->bUseInverseSquaredFalloff = false;
				LightComp->SetCastShadows(false);
				LightComp->RegisterComponent();

				FRanLevelEffSpawnEntry Entry;
				Entry.WorldPos = LayerWorldPos;
				Entry.bIsPointLight = true;
				Entry.Component = LightComp;
				State.Entries.Add(Entry);
				continue;
			}

			bool bUsedFallbackMat = false;
			UMaterialInterface* BaseMat = LoadLevelEffBaseMaterial(Layer.BlendMode, State, bUsedFallbackMat);
			if (bUsedFallbackMat)
			{
				++MissingMatCount;
			}

			UTexture2D* LayerTex = LoadLevelEffTexture(Layer.TextureStem, State, TexCache, MissingTexCount);
			if (!LayerTex && !Layer.TextureStem.IsEmpty())
			{
				// Never draw an untextured opaque/blank billboard square when texture is absent
				continue;
			}
			UMaterialInstanceDynamic* MID = BaseMat ? UMaterialInstanceDynamic::Create(BaseMat, HostActor) : nullptr;
			if (MID)
			{
				if (LayerTex)
				{
					MID->SetTextureParameterValue(TEXT("EffectTex"), LayerTex);
					MID->SetTextureParameterValue(TEXT("Texture"), LayerTex);
					MID->SetTextureParameterValue(TEXT("BaseTexture"), LayerTex);
				}
				const FLinearColor Tint(
					FMath::Clamp(Layer.ColorR, 0.0f, 1.4f),
					FMath::Clamp(Layer.ColorG, 0.0f, 1.4f),
					FMath::Clamp(Layer.ColorB, 0.0f, 1.4f),
					FMath::Clamp(Layer.ColorA > 0.01f ? Layer.ColorA * 0.65f : 0.55f, 0.08f, 0.72f));
				MID->SetVectorParameterValue(TEXT("TintColor"), Tint);
				MID->SetScalarParameterValue(TEXT("Opacity"), Tint.A);
				const float BlendIntensity = (Layer.BlendMode == 3) ? 1.35f : ((Layer.BlendMode == 2) ? 1.10f : 0.95f);
				MID->SetScalarParameterValue(TEXT("Intensity"), BlendIntensity);
			}

			const float RawSize = FMath::Max(FMath::Max(Layer.SizeStart, Layer.SizeEnd), 10.0f);
			const float WorldSizeCm = FMath::Clamp(RawSize * Placement.Scale * 2.5f, 28.0f, 165.0f);

			// Ground / Decal horizontal quad (0x0003 GROUND, 0x0006 DECAL)
			if ((Layer.TypeID == 0x0003 || Layer.TypeID == 0x0006) && PlaneMesh && MID)
			{
				UStaticMeshComponent* QuadComp = NewObject<UStaticMeshComponent>(
					HostActor,
					*FString::Printf(TEXT("LevelEffGround_%d"), CompSeq++));
				if (QuadComp)
				{
					QuadComp->SetupAttachment(Root);
					QuadComp->SetStaticMesh(PlaneMesh);
					QuadComp->SetMaterial(0, MID);
					QuadComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					QuadComp->SetCastShadow(false);
					const float PlaneScale = FMath::Clamp(WorldSizeCm / 100.0f, 0.35f, 20.0f);
					QuadComp->SetWorldLocationAndRotation(
						LayerWorldPos + FVector(0.0, 0.0, 2.5),
						FRotator(0.0, static_cast<double>(EffectiveYaw), 0.0));
					QuadComp->SetWorldScale3D(FVector(PlaneScale, PlaneScale, 1.0f));
					QuadComp->RegisterComponent();

					FRanLevelEffSpawnEntry Entry;
					Entry.WorldPos = LayerWorldPos;
					Entry.Component = QuadComp;
					State.Entries.Add(Entry);
					++SpawnedVisualForPlacement;
				}
			}
			else if (MID)
			{
				// Sprite billboard for PARTICLESYS (0x0002), SEQUENCE (0x0005), MESH/SKINMESH fallback (0x0004/0x0011), BLURSYS (0x0008), LIGHTING (0x0009)
				UMaterialBillboardComponent* BillComp = NewObject<UMaterialBillboardComponent>(
					HostActor,
					*FString::Printf(TEXT("LevelEffSprite_%d"), CompSeq++));
				if (BillComp)
				{
					BillComp->SetupAttachment(Root);
					BillComp->SetWorldLocation(LayerWorldPos + FVector(0.0, 0.0, WorldSizeCm * 0.28f));
					BillComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					BillComp->SetCastShadow(false);
					BillComp->AddElement(MID, nullptr, false, WorldSizeCm, WorldSizeCm, nullptr);
					BillComp->RegisterComponent();

					FRanLevelEffSpawnEntry Entry;
					Entry.WorldPos = LayerWorldPos;
					Entry.Component = BillComp;
					State.Entries.Add(Entry);
					++SpawnedVisualForPlacement;
				}
			}

			// Optional pooled Niagara enhancer for matching elemental/portal placements
			if (!bSpawnedNiagaraForPlacement && Layer.TypeID == 0x0002 && QualityTier >= 1)
			{
				ERanVfxArchetype Arch = ERanVfxArchetype::Buff;
				if (TryMatchNiagaraArchetypeForEgp(Placement.EgpStem, Placement.EffectName, Layer.TextureStem, Arch))
				{
					if (UNiagaraSystem* Sys = FRanVfxAudioManager::LoadOrGetNiagaraSystem(Controller, Arch))
					{
						UNiagaraComponent* NComp = UNiagaraFunctionLibrary::SpawnSystemAttached(
							Sys,
							Root,
							NAME_None,
							LayerWorldPos + FVector(0.0, 0.0, 22.0),
							FRotator(0.0, static_cast<double>(EffectiveYaw), 0.0),
							FVector(FMath::Clamp(Placement.Scale, 0.5f, 3.0f)),
							EAttachLocation::KeepWorldPosition,
							false,
							ENCPoolMethod::None,
							true,
							true);
						if (NComp)
						{
							const FLinearColor Tint(
								FMath::Clamp(Layer.ColorR, 0.05f, 1.5f),
								FMath::Clamp(Layer.ColorG, 0.05f, 1.5f),
								FMath::Clamp(Layer.ColorB, 0.05f, 1.5f),
								1.0f);
							NComp->SetVariableLinearColor(TEXT("User.TintColor"), Tint);
							NComp->SetVariableFloat(TEXT("User.VfxScale"), FMath::Clamp(Placement.Scale, 0.5f, 3.0f));
							bSpawnedNiagaraForPlacement = true;

							FRanLevelEffSpawnEntry Entry;
							Entry.WorldPos = LayerWorldPos;
							Entry.bIsNiagara = true;
							Entry.Component = NComp;
							State.Entries.Add(Entry);
						}
					}
				}
			}
		}
	}

	State.LastMissingTexCount = MissingTexCount;
	State.LastMissingMatCount = MissingMatCount;

	FVector InitialViewerLoc = FVector::ZeroVector;
	if (APawn* Pawn = Controller->GetPawn())
	{
		InitialViewerLoc = Pawn->GetActorLocation();
	}
	else if (Placements.Num() > 0)
	{
		float UnusedYaw = 0.0f;
		FRanEffectEgpLayer ZeroLayer;
		InitialViewerLoc = ComputeLevelEffLayerWorldPos(Placements[0], ZeroLayer, bFlipY, UnusedYaw);
	}

	UpdateEffectBudgetAndDistanceCulling(Controller, InitialViewerLoc, QualityTier);

	if (bAuditLog)
	{
		UE_LOG(LogTemp, Display,
			TEXT("[PhaseC][LevelEff] WldStem=%s MapDefs=%d Spawned=%d Culled=%d ActiveLights=%d MissingTex=%d MissingMat=%d FlipY=%d"),
			*State.ActiveWldStem,
			Placements.Num(),
			State.LastSpawnedCount,
			State.LastCulledCount,
			State.LastActiveLights,
			State.LastMissingTexCount,
			State.LastMissingMatCount,
			bFlipY ? 1 : 0);
	}
}

void FRanLevelEffectManager::UpdateEffectBudgetAndDistanceCulling(ARanPlayerController* Controller, const FVector& ViewerLoc, int32 QualityTier)
{
	FRanLevelEffWorldState& State = GetLevelEffState();
	if (State.Entries.Num() == 0)
	{
		State.LastSpawnedCount = 0;
		State.LastCulledCount = 0;
		State.LastActiveLights = 0;
		return;
	}

	const FRanLevelEffTierBudget Budget = GetLevelEffBudgetForTier(QualityTier);
	const double MaxDistSq = static_cast<double>(Budget.MaxDistCm) * static_cast<double>(Budget.MaxDistCm);

	struct FSortableIdx
	{
		int32 Index;
		double DistSq;
	};
	TArray<FSortableIdx> SortedEmitters;
	TArray<FSortableIdx> SortedLights;
	SortedEmitters.Reserve(State.Entries.Num());

	for (int32 i = 0; i < State.Entries.Num(); ++i)
	{
		const FRanLevelEffSpawnEntry& E = State.Entries[i];
		const double D2 = FVector::DistSquared(E.WorldPos, ViewerLoc);
		if (E.bIsPointLight)
		{
			SortedLights.Add({ i, D2 });
		}
		else
		{
			SortedEmitters.Add({ i, D2 });
		}
	}

	auto DistLess = [](const FSortableIdx& A, const FSortableIdx& B) { return A.DistSq < B.DistSq; };
	SortedEmitters.Sort(DistLess);
	SortedLights.Sort(DistLess);

	int32 ActiveEmitterCount = 0;
	int32 CulledCount = 0;
	for (const FSortableIdx& Item : SortedEmitters)
	{
		const FRanLevelEffSpawnEntry& E = State.Entries[Item.Index];
		USceneComponent* Comp = E.Component.Get();
		if (!Comp || !IsValid(Comp)) continue;

		const bool bVisible = (Item.DistSq <= MaxDistSq) && (ActiveEmitterCount < Budget.MaxActiveEmitters);
		Comp->SetVisibility(bVisible, true);
		Comp->SetHiddenInGame(!bVisible, true);
		if (E.bIsNiagara)
		{
			if (UNiagaraComponent* NComp = Cast<UNiagaraComponent>(Comp))
			{
				if (bVisible && !NComp->IsActive())
				{
					NComp->Activate(false);
				}
				else if (!bVisible && NComp->IsActive())
				{
					NComp->Deactivate();
				}
			}
		}

		if (bVisible)
		{
			++ActiveEmitterCount;
		}
		else
		{
			++CulledCount;
		}
	}

	int32 ActiveLightCount = 0;
	for (const FSortableIdx& Item : SortedLights)
	{
		const FRanLevelEffSpawnEntry& E = State.Entries[Item.Index];
		USceneComponent* Comp = E.Component.Get();
		if (!Comp || !IsValid(Comp)) continue;

		const bool bVisible = (Budget.MaxPointLights > 0) && (Item.DistSq <= MaxDistSq) && (ActiveLightCount < Budget.MaxPointLights);
		Comp->SetVisibility(bVisible, true);
		Comp->SetHiddenInGame(!bVisible, true);
		if (bVisible)
		{
			++ActiveLightCount;
		}
		else
		{
			++CulledCount;
		}
	}

	State.LastSpawnedCount = ActiveEmitterCount + ActiveLightCount;
	State.LastCulledCount = CulledCount;
	State.LastActiveLights = ActiveLightCount;
}

void FRanLevelEffectManager::GetLastAuditStats(int32& OutSpawnedCount, int32& OutCulledCount, int32& OutActiveLights)
{
	const FRanLevelEffWorldState& State = GetLevelEffState();
	OutSpawnedCount = State.LastSpawnedCount;
	OutCulledCount = State.LastCulledCount;
	OutActiveLights = State.LastActiveLights;
}

void FRanLevelEffectManager::GetLastAuditDetail(int32& OutMissingTex, int32& OutMissingMat)
{
	const FRanLevelEffWorldState& State = GetLevelEffState();
	OutMissingTex = State.LastMissingTexCount;
	OutMissingMat = State.LastMissingMatCount;
}
