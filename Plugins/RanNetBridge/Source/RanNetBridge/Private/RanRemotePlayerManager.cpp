#include "RanRemotePlayerManager.h"
#include "RanCharacterAppearance.h"
#include "RanClubEmblemManager.h"
#include "RanGameMode.h"
#include "RanNpcAnimHelper.h"
#include "RanPlayerCharacter.h"
#include "RanVfxAudioManager.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	bool IsIgnoredFloorActor(const AActor* HitActor, const AActor* ExtraIgnoreActor)
	{
		if (!HitActor) return false;
		if (HitActor == ExtraIgnoreActor) return true;
		for (const FName& T : HitActor->Tags)
		{
			const FString TS = T.ToString();
			if (TS.StartsWith(TEXT("PC_")) || TS.StartsWith(TEXT("CROW_")) || TS.StartsWith(TEXT("ITEM_")) || TS.StartsWith(TEXT("MONEY_")) || TS == TEXT("RAN_NIGHT_LAMP"))
			{
				return true;
			}
		}
		return false;
	}

	bool IsNegScaleComponent(const UPrimitiveComponent* Comp)
	{
		if (!Comp) return false;
		const FVector S = Comp->GetComponentScale();
		return (S.X * S.Y * S.Z) < 0.0;
	}

	bool ShouldEnableCharacterShadows()
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ShadowQuality")))
		{
			return CVar->GetInt() >= 1;
		}
		return true;
	}

	UNiagaraComponent* FindOrCreateRemoteEmbersComp(AActor* OwnerActor, UStaticMeshComponent* WeaponR, bool bCreateIfMissing)
	{
		if (!OwnerActor) return nullptr;
		TInlineComponentArray<UNiagaraComponent*> NCs;
		OwnerActor->GetComponents(NCs);
		for (UNiagaraComponent* NC : NCs)
		{
			if (NC && NC->GetName() == TEXT("RemotePcWeaponAuraEmbers"))
			{
				return NC;
			}
		}
		if (!bCreateIfMissing || !WeaponR) return nullptr;
		UNiagaraComponent* NewComp = NewObject<UNiagaraComponent>(OwnerActor, TEXT("RemotePcWeaponAuraEmbers"));
		if (NewComp)
		{
			NewComp->SetupAttachment(WeaponR);
			NewComp->SetRelativeLocation(FVector(0.0f, 0.0f, 20.0f));
			NewComp->SetAutoActivate(false);
			NewComp->SetVisibility(false);
			NewComp->RegisterComponent();
		}
		return NewComp;
	}

	bool ResolveRemoteAttBone(
		const URanNetBridgeSubsystem* Net,
		const FString& PrimaryToken,
		const FString& FallbackToken,
		FRanAttBoneDef& OutDef)
	{
		if (!Net)
		{
			return false;
		}
		if (!PrimaryToken.IsEmpty() && Net->ResolveAttBoneAsset(PrimaryToken, OutDef))
		{
			return true;
		}
		if (!FallbackToken.IsEmpty() && Net->ResolveAttBoneAsset(FallbackToken, OutDef))
		{
			return true;
		}
		return false;
	}

	bool IsRemoteBowWeaponTokenOrArchetype(int32 Archetype, const FString& TokenOrPath)
	{
		if (Archetype == 2)
		{
			return true;
		}
		const FString Lo = TokenOrPath.ToLower();
		if (Lo.IsEmpty())
		{
			return false;
		}
		if (Lo.Contains(TEXT("gun")) || Lo.Contains(TEXT("glv")) || Lo.Contains(TEXT("brawler"))
			|| Lo.Contains(TEXT("fist")) || Lo.Contains(TEXT("sword")) || Lo.Contains(TEXT("scythe"))
			|| Lo.Contains(TEXT("dagger")) || Lo.Contains(TEXT("staff")) || Lo.Contains(TEXT("spear")))
		{
			return false;
		}
		return Lo.Contains(TEXT("bdn")) || Lo.Contains(TEXT("_bow")) || Lo.Contains(TEXT("bow_")) || Lo.Contains(TEXT("whal"));
	}

	FName ResolveRemoteBowAttachSocket(const USkeletalMeshComponent* SkelMesh, const FName& FallbackHandSocket)
	{
		if (SkelMesh)
		{
			const FName WhalSock = FRanCharacterAppearance::ResolveAttachBoneName(SkelMesh, TEXT("whal"));
			if (WhalSock != NAME_None)
			{
				return WhalSock;
			}
		}
		return FallbackHandSocket;
	}

	void ResetRemoteSkelWeaponToLeaderPose(USkeletalMeshComponent* BaseMesh, USkeletalMeshComponent* WeaponSkelComp, USkeletalMesh* NewMesh, bool bVisible)
	{
		if (!BaseMesh || !WeaponSkelComp)
		{
			return;
		}
		WeaponSkelComp->AttachToComponent(BaseMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, NAME_None);
		WeaponSkelComp->SetUsingAbsoluteScale(false);
		WeaponSkelComp->SetRelativeLocation(FVector::ZeroVector);
		WeaponSkelComp->SetRelativeRotation(FRotator::ZeroRotator);
		WeaponSkelComp->SetRelativeScale3D(FVector::OneVector);
		WeaponSkelComp->EmptyOverrideMaterials();
		WeaponSkelComp->SetSkeletalMesh(NewMesh);
		WeaponSkelComp->SetLeaderPoseComponent(BaseMesh);
		WeaponSkelComp->SetVisibility(bVisible, true);
	}

	void AttachRemoteBowSkelMeshToHandOrWhal(USkeletalMeshComponent* BaseMesh, USkeletalMeshComponent* BowSkelComp, USkeletalMesh* BowSkel, bool bFemale, bool bVisible)
	{
		if (!BaseMesh || !BowSkelComp || !BowSkel)
		{
			return;
		}

		const FReferenceSkeleton& RefSkel = BowSkel->GetRefSkeleton();
		int32 HandBoneIdx = RefSkel.FindBoneIndex(TEXT("Bip01_L_Hand"));
		if (HandBoneIdx == INDEX_NONE)
		{
			HandBoneIdx = RefSkel.FindBoneIndex(TEXT("Bip01 L Hand"));
		}
		if (HandBoneIdx == INDEX_NONE)
		{
			ResetRemoteSkelWeaponToLeaderPose(BaseMesh, BowSkelComp, BowSkel, bVisible);
			return;
		}

		const TArray<FTransform>& RefPoses = RefSkel.GetRefBonePose();
		FTransform T_HandRef = RefPoses[HandBoneIdx];
		int32 WalkIdx = RefSkel.GetParentIndex(HandBoneIdx);
		int32 Guard = 0;
		while (WalkIdx != INDEX_NONE && Guard++ < 64)
		{
			T_HandRef = T_HandRef * RefPoses[WalkIdx];
			WalkIdx = RefSkel.GetParentIndex(WalkIdx);
		}

		const FName WhalSock = FRanCharacterAppearance::ResolveAttachBoneName(BaseMesh, TEXT("whal"));
		const bool bHasWhalSocket = (WhalSock != NAME_None);
		const FName TargetSocket = bHasWhalSocket ? WhalSock : FName(TEXT("Bip01_L_Hand"));

		const FRotator FixRot = bHasWhalSocket
			? (bFemale ? FRotator(-0.978f, -175.328f, -0.331f) : FRotator(-1.489f, 175.688f, -0.114f))
			: (bFemale ? FRotator(-0.071f, 0.086f, 95.132f)    : FRotator(7.365f, -16.923f, 89.438f));

		BowSkelComp->SetLeaderPoseComponent(nullptr);
		BowSkelComp->EmptyOverrideMaterials();
		BowSkelComp->SetSkeletalMesh(BowSkel);
		BowSkelComp->AttachToComponent(BaseMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TargetSocket);
		BowSkelComp->SetUsingAbsoluteScale(true);

		const FVector S_sock = BaseMesh->GetSocketTransform(TargetSocket, RTS_Component).GetScale3D();
		const FVector SafeSockScale(
			FMath::Abs(S_sock.X) > 1e-4 ? S_sock.X : 1.0,
			FMath::Abs(S_sock.Y) > 1e-4 ? S_sock.Y : 1.0,
			FMath::Abs(S_sock.Z) > 1e-4 ? S_sock.Z : 1.0);

		const FQuat ChildRelQuat = FQuat(FixRot) * T_HandRef.GetRotation().Inverse();
		const FVector HandGripPivotLocal = ChildRelQuat.RotateVector(T_HandRef.GetLocation());
		const FVector ChildRelLoc(
			-HandGripPivotLocal.X / SafeSockScale.X,
			-HandGripPivotLocal.Y / SafeSockScale.Y,
			-HandGripPivotLocal.Z / SafeSockScale.Z);

		BowSkelComp->SetRelativeLocation(ChildRelLoc);
		BowSkelComp->SetRelativeRotation(ChildRelQuat.Rotator());
		BowSkelComp->SetWorldScale3D(BaseMesh->GetComponentScale());
		BowSkelComp->SetVisibility(bVisible, true);
	}

	void ApplyRemoteAttBoneTransform(
		USkeletalMeshComponent* SkelMesh,
		UStaticMeshComponent* Comp,
		const FName& DefaultSocket,
		const FVector& DefaultRelLoc,
		const FRotator& DefaultRelRot,
		float DefaultWorldScale,
		const FRanAttBoneDef& AttDef,
		bool bIsFemale = false)
	{
		if (!SkelMesh || !Comp)
		{
			return;
		}
		FName TargetSocket = DefaultSocket;
		bool bWhalFallbackToLHand = false;
		if (!AttDef.AttachBone.IsEmpty())
		{
			const FName CustomSocket = FRanCharacterAppearance::ResolveAttachBoneName(SkelMesh, AttDef.AttachBone);
			if (CustomSocket != NAME_None)
			{
				TargetSocket = CustomSocket;
			}
			else if (AttDef.AttachBone.Equals(TEXT("whal"), ESearchCase::IgnoreCase))
			{
				const FName LHandSock = FRanCharacterAppearance::ResolveAttachBoneName(SkelMesh, TEXT("Bip01_L_Hand"));
				TargetSocket = (LHandSock != NAME_None) ? LHandSock : DefaultSocket;
				bWhalFallbackToLHand = true;
			}
		}
		Comp->AttachToComponent(SkelMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TargetSocket);
		Comp->SetUsingAbsoluteScale(true);

		double SockScale = 1.0;
		if (TargetSocket != NAME_None && SkelMesh->DoesSocketExist(TargetSocket))
		{
			const FVector S = SkelMesh->GetSocketTransform(TargetSocket, RTS_World).GetScale3D();
			if (S.X > 0.002)
			{
				SockScale = S.X;
			}
		}

		const float AttScale = (AttDef.Scale > 0.01f && AttDef.Scale <= 20.0f) ? AttDef.Scale : 1.0f;
		const FVector ScaledOffset = AttDef.Offset.IsNearlyZero() ? FVector::ZeroVector : (AttDef.Offset / SockScale);
		const bool bIsAbl = AttDef.Type.Equals(TEXT("ABL"), ESearchCase::IgnoreCase) && !AttDef.AttachBone.IsEmpty();
		const bool bHasExplicitAtt = bIsAbl || !AttDef.Offset.IsNearlyZero() || !AttDef.Rot.IsNearlyZero();
		FRotator FinalRot = bHasExplicitAtt ? AttDef.Rot : DefaultRelRot;
		if (bWhalFallbackToLHand)
		{
			const FRotator WhalToLHandRot = bIsFemale
				? FRotator(-4.487f, -178.494f, -95.478f)
				: FRotator(-3.063f, 164.598f, -89.746f);
			FinalRot = (FQuat(WhalToLHandRot) * FQuat(FinalRot)).Rotator();
		}
		Comp->SetRelativeLocation(bHasExplicitAtt ? ScaledOffset : DefaultRelLoc);
		Comp->SetRelativeRotation(FinalRot);
		Comp->SetWorldScale3D(FVector(DefaultWorldScale * AttScale));
	}

	UAnimSequence* LoadRemoteVehicleClip(const URanNetBridgeSubsystem* Net, const FString& SkelStem, bool bMoving, bool bBooster)
	{
		if (!Net || SkelStem.IsEmpty())
		{
			return nullptr;
		}
		auto TryMain = [Net, &SkelStem](int32 MainType) -> UAnimSequence*
		{
			const FString Path = Net->ResolveAnimClipAssetPath(SkelStem, MainType, -1);
			return !Path.IsEmpty() ? LoadObject<UAnimSequence>(nullptr, *Path) : nullptr;
		};

		if (bMoving)
		{
			if (bBooster)
			{
				if (UAnimSequence* Seq = TryMain(2)) return Seq; // AN_VEHICLE_BOOSTER
			}
			if (UAnimSequence* Seq = TryMain(3)) return Seq; // AN_VEHICLE_RUN
			if (UAnimSequence* Seq = TryMain(1)) return Seq; // AN_VEHICLE_WALK
		}
		if (UAnimSequence* Seq = TryMain(0)) return Seq; // AN_VEHICLE_STAY
		return TryMain(1); // Fallback if sheet uses 1 for Idle
	}
}

bool FRanRemotePlayerManager::FindWalkableFloorZ(
	UWorld* World,
	double X,
	double Y,
	double SearchTopZ,
	double SearchBotZ,
	double RefFloorZ,
	const AActor* IgnoreActor,
	double& OutFloorZ)
{
	if (!World || SearchTopZ <= SearchBotZ)
	{
		return false;
	}

	struct FFloorCandidate
	{
		double Z = 0.0;
		bool bExtraMap = false;
	};
	TArray<FFloorCandidate> Candidates;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(RanWalkableFloorTrace), true);
	if (IgnoreActor)
	{
		Params.AddIgnoredActor(IgnoreActor);
	}

	auto CollectDirectionalHits = [&](bool bDownward, ECollisionChannel Channel)
	{
		double CurZ = bDownward ? SearchTopZ : SearchBotZ;
		const double EndZ = bDownward ? SearchBotZ : SearchTopZ;
		constexpr int32 MaxSteps = 12;

		for (int32 Step = 0; Step < MaxSteps; ++Step)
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
				if (IsIgnoredFloorActor(HitActor, IgnoreActor))
				{
					continue;
				}

				const bool bNegScale = IsNegScaleComponent(H.GetComponent());
				// Normal winding: downward trace hits upward-facing floor (Normal.Z > 0.35).
				// Negative-Y-scaled streamed maps: upward trace hits inverted-winding floor (Normal.Z < -0.35).
				const bool bValidFloor = bDownward
					? (!bNegScale && H.ImpactNormal.Z > 0.35f)
					: (bNegScale && H.ImpactNormal.Z < -0.35f);

				if (bValidFloor)
				{
					const bool bExtra = HitActor && HitActor->Tags.Contains(TEXT("RAN_EXTRA_MAP"));
					Candidates.Add({ HZ, bExtra });
				}
			}

			if (!bHadBlocking)
			{
				break;
			}
			CurZ = bDownward ? FMath::Min(CurZ - 2.0, NextZ - 2.0) : FMath::Max(CurZ + 2.0, NextZ + 2.0);
		}
	};

	// Always query BOTH ECC_WorldStatic and ECC_Visibility in both directions
	CollectDirectionalHits(true, ECC_WorldStatic);
	CollectDirectionalHits(false, ECC_WorldStatic);
	CollectDirectionalHits(true, ECC_Visibility);
	CollectDirectionalHits(false, ECC_Visibility);

	if (Candidates.Num() == 0)
	{
		return false;
	}

	bool bAnyExtraMap = false;
	for (const FFloorCandidate& C : Candidates)
	{
		if (C.bExtraMap)
		{
			bAnyExtraMap = true;
			break;
		}
	}

	bool bFoundBand = false;
	double BestBandZ = -1e12;
	bool bFound = false;
	double BestZ = 0.0;
	double BestDist = 1e12;
	for (const FFloorCandidate& C : Candidates)
	{
		if (bAnyExtraMap && !C.bExtraMap)
		{
			continue;
		}
		// Prefer the topmost walkable surface within the local ground band [RefFloorZ - 120, RefFloorZ + 180]
		// so characters never spawn sunken beneath raised courtyard emblems or stepped platforms.
		if (C.Z >= RefFloorZ - 120.0 && C.Z <= RefFloorZ + 180.0)
		{
			if (!bFoundBand || C.Z > BestBandZ)
			{
				BestBandZ = C.Z;
				bFoundBand = true;
			}
		}
		const double Dist = FMath::Abs(C.Z - RefFloorZ);
		if (!bFound || Dist < BestDist - 0.5 || (FMath::Abs(Dist - BestDist) <= 0.5 && C.Z > BestZ))
		{
			BestZ = C.Z;
			BestDist = Dist;
			bFound = true;
		}
	}

	if (bFoundBand)
	{
		OutFloorZ = BestBandZ;
		return true;
	}
	if (bFound)
	{
		OutFloorZ = BestZ;
	}
	return bFound;
}

FVector FRanRemotePlayerManager::SnapPosToGround(ARanPlayerController* Controller, const FVector& RanPos, float HalfHeight)
{
	const FVector RawUE = URanNetBridgeSubsystem::RanPosToUnrealPos(RanPos);
	UWorld* World = Controller ? Controller->GetWorld() : nullptr;
	APawn* LocalPawn = Controller ? Controller->GetPawn() : nullptr;
	URanNetBridgeSubsystem* Net = (Controller && Controller->GetGameInstance())
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;

	const bool bNearLocalElevation = (LocalPawn != nullptr && Net != nullptr && FMath::Abs(RanPos.Y - Net->GetLastRanWorldPos().Y) < 12.0);
	const double LocalPawnGroundZ = LocalPawn ? (LocalPawn->GetActorLocation().Z - static_cast<double>(HalfHeight)) : RawUE.Z;
	const double RefFloorZ = bNearLocalElevation ? LocalPawnGroundZ : RawUE.Z;

	double FoundFloorZ = RawUE.Z;
	bool bFound = FindWalkableFloorZ(
		World,
		RawUE.X,
		RawUE.Y,
		RefFloorZ + 180.0,
		RefFloorZ - 1200.0,
		RefFloorZ,
		LocalPawn,
		FoundFloorZ);

	if (!bFound && !bNearLocalElevation)
	{
		bFound = FindWalkableFloorZ(
			World,
			RawUE.X,
			RawUE.Y,
			RefFloorZ + 600.0,
			RefFloorZ - 2500.0,
			RefFloorZ,
			LocalPawn,
			FoundFloorZ);
	}

	// Guard against falling through to a hidden base-level floor below the active plaza
	if (bNearLocalElevation && (!bFound || FoundFloorZ < LocalPawnGroundZ - 80.0))
	{
		FoundFloorZ = LocalPawnGroundZ;
	}

	return FVector(RawUE.X, RawUE.Y, FoundFloorZ + static_cast<double>(HalfHeight));
}

void FRanRemotePlayerManager::SpawnOrUpdateRemotePlayer(ARanPlayerController* Controller, const FRanRemotePlayerInfo& PlayerInfo)
{
	if (!Controller || PlayerInfo.GaeaID == 0 || PlayerInfo.GaeaID == Controller->CurrentGaeaID)
	{
		return;
	}

	const FVector PlayerUEPos = SnapPosToGround(Controller, PlayerInfo.RanPos, 52.0f);

	// Update existing spawned remote player in place if DROP_PC re-streams
	if (ARanPlayerController::FSyncedEntity* Existing = Controller->SpawnedPlayers.Find(PlayerInfo.GaeaID))
	{
		Existing->TargetUEPos = PlayerUEPos;
		if (AActor* ExistingActor = Existing->Actor.Get())
		{
			ExistingActor->SetActorLocation(PlayerUEPos);
		}
		Existing->DisplayName = PlayerInfo.PlayerName;
		Existing->NowHP = PlayerInfo.HPNow;
		Existing->MaxHP = FMath::Max(1, PlayerInfo.HPMax);
		Controller->UpdateEntityNameplate(*Existing);

		FRemotePcVisualState& State = VisualStates.FindOrAdd(PlayerInfo.GaeaID);
		State.Info = PlayerInfo;
		ApplyAppearanceAndEquipment(Controller, PlayerInfo.GaeaID, State);

		if (PlayerInfo.bPrivateMarketOpen)
		{
			Controller->NearbyPMarketStalls.Add(
				PlayerInfo.GaeaID,
				PlayerInfo.MarketTitle.IsEmpty() ? TEXT("ร้านตั้งแผง") : PlayerInfo.MarketTitle);
		}
		else
		{
			Controller->NearbyPMarketStalls.Remove(PlayerInfo.GaeaID);
		}
		return;
	}

	const FString BaseName = PlayerInfo.PlayerName.IsEmpty()
		? FString::Printf(TEXT("Player_%d"), PlayerInfo.GaeaID)
		: PlayerInfo.PlayerName;
	const FName Tag(*FString::Printf(TEXT("PC_%d"), PlayerInfo.GaeaID));
	const FLinearColor PCColor(0.08f, 0.78f, 0.92f);

	UTextRenderComponent* Nameplate = nullptr;
	USkeletalMeshComponent* SkelMesh = nullptr;
	UMaterialInstanceDynamic* BodyMat = nullptr;
	AActor* Actor = Controller->SpawnStylizedHumanoid(
		PlayerUEPos,
		Controller->RemotePlayerTex.Get(),
		PCColor,
		BaseName,
		FColor::Cyan,
		Tag,
		1.0f,
		false,
		Nameplate,
		SkelMesh,
		BodyMat);
	if (!Actor)
	{
		return;
	}
	Actor->SetActorLocation(PlayerUEPos);

	// Screen-space Thai+English Slate Nameplate + Rank Badge/Name + 16x11 Club Emblem
	TSharedPtr<STextBlock> PcNameText;
	TSharedPtr<SBox> PcRankBadgeBox;
	TSharedPtr<SImage> PcRankBadgeImage;
	TSharedPtr<STextBlock> PcRankNameText;
	TSharedPtr<SBox> PcEmblemBox;
	TSharedPtr<SImage> PcEmblemImage;
	if (UWidgetComponent* NameWidget = NewObject<UWidgetComponent>(Actor, TEXT("PcThaiNameplateWidget")))
	{
		NameWidget->SetupAttachment(Actor->GetRootComponent());
		NameWidget->SetRelativeLocation(FVector(0.0f, 0.0f, 68.0f));
		NameWidget->SetWidgetSpace(EWidgetSpace::Screen);
		NameWidget->SetDrawAtDesiredSize(true);
		NameWidget->SetPivot(FVector2D(0.5f, 1.0f));
		NameWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		const FSlateBrush* WBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
		NameWidget->SetSlateWidget(
			SNew(SBorder)
			.BorderImage(WBrush)
			.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f))
			.Padding(FMargin(2.0f, 1.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 3.0f, 0.0f)
				[
					SAssignNew(PcRankBadgeBox, SBox)
					.WidthOverride(16.0f)
					.HeightOverride(16.0f)
					.Visibility(EVisibility::Collapsed)
					[
						SAssignNew(PcRankBadgeImage, SImage)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(PcRankNameText, STextBlock)
					.Font(Controller->GetThaiFont(9))
					.Text(FText::GetEmpty())
					.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.86f, 0.35f, 1.0f)))
					.Justification(ETextJustify::Center)
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
					.Visibility(EVisibility::Collapsed)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SAssignNew(PcEmblemBox, SBox)
					.WidthOverride(16.0f)
					.HeightOverride(11.0f)
					.Visibility(EVisibility::Collapsed)
					[
						SAssignNew(PcEmblemImage, SImage)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(PcNameText, STextBlock)
					.Font(Controller->GetThaiFont(9))
					.Text(FText::FromString(BaseName))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.35f, 0.92f, 1.0f, 1.0f)))
					.Justification(ETextJustify::Center)
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::Black)
				]
			]
		);
		NameWidget->RegisterComponent();
	}

	ARanPlayerController::FSyncedEntity E;
	E.Actor = Actor;
	E.Nameplate = Nameplate;
	E.NameplateText = PcNameText;
	E.SkelMesh = SkelMesh;
	E.BodyMat = BodyMat;
	E.BaseColor = PCColor;
	E.TargetUEPos = PlayerUEPos;
	E.DisplayName = BaseName;
	E.CrowType = 0;
	E.EntityID = PlayerInfo.GaeaID;
	E.NowHP = PlayerInfo.HPNow;
	E.MaxHP = FMath::Max(1, PlayerInfo.HPMax);
	Controller->SpawnedPlayers.Add(PlayerInfo.GaeaID, E);

	FRemotePcVisualState& State = VisualStates.FindOrAdd(PlayerInfo.GaeaID);
	State.Info = PlayerInfo;
	State.OwnerActor = E.Actor;
	State.RankBadgeBox = PcRankBadgeBox;
	State.RankBadgeImage = PcRankBadgeImage;
	State.RankNameText = PcRankNameText;
	State.ClubEmblemBox = PcEmblemBox;
	State.ClubEmblemImage = PcEmblemImage;
	ApplyAppearanceAndEquipment(Controller, PlayerInfo.GaeaID, State);

	if (PlayerInfo.bPrivateMarketOpen)
	{
		Controller->NearbyPMarketStalls.Add(
			PlayerInfo.GaeaID,
			PlayerInfo.MarketTitle.IsEmpty() ? TEXT("ร้านตั้งแผง") : PlayerInfo.MarketTitle);
	}

	Controller->AppendChatLine(FString::Printf(
		TEXT("[World] %s (Lv.%d, %s) appeared nearby"),
		*BaseName,
		PlayerInfo.Level,
		State.bIsFemale ? TEXT("Female") : TEXT("Male")));
	Controller->HandleStatusChanged(Controller->CurrentStatus);
}

void FRanRemotePlayerManager::ApplyAppearanceAndEquipment(ARanPlayerController* Controller, int32 GaeaID, FRemotePcVisualState& State)
{
	if (!Controller) return;
	ARanPlayerController::FSyncedEntity* Entity = Controller->SpawnedPlayers.Find(GaeaID);
	if (!Entity) return;
	AActor* Actor = Entity->Actor.Get();
	USkeletalMeshComponent* SkelMesh = Entity->SkelMesh.Get();
	if (!Actor || !SkelMesh) return;
	State.OwnerActor = Actor;

	URanNetBridgeSubsystem* Net = Controller->GetGameInstance()
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;

	State.bIsFemale = State.Info.IsFemale();
	const int32 RSlot = State.Info.bUseArmSub ? 11 : 5;
	const int32 LSlot = State.Info.bUseArmSub ? 12 : 6;
	int32 RMain = -1, RSub = -1, RGrade = 0;
	const bool bHasRWeapon = State.Info.GetVisualPutOnItem(RSlot, RMain, RSub, RGrade);
	int32 LMain = -1, LSub = -1, LGrade = 0;
	const bool bHasLWeapon = State.Info.GetVisualPutOnItem(LSlot, LMain, LSub, LGrade);
	const FString RCpsFile = (bHasRWeapon && Net) ? Net->GetItemCpsFileNameForGender(RMain, RSub, State.bIsFemale) : FString();
	const FString RGear = (bHasRWeapon && Net) ? Net->GetItemCpsAssetForGender(RMain, RSub, State.bIsFemale) : FString();

	State.WeaponClassIdx = FRanCharacterAppearance::DetectWeaponArchetype(State.Info.ClassFlags, RCpsFile, RGear);
	State.WeaponAniSubType = (Net && bHasRWeapon)
		? Net->ComputeWeaponAniSubType(RMain, RSub, bHasLWeapon ? LMain : -1, bHasLWeapon ? LSub : -1)
		: 0;
	State.ScaleRange = FMath::Clamp(State.Info.ScaleRange <= 0.01f ? 1.0f : State.Info.ScaleRange, 0.75f, 1.35f);
	State.bVehicleMounted = State.Info.bVehicle;
	if (State.Info.VehicleType >= 0)
	{
		State.VehicleType = State.Info.VehicleType;
	}
	else if (State.bVehicleMounted && State.VehicleType < 0)
	{
		State.VehicleType = 1;
	}
	UpdateRemoteEmblem(Controller, State);
	UpdateRemoteRankBadge(Controller, State);

	const int32 TransformSkinID = Net ? Net->GetActiveTransformSkinID(GaeaID, false) : -1;
	const FString TransformChf = (TransformSkinID >= 0 && Net) ? Net->GetActiveTransformSkinChf(GaeaID, false) : FString();
	State.ActiveTransformSkinID = TransformSkinID;
	if (TransformSkinID >= 0 && !TransformChf.IsEmpty())
	{
		const FString TransMeshPath = FRanCharacterAppearance::ResolveTransformSkinMeshPath(Net, TransformChf);
		USkeletalMesh* TransMesh = !TransMeshPath.IsEmpty() ? LoadObject<USkeletalMesh>(nullptr, *TransMeshPath) : nullptr;
		if (TransMesh)
		{
			auto HideSkelSlot = [](const TWeakObjectPtr<USkeletalMeshComponent>& CompPtr)
			{
				if (USkeletalMeshComponent* C = CompPtr.Get())
				{
					C->SetLeaderPoseComponent(nullptr);
					C->SetVisibility(false, true);
				}
			};
			HideSkelSlot(State.FaceComp);
			HideSkelSlot(State.HairComp);
			HideSkelSlot(State.ArmorUpperComp);
			HideSkelSlot(State.ArmorLowerComp);
			HideSkelSlot(State.ArmorHandComp);
			HideSkelSlot(State.ArmorFootComp);
			HideSkelSlot(State.ArmorCostumeComp);
			HideSkelSlot(State.HeadSkelComp);
			HideSkelSlot(State.WeaponSkelCompR);
			HideSkelSlot(State.WeaponSkelCompL);
			HideSkelSlot(State.WingsSkelComp);
			if (UStaticMeshComponent* Head = State.HeadComp.Get()) Head->SetVisibility(false, true);
			if (UStaticMeshComponent* Wings = State.WingsComp.Get()) Wings->SetVisibility(false, true);
			if (UStaticMeshComponent* WR = State.WeaponCompR.Get()) WR->SetVisibility(false, true);
			if (UStaticMeshComponent* WL = State.WeaponCompL.Get()) WL->SetVisibility(false, true);
			if (UStaticMeshComponent* Aura = State.WeaponAuraShellComp.Get()) Aura->SetVisibility(false, true);

			if (SkelMesh->GetSkeletalMeshAsset() != TransMesh)
			{
				SkelMesh->SetSkeletalMesh(TransMesh);
			}
			SkelMesh->SetRelativeScale3D(FVector(0.54f * State.ScaleRange));
			SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
			SkelMesh->SetVisibility(true, true);
			if (UAnimSequence* TransIdle = FRanNpcAnimHelper::LoadEntityClip(TransMesh, TEXT("Idle")))
			{
				SkelMesh->PlayAnimation(TransIdle, true);
			}
			return;
		}
	}

	State.bPrivateMarketOpen = State.Info.bPrivateMarketOpen;
	if (State.bPrivateMarketOpen)
	{
		if (!State.Info.MarketTitle.IsEmpty())
		{
			State.MarketTitle = State.Info.MarketTitle;
		}
	}
	else
	{
		State.MarketTitle.Reset();
	}

	// 1. Exact gender skeletal mesh (SKM_RanPlayer_Female vs SKM_RanPlayer_Master) + ScaleRange
	const TCHAR* MeshStem = State.bIsFemale ? TEXT("SKM_RanPlayer_Female") : TEXT("SKM_RanPlayer_Master");
	const FString MeshPath = FString::Printf(TEXT("/Game/RanChars/PlayerV2/%s/%s/SkeletalMeshes/%s.%s"), MeshStem, MeshStem, MeshStem, MeshStem);
	USkeletalMesh* BaseSkel = LoadObject<USkeletalMesh>(nullptr, *MeshPath);
	if (!BaseSkel && State.bIsFemale)
	{
		MeshStem = TEXT("SKM_RanPlayer_Master");
		BaseSkel = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_Master.SKM_RanPlayer_Master"));
	}
	if (BaseSkel && SkelMesh->GetSkeletalMeshAsset() != BaseSkel)
	{
		SkelMesh->SetSkeletalMesh(BaseSkel);
	}
	const float BaseScale = State.bIsFemale ? 0.52f : 0.54f;
	SkelMesh->SetRelativeScale3D(FVector(BaseScale * State.ScaleRange));
	const float MountedBaseZ = (State.VehicleType == 0) ? -36.0f : -20.0f;
	SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, State.bVehicleMounted ? MountedBaseZ : -52.0f));

	if (AActor* OwnerActor = SkelMesh->GetOwner())
	{
		TInlineComponentArray<UWidgetComponent*> WidgetComps;
		OwnerActor->GetComponents(WidgetComps);
		for (UWidgetComponent* WC : WidgetComps)
		{
			if (WC && WC->GetFName() == TEXT("PcThaiNameplateWidget"))
			{
				WC->SetRelativeLocation(FVector(0.0f, 0.0f, State.bVehicleMounted ? 78.0f : 68.0f));
				break;
			}
		}
	}
	SkelMesh->SetVisibility(true, true);
	const bool bEnableCharShadows = ShouldEnableCharacterShadows();
	FRanCharacterAppearance::ApplyContactAndCapsuleShadows(SkelMesh, bEnableCharShadows, bEnableCharShadows, 0.25f);

	if (UAnimSequence* IdleSeq = ResolveRemoteAnim(GaeaID, TEXT("Idle")))
	{
		if (Entity->ActionAnimTimer <= 0.0f && !Entity->bIsWalking)
		{
			SkelMesh->PlayAnimation(IdleSeq, true);
		}
	}

	// Reset base body visibility before re-applying modular armor slots
	FRanCharacterAppearance::SetBaseBodyRegionVisible(SkelMesh, -1, true);

	// 2. Modular 3D Face, Hair & Armor Slots (Face, Hair, 1=Upper, 2=Lower, 3=Hand, 4=Foot, 14=Costume if present)
	auto EnsureArmorComp = [&](TWeakObjectPtr<USkeletalMeshComponent>& Ptr, const TCHAR* CompName) -> USkeletalMeshComponent*
	{
		if (USkeletalMeshComponent* Existing = Ptr.Get()) return Existing;
		USkeletalMeshComponent* Comp = NewObject<USkeletalMeshComponent>(Actor, CompName);
		Comp->SetupAttachment(SkelMesh);
		Comp->SetRelativeLocation(FVector::ZeroVector);
		Comp->SetRelativeRotation(FRotator::ZeroRotator);
		Comp->SetRelativeScale3D(FVector(1.0f));
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(true);
		FRanCharacterAppearance::ApplyContactAndCapsuleShadows(Comp, bEnableCharShadows, false, 0.25f);
		Comp->SetVisibility(false);
		Comp->RegisterComponent();
		Ptr = Comp;
		return Comp;
	};

	bool bAppliedFaceMesh = false;
	if (USkeletalMeshComponent* FaceComp = EnsureArmorComp(State.FaceComp, TEXT("RemotePcFace")))
	{
		const FString FacePath = FRanCharacterAppearance::ResolveFaceMeshPath(State.bIsFemale, State.Info.FaceIdx);
		if (USkeletalMesh* FaceSkel = LoadObject<USkeletalMesh>(nullptr, *FacePath))
		{
			FaceComp->SetSkeletalMesh(FaceSkel);
			FaceComp->SetLeaderPoseComponent(SkelMesh);
			FaceComp->SetVisibility(true, true);
			bAppliedFaceMesh = true;
		}
		else
		{
			FaceComp->SetVisibility(false, true);
		}
	}

	bool bAppliedHairMesh = false;
	if (USkeletalMeshComponent* HairComp = EnsureArmorComp(State.HairComp, TEXT("RemotePcHair")))
	{
		const FString HairPath = FRanCharacterAppearance::ResolveHairMeshPath(State.bIsFemale, State.Info.HairIdx);
		if (USkeletalMesh* HairSkel = LoadObject<USkeletalMesh>(nullptr, *HairPath))
		{
			HairComp->SetSkeletalMesh(HairSkel);
			HairComp->SetLeaderPoseComponent(SkelMesh);
			HairComp->SetVisibility(true, true);
			bAppliedHairMesh = true;
		}
		else
		{
			HairComp->SetVisibility(false, true);
		}
	}
	FRanCharacterAppearance::SetBaseFaceHairSectionsVisible(SkelMesh, !bAppliedFaceMesh, !bAppliedHairMesh);

	struct FArmorSlotDesc
	{
		int32 SlotIdx;
		TWeakObjectPtr<USkeletalMeshComponent>* CompPtr;
		const TCHAR* CompName;
	};
	FArmorSlotDesc ArmorDescs[5] = {
		{ 1,  &State.ArmorUpperComp,   TEXT("RemotePcArmor_Upper") },
		{ 2,  &State.ArmorLowerComp,   TEXT("RemotePcArmor_Lower") },
		{ 3,  &State.ArmorHandComp,    TEXT("RemotePcArmor_Hand") },
		{ 4,  &State.ArmorFootComp,    TEXT("RemotePcArmor_Foot") },
		{ 14, &State.ArmorCostumeComp, TEXT("RemotePcArmor_Costume") }
	};
	auto IsRemoteSkelCompatible = [SkelMesh](const USkeletalMesh* Cand) -> bool
	{
		return Cand && SkelMesh && SkelMesh->GetSkeletalMeshAsset()
			&& Cand->GetSkeleton() != nullptr
			&& Cand->GetSkeleton() == SkelMesh->GetSkeletalMeshAsset()->GetSkeleton();
	};

	bool bEquippedCostumeSlot14 = false;
	for (const FArmorSlotDesc& Desc : ArmorDescs)
	{
		int32 VisMain = -1, VisSub = -1, Grade = 0;
		const bool bHasItem = State.Info.GetVisualPutOnItem(Desc.SlotIdx, VisMain, VisSub, Grade);
		USkeletalMeshComponent* ArmorComp = EnsureArmorComp(*Desc.CompPtr, Desc.CompName);
		bool bEquippedMesh = false;
		if (bHasItem && ArmorComp && !(Desc.SlotIdx != 14 && bEquippedCostumeSlot14 && Desc.SlotIdx != 3))
		{
			const FString CpsAsset = Net ? Net->GetItemCpsAssetForGender(VisMain, VisSub, State.bIsFemale) : FString();
			const FString CpsFile = Net ? Net->GetItemCpsFileNameForGender(VisMain, VisSub, State.bIsFemale) : FString();
			FString ArmorPath = !CpsAsset.IsEmpty()
				? FRanCharacterAppearance::ResolveCpsArmorMeshPath(CpsAsset, State.bIsFemale)
				: FString();
			if (ArmorPath.IsEmpty())
			{
				ArmorPath = FRanCharacterAppearance::ResolveBodyArmorMeshPath(Desc.SlotIdx, VisMain, VisSub, State.bIsFemale, CpsFile);
			}
			if (!ArmorPath.IsEmpty())
			{
				if (USkeletalMesh* ArmorSkel = LoadObject<USkeletalMesh>(nullptr, *ArmorPath))
				{
					if (IsRemoteSkelCompatible(ArmorSkel))
					{
						ArmorComp->SetSkeletalMesh(ArmorSkel);
						ArmorComp->SetLeaderPoseComponent(SkelMesh);
						ArmorComp->SetVisibility(true, true);
						FRanCharacterAppearance::SetBaseBodyRegionVisible(SkelMesh, Desc.SlotIdx, false);
						bEquippedMesh = true;
						if (Desc.SlotIdx == 14)
						{
							bEquippedCostumeSlot14 = true;
							if (USkeletalMeshComponent* C = State.ArmorUpperComp.Get()) C->SetVisibility(false, true);
							if (USkeletalMeshComponent* C = State.ArmorLowerComp.Get()) C->SetVisibility(false, true);
							if (USkeletalMeshComponent* C = State.ArmorFootComp.Get()) C->SetVisibility(false, true);
						}
					}
				}
			}
		}
		if (!bEquippedMesh && ArmorComp)
		{
			ArmorComp->SetVisibility(false, true);
		}
	}

	// 3. Headgear (Slot 0): Try rigged .cps SkeletalMesh FIRST (1:1 head fit), else StaticMesh via Bip01_Head upright basis!
	{
		int32 HeadM = -1, HeadS = -1, HeadGrade = 0;
		const bool bHasHead = State.Info.GetVisualPutOnItem(0, HeadM, HeadS, HeadGrade);
		const FString HeadAsset = (bHasHead && Net) ? Net->GetItemCpsAssetForGender(HeadM, HeadS, State.bIsFemale) : FString();
		const FString HeadCpsFile = (bHasHead && Net) ? Net->GetItemCpsFileNameForGender(HeadM, HeadS, State.bIsFemale) : FString();
		const FString HeadLookup = !HeadAsset.IsEmpty() ? HeadAsset : HeadCpsFile;
		bool bAppliedSkelHead = false;
		if (bHasHead && !HeadLookup.IsEmpty())
		{
			const FString SkelHeadPath = FRanCharacterAppearance::ResolveCpsArmorMeshPath(HeadLookup, State.bIsFemale);
			if (USkeletalMesh* SkelHead = !SkelHeadPath.IsEmpty() ? LoadObject<USkeletalMesh>(nullptr, *SkelHeadPath) : nullptr)
			{
				if (IsRemoteSkelCompatible(SkelHead))
				{
					if (USkeletalMeshComponent* HeadSkel = EnsureArmorComp(State.HeadSkelComp, TEXT("RemotePcHeadSkel")))
					{
						HeadSkel->SetSkeletalMesh(SkelHead);
						HeadSkel->SetLeaderPoseComponent(SkelMesh);
						HeadSkel->SetVisibility(true, true);
						bAppliedSkelHead = true;
					}
				}
			}
		}
		if (!bAppliedSkelHead)
		{
			if (USkeletalMeshComponent* HeadSkel = State.HeadSkelComp.Get()) HeadSkel->SetVisibility(false, true);
		}

		FRanAttBoneDef HeadAttDef;
		const bool bHasHeadAttBone = !bAppliedSkelHead && bHasHead && ResolveRemoteAttBone(Net, HeadLookup, HeadCpsFile, HeadAttDef);
		FString HeadPath = (!bAppliedSkelHead && !HeadLookup.IsEmpty()) ? FRanCharacterAppearance::ResolveHeadGearMeshPath(HeadLookup) : FString();
		if (!bAppliedSkelHead && HeadPath.IsEmpty() && bHasHeadAttBone)
		{
			HeadPath = FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, HeadAttDef.Key, nullptr);
		}
		if (!bAppliedSkelHead && !HeadPath.IsEmpty())
		{
			if (UStaticMesh* HeadMesh = LoadObject<UStaticMesh>(nullptr, *HeadPath))
			{
				UStaticMeshComponent* HeadComp = State.HeadComp.Get();
				const bool bHasHeadBone = (SkelMesh->GetBoneIndex(TEXT("Bip01_Head")) != INDEX_NONE);
				const FName HeadSocket = bHasHeadBone ? FName(TEXT("Bip01_Head")) : FName(NAME_None);
				if (!HeadComp)
				{
					HeadComp = NewObject<UStaticMeshComponent>(Actor, TEXT("RemotePcHeadGear"));
					HeadComp->SetupAttachment(SkelMesh, HeadSocket);
					HeadComp->SetUsingAbsoluteScale(true);
					HeadComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					HeadComp->SetCastShadow(true);
					HeadComp->RegisterComponent();
					State.HeadComp = HeadComp;
				}
				const FVector DefHeadLoc = bHasHeadBone ? FVector::ZeroVector : FVector(0.0f, 0.0f, 140.0f);
				const FRotator DefHeadRot = bHasHeadBone ? FRanCharacterAppearance::GetBipedSpineUprightRotation() : FRotator::ZeroRotator;
				const float HeadScale = FRanCharacterAppearance::GetCustomStaticEquipmentScale(State.bIsFemale) * State.ScaleRange;
				if (bHasHeadAttBone)
				{
					ApplyRemoteAttBoneTransform(SkelMesh, HeadComp, HeadSocket, DefHeadLoc, DefHeadRot, HeadScale, HeadAttDef);
				}
				else
				{
					HeadComp->AttachToComponent(SkelMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, HeadSocket);
					HeadComp->SetUsingAbsoluteScale(true);
					HeadComp->SetRelativeLocation(DefHeadLoc);
					HeadComp->SetRelativeRotation(DefHeadRot);
					HeadComp->SetWorldScale3D(FVector(HeadScale));
				}
				HeadComp->EmptyOverrideMaterials();
				HeadComp->SetStaticMesh(HeadMesh);
				HeadComp->SetVisibility(true, true);
			}
			else if (UStaticMeshComponent* HeadComp = State.HeadComp.Get())
			{
				HeadComp->SetVisibility(false, true);
			}
		}
		else if (UStaticMeshComponent* HeadComp = State.HeadComp.Get())
		{
			HeadComp->SetVisibility(false, true);
		}
	}

	// 4. Right & Left Hand Weapons (RHand=5 or 11, LHand=6 or 12 when bUseArmSub)
	const FRanWeaponGripSpec& Grip = FRanCharacterAppearance::GetWeaponGripSpec(State.WeaponClassIdx, State.bIsFemale);
	UStaticMesh* RMesh = nullptr;
	bool bAppliedSkelWeaponR = false;

	if (bHasRWeapon)
	{
		const FString RWeaponLookup = (!RCpsFile.IsEmpty() && RCpsFile.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
			? RCpsFile
			: (!RGear.IsEmpty() ? RGear : RCpsFile);
		const FString SkelWeapRPath = !RWeaponLookup.IsEmpty()
			? FRanCharacterAppearance::ResolveCpsArmorMeshPath(RWeaponLookup, State.bIsFemale)
			: FString();
		if (USkeletalMesh* SkelWeapR = !SkelWeapRPath.IsEmpty() ? LoadObject<USkeletalMesh>(nullptr, *SkelWeapRPath) : nullptr)
		{
			if (IsRemoteSkelCompatible(SkelWeapR))
			{
				if (USkeletalMeshComponent* WSkelR = EnsureArmorComp(State.WeaponSkelCompR, TEXT("RemotePcWeaponSkelR")))
				{
					const bool bIsBowCps = IsRemoteBowWeaponTokenOrArchetype(State.WeaponClassIdx, RWeaponLookup + TEXT(" ") + SkelWeapRPath);
					if (bIsBowCps)
					{
						AttachRemoteBowSkelMeshToHandOrWhal(SkelMesh, WSkelR, SkelWeapR, State.bIsFemale, true);
					}
					else
					{
						ResetRemoteSkelWeaponToLeaderPose(SkelMesh, WSkelR, SkelWeapR, true);
					}
					bAppliedSkelWeaponR = true;
					if (UStaticMeshComponent* WeaponR = State.WeaponCompR.Get()) WeaponR->SetVisibility(false, true);
				}
			}
		}
		if (!bAppliedSkelWeaponR)
		{
			if (USkeletalMeshComponent* WSkelR = State.WeaponSkelCompR.Get())
			{
				ResetRemoteSkelWeaponToLeaderPose(SkelMesh, WSkelR, nullptr, false);
			}
			UStaticMeshComponent* WeaponR = State.WeaponCompR.Get();
			const FName BaseHandSock = Grip.bPrimaryLeftHand ? FName(TEXT("Bip01_L_Hand")) : FName(TEXT("Bip01_R_Hand"));
			const FName PrimarySocket = (State.WeaponClassIdx == 2) ? ResolveRemoteBowAttachSocket(SkelMesh, BaseHandSock) : BaseHandSock;
			if (!WeaponR)
			{
				WeaponR = NewObject<UStaticMeshComponent>(Actor, TEXT("RemotePcWeaponR"));
				WeaponR->SetupAttachment(SkelMesh, PrimarySocket);
				WeaponR->SetUsingAbsoluteScale(true);
				WeaponR->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				WeaponR->SetCastShadow(true);
				WeaponR->RegisterComponent();
				State.WeaponCompR = WeaponR;
			}
			FRanAttBoneDef RAttDef;
			const bool bHasRAttBone = ResolveRemoteAttBone(Net, RWeaponLookup, RCpsFile, RAttDef);
			FString RWeaponPath = !RWeaponLookup.IsEmpty() ? FRanCharacterAppearance::ResolveWeaponSkinMeshPath(RWeaponLookup) : FString();
			if (RWeaponPath.IsEmpty() && bHasRAttBone)
			{
				RWeaponPath = FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, RAttDef.Key, nullptr);
			}
			bool bIsCustomR = false;
			bool bIsHeroR = false;
			RMesh = !RWeaponPath.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, *RWeaponPath) : nullptr;
			bIsCustomR = (RMesh != nullptr);
			if (!RMesh)
			{
				const FString HeroPath = FRanCharacterAppearance::ResolveHeroWeaponMeshPath(State.WeaponClassIdx);
				if (!HeroPath.IsEmpty())
				{
					RMesh = LoadObject<UStaticMesh>(nullptr, *HeroPath);
					bIsHeroR = (RMesh != nullptr);
				}
			}
			if (!RMesh && Grip.MeshPath)
			{
				RMesh = LoadObject<UStaticMesh>(nullptr, Grip.MeshPath);
			}
			if (RMesh)
			{
				WeaponR->bCastContactShadow = bEnableCharShadows ? 1 : 0;
				const float WScale = (bIsCustomR
					? FRanCharacterAppearance::GetCustomStaticEquipmentScale(State.bIsFemale)
					: (bIsHeroR ? Grip.HeroWorldScale : Grip.WorldScale)) * State.ScaleRange;
				const FRotator PrimaryRot = Grip.bPrimaryLeftHand ? Grip.LeftRelRotation : Grip.RightRelRotation;
				const FVector PrimaryGrip = bIsCustomR ? FVector::ZeroVector : (Grip.bPrimaryLeftHand ? Grip.LeftGripPointCm : Grip.RightGripPointCm);
				const FVector PrimaryPalm = bIsCustomR ? FVector::ZeroVector : ((Grip.bPrimaryLeftHand ? Grip.LeftPalmOffsetCm : Grip.RightPalmOffsetCm) * State.ScaleRange);
				const FVector RelLocR = FRanCharacterAppearance::ComputeHandRelativeLocation(
					SkelMesh, PrimarySocket, PrimaryRot, PrimaryGrip, WScale, PrimaryPalm);
				WeaponR->EmptyOverrideMaterials();
				State.WeaponAuraDynMat = nullptr;
				WeaponR->SetStaticMesh(RMesh);
				if (bHasRAttBone)
				{
					ApplyRemoteAttBoneTransform(SkelMesh, WeaponR, PrimarySocket, RelLocR, PrimaryRot, WScale, RAttDef, State.bIsFemale);
				}
				else
				{
					WeaponR->AttachToComponent(SkelMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, PrimarySocket);
					WeaponR->SetUsingAbsoluteScale(true);
					WeaponR->SetRelativeLocation(RelLocR);
					WeaponR->SetRelativeRotation(PrimaryRot);
					WeaponR->SetWorldScale3D(FVector(WScale));
				}
				WeaponR->SetVisibility(true, true);
			}
		}
		ApplyWeaponAura(Actor, State, FMath::Max(RGrade, LGrade), Net);
	}
	else
	{
		if (USkeletalMeshComponent* WSkelR = State.WeaponSkelCompR.Get())
		{
			ResetRemoteSkelWeaponToLeaderPose(SkelMesh, WSkelR, nullptr, false);
		}
		if (UStaticMeshComponent* WeaponR = State.WeaponCompR.Get())
		{
			WeaponR->SetVisibility(false, true);
		}
		ApplyWeaponAura(Actor, State, 0, Net);
	}

	// v4.9.2: Never show left-hand 3D weapon for Ammo (Arrows/Bullets/Charms), AND support dual-hand Left piece from RWeapon!
	const bool bLIsAmmo = (bHasLWeapon && Net && Net->IsAmmoItem(LMain, LSub));
	const FString DualLAsset = (bHasRWeapon && Net) ? Net->GetItemCpsLeftAssetForGender(RMain, RSub, State.bIsFemale) : FString();
	const FString DualLCps = (bHasRWeapon && Net) ? Net->GetItemCpsLeftFileNameForGender(RMain, RSub, State.bIsFemale) : FString();
	const FString DualLTok = (!DualLCps.IsEmpty() && DualLCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
		? DualLCps
		: (!DualLAsset.IsEmpty() ? DualLAsset : DualLCps);
	const bool bHasDualLeft = !DualLTok.IsEmpty();
	const bool bHasRealLeft = (bHasLWeapon && !bLIsAmmo) || bHasDualLeft;
	const bool bShouldShowLeft = bHasRealLeft;
	if (bShouldShowLeft)
	{
		bool bAppliedSkelWeaponL = false;
		const FString EffLGear = (bHasLWeapon && !bLIsAmmo && Net) ? Net->GetItemCpsAssetForGender(LMain, LSub, State.bIsFemale) : DualLAsset;
		const FString EffLCps = (bHasLWeapon && !bLIsAmmo && Net) ? Net->GetItemCpsFileNameForGender(LMain, LSub, State.bIsFemale) : DualLCps;
		const FString EffLLookup = (!EffLCps.IsEmpty() && EffLCps.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
			? EffLCps
			: (!EffLGear.IsEmpty() ? EffLGear : EffLCps);
		if (!EffLLookup.IsEmpty())
		{
			const FString SkelLPath = FRanCharacterAppearance::ResolveCpsArmorMeshPath(EffLLookup, State.bIsFemale);
			if (USkeletalMesh* SkelL = !SkelLPath.IsEmpty() ? LoadObject<USkeletalMesh>(nullptr, *SkelLPath) : nullptr)
			{
				if (IsRemoteSkelCompatible(SkelL))
				{
					if (USkeletalMeshComponent* WSkelL = EnsureArmorComp(State.WeaponSkelCompL, TEXT("RemotePcWeaponSkelL")))
					{
						WSkelL->SetSkeletalMesh(SkelL);
						WSkelL->SetLeaderPoseComponent(SkelMesh);
						WSkelL->SetVisibility(true, true);
						bAppliedSkelWeaponL = true;
						if (UStaticMeshComponent* WeaponL = State.WeaponCompL.Get()) WeaponL->SetVisibility(false, true);
					}
				}
			}
		}
		if (!bAppliedSkelWeaponL)
		{
			if (USkeletalMeshComponent* WSkelL = State.WeaponSkelCompL.Get()) WSkelL->SetVisibility(false, true);
			UStaticMeshComponent* WeaponL = State.WeaponCompL.Get();
			if (!WeaponL)
			{
				WeaponL = NewObject<UStaticMeshComponent>(Actor, TEXT("RemotePcWeaponL"));
				WeaponL->SetupAttachment(SkelMesh, TEXT("Bip01_L_Hand"));
				WeaponL->SetUsingAbsoluteScale(true);
				WeaponL->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				WeaponL->SetCastShadow(true);
				WeaponL->RegisterComponent();
				State.WeaponCompL = WeaponL;
			}
			UStaticMesh* LMesh = nullptr;
			FRanAttBoneDef LAttDef;
			bool bHasLAttBone = false;
			bool bIsCustomL = false;
			bool bIsHeroL = false;
			if (!EffLLookup.IsEmpty())
			{
				bHasLAttBone = ResolveRemoteAttBone(Net, EffLLookup, EffLCps, LAttDef);
				FString LWeaponPath = FRanCharacterAppearance::ResolveWeaponSkinMeshPath(EffLLookup);
				if (LWeaponPath.IsEmpty() && bHasLAttBone)
				{
					LWeaponPath = FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, LAttDef.Key, nullptr);
				}
				if (!LWeaponPath.IsEmpty())
				{
					LMesh = LoadObject<UStaticMesh>(nullptr, *LWeaponPath);
					bIsCustomL = (LMesh != nullptr);
				}
			}
			if (LMesh)
			{
				const float WScaleL = (bIsCustomL
					? FRanCharacterAppearance::GetCustomStaticEquipmentScale(State.bIsFemale)
					: (bIsHeroL ? Grip.HeroWorldScale : Grip.WorldScale)) * State.ScaleRange;
				const FVector LGrip = bIsCustomL ? FVector::ZeroVector : Grip.LeftGripPointCm;
				const FVector LPalm = bIsCustomL ? FVector::ZeroVector : (Grip.LeftPalmOffsetCm * State.ScaleRange);
				const FVector RelLocL = FRanCharacterAppearance::ComputeHandRelativeLocation(
					SkelMesh, TEXT("Bip01_L_Hand"), Grip.LeftRelRotation, LGrip, WScaleL, LPalm);
				WeaponL->EmptyOverrideMaterials();
				WeaponL->SetStaticMesh(LMesh);
				if (bHasLAttBone)
				{
					ApplyRemoteAttBoneTransform(SkelMesh, WeaponL, TEXT("Bip01_L_Hand"), RelLocL, Grip.LeftRelRotation, WScaleL, LAttDef, State.bIsFemale);
				}
				else
				{
					WeaponL->AttachToComponent(SkelMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("Bip01_L_Hand"));
					WeaponL->SetUsingAbsoluteScale(true);
					WeaponL->SetRelativeLocation(RelLocL);
					WeaponL->SetRelativeRotation(Grip.LeftRelRotation);
					WeaponL->SetWorldScale3D(FVector(WScaleL));
				}
				WeaponL->SetVisibility(true, true);
			}
			else if (WeaponL)
			{
				WeaponL->SetVisibility(false, true);
			}
		}
	}
	else
	{
		if (USkeletalMeshComponent* WSkelL = State.WeaponSkelCompL.Get()) WSkelL->SetVisibility(false, true);
		if (UStaticMeshComponent* WeaponL = State.WeaponCompL.Get()) WeaponL->SetVisibility(false, true);
	}

	// 5. Wings (Slot 19): Try rigged .cps Wing SkeletalMesh FIRST, else StaticMesh on Bip01_Spine2 with upright basis!
	int32 WingM = -1, WingS = -1, WingGrade = 0;
	bool bShowWings = false;
	bool bShowSkelWings = false;
	if (State.Info.GetVisualPutOnItem(19, WingM, WingS, WingGrade))
	{
		const FString WingAsset = Net ? Net->GetItemCpsAssetForGender(WingM, WingS, State.bIsFemale) : FString();
		const FString WingCps = Net ? Net->GetItemCpsFileNameForGender(WingM, WingS, State.bIsFemale) : FString();
		const FString WingLookup = !WingAsset.IsEmpty() ? WingAsset : WingCps;
		const FString SkelWingPath = !WingLookup.IsEmpty()
			? FRanCharacterAppearance::ResolveCpsArmorMeshPath(WingLookup, State.bIsFemale)
			: FString();
		if (USkeletalMesh* SkelWing = !SkelWingPath.IsEmpty() ? LoadObject<USkeletalMesh>(nullptr, *SkelWingPath) : nullptr)
		{
			if (IsRemoteSkelCompatible(SkelWing))
			{
				if (USkeletalMeshComponent* WSkel = EnsureArmorComp(State.WingsSkelComp, TEXT("RemotePcWingsSkel")))
				{
					WSkel->SetSkeletalMesh(SkelWing);
					WSkel->SetLeaderPoseComponent(SkelMesh);
					WSkel->SetVisibility(true, true);
					bShowSkelWings = true;
				}
			}
		}

		if (!bShowSkelWings)
		{
			FRanAttBoneDef WingAttDef;
			const bool bHasWingAttBone = ResolveRemoteAttBone(Net, WingLookup, WingCps, WingAttDef);
			FString WingPath = FRanCharacterAppearance::ResolveWingMeshPath(WingLookup);
			if (bHasWingAttBone && WingPath.Contains(TEXT("SM_RanWings_Phoenix")))
			{
				const FString AttWingPath = FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, WingAttDef.Key, nullptr);
				if (!AttWingPath.IsEmpty())
				{
					WingPath = AttWingPath;
				}
			}
			if (UStaticMesh* WingMesh = !WingPath.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, *WingPath) : nullptr)
			{
				static const TCHAR* SpineCandidates[] = {
					TEXT("Bip01_Spine2"),
					TEXT("Bip01_Spine1"),
					TEXT("Bip01_Spine")
				};
				FName SpineSocket(NAME_None);
				for (const TCHAR* Cand : SpineCandidates)
				{
					if (SkelMesh->DoesSocketExist(Cand) || SkelMesh->GetBoneIndex(FName(Cand)) != INDEX_NONE)
					{
						SpineSocket = FName(Cand);
						break;
					}
				}

				UStaticMeshComponent* Wings = State.WingsComp.Get();
				if (!Wings)
				{
					Wings = NewObject<UStaticMeshComponent>(Actor, TEXT("RemotePcWings"));
					Wings->SetupAttachment(SkelMesh, SpineSocket);
					Wings->SetUsingAbsoluteScale(true);
					Wings->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Wings->RegisterComponent();
					State.WingsComp = Wings;
				}
				double SpineScale = 0.05;
				if (SpineSocket != NAME_None && SkelMesh->DoesSocketExist(SpineSocket))
				{
					const FVector S = SkelMesh->GetSocketTransform(SpineSocket, RTS_World).GetScale3D();
					if (S.X > 0.002) SpineScale = S.X;
				}
				const FVector BackRelLoc(0.0f, static_cast<float>(6.0 / SpineScale), 0.0f);
				const FRotator UprightRot = FRanCharacterAppearance::GetBipedSpineUprightRotation();
				const bool bIsLegacyPhoenix = WingPath.Contains(TEXT("SM_RanWings_Phoenix"));
				const float WingScale = (bIsLegacyPhoenix ? 0.36f : FRanCharacterAppearance::GetCustomStaticEquipmentScale(State.bIsFemale)) * State.ScaleRange;
				if (bHasWingAttBone)
				{
					ApplyRemoteAttBoneTransform(SkelMesh, Wings, SpineSocket, BackRelLoc, UprightRot, WingScale, WingAttDef);
				}
				else
				{
					Wings->AttachToComponent(SkelMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, SpineSocket);
					Wings->SetUsingAbsoluteScale(true);
					Wings->SetRelativeLocation(BackRelLoc);
					Wings->SetRelativeRotation(UprightRot);
					Wings->SetWorldScale3D(FVector(WingScale));
				}
				Wings->EmptyOverrideMaterials();
				Wings->SetStaticMesh(WingMesh);
				if (bIsLegacyPhoenix)
				{
					if (UMaterialInterface* GoldMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_Aura_Plus9_Gold.M_Aura_Plus9_Gold")))
					{
						for (int32 m = 0; m < FMath::Max(1, Wings->GetNumMaterials()); ++m)
						{
							Wings->SetMaterial(m, GoldMat);
						}
					}
				}
				Wings->SetVisibility(true, true);
				bShowWings = true;
			}
		}
	}
	if (!bShowSkelWings)
	{
		if (USkeletalMeshComponent* WSkel = State.WingsSkelComp.Get()) WSkel->SetVisibility(false, true);
	}
	if (!bShowWings)
	{
		if (UStaticMeshComponent* Wings = State.WingsComp.Get())
		{
			Wings->SetVisibility(false, true);
		}
	}

	// 6. Vehicle & Overhead Private Market Signplate
	{
		int32 VehM = -1, VehS = -1, VehGrade = 0;
		if (State.Info.GetVisualPutOnItem(13, VehM, VehS, VehGrade) && Net)
		{
			const FString VehAsset = Net->GetItemCpsAsset(VehM, VehS);
			const FString VehCps = Net->GetItemCpsFileName(VehM, VehS);
			State.VehicleLookupToken = !VehAsset.IsEmpty() ? VehAsset : VehCps;
			State.VehicleMeshPath = FRanCharacterAppearance::ResolveVehicleMeshPath(State.VehicleLookupToken, State.VehicleType);
			FRanAttBoneDef VehAttDef;
			if (ResolveRemoteAttBone(Net, State.VehicleLookupToken, VehCps, VehAttDef))
			{
				State.VehicleAttBoneKey = !VehAttDef.Key.IsEmpty() ? VehAttDef.Key : VehCps;
				State.VehicleSkeletonStem = VehAttDef.SkeletonStem;
			}
			else
			{
				State.VehicleAttBoneKey = VehCps;
				State.VehicleSkeletonStem.Reset();
			}
		}
		else
		{
			State.VehicleMeshPath.Reset();
			State.VehicleLookupToken.Reset();
			State.VehicleAttBoneKey.Reset();
			State.VehicleSkeletonStem.Reset();
		}
	}
	UpdateVehicleVisual(Actor, SkelMesh, State, Net);
	UpdateMarketSignVisual(Controller, Actor, State);
}

void FRanRemotePlayerManager::ApplyWeaponAura(AActor* OwnerActor, FRemotePcVisualState& State, int32 Grade, const URanNetBridgeSubsystem* Net)
{
	UStaticMeshComponent* WeaponR = State.WeaponCompR.Get();
	if (!OwnerActor || !WeaponR) return;

	const FRanWeaponAuraSpec AuraSpec = FRanCharacterAppearance::GetWeaponAuraSpec(Grade, Net);
	if (!AuraSpec.bActive || !WeaponR->IsVisible())
	{
		if (UStaticMeshComponent* Shell = State.WeaponAuraShellComp.Get())
		{
			Shell->SetVisibility(false, true);
		}
		if (UPointLightComponent* Light = State.WeaponAuraLightComp.Get())
		{
			Light->SetIntensity(0.0f);
			Light->SetVisibility(false);
		}
		if (UNiagaraComponent* Embers = FindOrCreateRemoteEmbersComp(OwnerActor, WeaponR, false))
		{
			if (Embers->IsActive())
			{
				Embers->Deactivate();
			}
			Embers->SetVisibility(false);
		}
		return;
	}

	const FLinearColor AuraColor = AuraSpec.Color;
	const float LightIntensity = AuraSpec.LightIntensity;
	const float AttenRadius = AuraSpec.AttenRadius;
	const float EmissiveBoost = AuraSpec.EmissiveBoost;
	const TCHAR* AuraMatPath = AuraSpec.MaterialPath;

	UStaticMeshComponent* Shell = State.WeaponAuraShellComp.Get();
	if (!Shell)
	{
		Shell = NewObject<UStaticMeshComponent>(OwnerActor, TEXT("RemotePcWeaponAuraShell"));
		Shell->SetupAttachment(WeaponR);
		Shell->SetRelativeLocation(FVector::ZeroVector);
		Shell->SetRelativeRotation(FRotator::ZeroRotator);
		Shell->SetRelativeScale3D(FVector(1.08f, 1.08f, 1.04f));
		Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Shell->SetCastShadow(false);
		Shell->RegisterComponent();
		State.WeaponAuraShellComp = Shell;
	}
	if (WeaponR->GetStaticMesh())
	{
		Shell->SetStaticMesh(WeaponR->GetStaticMesh());
		if (UMaterialInterface* AuraMat = LoadObject<UMaterialInterface>(nullptr, AuraMatPath))
		{
			for (int32 m = 0; m < FMath::Max(1, Shell->GetNumMaterials()); ++m)
			{
				Shell->SetMaterial(m, AuraMat);
			}
		}
		Shell->SetVisibility(true, true);
	}

	if (UNiagaraComponent* Embers = FindOrCreateRemoteEmbersComp(OwnerActor, WeaponR, true))
	{
		if (!Embers->GetAsset())
		{
			if (UNiagaraSystem* EmberSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/RanEffects/Niagara/NS_Ran_WeaponAuraEmbers.NS_Ran_WeaponAuraEmbers")))
			{
				Embers->SetAsset(EmberSys);
			}
		}
		if (Embers->GetAsset())
		{
			Embers->SetVariableLinearColor(TEXT("User.TintColor"), AuraColor);
			Embers->SetColorParameter(TEXT("TintColor"), AuraColor);
			Embers->SetVariableFloat(TEXT("User.GradeScale"), AuraSpec.EmberGradeScale);
			Embers->SetFloatParameter(TEXT("GradeScale"), AuraSpec.EmberGradeScale);
			Embers->SetVariableFloat(TEXT("User.SpawnRateScale"), AuraSpec.EmberSpawnRateScale);
			Embers->SetFloatParameter(TEXT("SpawnRateScale"), AuraSpec.EmberSpawnRateScale);
			Embers->SetVisibility(true);
			if (!Embers->IsActive())
			{
				Embers->Activate(true);
			}
		}
	}

	UPointLightComponent* Light = State.WeaponAuraLightComp.Get();
	if (!Light)
	{
		Light = NewObject<UPointLightComponent>(OwnerActor, TEXT("RemotePcWeaponAuraLight"));
		Light->SetupAttachment(WeaponR);
		Light->SetRelativeLocation(FVector(0.0f, 0.0f, 45.0f));
		Light->bUseInverseSquaredFalloff = false;
		Light->SetLightFalloffExponent(2.2f);
		Light->SetSourceRadius(16.0f);
		Light->SetCastShadows(false);
		Light->RegisterComponent();
		State.WeaponAuraLightComp = Light;
	}
	Light->SetLightColor(AuraColor);
	Light->SetIntensity(LightIntensity);
	Light->SetAttenuationRadius(AttenRadius);
	Light->SetVisibility(true);

	if (UMaterialInterface* BaseMat = WeaponR->GetMaterial(0))
	{
		UMaterialInstanceDynamic* DynMat = State.WeaponAuraDynMat.Get();
		if (!DynMat)
		{
			DynMat = UMaterialInstanceDynamic::Create(BaseMat, OwnerActor);
			if (DynMat)
			{
				WeaponR->SetMaterial(0, DynMat);
				State.WeaponAuraDynMat = DynMat;
			}
		}
		if (DynMat)
		{
			const float MeshEmissiveScale = (Grade >= 15) ? 0.85f : (Grade >= 11 ? 0.65f : 0.42f);
			const FLinearColor EmissiveVal = AuraColor * MeshEmissiveScale;
			DynMat->SetVectorParameterValue(TEXT("EmissiveColor"), EmissiveVal);
			DynMat->SetVectorParameterValue(TEXT("GlowColor"), EmissiveVal);
			DynMat->SetScalarParameterValue(TEXT("EmissiveStrength"), FMath::Min(EmissiveBoost * 0.45f, 1.15f));
			if (!AuraSpec.EffectCharTexturePath.IsEmpty())
			{
				if (UTexture2D* AuraTex = LoadObject<UTexture2D>(nullptr, *AuraSpec.EffectCharTexturePath))
				{
					DynMat->SetTextureParameterValue(TEXT("EffectTex"), AuraTex);
					DynMat->SetTextureParameterValue(TEXT("AuraTexture"), AuraTex);
				}
			}
		}
	}
}

void FRanRemotePlayerManager::UpdateVehicleVisual(AActor* OwnerActor, USkeletalMeshComponent* SkelMesh, FRemotePcVisualState& State, const URanNetBridgeSubsystem* Net)
{
	if (!OwnerActor || !SkelMesh) return;
	if (!Net && OwnerActor->GetWorld() && OwnerActor->GetWorld()->GetGameInstance())
	{
		Net = OwnerActor->GetWorld()->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>();
	}
	const float MountedBaseZ = (State.VehicleType == 0) ? -36.0f : -20.0f;
	SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, State.bVehicleMounted ? MountedBaseZ : -52.0f));

	TInlineComponentArray<UWidgetComponent*> WidgetComps;
	OwnerActor->GetComponents(WidgetComps);
	for (UWidgetComponent* WC : WidgetComps)
	{
		if (WC && WC->GetFName() == TEXT("PcThaiNameplateWidget"))
		{
			WC->SetRelativeLocation(FVector(0.0f, 0.0f, State.bVehicleMounted ? 78.0f : 68.0f));
			break;
		}
	}

	if (State.bVehicleMounted)
	{
		const bool bIsBike = (State.VehicleType != 0); // 0=Board, 1/2/3/10=Bike
		FRanAttBoneDef AttDef;
		const bool bHasAttBone = ResolveRemoteAttBone(Net, State.VehicleAttBoneKey, State.VehicleLookupToken, AttDef);
		const FString AttVehiclePath = bHasAttBone ? FRanCharacterAppearance::ResolveAttBoneMeshPath(Net, AttDef.Key, nullptr) : FString();
		const FString ResolvedVehiclePath = !State.VehicleMeshPath.IsEmpty()
			? State.VehicleMeshPath
			: FRanCharacterAppearance::ResolveVehicleMeshPath(FString(), State.VehicleType);

		USkeletalMesh* VSkel = !ResolvedVehiclePath.IsEmpty() ? LoadObject<USkeletalMesh>(nullptr, *ResolvedVehiclePath) : nullptr;
		if (!VSkel && !AttVehiclePath.IsEmpty())
		{
			VSkel = LoadObject<USkeletalMesh>(nullptr, *AttVehiclePath);
		}

		const float VehScale = (VSkel ? 0.27f : 0.54f) * State.ScaleRange * ((bHasAttBone && AttDef.Scale > 0.05f && AttDef.Scale <= 10.0f) ? AttDef.Scale : 1.0f);
		if (VSkel)
		{
			State.bUsingSkeletalVehicle = true;
			if (UStaticMeshComponent* StaticVeh = State.VehicleComp.Get())
			{
				StaticVeh->SetVisibility(false, true);
			}
			USkeletalMeshComponent* VehSkelComp = State.VehicleSkelComp.Get();
			if (!VehSkelComp)
			{
				VehSkelComp = NewObject<USkeletalMeshComponent>(OwnerActor, TEXT("RemotePcVehicleSkel"));
				VehSkelComp->SetupAttachment(OwnerActor->GetRootComponent());
				VehSkelComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				VehSkelComp->SetCastShadow(true);
				VehSkelComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				VehSkelComp->RegisterComponent();
				State.VehicleSkelComp = VehSkelComp;
			}
			VehSkelComp->SetSkeletalMesh(VSkel);
			VehSkelComp->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f) + (bHasAttBone ? AttDef.Offset : FVector::ZeroVector));
			VehSkelComp->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f) + (bHasAttBone ? AttDef.Rot : FRotator::ZeroRotator));
			VehSkelComp->SetRelativeScale3D(FVector(VehScale));
			VehSkelComp->SetVisibility(true, true);

			if (State.VehicleSkeletonStem.IsEmpty())
			{
				if (bHasAttBone && !AttDef.SkeletonStem.IsEmpty())
				{
					State.VehicleSkeletonStem = AttDef.SkeletonStem;
				}
				else
				{
					FString Stem = FPaths::GetBaseFilename(VSkel->GetPathName()).ToLower();
					if (Stem.StartsWith(TEXT("skm_vehicle_"))) Stem.RightChopInline(12);
					State.VehicleSkeletonStem = Stem;
				}
			}
			if (UAnimSequence* VehAnim = LoadRemoteVehicleClip(Net, State.VehicleSkeletonStem, false, false))
			{
				if (State.LastVehicleAnim.Get() != VehAnim)
				{
					VehSkelComp->PlayAnimation(VehAnim, true);
					VehSkelComp->SetPlayRate(1.0f);
					State.LastVehicleAnim = VehAnim;
				}
			}
		}
		else
		{
			State.bUsingSkeletalVehicle = false;
			State.LastVehicleAnim.Reset();
			if (USkeletalMeshComponent* VehSkelComp = State.VehicleSkelComp.Get())
			{
				VehSkelComp->SetVisibility(false, true);
			}
			UStaticMeshComponent* Vehicle = State.VehicleComp.Get();
			if (!Vehicle)
			{
				Vehicle = NewObject<UStaticMeshComponent>(OwnerActor, TEXT("RemotePcVehicle"));
				Vehicle->SetupAttachment(OwnerActor->GetRootComponent());
				Vehicle->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f));
				Vehicle->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
				Vehicle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Vehicle->SetCastShadow(true);
				Vehicle->RegisterComponent();
				State.VehicleComp = Vehicle;
			}
			UStaticMesh* VMesh = !ResolvedVehiclePath.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, *ResolvedVehiclePath) : nullptr;
			if (!VMesh && !AttVehiclePath.IsEmpty())
			{
				VMesh = LoadObject<UStaticMesh>(nullptr, *AttVehiclePath);
			}
			if (VMesh)
			{
				Vehicle->EmptyOverrideMaterials();
				Vehicle->SetStaticMesh(VMesh);
				Vehicle->SetRelativeLocation(FVector(0.0f, 0.0f, -52.0f) + (bHasAttBone ? AttDef.Offset : FVector::ZeroVector));
				Vehicle->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f) + (bHasAttBone ? AttDef.Rot : FRotator::ZeroRotator));
				Vehicle->SetRelativeScale3D(FVector(VehScale));
			}
			Vehicle->SetVisibility(true, true);
		}

		UPointLightComponent* Thruster = State.VehicleThrusterLight.Get();
		if (!Thruster)
		{
			Thruster = NewObject<UPointLightComponent>(OwnerActor, TEXT("RemotePcVehicleLight"));
			Thruster->SetupAttachment(OwnerActor->GetRootComponent());
			Thruster->SetRelativeLocation(FVector(0.0f, 0.0f, -40.0f));
			Thruster->SetAttenuationRadius(340.0f);
			Thruster->SetCastShadows(false);
			Thruster->RegisterComponent();
			State.VehicleThrusterLight = Thruster;
		}
		Thruster->SetLightColor(bIsBike ? FLinearColor(0.15f, 0.85f, 1.0f) : FLinearColor(1.0f, 0.72f, 0.18f));
		Thruster->SetIntensity(3000.0f);
		Thruster->SetVisibility(true);
	}
	else
	{
		State.bUsingSkeletalVehicle = false;
		State.LastVehicleAnim.Reset();
		if (UStaticMeshComponent* Vehicle = State.VehicleComp.Get())
		{
			Vehicle->SetVisibility(false, true);
		}
		if (USkeletalMeshComponent* VehSkelComp = State.VehicleSkelComp.Get())
		{
			VehSkelComp->SetVisibility(false, true);
		}
		if (UPointLightComponent* Thruster = State.VehicleThrusterLight.Get())
		{
			Thruster->SetVisibility(false);
		}
	}
}

void FRanRemotePlayerManager::UpdateMarketSignVisual(ARanPlayerController* Controller, AActor* OwnerActor, FRemotePcVisualState& State)
{
	if (!Controller || !OwnerActor) return;

	if (!State.bPrivateMarketOpen)
	{
		if (UWidgetComponent* Sign = State.MarketSignWidget.Get())
		{
			Sign->SetVisibility(false, true);
		}
		return;
	}

	const FString TitleText = FString::Printf(
		TEXT("[SHOP] %s"),
		State.MarketTitle.IsEmpty() ? TEXT("ร้านตั้งแผง") : *State.MarketTitle);

	UWidgetComponent* Sign = State.MarketSignWidget.Get();
	if (!Sign)
	{
		Sign = NewObject<UWidgetComponent>(OwnerActor, TEXT("RemotePcPMarketSign"));
		Sign->SetupAttachment(OwnerActor->GetRootComponent());
		Sign->SetRelativeLocation(FVector(0.0f, 0.0f, 152.0f));
		Sign->SetWidgetSpace(EWidgetSpace::Screen);
		Sign->SetDrawAtDesiredSize(true);
		Sign->SetPivot(FVector2D(0.5f, 1.0f));
		Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		const FSlateBrush* WBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
		TSharedPtr<STextBlock> SignTextBlock;
		Sign->SetSlateWidget(
			SNew(SButton)
			.ButtonStyle(&Controller->RanButtonStyle)
			.ContentPadding(FMargin(0.0f))
			.OnClicked_Lambda([Controller, SellerID = State.Info.GaeaID]() -> FReply
			{
				if (Controller)
				{
					Controller->InspectRemotePMarket(SellerID);
				}
				return FReply::Handled();
			})
			[
				SNew(SBorder)
				.BorderImage(WBrush)
				.BorderBackgroundColor(FLinearColor(0.95f, 0.72f, 0.16f, 0.95f))
				.Padding(FMargin(1.5f))
				[
					SNew(SBorder)
					.BorderImage(WBrush)
					.BorderBackgroundColor(FLinearColor(0.08f, 0.05f, 0.02f, 0.88f))
					.Padding(FMargin(7.0f, 3.0f))
					[
						SAssignNew(SignTextBlock, STextBlock)
						.Font(Controller->GetThaiFont(9))
						.Text(FText::FromString(TitleText))
						.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.90f, 0.35f, 1.0f)))
						.Justification(ETextJustify::Center)
						.ShadowOffset(FVector2D(1.0f, 1.0f))
						.ShadowColorAndOpacity(FLinearColor::Black)
					]
				]
			]
		);
		Sign->RegisterComponent();
		State.MarketSignWidget = Sign;
		State.MarketSignText = SignTextBlock;
	}
	if (State.MarketSignText.IsValid())
	{
		State.MarketSignText->SetText(FText::FromString(TitleText));
	}
	Sign->SetVisibility(true, true);
}

void FRanRemotePlayerManager::RefreshRemotePlayerFromSubsystem(ARanPlayerController* Controller, int32 GaeaID)
{
	if (!Controller) return;
	URanNetBridgeSubsystem* Net = Controller->GetGameInstance()
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;
	if (!Net) return;

	if (const FRanRemotePlayerInfo* Latest = Net->FindRemotePlayer(GaeaID))
	{
		FRemotePcVisualState& State = VisualStates.FindOrAdd(GaeaID);
		State.Info = *Latest;
		ApplyAppearanceAndEquipment(Controller, GaeaID, State);
	}
}

void FRanRemotePlayerManager::HandlePutOnUpdated(ARanPlayerController* Controller, int32 GaeaID, int32 SlotIndex, int32 ReleaseSlot)
{
	(void)SlotIndex;
	(void)ReleaseSlot;
	RefreshRemotePlayerFromSubsystem(Controller, GaeaID);
}

void FRanRemotePlayerManager::HandlePutOnReleased(ARanPlayerController* Controller, int32 GaeaID, int32 SlotIndex)
{
	(void)SlotIndex;
	RefreshRemotePlayerFromSubsystem(Controller, GaeaID);
}

void FRanRemotePlayerManager::HandlePutOnChanged(ARanPlayerController* Controller, int32 GaeaID, bool bUseArmSub)
{
	if (FRemotePcVisualState* State = VisualStates.Find(GaeaID))
	{
		State->Info.bUseArmSub = bUseArmSub;
		ApplyAppearanceAndEquipment(Controller, GaeaID, *State);
	}
	else
	{
		RefreshRemotePlayerFromSubsystem(Controller, GaeaID);
	}
}

void FRanRemotePlayerManager::HandleRemoteAttacked(ARanPlayerController* Controller, int32 AttackerGaeaID, int32 TargetCrowType, int32 TargetID, int32 AniSel)
{
	(void)AniSel;
	if (!Controller) return;
	ARanPlayerController::FSyncedEntity* Attacker = Controller->SpawnedPlayers.Find(AttackerGaeaID);
	if (!Attacker || Attacker->bIsDead) return;

	AActor* AttackerActor = Attacker->Actor.Get();
	USkeletalMeshComponent* Skel = Attacker->SkelMesh.Get();
	if (!AttackerActor || !Skel) return;

	FVector TargetUEPos = FVector::ZeroVector;
	bool bHasTargetPos = false;
	if (TargetCrowType == 0)
	{
		if (TargetID == Controller->CurrentGaeaID && Controller->GetPawn())
		{
			TargetUEPos = Controller->GetPawn()->GetActorLocation();
			bHasTargetPos = true;
		}
		else if (const ARanPlayerController::FSyncedEntity* TarPC = Controller->SpawnedPlayers.Find(TargetID))
		{
			if (AActor* A = TarPC->Actor.Get()) { TargetUEPos = A->GetActorLocation(); bHasTargetPos = true; }
		}
	}
	else if (const ARanPlayerController::FSyncedEntity* TarCrow = Controller->SpawnedCrows.Find(TargetID))
	{
		if (AActor* A = TarCrow->Actor.Get()) { TargetUEPos = A->GetActorLocation(); bHasTargetPos = true; }
	}

	if (bHasTargetPos)
	{
		FVector Dir = TargetUEPos - AttackerActor->GetActorLocation();
		Dir.Z = 0.0;
		if (!Dir.IsNearlyZero(1.0))
		{
			AttackerActor->SetActorRotation(FRotator(0.0f, Dir.Rotation().Yaw, 0.0f));
		}
	}

	static const TCHAR* AttackVariants[3] = { TEXT("Attack"), TEXT("Attack2"), TEXT("Attack3") };
	const TCHAR* ChosenAttackSuffix = AttackVariants[FMath::Abs(AniSel) % 3];
	UAnimSequence* AttackSeq = ResolveRemoteAnim(AttackerGaeaID, ChosenAttackSuffix);
	if (AttackSeq)
	{
		Skel->PlayAnimation(AttackSeq, false);
		Skel->SetPlayRate(1.1f);
		Attacker->ActionAnimTimer = 0.45f;
		Attacker->bIsWalking = false;
	}

	int32 WeaponClassIdx = 1;
	bool bIsFemaleCaster = false;
	if (const FRemotePcVisualState* State = VisualStates.Find(AttackerGaeaID))
	{
		WeaponClassIdx = State->WeaponClassIdx;
		bIsFemaleCaster = State->bIsFemale;
	}
	const FVector CasterLoc = AttackerActor->GetActorLocation();
	const FVector TargetLoc = bHasTargetPos ? TargetUEPos : (CasterLoc + AttackerActor->GetActorForwardVector() * 140.0);
	FRanVfxAudioManager::TriggerClassCombatVfx(Controller, WeaponClassIdx, CasterLoc, TargetLoc);

	if (AttackSeq)
	{
		static const int32 WeaponClassToAniSub[7] = { 15, 1, 6, 10, 19, 20, 4 };
		const int32 AniSub = WeaponClassToAniSub[FMath::Clamp(WeaponClassIdx, 0, 6)];
		const FString SkelStem = bIsFemaleCaster ? TEXT("b_w") : TEXT("b_m");
		FRanVfxAudioManager::ScheduleAnimCfgEvents(
			Controller,
			AttackerActor,
			AttackSeq,
			SkelStem,
			4, // AN_ATTACK
			AniSub,
			CasterLoc,
			1.1f);
	}
}

void FRanRemotePlayerManager::HandleRemoteSkill(ARanPlayerController* Controller, int32 CasterGaeaID, int32 SkillMainID, int32 SkillSubID, const FVector& TargetRanPos)
{
	if (!Controller) return;
	ARanPlayerController::FSyncedEntity* Caster = Controller->SpawnedPlayers.Find(CasterGaeaID);
	if (!Caster || Caster->bIsDead) return;

	AActor* CasterActor = Caster->Actor.Get();
	USkeletalMeshComponent* Skel = Caster->SkelMesh.Get();
	if (!CasterActor || !Skel) return;

	if (!TargetRanPos.IsNearlyZero(0.1))
	{
		FVector Dir = URanNetBridgeSubsystem::RanPosToUnrealPos(TargetRanPos) - CasterActor->GetActorLocation();
		Dir.Z = 0.0;
		if (!Dir.IsNearlyZero(1.0))
		{
			CasterActor->SetActorRotation(FRotator(0.0f, Dir.Rotation().Yaw, 0.0f));
		}
	}

	int32 WeaponClassIdx = 1;
	bool bIsFemaleCaster = false;
	if (const FRemotePcVisualState* State = VisualStates.Find(CasterGaeaID))
	{
		WeaponClassIdx = State->WeaponClassIdx;
		bIsFemaleCaster = State->bIsFemale;
	}
	const FString SkelStem = bIsFemaleCaster ? TEXT("b_w") : TEXT("b_m");
	URanNetBridgeSubsystem* Net = Controller->GetGameInstance()
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;

	UAnimSequence* SkillSeq = nullptr;
	if (Net && SkillMainID >= 0 && SkillSubID >= 0)
	{
		FRanSkillEffectsEntry SkillEff;
		if (Net->GetSkillEffectsEntry(SkillMainID, SkillSubID, SkillEff) && SkillEff.AnimMain >= 0)
		{
			const FString ClipPath = Net->ResolveAnimClipAssetPath(SkelStem, SkillEff.AnimMain, SkillEff.AnimSub);
			if (!ClipPath.IsEmpty())
			{
				SkillSeq = LoadObject<UAnimSequence>(nullptr, *ClipPath);
			}
		}
	}
	if (!SkillSeq)
	{
		static const TCHAR* SkillVariants[3] = { TEXT("Skill"), TEXT("Skill2"), TEXT("Skill3") };
		const uint32 Hash = static_cast<uint32>(FMath::Abs(SkillMainID * 31 + SkillSubID * 17));
		SkillSeq = ResolveRemoteAnim(CasterGaeaID, SkillVariants[Hash % 3u]);
		if (!SkillSeq) SkillSeq = ResolveRemoteAnim(CasterGaeaID, TEXT("Skill"));
		if (!SkillSeq) SkillSeq = ResolveRemoteAnim(CasterGaeaID, TEXT("Attack"));
	}
	if (SkillSeq)
	{
		Skel->PlayAnimation(SkillSeq, false);
		Skel->SetPlayRate(1.05f);
		Caster->ActionAnimTimer = FMath::Clamp(SkillSeq->GetPlayLength(), 0.70f, 1.80f);
		Caster->bIsWalking = false;

		static const int32 WeaponClassToAniSub[7] = { 15, 1, 6, 10, 19, 20, 4 };
		const int32 AniSub = WeaponClassToAniSub[FMath::Clamp(WeaponClassIdx, 0, 6)];
		FRanVfxAudioManager::ScheduleAnimCfgEvents(
			Controller,
			CasterActor,
			SkillSeq,
			SkelStem,
			5, // Skill
			AniSub,
			CasterActor->GetActorLocation(),
			1.05f,
			SkillMainID,
			SkillSubID);
	}
}

void FRanRemotePlayerManager::HandleVehicleChanged(ARanPlayerController* Controller, int32 GaeaID, bool bActive)
{
	if (!Controller) return;
	FRemotePcVisualState* State = VisualStates.Find(GaeaID);
	ARanPlayerController::FSyncedEntity* Entity = Controller->SpawnedPlayers.Find(GaeaID);
	if (!State || !Entity) return;

	const bool bWasMounted = State->bVehicleMounted;
	State->Info.bVehicle = bActive;
	State->bVehicleMounted = bActive;
	if (bActive && !bWasMounted && State->VehicleType < 0)
	{
		// Only default to Bike on false -> true transition if vehicle type was never known
		State->VehicleType = 1;
	}
	URanNetBridgeSubsystem* Net = Controller->GetGameInstance()
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;
	int32 VehM = -1, VehS = -1, VehGrade = 0;
	if (State->Info.GetVisualPutOnItem(13, VehM, VehS, VehGrade) && Net)
	{
		const FString VehAsset = Net->GetItemCpsAsset(VehM, VehS);
		const FString VehCps = Net->GetItemCpsFileName(VehM, VehS);
		State->VehicleLookupToken = !VehAsset.IsEmpty() ? VehAsset : VehCps;
		State->VehicleMeshPath = FRanCharacterAppearance::ResolveVehicleMeshPath(State->VehicleLookupToken, State->VehicleType);
		FRanAttBoneDef VehAttDef;
		if (ResolveRemoteAttBone(Net, State->VehicleLookupToken, VehCps, VehAttDef))
		{
			State->VehicleAttBoneKey = !VehAttDef.Key.IsEmpty() ? VehAttDef.Key : VehCps;
			State->VehicleSkeletonStem = VehAttDef.SkeletonStem;
		}
		else
		{
			State->VehicleAttBoneKey = VehCps;
			State->VehicleSkeletonStem.Reset();
		}
	}
	else
	{
		State->VehicleMeshPath.Reset();
		State->VehicleLookupToken.Reset();
		State->VehicleAttBoneKey.Reset();
		State->VehicleSkeletonStem.Reset();
	}
	UpdateVehicleVisual(Entity->Actor.Get(), Entity->SkelMesh.Get(), *State, Net);
	UpdateRemoteVehicleAnim(Controller, GaeaID, Entity->bIsWalking, false);
	if (UAnimSequence* Seq = ResolveRemoteAnim(GaeaID, Entity->bIsWalking ? TEXT("Walk") : TEXT("Idle")))
	{
		if (USkeletalMeshComponent* Skel = Entity->SkelMesh.Get())
		{
			Skel->PlayAnimation(Seq, true);
		}
	}
}

void FRanRemotePlayerManager::UpdateRemoteVehicleAnim(ARanPlayerController* Controller, int32 GaeaID, bool bMoving, bool bBooster)
{
	FRemotePcVisualState* State = VisualStates.Find(GaeaID);
	if (!State || !State->bVehicleMounted || !State->bUsingSkeletalVehicle)
	{
		return;
	}
	USkeletalMeshComponent* VehSkelComp = State->VehicleSkelComp.Get();
	if (!VehSkelComp || !VehSkelComp->IsVisible())
	{
		return;
	}
	URanNetBridgeSubsystem* Net = nullptr;
	if (Controller && Controller->GetGameInstance())
	{
		Net = Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>();
	}
	else if (AActor* Owner = State->OwnerActor.Get())
	{
		if (Owner->GetWorld() && Owner->GetWorld()->GetGameInstance())
		{
			Net = Owner->GetWorld()->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>();
		}
	}
	if (UAnimSequence* VehAnim = LoadRemoteVehicleClip(Net, State->VehicleSkeletonStem, bMoving, bBooster))
	{
		if (State->LastVehicleAnim.Get() != VehAnim)
		{
			VehSkelComp->PlayAnimation(VehAnim, true);
			State->LastVehicleAnim = VehAnim;
		}
		VehSkelComp->SetPlayRate(bMoving ? (bBooster ? 1.5f : 1.15f) : 1.0f);
	}
}

void FRanRemotePlayerManager::UpdateRemoteEmblem(ARanPlayerController* Controller, FRemotePcVisualState& State)
{
	if (!State.ClubEmblemImage.IsValid() || !State.ClubEmblemBox.IsValid())
	{
		return;
	}
	URanNetBridgeSubsystem* Net = (Controller && Controller->GetGameInstance())
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;
	State.ClubEmblemBrushHold = (State.Info.ClubID > 0)
		? FRanClubEmblemManager::Get().GetOrRequestEmblemBrush(State.Info.ClubID, State.Info.ClubMarkVer, Net)
		: nullptr;
	if (State.ClubEmblemBrushHold.IsValid())
	{
		State.ClubEmblemImage->SetImage(State.ClubEmblemBrushHold.Get());
		State.ClubEmblemBox->SetVisibility(EVisibility::Visible);
	}
	else
	{
		State.ClubEmblemBox->SetVisibility(EVisibility::Collapsed);
	}
}

void FRanRemotePlayerManager::UpdateRemoteRankBadge(ARanPlayerController* Controller, FRemotePcVisualState& State)
{
	URanNetBridgeSubsystem* Net = (Controller && Controller->GetGameInstance())
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;

	int32 RankIdx = 0;
	FString RankName;
	FString BadgePath;
	if (!Net || !Net->GetRankInfoForMMR(State.Info.MMR, RankIdx, RankName, BadgePath))
	{
		static constexpr int32 GRemoteFallbackMinMMR[10] = { 0, 3000, 4800, 6800, 9000, 11400, 13400, 15600, 17800, 20000 };
		static const TCHAR* GRemoteFallbackRankNames[10] = {
			TEXT("Beginner"), TEXT("Trainee"), TEXT("Amatuer"), TEXT("Hustler"), TEXT("Veterean"),
			TEXT("SemiPro"), TEXT("Professional"), TEXT("Master"), TEXT("Legend"), TEXT("Immortal")
		};
		for (int32 i = 9; i >= 0; --i)
		{
			if (State.Info.MMR >= GRemoteFallbackMinMMR[i])
			{
				RankIdx = i;
				break;
			}
		}
		RankName = GRemoteFallbackRankNames[RankIdx];
		BadgePath = FRanCharacterAppearance::ResolveRankBadgePath(RankIdx, false);
	}

	if (State.RankBadgeBox.IsValid() && State.RankBadgeImage.IsValid())
	{
		const bool bShowBadge = (State.Info.bRankMark || State.Info.MMR > 0) && !BadgePath.IsEmpty();
		UTexture2D* RankTex = bShowBadge
			? (Net ? Net->LoadOrGetCachedRankTexture(BadgePath) : LoadObject<UTexture2D>(nullptr, *BadgePath))
			: nullptr;
		if (RankTex)
		{
			State.RankBadgeTextureHold.Reset(RankTex);
			State.RankBadgeBrushHold = MakeShared<FSlateBrush>();
			State.RankBadgeBrushHold->SetResourceObject(RankTex);
			State.RankBadgeBrushHold->ImageSize = FVector2D(16.0f, 16.0f);
			State.RankBadgeBrushHold->DrawAs = ESlateBrushDrawType::Image;
			State.RankBadgeImage->SetImage(State.RankBadgeBrushHold.Get());
			State.RankBadgeBox->SetVisibility(EVisibility::Visible);
		}
		else
		{
			State.RankBadgeTextureHold.Reset();
			State.RankBadgeBrushHold.Reset();
			State.RankBadgeBox->SetVisibility(EVisibility::Collapsed);
		}
	}

	if (State.RankNameText.IsValid())
	{
		if (State.Info.bRankName && !RankName.IsEmpty())
		{
			State.RankNameText->SetText(FText::FromString(RankName + TEXT(" ")));
			State.RankNameText->SetVisibility(EVisibility::Visible);
		}
		else
		{
			State.RankNameText->SetText(FText::GetEmpty());
			State.RankNameText->SetVisibility(EVisibility::Collapsed);
		}
	}
}

void FRanRemotePlayerManager::HandleRemoteClubUpdated(ARanPlayerController* Controller, int32 GaeaID, int32 ClubID, int32 MarkVer, const FString& NickName)
{
	FRemotePcVisualState* State = VisualStates.Find(GaeaID);
	if (!State)
	{
		return;
	}
	State->Info.ClubID = ClubID;
	State->Info.ClubMarkVer = MarkVer;
	if (!NickName.IsEmpty())
	{
		State->Info.ClubName = NickName;
	}
	UpdateRemoteEmblem(Controller, *State);
}

void FRanRemotePlayerManager::HandleTransformSkinChanged(ARanPlayerController* Controller, int32 GaeaID, int32 SkinID)
{
	(void)SkinID;
	if (!Controller) return;
	if (FRemotePcVisualState* State = VisualStates.Find(GaeaID))
	{
		ApplyAppearanceAndEquipment(Controller, GaeaID, *State);
	}
	else
	{
		RefreshRemotePlayerFromSubsystem(Controller, GaeaID);
	}
}

void FRanRemotePlayerManager::RefreshClubEmblems(ARanPlayerController* Controller, int32 TargetClubID)
{
	for (auto& Pair : VisualStates)
	{
		if (TargetClubID <= 0 || Pair.Value.Info.ClubID == TargetClubID)
		{
			UpdateRemoteEmblem(Controller, Pair.Value);
		}
	}
}

void FRanRemotePlayerManager::HandlePMarketStateChanged(ARanPlayerController* Controller, int32 SellerGaeaID, bool bOpen, const FString& StallTitle)
{
	if (!Controller) return;
	FRemotePcVisualState* State = VisualStates.Find(SellerGaeaID);
	ARanPlayerController::FSyncedEntity* Entity = Controller->SpawnedPlayers.Find(SellerGaeaID);
	if (!State || !Entity) return;

	State->Info.bPrivateMarketOpen = bOpen;
	State->bPrivateMarketOpen = bOpen;
	if (bOpen)
	{
		if (!StallTitle.IsEmpty())
		{
			State->Info.MarketTitle = StallTitle;
			State->MarketTitle = StallTitle;
		}
	}
	else
	{
		State->Info.MarketTitle.Reset();
		State->MarketTitle.Reset();
	}
	UpdateMarketSignVisual(Controller, Entity->Actor.Get(), *State);
}

void FRanRemotePlayerManager::RemoveRemotePlayer(int32 GaeaID)
{
	if (const FRemotePcVisualState* State = VisualStates.Find(GaeaID))
	{
		if (AActor* Owner = State->OwnerActor.Get())
		{
			FRanVfxAudioManager::StopLoopingAnimAudioForActor(Owner);
		}
	}
	VisualStates.Remove(GaeaID);
}

void FRanRemotePlayerManager::ClearAll()
{
	for (const auto& Pair : VisualStates)
	{
		if (AActor* Owner = Pair.Value.OwnerActor.Get())
		{
			FRanVfxAudioManager::StopLoopingAnimAudioForActor(Owner);
		}
	}
	VisualStates.Empty();
}

UAnimSequence* FRanRemotePlayerManager::ResolveRemoteAnim(int32 GaeaID, const TCHAR* Suffix) const
{
	const FRemotePcVisualState* State = VisualStates.Find(GaeaID);
	const bool bIsFemale = State ? State->bIsFemale : false;
	const int32 WeaponIdx = State ? State->WeaponClassIdx : 1;

	if (State && State->ActiveTransformSkinID >= 0)
	{
		if (AActor* Owner = State->OwnerActor.Get())
		{
			if (USkeletalMeshComponent* Skel = Owner->FindComponentByClass<USkeletalMeshComponent>())
			{
				if (USkeletalMesh* MeshAsset = Skel->GetSkeletalMeshAsset())
				{
					const TCHAR* Clip = Suffix ? Suffix : TEXT("Idle");
					if (UAnimSequence* Seq = FRanNpcAnimHelper::LoadEntityClip(MeshAsset, Clip))
					{
						return Seq;
					}
					return FRanNpcAnimHelper::LoadEntityClip(MeshAsset, TEXT("Idle"));
				}
			}
		}
	}

	if (State && State->bVehicleMounted)
	{
		const int32 EffType = (State->VehicleType >= 0) ? State->VehicleType : 1;
		const TCHAR* Action = (Suffix && FCString::Stricmp(Suffix, TEXT("Walk")) == 0) ? TEXT("Run") : TEXT("Stay");
		const URanNetBridgeSubsystem* Net = nullptr;
		if (AActor* Owner = State->OwnerActor.Get())
		{
			if (Owner->GetWorld() && Owner->GetWorld()->GetGameInstance())
			{
				Net = Owner->GetWorld()->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>();
			}
		}
		if (UAnimSequence* VehicleSeq = ARanPlayerCharacter::ResolveVehicleAnim(Net, bIsFemale, EffType, Action, State->VehicleLookupToken))
		{
			return VehicleSeq;
		}
	}

	// v4.9.2: Resolve ALL 29 authentic Juver2010 EMANI_SUBTYPE stances from AnimClipRegistry.tsv for remote players too!
	if (State && Suffix)
	{
		const URanNetBridgeSubsystem* Net = nullptr;
		if (AActor* Owner = State->OwnerActor.Get())
		{
			if (Owner->GetWorld() && Owner->GetWorld()->GetGameInstance())
			{
				Net = Owner->GetWorld()->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>();
			}
		}
		if (Net)
		{
			int32 MainT = -1;
			const TCHAR* UnarmedStem = nullptr;
			if (FCString::Stricmp(Suffix, TEXT("Idle")) == 0) { MainT = 0; UnarmedStem = bIsFemale ? TEXT("a_w_00_stay") : TEXT("a_m_00_stay"); }
			else if (FCString::Stricmp(Suffix, TEXT("Walk")) == 0) { MainT = 2; UnarmedStem = bIsFemale ? TEXT("a_w_00_walk") : TEXT("a_m_00_walk"); }
			else if (FCString::Stricmp(Suffix, TEXT("Run")) == 0) { MainT = 3; UnarmedStem = bIsFemale ? TEXT("a_w_00_run") : TEXT("a_m_00_run"); }
			else if (FCString::Stricmp(Suffix, TEXT("Attack")) == 0) { MainT = 4; }
			else if (FCString::Stricmp(Suffix, TEXT("Skill")) == 0) { MainT = 5; }
			if (MainT >= 0)
			{
				int32 EffSub = State->WeaponAniSubType;
				if (EffSub < 0)
				{
					switch (FMath::Clamp(WeaponIdx, 0, 6))
					{
					case 0: EffSub = 15; break;
					case 1: EffSub = 1;  break;
					case 2: EffSub = 6;  break;
					case 3: EffSub = 10; break;
					case 4: EffSub = 19; break;
					case 5: EffSub = 20; break;
					case 6: EffSub = 4;  break;
					default: EffSub = 0; break;
					}
				}
				UAnimSequence* AuthSeq = nullptr;
				if (EffSub == 0 && UnarmedStem)
				{
					const FString DirectPath = FString::Printf(
						TEXT("/Game/RanChars/PlayerV2/Anims/%s/A_%s.A_%s"),
						bIsFemale ? TEXT("Female") : TEXT("Male"), UnarmedStem, UnarmedStem);
					AuthSeq = LoadObject<UAnimSequence>(nullptr, *DirectPath);
				}
				else if (EffSub > 0)
				{
					const FString ClipPath = Net->ResolveAnimClipAssetPath(bIsFemale ? TEXT("b_w") : TEXT("b_m"), MainT, EffSub);
					if (!ClipPath.IsEmpty())
					{
						AuthSeq = LoadObject<UAnimSequence>(nullptr, *ClipPath);
					}
				}
				if (AuthSeq)
				{
					return AuthSeq;
				}
			}
		}
	}

	const TCHAR* MeshStem = bIsFemale ? TEXT("SKM_RanPlayer_Female") : TEXT("SKM_RanPlayer_Master");
	const TCHAR* Pref = FRanCharacterAppearance::GetWeaponGripSpec(WeaponIdx).AnimPrefix;
	auto TryResolveClip = [&](const TCHAR* ClipSuffix) -> UAnimSequence*
	{
		if (!ClipSuffix) return nullptr;
		const FString ClipName = FString::Printf(TEXT("%s%s_%s"), MeshStem, Pref, ClipSuffix);
		const FString FullPath = FString::Printf(TEXT("/Game/RanChars/PlayerV2/%s/%s/SkeletalMeshes/%s.%s"), MeshStem, MeshStem, *ClipName, *ClipName);
		if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *FullPath))
		{
			return Seq;
		}
		if (bIsFemale)
		{
			const FString FallbackMale = FString::Printf(
				TEXT("/Game/RanChars/PlayerV2/SKM_RanPlayer_Master/SKM_RanPlayer_Master/SkeletalMeshes/SKM_RanPlayer_Master%s_%s.SKM_RanPlayer_Master%s_%s"),
				Pref, ClipSuffix, Pref, ClipSuffix);
			return LoadObject<UAnimSequence>(nullptr, *FallbackMale);
		}
		return nullptr;
	};

	if (UAnimSequence* PrimarySeq = TryResolveClip(Suffix))
	{
		return PrimarySeq;
	}
	if (Suffix)
	{
		if (FCString::Stricmp(Suffix, TEXT("Run")) == 0)
		{
			if (UAnimSequence* Seq = TryResolveClip(TEXT("Walk"))) return Seq;
			return TryResolveClip(TEXT("Idle"));
		}
		if (FCString::Stricmp(Suffix, TEXT("Walk")) == 0)
		{
			return TryResolveClip(TEXT("Idle"));
		}
		if (FCString::Stricmp(Suffix, TEXT("Attack2")) == 0 || FCString::Stricmp(Suffix, TEXT("Attack3")) == 0)
		{
			return TryResolveClip(TEXT("Attack"));
		}
		if (FCString::Stricmp(Suffix, TEXT("Skill2")) == 0 || FCString::Stricmp(Suffix, TEXT("Skill3")) == 0)
		{
			if (UAnimSequence* Seq = TryResolveClip(TEXT("Skill"))) return Seq;
			return TryResolveClip(TEXT("Attack"));
		}
	}
	return nullptr;
}

float FRanRemotePlayerManager::GetRemoteMoveSpeed(int32 GaeaID) const
{
	if (const FRemotePcVisualState* State = VisualStates.Find(GaeaID))
	{
		return State->bVehicleMounted ? 860.0f : 520.0f;
	}
	return 520.0f;
}
