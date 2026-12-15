// RanClubEmblemManager.h — Step 8 (v3.8.0): Club Emblem Atlas (Club_Tex.dec + DDS) & Live 3742 Mark Cache

#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "Styling/SlateBrush.h"

class UTexture2D;
class URanNetBridgeSubsystem;

/**
 * Loads Club_Tex.dec + 256x256 BGRA DDS club emblem atlases and caches dynamic 16x11 UTexture2D + FSlateBrush
 * entries rooted via TStrongObjectPtr<UTexture2D> to prevent UE5 GC collection.
 * Also handles live 704-byte club marks received via net 3742 (OnClubMarkReceived) and throttles
 * automatic SendRequestClubMark requests for unknown (ClubID, MarkVer) pairs.
 */
class RANNETBRIDGE_API FRanClubEmblemManager
{
public:
	static constexpr int32 EmblemWidth = 16;
	static constexpr int32 EmblemHeight = 11;
	static constexpr int32 EmblemByteSize = EmblemWidth * EmblemHeight * 4; // 704 bytes BGRA

	static FRanClubEmblemManager& Get();

	/** Ensures Club_Tex.dec and referenced .dds atlases are parsed and loaded once (safe to call repeatedly). */
	void EnsureInitialized();

	/** Resets request throttle state (e.g. on reconnect/map change) while keeping loaded atlas entries. */
	void ResetPendingRequests();

	/** Handles raw 704-byte BGRA mark received from server (NET_MSG_GCTRL_CLUB_MARK_INFO_FB = 3742). */
	bool OnClubMarkReceived(int32 ClubID, int32 MarkVer, const TArray<uint8>& BGRA704);

	/**
	 * Looks up a cached 16x11 brush for ClubID.
	 * If missing or MarkVer > 0 mismatches cached version, optionally triggers Net->SendRequestClubMark(ClubID).
	 */
	TSharedPtr<FSlateBrush> GetOrRequestEmblemBrush(
		int32 ClubID,
		int32 ExpectedMarkVer = 0,
		URanNetBridgeSubsystem* Net = nullptr);

	/** Read-only lookup without triggering a network request. */
	TSharedPtr<FSlateBrush> FindEmblemBrush(int32 ClubID) const;

	/** True if we have a valid cached texture for ClubID (and matching MarkVer if ExpectedMarkVer > 0). */
	bool HasEmblem(int32 ClubID, int32 ExpectedMarkVer = 0) const;

	/** Diagnostics for -RanTestStep8 audit. */
	int32 GetAtlasEntryCount() const { return AtlasEntryCount; }
	int32 GetLoadedDdsCount() const { return LoadedDdsAtlases.Num(); }
	int32 GetCachedBrushCount() const { return EmblemCache.Num(); }
	int32 GetAtlasVersion() const { return AtlasVersion; }
	int32 GetAtlasServerCount() const { return AtlasServerCount; }

private:
	FRanClubEmblemManager() = default;
	~FRanClubEmblemManager() = default;

	FRanClubEmblemManager(const FRanClubEmblemManager&) = delete;
	FRanClubEmblemManager& operator=(const FRanClubEmblemManager&) = delete;

	struct FAtlasDdsData
	{
		int32 Width = 0;
		int32 Height = 0;
		TArray<uint8> PixelsBGRA;
	};

	struct FCachedEmblem
	{
		int32 ClubID = 0;
		int32 MarkVer = 0;
		TStrongObjectPtr<UTexture2D> Texture;
		TSharedPtr<FSlateBrush> Brush;
	};

	bool LoadClubTexDec();
	bool LoadDdsAtlas(const FString& TexFileName, const FString& BaseDir);
	bool CreateOrUpdateEmblem(int32 ClubID, int32 MarkVer, const uint8* BGRA704, int32 ByteLen);

	bool bInitialized = false;
	int32 AtlasVersion = 0;
	int32 AtlasServerCount = 0;
	int32 AtlasEntryCount = 0;

	TMap<FString, FAtlasDdsData> LoadedDdsAtlases;
	TMap<int32, FCachedEmblem> EmblemCache;
	TMap<int32, double> LastMarkRequestTimeSec;
};
