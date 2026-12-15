// RanClubEmblemManager.cpp — Step 8 (v3.8.0): Club Emblem Atlas (Club_Tex.dec + DDS) & Live 3742 Mark Cache

#include "RanClubEmblemManager.h"
#include "RanNetBridgeSubsystem.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"

namespace
{
	constexpr int32 ClubTexSerialHeaderBytes = 132;
	constexpr int32 DdsHeaderBytes = 128;
	constexpr uint32 DdsMagic = 0x20534444; // "DDS "
	constexpr int32 AtlasCols = 15;
	constexpr int32 AtlasStrideX = 17;
	constexpr int32 AtlasStrideY = 12;
	constexpr double MarkRequestCooldownSec = 5.0;

	bool ReadUInt32LE(const TArray<uint8>& Bytes, int32& Offset, uint32& OutVal)
	{
		if (Offset + 4 > Bytes.Num())
		{
			return false;
		}
		OutVal = static_cast<uint32>(Bytes[Offset])
			| (static_cast<uint32>(Bytes[Offset + 1]) << 8)
			| (static_cast<uint32>(Bytes[Offset + 2]) << 16)
			| (static_cast<uint32>(Bytes[Offset + 3]) << 24);
		Offset += 4;
		return true;
	}

	bool ReadSerialString(const TArray<uint8>& Bytes, int32& Offset, FString& OutStr)
	{
		uint32 Len = 0;
		if (!ReadUInt32LE(Bytes, Offset, Len))
		{
			return false;
		}
		if (Len > 4096 || Offset + static_cast<int32>(Len) > Bytes.Num())
		{
			return false;
		}
		if (Len == 0)
		{
			OutStr.Empty();
			return true;
		}
		TArray<ANSICHAR> Buf;
		Buf.SetNumUninitialized(static_cast<int32>(Len) + 1);
		FMemory::Memcpy(Buf.GetData(), Bytes.GetData() + Offset, Len);
		Buf[Len] = '\0';
		Offset += static_cast<int32>(Len);
		OutStr = ANSI_TO_TCHAR(Buf.GetData());
		OutStr.TrimStartAndEndInline();
		return true;
	}
}

FRanClubEmblemManager& FRanClubEmblemManager::Get()
{
	static FRanClubEmblemManager Instance;
	return Instance;
}

void FRanClubEmblemManager::EnsureInitialized()
{
	if (bInitialized)
	{
		return;
	}
	bInitialized = true;
	LoadClubTexDec();
}

void FRanClubEmblemManager::ResetPendingRequests()
{
	LastMarkRequestTimeSec.Reset();
}

bool FRanClubEmblemManager::LoadClubTexDec()
{
	TArray<FString> CandidateDirs = {
		FPaths::ProjectContentDir() / TEXT("RanData/club"),
		FPaths::ProjectContentDir() / TEXT("RanData/Club"),
		FPaths::ProjectDir() / TEXT("Content/RanData/club")
	};

	FString FoundDir;
	FString DecPath;
	for (const FString& Dir : CandidateDirs)
	{
		const FString Candidate = Dir / TEXT("Club_Tex.dec");
		if (FPaths::FileExists(Candidate))
		{
			FoundDir = Dir;
			DecPath = Candidate;
			break;
		}
	}

	if (DecPath.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[Step8][ClubEmblem] Club_Tex.dec not found under Content/RanData/club/"));
		return false;
	}

	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *DecPath))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Step8][ClubEmblem] Failed to read %s"), *DecPath);
		return false;
	}

	if (Bytes.Num() < ClubTexSerialHeaderBytes + 8)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Step8][ClubEmblem] Club_Tex.dec truncated (%d bytes)"), Bytes.Num());
		return false;
	}

	int32 Offset = ClubTexSerialHeaderBytes;
	uint32 Ver = 0;
	uint32 NumServers = 0;
	if (!ReadUInt32LE(Bytes, Offset, Ver) || !ReadUInt32LE(Bytes, Offset, NumServers))
	{
		return false;
	}
	AtlasVersion = static_cast<int32>(Ver);
	AtlasServerCount = static_cast<int32>(NumServers);
	AtlasEntryCount = 0;

	if (NumServers > 64)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Step8][ClubEmblem] Unexpected NumServers=%u in Club_Tex.dec"), NumServers);
		return false;
	}

	for (uint32 SrvIdx = 0; SrvIdx < NumServers; ++SrvIdx)
	{
		uint32 ServerId = 0;
		uint32 TexCount = 0;
		if (!ReadUInt32LE(Bytes, Offset, ServerId) || !ReadUInt32LE(Bytes, Offset, TexCount))
		{
			return false;
		}
		if (TexCount > 256)
		{
			return false;
		}

		for (uint32 t = 0; t < TexCount; ++t)
		{
			FString TexName;
			if (!ReadSerialString(Bytes, Offset, TexName))
			{
				return false;
			}
			LoadDdsAtlas(TexName, FoundDir);
		}

		uint32 EntryCount = 0;
		if (!ReadUInt32LE(Bytes, Offset, EntryCount) || EntryCount > 8192)
		{
			return false;
		}

		for (uint32 e = 0; e < EntryCount; ++e)
		{
			uint32 ClubID = 0;
			uint32 MarkVer = 0;
			uint32 SlotIndex = 0;
			FString TexName;
			if (!ReadUInt32LE(Bytes, Offset, ClubID)
				|| !ReadUInt32LE(Bytes, Offset, MarkVer)
				|| !ReadUInt32LE(Bytes, Offset, SlotIndex)
				|| !ReadSerialString(Bytes, Offset, TexName))
			{
				return false;
			}

			++AtlasEntryCount;

			const FString Key = TexName.ToLower();
			if (!LoadedDdsAtlases.Contains(Key))
			{
				LoadDdsAtlas(TexName, FoundDir);
			}

			if (const FAtlasDdsData* Atlas = LoadedDdsAtlases.Find(Key))
			{
				const int32 Col = static_cast<int32>(SlotIndex) % AtlasCols;
				const int32 Row = static_cast<int32>(SlotIndex) / AtlasCols;
				const int32 X0 = Col * AtlasStrideX;
				const int32 Y0 = Row * AtlasStrideY;

				if (X0 + EmblemWidth <= Atlas->Width && Y0 + EmblemHeight <= Atlas->Height)
				{
					TArray<uint8> Patch;
					Patch.SetNumUninitialized(EmblemByteSize);
					for (int32 y = 0; y < EmblemHeight; ++y)
					{
						const int32 SrcOffset = ((Y0 + y) * Atlas->Width + X0) * 4;
						FMemory::Memcpy(Patch.GetData() + y * EmblemWidth * 4, Atlas->PixelsBGRA.GetData() + SrcOffset, EmblemWidth * 4);
					}
					CreateOrUpdateEmblem(static_cast<int32>(ClubID), static_cast<int32>(MarkVer), Patch.GetData(), Patch.Num());
				}
			}
		}

		uint32 CountNum = 0;
		FString CurTex;
		if (!ReadUInt32LE(Bytes, Offset, CountNum) || !ReadSerialString(Bytes, Offset, CurTex))
		{
			return false;
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[Step8][ClubEmblem] Loaded Club_Tex.dec (ver=%d servers=%d entries=%d dds=%d cached=%d)"),
		AtlasVersion, AtlasServerCount, AtlasEntryCount, LoadedDdsAtlases.Num(), EmblemCache.Num());
	return true;
}

bool FRanClubEmblemManager::LoadDdsAtlas(const FString& TexFileName, const FString& BaseDir)
{
	if (TexFileName.IsEmpty())
	{
		return false;
	}
	const FString Key = TexFileName.ToLower();
	if (LoadedDdsAtlases.Contains(Key))
	{
		return true;
	}

	const FString FullPath = BaseDir / TexFileName;
	TArray<uint8> FileBytes;
	if (!FFileHelper::LoadFileToArray(FileBytes, *FullPath))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Step8][ClubEmblem] Failed to load DDS atlas: %s"), *FullPath);
		return false;
	}

	if (FileBytes.Num() < DdsHeaderBytes + 4)
	{
		return false;
	}

	int32 HeaderOff = 0;
	uint32 Magic = 0;
	if (!ReadUInt32LE(FileBytes, HeaderOff, Magic) || Magic != DdsMagic)
	{
		return false;
	}

	// DDS_HEADER: offset 12 = dwHeight, offset 16 = dwWidth
	int32 HeightOff = 12;
	int32 WidthOff = 16;
	uint32 DdsHeight = 0;
	uint32 DdsWidth = 0;
	if (!ReadUInt32LE(FileBytes, HeightOff, DdsHeight) || !ReadUInt32LE(FileBytes, WidthOff, DdsWidth))
	{
		return false;
	}

	if (DdsWidth == 0 || DdsHeight == 0 || DdsWidth > 2048 || DdsHeight > 2048)
	{
		return false;
	}

	const int32 ExpectedPixelBytes = static_cast<int32>(DdsWidth * DdsHeight * 4);
	if (FileBytes.Num() < DdsHeaderBytes + ExpectedPixelBytes)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Step8][ClubEmblem] DDS %s size mismatch (%d < %d)"),
			*TexFileName, FileBytes.Num(), DdsHeaderBytes + ExpectedPixelBytes);
		return false;
	}

	FAtlasDdsData Data;
	Data.Width = static_cast<int32>(DdsWidth);
	Data.Height = static_cast<int32>(DdsHeight);
	Data.PixelsBGRA.SetNumUninitialized(ExpectedPixelBytes);
	FMemory::Memcpy(Data.PixelsBGRA.GetData(), FileBytes.GetData() + DdsHeaderBytes, ExpectedPixelBytes);

	LoadedDdsAtlases.Add(Key, MoveTemp(Data));
	return true;
}

bool FRanClubEmblemManager::CreateOrUpdateEmblem(int32 ClubID, int32 MarkVer, const uint8* BGRA704, int32 ByteLen)
{
	if (ClubID <= 0 || !BGRA704 || ByteLen < EmblemByteSize)
	{
		return false;
	}

	// Normalize alpha if all 176 pixels arrived with A=0 (RGB-only legacy mark payload)
	TArray<uint8> Normalized;
	Normalized.SetNumUninitialized(EmblemByteSize);
	FMemory::Memcpy(Normalized.GetData(), BGRA704, EmblemByteSize);

	bool bAnyAlphaNonZero = false;
	bool bAnyColorNonZero = false;
	for (int32 i = 0; i < EmblemByteSize; i += 4)
	{
		if (Normalized[i + 3] != 0)
		{
			bAnyAlphaNonZero = true;
			break;
		}
		if (Normalized[i] != 0 || Normalized[i + 1] != 0 || Normalized[i + 2] != 0)
		{
			bAnyColorNonZero = true;
		}
	}
	if (!bAnyAlphaNonZero && bAnyColorNonZero)
	{
		for (int32 i = 0; i < EmblemByteSize; i += 4)
		{
			Normalized[i + 3] = 0xFF;
		}
	}

	FCachedEmblem& Entry = EmblemCache.FindOrAdd(ClubID);
	Entry.ClubID = ClubID;
	Entry.MarkVer = MarkVer;

	UTexture2D* Tex = Entry.Texture.Get();
	if (!Tex)
	{
		Tex = UTexture2D::CreateTransient(EmblemWidth, EmblemHeight, PF_B8G8R8A8);
		if (!Tex)
		{
			return false;
		}
		Tex->Filter = TF_Nearest;
		Tex->SRGB = true;
		Tex->AddressX = TA_Clamp;
		Tex->AddressY = TA_Clamp;
		Tex->LODGroup = TEXTUREGROUP_UI;
		Tex->NeverStream = true;
		Entry.Texture = TStrongObjectPtr<UTexture2D>(Tex);
	}

	if (FTexturePlatformData* PlatformData = Tex->GetPlatformData())
	{
		if (PlatformData->Mips.Num() > 0)
		{
			FTexture2DMipMap& Mip = PlatformData->Mips[0];
			if (void* Dest = Mip.BulkData.Lock(LOCK_READ_WRITE))
			{
				FMemory::Memcpy(Dest, Normalized.GetData(), EmblemByteSize);
				Mip.BulkData.Unlock();
				Tex->UpdateResource();
			}
			else
			{
				Mip.BulkData.Unlock();
				return false;
			}
		}
	}

	if (!Entry.Brush.IsValid())
	{
		Entry.Brush = MakeShared<FSlateBrush>();
	}
	Entry.Brush->SetResourceObject(Tex);
	Entry.Brush->ImageSize = FVector2D(EmblemWidth, EmblemHeight);
	Entry.Brush->DrawAs = ESlateBrushDrawType::Image;
	Entry.Brush->Tiling = ESlateBrushTileType::NoTile;

	return true;
}

bool FRanClubEmblemManager::OnClubMarkReceived(int32 ClubID, int32 MarkVer, const TArray<uint8>& BGRA704)
{
	EnsureInitialized();
	LastMarkRequestTimeSec.Remove(ClubID);
	const bool bOk = CreateOrUpdateEmblem(ClubID, MarkVer, BGRA704.GetData(), BGRA704.Num());
	if (bOk)
	{
		UE_LOG(LogTemp, Log, TEXT("[Step8][ClubEmblem] Updated live emblem ClubID=%d MarkVer=%d (%dB)"),
			ClubID, MarkVer, BGRA704.Num());
	}
	return bOk;
}

TSharedPtr<FSlateBrush> FRanClubEmblemManager::GetOrRequestEmblemBrush(
	int32 ClubID,
	int32 ExpectedMarkVer,
	URanNetBridgeSubsystem* Net)
{
	EnsureInitialized();
	if (ClubID <= 0)
	{
		return nullptr;
	}

	const FCachedEmblem* Found = EmblemCache.Find(ClubID);
	const bool bVersionMatches = Found && (ExpectedMarkVer <= 0 || Found->MarkVer == ExpectedMarkVer);
	if (!bVersionMatches && Net)
	{
		const double NowSec = FPlatformTime::Seconds();
		const double* LastReq = LastMarkRequestTimeSec.Find(ClubID);
		if (!LastReq || (NowSec - *LastReq) >= MarkRequestCooldownSec)
		{
			LastMarkRequestTimeSec.Add(ClubID, NowSec);
			Net->SendRequestClubMark(ClubID);
		}
	}

	return Found ? Found->Brush : nullptr;
}

TSharedPtr<FSlateBrush> FRanClubEmblemManager::FindEmblemBrush(int32 ClubID) const
{
	if (ClubID <= 0)
	{
		return nullptr;
	}
	if (const FCachedEmblem* Found = EmblemCache.Find(ClubID))
	{
		return Found->Brush;
	}
	return nullptr;
}

bool FRanClubEmblemManager::HasEmblem(int32 ClubID, int32 ExpectedMarkVer) const
{
	if (const FCachedEmblem* Found = EmblemCache.Find(ClubID))
	{
		return Found->Brush.IsValid() && (ExpectedMarkVer <= 0 || Found->MarkVer == ExpectedMarkVer);
	}
	return false;
}
