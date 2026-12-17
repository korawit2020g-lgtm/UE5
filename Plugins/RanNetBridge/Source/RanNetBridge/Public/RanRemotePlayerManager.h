#pragma once

#include "CoreMinimal.h"
#include "RanNetBridgeSubsystem.h"
#include "UObject/StrongObjectPtr.h"

class ARanPlayerController;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UWidgetComponent;
class UMaterialInstanceDynamic;
class UAnimSequence;
class UTexture2D;
class STextBlock;
class SBox;
class SImage;
struct FSlateBrush;

/**
 * Step 1 (v3.1.0): Manages remote player (SDROP_CHAR) visual representation,
 * gender/scale sync, ItemCpsMap modular armor/weapons, +7/+9/+11 enhancement auras,
 * vehicle mounting, attack/skill animations, and overhead Private Market signplates.
 */
class RANNETBRIDGE_API FRanRemotePlayerManager
{
public:
	void SpawnOrUpdateRemotePlayer(ARanPlayerController* Controller, const FRanRemotePlayerInfo& PlayerInfo);
	void RefreshRemotePlayerFromSubsystem(ARanPlayerController* Controller, int32 GaeaID);
	void HandlePutOnUpdated(ARanPlayerController* Controller, int32 GaeaID, int32 SlotIndex, int32 ReleaseSlot);
	void HandlePutOnReleased(ARanPlayerController* Controller, int32 GaeaID, int32 SlotIndex);
	void HandlePutOnChanged(ARanPlayerController* Controller, int32 GaeaID, bool bUseArmSub);
	void HandleRemoteAttacked(ARanPlayerController* Controller, int32 AttackerGaeaID, int32 TargetCrowType, int32 TargetID, int32 AniSel);
	void HandleRemoteSkill(ARanPlayerController* Controller, int32 CasterGaeaID, int32 SkillMainID, int32 SkillSubID, const FVector& TargetRanPos);
	void HandleVehicleChanged(ARanPlayerController* Controller, int32 GaeaID, bool bActive);
	void HandlePMarketStateChanged(ARanPlayerController* Controller, int32 SellerGaeaID, bool bOpen, const FString& StallTitle);
	void HandleRemoteClubUpdated(ARanPlayerController* Controller, int32 GaeaID, int32 ClubID, int32 MarkVer, const FString& NickName);
	void HandleTransformSkinChanged(ARanPlayerController* Controller, int32 GaeaID, int32 SkinID);
	void RefreshClubEmblems(ARanPlayerController* Controller, int32 TargetClubID = -1);
	void RemoveRemotePlayer(int32 GaeaID);
	void ClearAll();

	UAnimSequence* ResolveRemoteAnim(int32 GaeaID, const TCHAR* Suffix) const;
	void UpdateRemoteVehicleAnim(ARanPlayerController* Controller, int32 GaeaID, bool bMoving, bool bBooster = false);
	float GetRemoteMoveSpeed(int32 GaeaID) const;
	static bool FindWalkableFloorZ(UWorld* World, double X, double Y, double SearchTopZ, double SearchBotZ, double RefFloorZ, const AActor* IgnoreActor, double& OutFloorZ);
	static FVector SnapPosToGround(ARanPlayerController* Controller, const FVector& RanPos, float HalfHeight = 52.0f);

private:
	struct FRemotePcVisualState
	{
		FRanRemotePlayerInfo Info;
		bool bIsFemale = false;
		int32 WeaponClassIdx = 1;
		int32 WeaponAniSubType = -1;
		float ScaleRange = 1.0f;
		int32 ActiveTransformSkinID = -1;
		bool bVehicleMounted = false;
		bool bUsingSkeletalVehicle = false;
		int32 VehicleType = -1;
		FString VehicleMeshPath;
		FString VehicleLookupToken;
		FString VehicleAttBoneKey;
		FString VehicleSkeletonStem;
		TWeakObjectPtr<UAnimSequence> LastVehicleAnim;
		bool bPrivateMarketOpen = false;
		FString MarketTitle;
		TWeakObjectPtr<AActor> OwnerActor;

		TWeakObjectPtr<USkeletalMeshComponent> FaceComp;
		TWeakObjectPtr<USkeletalMeshComponent> HairComp;
		TWeakObjectPtr<USkeletalMeshComponent> ArmorUpperComp;
		TWeakObjectPtr<USkeletalMeshComponent> ArmorLowerComp;
		TWeakObjectPtr<USkeletalMeshComponent> ArmorHandComp;
		TWeakObjectPtr<USkeletalMeshComponent> ArmorFootComp;
		TWeakObjectPtr<USkeletalMeshComponent> ArmorCostumeComp;
		TWeakObjectPtr<USkeletalMeshComponent> HeadSkelComp;
		TWeakObjectPtr<USkeletalMeshComponent> WeaponSkelCompR;
		TWeakObjectPtr<USkeletalMeshComponent> WeaponSkelCompL;
		TWeakObjectPtr<USkeletalMeshComponent> WingsSkelComp;
		TWeakObjectPtr<UStaticMeshComponent> HeadComp;
		TWeakObjectPtr<UStaticMeshComponent> WeaponCompR;
		TWeakObjectPtr<UStaticMeshComponent> WeaponCompL;
		TWeakObjectPtr<UStaticMeshComponent> WeaponAuraShellComp;
		TWeakObjectPtr<UPointLightComponent> WeaponAuraLightComp;
		TWeakObjectPtr<UStaticMeshComponent> VehicleComp;
		TWeakObjectPtr<USkeletalMeshComponent> VehicleSkelComp;
		TWeakObjectPtr<UPointLightComponent> VehicleThrusterLight;
		TWeakObjectPtr<UStaticMeshComponent> WingsComp;
		TWeakObjectPtr<UWidgetComponent> MarketSignWidget;
		TSharedPtr<STextBlock> MarketSignText;
		TSharedPtr<SBox> RankBadgeBox;
		TSharedPtr<SImage> RankBadgeImage;
		TSharedPtr<STextBlock> RankNameText;
		TSharedPtr<FSlateBrush> RankBadgeBrushHold;
		TStrongObjectPtr<UTexture2D> RankBadgeTextureHold;
		TSharedPtr<SBox> ClubEmblemBox;
		TSharedPtr<SImage> ClubEmblemImage;
		TSharedPtr<FSlateBrush> ClubEmblemBrushHold;
		TWeakObjectPtr<UMaterialInstanceDynamic> WeaponAuraDynMat;
	};

	void ApplyAppearanceAndEquipment(ARanPlayerController* Controller, int32 GaeaID, FRemotePcVisualState& State);
	void ApplyWeaponAura(AActor* OwnerActor, FRemotePcVisualState& State, int32 Grade, const URanNetBridgeSubsystem* Net = nullptr);
	void UpdateVehicleVisual(AActor* OwnerActor, USkeletalMeshComponent* SkelMesh, FRemotePcVisualState& State, const URanNetBridgeSubsystem* Net = nullptr);
	void UpdateMarketSignVisual(ARanPlayerController* Controller, AActor* OwnerActor, FRemotePcVisualState& State);
	void UpdateRemoteEmblem(ARanPlayerController* Controller, FRemotePcVisualState& State);
	void UpdateRemoteRankBadge(ARanPlayerController* Controller, FRemotePcVisualState& State);

	TMap<int32, FRemotePcVisualState> VisualStates;
};
