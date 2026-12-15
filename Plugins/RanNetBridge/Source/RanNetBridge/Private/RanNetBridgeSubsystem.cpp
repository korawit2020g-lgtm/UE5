#include "RanNetBridgeSubsystem.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "IPAddress.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogRanNetBridge, Log, All);

namespace
{
	const char* GRanGarbageTokens[] = { "K9IHANA", "L8IDUL", "M7HSET", "N6GNET", "O5FDASEOT" };
	constexpr int32 GRanGarbageCount = UE_ARRAY_COUNT(GRanGarbageTokens);
	const char* GRanTeaKeyStr = "XAtMVealQjDSGUIuWinhsbrv";
	TMap<uint32, FRanMapRegistryEntry> GRanMapRegistryCache;

	void RanTeaEncryptWords(uint32* v, uint32 n, const uint32* k)
	{
		if (n < 2) return;
		uint32 z = v[n - 1];
		uint32 y = v[0];
		constexpr uint32 delta = 0x9E3779B9u;
		uint32 q = static_cast<uint32>(FMath::FloorToInt(6.0f + 52.0f / static_cast<float>(n)));
		uint32 sum = 0;

		while (q-- > 0)
		{
			sum += delta;
			const uint32 e = (sum >> 2) & 3;
			uint32 p = 0;
			for (p = 0; p < n - 1; ++p)
			{
				y = v[p + 1];
				const uint32 mx = ((z >> 5 ^ y << 2) + (y >> 3 ^ z << 4)) ^ ((sum ^ y) + (k[(p & 3) ^ e] ^ z));
				z = v[p] += mx;
			}
			y = v[0];
			const uint32 mx = ((z >> 5 ^ y << 2) + (y >> 3 ^ z << 4)) ^ ((sum ^ y) + (k[(p & 3) ^ e] ^ z));
			z = v[n - 1] += mx;
		}
	}
}

void URanNetBridgeSubsystem::TeaEncryptField(char* Buffer, int32 MaxLength)
{
	int32 KeyLen = MaxLength;
	while (KeyLen > 0 && Buffer[KeyLen - 1] == 0)
	{
		--KeyLen;
	}

	TArray<uint8> Temp;
	Temp.Reserve(MaxLength + 8);
	if (KeyLen > 0)
	{
		Temp.Append(reinterpret_cast<const uint8*>(Buffer), KeyLen);
	}
	while (Temp.Num() <= 4) Temp.Add(0);
	while ((Temp.Num() & 3) != 0) Temp.Add(0);

	uint8 RealKey[16] = {};
	const int32 StrLen = FCStringAnsi::Strlen(GRanTeaKeyStr);
	for (int32 i = 0; i < 16; ++i)
	{
		RealKey[i] = static_cast<uint8>(GRanTeaKeyStr[i % StrLen]);
	}

	RanTeaEncryptWords(
		reinterpret_cast<uint32*>(Temp.GetData()),
		static_cast<uint32>(Temp.Num() / 4),
		reinterpret_cast<const uint32*>(RealKey));

	const int32 CopyLen = FMath::Min(Temp.Num(), MaxLength);
	FMemory::Memcpy(Buffer, Temp.GetData(), CopyLen);
}

bool URanNetBridgeSubsystem::Lzo1xDecompressSafe(const uint8* In, int32 InLen, TArray<uint8>& Out)
{
	if (!In || InLen <= 0) return false;

	Out.Reset();
	Out.Reserve(FMath::Min(InLen * 4, 65536));

	const uint8* ip = In;
	const uint8* const ip_end = In + InLen;
	uint32 t = 0;
	bool bFirstLiteralRun = false;

	auto CopyLiterals = [&](uint32 Count) -> bool
	{
		if (ip + Count > ip_end || Out.Num() + static_cast<int32>(Count) > 131072) return false;
		Out.Append(ip, Count);
		ip += Count;
		return true;
	};

	auto CopyMatch = [&](int32 BackOffset, uint32 Count) -> bool
	{
		if (BackOffset <= 0 || BackOffset > Out.Num() || Out.Num() + static_cast<int32>(Count) > 131072) return false;
		for (uint32 i = 0; i < Count; ++i)
		{
			const uint8 B = Out[Out.Num() - BackOffset];
			Out.Add(B);
		}
		return true;
	};

	if (*ip > 17)
	{
		t = *ip++ - 17;
		if (!CopyLiterals(t)) return false;
		bFirstLiteralRun = (t >= 4);
	}

	int32 Dist = 0;
	uint32 Len = 0;

	while (ip < ip_end)
	{
		if (bFirstLiteralRun)
		{
			bFirstLiteralRun = false;
			t = *ip++;
			if (t >= 16) goto MatchLoop;
			if (ip >= ip_end) return false;
			Dist = 1 + 0x0800 + (t >> 2) + (*ip++ << 2);
			if (!CopyMatch(Dist, 3)) return false;
			goto MatchDone;
		}

		t = *ip++;
		if (t >= 16) goto MatchLoop;
		if (t == 0)
		{
			while (ip < ip_end && *ip == 0) { t += 255; ip++; }
			if (ip >= ip_end) return false;
			t += 15 + *ip++;
		}
		if (!CopyLiterals(t + 3)) return false;
		bFirstLiteralRun = true;
		continue;

	MatchLoop:
		while (true)
		{
			Dist = 0;
			Len = 0;

			if (t >= 64)
			{
				if (ip >= ip_end) return false;
				Dist = 1 + ((t >> 2) & 7) + (*ip++ << 3);
				Len = (t >> 5) - 1 + 2;
			}
			else if (t >= 32)
			{
				t &= 31;
				if (t == 0)
				{
					while (ip < ip_end && *ip == 0) { t += 255; ip++; }
					if (ip >= ip_end) return false;
					t += 31 + *ip++;
				}
				if (ip + 2 > ip_end) return false;
				Dist = 1 + (ip[0] >> 2) + (ip[1] << 6);
				Len = t + 2;
				t = ip[0];
				ip += 2;
				if (!CopyMatch(Dist, Len)) return false;
				goto MatchDone;
			}
			else if (t >= 16)
			{
				int32 BaseDist = (t & 8) << 11;
				t &= 7;
				if (t == 0)
				{
					while (ip < ip_end && *ip == 0) { t += 255; ip++; }
					if (ip >= ip_end) return false;
					t += 7 + *ip++;
				}
				if (ip + 2 > ip_end) return false;
				Dist = BaseDist + (ip[0] >> 2) + (ip[1] << 6);
				uint32 NextT = ip[0];
				ip += 2;
				if (Dist == 0) return true;
				Dist += 0x4000;
				Len = t + 2;
				t = NextT;
				if (!CopyMatch(Dist, Len)) return false;
				goto MatchDone;
			}
			else
			{
				if (ip >= ip_end) return false;
				Dist = 1 + (t >> 2) + (*ip++ << 2);
				Len = 2;
			}

			if (!CopyMatch(Dist, Len)) return false;

		MatchDone:
			t = t & 3;
			if (t == 0) break;
			if (!CopyLiterals(t)) return false;
			if (ip >= ip_end) return true;
			t = *ip++;
		}
	}

	return true;
}

void URanNetBridgeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	CachedSkillQuick.Init(FRanQuickbarSkillSlot(), 40);
	CachedActionQuick.Init(FRanQuickbarActionSlot(), 6);
	LoadRanStringTables();
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &URanNetBridgeSubsystem::TickSocket), 0.05f);
}

void URanNetBridgeSubsystem::LoadTsvTable(const FString& FilePath, TMap<uint32, FString>& OutMap)
{
	OutMap.Reset();
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *FilePath))
	{
		return;
	}
	OutMap.Reserve(Lines.Num());
	for (const FString& Line : Lines)
	{
		FString KeyPart, NamePart;
		if (Line.Split(TEXT("\t"), &KeyPart, &NamePart))
		{
			FString MainStr, SubStr;
			if (KeyPart.Split(TEXT(","), &MainStr, &SubStr))
			{
				const int32 MainID = FCString::Atoi(*MainStr);
				const int32 SubID = FCString::Atoi(*SubStr);
				OutMap.Add(MakeNativeKey(MainID, SubID), NamePart.TrimStartAndEnd());
			}
		}
	}
}

void URanNetBridgeSubsystem::LoadRanStringTables()
{
	const FString DataDir = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("RanData"));
	LoadTsvTable(FPaths::Combine(DataDir, TEXT("CrowNames.tsv")), CrowNameMap);
	// Load 1:1 Crow (MainID,SubID) -> Real CHF 3D Asset Name & RiggedAssetPath (CrowChfMap.tsv)
	CrowChfAssetMap.Reset();
	CrowRigAssetMap.Reset();
	{
		TArray<FString> ChfLines;
		if (FFileHelper::LoadFileToStringArray(ChfLines, *FPaths::Combine(DataDir, TEXT("CrowChfMap.tsv"))))
		{
			for (const FString& L : ChfLines)
			{
				TArray<FString> Cols;
				L.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 3) continue;
				FString MainS, SubS;
				if (Cols[0].Split(TEXT(","), &MainS, &SubS) && MainS.IsNumeric() && SubS.IsNumeric())
				{
					const uint32 Key = MakeNativeKey(FCString::Atoi(*MainS), FCString::Atoi(*SubS));
					const FString ChfAsset = Cols[2].TrimStartAndEnd();
					if (!ChfAsset.IsEmpty())
					{
						CrowChfAssetMap.Add(Key, ChfAsset);
					}
					if (Cols.Num() >= 4)
					{
						const FString RigAsset = Cols[3].TrimStartAndEnd();
						if (!RigAsset.IsEmpty())
						{
							CrowRigAssetMap.Add(Key, RigAsset);
						}
					}
				}
			}
		}
	}
	// Load 1:1 Item (MainID,SubID) -> Modular CPS filename & 3D Asset Name (ItemCpsMap.tsv)
	ItemCpsAssetMap.Reset();
	ItemCpsFileMap.Reset();
	{
		TArray<FString> ItemCpsLines;
		if (FFileHelper::LoadFileToStringArray(ItemCpsLines, *FPaths::Combine(DataDir, TEXT("ItemCpsMap.tsv"))))
		{
			for (const FString& L : ItemCpsLines)
			{
				TArray<FString> Cols;
				L.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 2) continue;
				FString MainS, SubS;
				if (Cols[0].Split(TEXT(","), &MainS, &SubS) && MainS.IsNumeric() && SubS.IsNumeric())
				{
					const uint32 Key = MakeNativeKey(FCString::Atoi(*MainS), FCString::Atoi(*SubS));
					const FString CpsFile = Cols[1].TrimStartAndEnd();
					if (!CpsFile.IsEmpty())
					{
						ItemCpsFileMap.Add(Key, CpsFile);
					}
					if (Cols.Num() >= 3)
					{
						const FString AssetName = Cols[2].TrimStartAndEnd();
						if (!AssetName.IsEmpty())
						{
							ItemCpsAssetMap.Add(Key, AssetName);
						}
					}
				}
			}
		}
	}
	LoadTsvTable(FPaths::Combine(DataDir, TEXT("ItemNames.tsv")), ItemNameMap);
	LoadTsvTable(FPaths::Combine(DataDir, TEXT("SkillNames.tsv")), SkillNameMap);
	LoadTsvTable(FPaths::Combine(DataDir, TEXT("SkillHashes.tsv")), SkillHashMap);

	auto LoadIconTable = [](const FString& FilePath, TMap<uint32, FRanIconAtlasRef>& OutMap)
	{
		OutMap.Reset();
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *FilePath)) return;
		OutMap.Reserve(Lines.Num());
		for (const FString& Line : Lines)
		{
			TArray<FString> Cols;
			Line.ParseIntoArray(Cols, TEXT("\t"), false);
			if (Cols.Num() < 4) continue;
			FString MainStr, SubStr;
			if (!Cols[0].Split(TEXT(","), &MainStr, &SubStr)) continue;
			FRanIconAtlasRef Ref;
			Ref.FileStem = FPaths::GetBaseFilename(Cols[1]).ToLower();
			Ref.IconX = FCString::Atoi(*Cols[2]);
			Ref.IconY = FCString::Atoi(*Cols[3]);
			Ref.ItemType = (Cols.Num() >= 5) ? FCString::Atoi(*Cols[4]) : 0;
			OutMap.Add(MakeNativeKey(FCString::Atoi(*MainStr), FCString::Atoi(*SubStr)), Ref);
		}
	};
	LoadIconTable(FPaths::Combine(DataDir, TEXT("SkillIcons.tsv")), SkillIconMap);
	LoadIconTable(FPaths::Combine(DataDir, TEXT("ItemIcons.tsv")), ItemIconMap);

	// Load MapRegistry.tsv (MainID\tSubID\tWldStem\tDisplayName\tBgmName)
	MapRegistry.Reset();
	GRanMapRegistryCache.Reset();
	{
		TArray<FString> MapLines;
		const FString MapRegPath = FPaths::Combine(DataDir, TEXT("MapRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(MapLines, *MapRegPath))
		{
			MapRegistry.Reserve(MapLines.Num());
			for (const FString& RawLine : MapLines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 4) continue;
				const FString MainTrim = Cols[0].TrimStartAndEnd();
				if (!MainTrim.IsNumeric()) continue; // Skip header row ("MainID")
				FRanMapRegistryEntry Entry;
				Entry.MainID = FCString::Atoi(*MainTrim);
				Entry.SubID = FCString::Atoi(*Cols[1].TrimStartAndEnd());
				Entry.WldStem = Cols[2].TrimStartAndEnd();
				Entry.DisplayName = Cols[3].TrimStartAndEnd();
				Entry.BgmName = (Cols.Num() >= 5) ? Cols[4].TrimStartAndEnd() : FString();
				const uint32 Key = MakeNativeKey(Entry.MainID, Entry.SubID);
				MapRegistry.Add(Key, Entry);
				GRanMapRegistryCache.Add(Key, Entry);
			}
		}
	}

	// Load MapLightsRegistry.tsv (WldStem\tIsIndoor\tSource\tUEX\tUEY\tUEZ\tRangeUE\tR\tG\tB)
	MapIndoorFlags.Reset();
	MapLightFixtures.Reset();
	{
		TArray<FString> LightLines;
		const FString LightsPath = FPaths::Combine(DataDir, TEXT("MapLightsRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(LightLines, *LightsPath))
		{
			for (const FString& RawLine : LightLines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 2) continue;
				const FString StemLower = Cols[0].TrimStartAndEnd().ToLower();
				if (StemLower.IsEmpty() || StemLower.Equals(TEXT("wldstem"))) continue;

				const FString IndoorStr = Cols[1].TrimStartAndEnd();
				const bool bIndoor = IndoorStr.Equals(TEXT("1"))
					|| IndoorStr.Equals(TEXT("true"), ESearchCase::IgnoreCase)
					|| IndoorStr.Equals(TEXT("indoor"), ESearchCase::IgnoreCase);
				MapIndoorFlags.Add(StemLower, bIndoor);

				if (Cols.Num() >= 10)
				{
					const FString SourceStr = Cols[2].TrimStartAndEnd();
					if (!SourceStr.IsEmpty() && !SourceStr.Equals(TEXT("None"), ESearchCase::IgnoreCase))
					{
						FRanMapLightFixtureEntry Fix;
						Fix.WldStem = StemLower;
						Fix.bIsIndoor = bIndoor;
						Fix.Source = SourceStr;
						Fix.UEX = FCString::Atof(*Cols[3].TrimStartAndEnd());
						Fix.UEY = FCString::Atof(*Cols[4].TrimStartAndEnd());
						Fix.UEZ = FCString::Atof(*Cols[5].TrimStartAndEnd());
						Fix.RangeUE = FCString::Atof(*Cols[6].TrimStartAndEnd());
						Fix.R = FCString::Atof(*Cols[7].TrimStartAndEnd());
						Fix.G = FCString::Atof(*Cols[8].TrimStartAndEnd());
						Fix.B = FCString::Atof(*Cols[9].TrimStartAndEnd());
						MapLightFixtures.FindOrAdd(StemLower).Add(Fix);
					}
				}
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] MapLightsRegistry.tsv not found at '%s'"), *LightsPath);
		}
	}

	// Load GateRegistry.tsv (MapMain\tMapSub\tGateID\tRanX\tRanY\tRanZ\tDestMain\tDestSub\tLabel)
	GateRegistry.Reset();
	{
		TArray<FString> GateLines;
		const FString GatePath = FPaths::Combine(DataDir, TEXT("GateRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(GateLines, *GatePath))
		{
			for (const FString& RawLine : GateLines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 8) continue;
				const FString MainStr = Cols[0].TrimStartAndEnd();
				if (!MainStr.IsNumeric()) continue;
				FRanGateRegistryEntry G;
				G.MapMain = FCString::Atoi(*MainStr);
				G.MapSub = FCString::Atoi(*Cols[1].TrimStartAndEnd());
				G.GateID = FCString::Atoi(*Cols[2].TrimStartAndEnd());
				G.RanPos = FVector(
					FCString::Atof(*Cols[3].TrimStartAndEnd()),
					FCString::Atof(*Cols[4].TrimStartAndEnd()),
					FCString::Atof(*Cols[5].TrimStartAndEnd()));
				G.DestMain = FCString::Atoi(*Cols[6].TrimStartAndEnd());
				G.DestSub = FCString::Atoi(*Cols[7].TrimStartAndEnd());
				G.Label = (Cols.Num() >= 9) ? Cols[8].TrimStartAndEnd() : FString();
				GateRegistry.FindOrAdd(MakeNativeKey(G.MapMain, G.MapSub)).Add(G);
			}
		}
	}

	// Load AudioRegistry.tsv (LogicalKey\tCategory\tAssetPath\tSourceFile)
	AudioRegistryMap.Reset();
	{
		TArray<FString> AudioLines;
		const FString AudioRegPath = FPaths::Combine(DataDir, TEXT("AudioRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(AudioLines, *AudioRegPath))
		{
			for (const FString& RawLine : AudioLines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 3) continue;
				const FString KeyRaw = Cols[0].TrimStartAndEnd();
				if (KeyRaw.IsEmpty() || KeyRaw.Equals(TEXT("LogicalKey"), ESearchCase::IgnoreCase)) continue;
				FString AssetPath = Cols[2].TrimStartAndEnd();
				if (!AssetPath.IsEmpty())
				{
					// Normalize object path (/Game/Audio/SFX/Name -> /Game/Audio/SFX/Name.Name) if needed
					if (!AssetPath.Contains(TEXT(".")))
					{
						const FString BaseName = FPackageName::GetShortName(AssetPath);
						AssetPath = FString::Printf(TEXT("%s.%s"), *AssetPath, *BaseName);
					}
					AudioRegistryMap.Add(KeyRaw.ToLower(), AssetPath);
				}
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] AudioRegistry.tsv not found at '%s'"), *AudioRegPath);
		}
	}

	UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] Loaded RAN Tables from '%s': Crows=%d Items=%d Skills=%d SkillHashes=%d SkillIcons=%d ItemIcons=%d Maps=%d LightStems=%d Gates=%d Audio=%d"),
		*DataDir, CrowNameMap.Num(), ItemNameMap.Num(), SkillNameMap.Num(), SkillHashMap.Num(), SkillIconMap.Num(), ItemIconMap.Num(), MapRegistry.Num(), MapIndoorFlags.Num(), GateRegistry.Num(), AudioRegistryMap.Num());
}

bool URanNetBridgeSubsystem::HasMapLightEntry(const FString& WldStem) const
{
	const FString Key = WldStem.TrimStartAndEnd().ToLower();
	return !Key.IsEmpty() && MapIndoorFlags.Contains(Key);
}

bool URanNetBridgeSubsystem::IsMapIndoor(const FString& WldStem, bool& bOutKnownIndoor) const
{
	const FString Key = WldStem.TrimStartAndEnd().ToLower();
	if (const bool* Found = MapIndoorFlags.Find(Key))
	{
		bOutKnownIndoor = *Found;
		return true;
	}
	bOutKnownIndoor = false;
	return false;
}

TArray<FRanMapLightFixtureEntry> URanNetBridgeSubsystem::GetMapLightFixtures(const FString& WldStem) const
{
	const FString Key = WldStem.TrimStartAndEnd().ToLower();
	if (const TArray<FRanMapLightFixtureEntry>* Found = MapLightFixtures.Find(Key))
	{
		return *Found;
	}
	return TArray<FRanMapLightFixtureEntry>();
}

TArray<FRanGateRegistryEntry> URanNetBridgeSubsystem::GetMapGates(int32 MapMain, int32 MapSub) const
{
	if (const TArray<FRanGateRegistryEntry>* Found = GateRegistry.Find(MakeNativeKey(MapMain, MapSub)))
	{
		return *Found;
	}
	return TArray<FRanGateRegistryEntry>();
}

FString URanNetBridgeSubsystem::GetMapWldStem(int32 MainID, int32 SubID) const
{
	if (const FRanMapRegistryEntry* Found = MapRegistry.Find(MakeNativeKey(MainID, SubID)))
	{
		return Found->WldStem;
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetMapBgmName(int32 MainID, int32 SubID) const
{
	if (const FRanMapRegistryEntry* Found = MapRegistry.Find(MakeNativeKey(MainID, SubID)))
	{
		return Found->BgmName;
	}
	if (SubID != 0)
	{
		if (const FRanMapRegistryEntry* FoundSub0 = MapRegistry.Find(MakeNativeKey(MainID, 0)))
		{
			return FoundSub0->BgmName;
		}
	}
	for (const auto& Pair : MapRegistry)
	{
		if (Pair.Value.MainID == MainID && !Pair.Value.BgmName.IsEmpty())
		{
			return Pair.Value.BgmName;
		}
	}
	return FString();
}

FString URanNetBridgeSubsystem::ResolveAudioAssetPath(const FString& LogicalKey) const
{
	const FString KeyLower = LogicalKey.TrimStartAndEnd().ToLower();
	if (KeyLower.IsEmpty())
	{
		return FString();
	}
	if (const FString* Found = AudioRegistryMap.Find(KeyLower))
	{
		return *Found;
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetCrowName(int32 MainID, int32 SubID) const
{
	if (const FString* Found = CrowNameMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString::Printf(TEXT("NPC/Mob (%d,%d)"), MainID, SubID);
}

FString URanNetBridgeSubsystem::GetCrowChfAsset(int32 MainID, int32 SubID) const
{
	if (const FString* Found = CrowChfAssetMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetCrowRigAssetPath(int32 MainID, int32 SubID) const
{
	if (const FString* Found = CrowRigAssetMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetItemCpsAsset(int32 MainID, int32 SubID) const
{
	if (const FString* Found = ItemCpsAssetMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetItemCpsFileName(int32 MainID, int32 SubID) const
{
	if (const FString* Found = ItemCpsFileMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetItemName(int32 MainID, int32 SubID) const
{
	if (const FString* Found = ItemNameMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString::Printf(TEXT("Item (%d,%d)"), MainID, SubID);
}

FString URanNetBridgeSubsystem::GetSkillName(int32 MainID, int32 SubID) const
{
	if (const FString* Found = SkillNameMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString::Printf(TEXT("Skill (%d,%d)"), MainID, SubID);
}

FString URanNetBridgeSubsystem::GetSkillHash(int32 MainID, int32 SubID) const
{
	if (const FString* Found = SkillHashMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString();
}

bool URanNetBridgeSubsystem::GetSkillIconInfo(int32 MainID, int32 SubID, FString& OutFileStem, int32& OutIconX, int32& OutIconY) const
{
	if (const FRanIconAtlasRef* Found = SkillIconMap.Find(MakeNativeKey(MainID, SubID)))
	{
		OutFileStem = Found->FileStem;
		OutIconX = Found->IconX;
		OutIconY = Found->IconY;
		return !OutFileStem.IsEmpty();
	}
	return false;
}

bool URanNetBridgeSubsystem::GetItemIconInfo(int32 MainID, int32 SubID, FString& OutFileStem, int32& OutIconX, int32& OutIconY, int32& OutItemType) const
{
	if (const FRanIconAtlasRef* Found = ItemIconMap.Find(MakeNativeKey(MainID, SubID)))
	{
		OutFileStem = Found->FileStem;
		OutIconX = Found->IconX;
		OutIconY = Found->IconY;
		OutItemType = Found->ItemType;
		return !OutFileStem.IsEmpty();
	}
	return false;
}

void URanNetBridgeSubsystem::Deinitialize()
{
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}
	Disconnect();
	Super::Deinitialize();
}

void URanNetBridgeSubsystem::SetStatus(const FString& NewStatus)
{
	LastStatus = NewStatus;
	UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] %s"), *NewStatus);
	OnStatusChanged.Broadcast(NewStatus);
}

bool URanNetBridgeSubsystem::IsConnected() const
{
	return Socket != nullptr && Socket->GetConnectionState() == SCS_Connected;
}

bool URanNetBridgeSubsystem::IsFieldConnected() const
{
	return FieldSocket != nullptr && FieldSocket->GetConnectionState() == SCS_Connected;
}

FVector URanNetBridgeSubsystem::RanPosToUnrealPos(FVector RanPos, FVector MapOrigin, float MapScale)
{
	// Blender w_school_01 import uses (RanX/100, RanZ/100, RanY/100) and FBX axis_forward='-Y' flips Y
	const double Factor = static_cast<double>(MapScale) / 100.0;
	return FVector(
		MapOrigin.X + RanPos.X * Factor,
		MapOrigin.Y - RanPos.Z * Factor,
		MapOrigin.Z + RanPos.Y * Factor
	);
}

FVector URanNetBridgeSubsystem::UnrealPosToRanPos(FVector UnrealPos, FVector MapOrigin, float MapScale)
{
	const double Factor = static_cast<double>(MapScale) / 100.0;
	if (FMath::IsNearlyZero(Factor))
	{
		return FVector::ZeroVector;
	}
	return FVector(
		(UnrealPos.X - MapOrigin.X) / Factor,
		(UnrealPos.Z - MapOrigin.Z) / Factor,
		-(UnrealPos.Y - MapOrigin.Y) / Factor
	);
}

void URanNetBridgeSubsystem::DisconnectField()
{
	if (FieldSocket)
	{
		FieldSocket->Close();
		ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(FieldSocket);
		FieldSocket = nullptr;
	}
	FieldRecvBuffer.Reset();
	FieldGarbageIndex = 0;
	NearbyCrowCount = 0;
	NearbyPlayerCount = 0;
	bLoggedFirstDropPc = false;
	RemotePlayers.Empty();
}

void URanNetBridgeSubsystem::Disconnect()
{
	DisconnectField();
	if (Socket)
	{
		Socket->Close();
		ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(Socket);
		Socket = nullptr;
	}
	RecvBuffer.Reset();
	bRequestedServerList = false;
	bIsAgentConnection = false;
	bLoginSent = false;
	ResetQuickbarState(!HasAnyFlags(RF_BeginDestroyed | RF_FinishDestroyed) && !IsEngineExitRequested());
}

FSocket* URanNetBridgeSubsystem::CreateAndConnectTcp(const FString& Ip, int32 Port, const TCHAR* SocketName)
{
	ISocketSubsystem* SocketSub = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SocketSub)
	{
		SetStatus(TEXT("Error: No SocketSubsystem"));
		return nullptr;
	}

	FIPv4Address ParsedIp;
	if (!FIPv4Address::Parse(Ip, ParsedIp))
	{
		SetStatus(FString::Printf(TEXT("Error: Invalid IP %s"), *Ip));
		return nullptr;
	}

	TSharedRef<FInternetAddr> Addr = SocketSub->CreateInternetAddr();
	Addr->SetIp(ParsedIp.Value);
	Addr->SetPort(Port);

	FSocket* NewSock = SocketSub->CreateSocket(NAME_Stream, SocketName, false);
	if (!NewSock)
	{
		SetStatus(TEXT("Error: Failed to create TCP socket"));
		return nullptr;
	}

	if (!NewSock->Connect(*Addr))
	{
		NewSock->Close();
		SocketSub->DestroySocket(NewSock);
		SetStatus(FString::Printf(TEXT("Error: Failed to connect to %s:%d"), *Ip, Port));
		return nullptr;
	}

	NewSock->SetNonBlocking(true);
	return NewSock;
}

bool URanNetBridgeSubsystem::ConnectRawTcp(const FString& Ip, int32 Port)
{
	Disconnect();
	GarbageIndex = 0;
	Socket = CreateAndConnectTcp(Ip, Port, TEXT("RanMainSocket"));
	return Socket != nullptr;
}

bool URanNetBridgeSubsystem::ConnectLoginServer(const FString& Ip, int32 Port, int32 PatchVer, int32 GameVer)
{
	ServerList.Reset();
	CharacterIds.Reset();
	EncryptKey.Empty();

	if (!ConnectRawTcp(Ip, Port)) return false;

	bIsAgentConnection = false;
	SetStatus(FString::Printf(TEXT("Connected to LoginServer %s:%d (Ver %d/%d)"), *Ip, Port, PatchVer, GameVer));

	uint8 Body[12];
	FMemory::Memcpy(Body + 0, &PatchVer, 4);
	FMemory::Memcpy(Body + 4, &GameVer, 4);
	uint32 Key = 0x0BADF00Du;
	FMemory::Memcpy(Body + 8, &Key, 4);

	return SendRawPacket(Socket, RAN_MSG_VERSION_INFO, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::ConnectAgentAndLogin(const FString& AgentIp, int32 AgentPort, const FString& UserId, const FString& Password, int32 Channel)
{
	PendingUserId = UserId;
	PendingPassword = Password;
	PendingRandomPass.Empty();
	PendingChannel = Channel;

	if (!ConnectRawTcp(AgentIp, AgentPort)) return false;

	bIsAgentConnection = true;
	bLoginSent = false;
	SetStatus(FString::Printf(TEXT("Connected to AgentServer %s:%d — requesting RandomKey..."), *AgentIp, AgentPort));

	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_REQ_RAND_KEY, nullptr, 0);
}

bool URanNetBridgeSubsystem::RequestServerList()
{
	if (!IsConnected()) return false;
	ServerList.Reset();
	bRequestedServerList = true;
	return SendRawPacket(Socket, RAN_MSG_REQ_GAME_SVR, nullptr, 0);
}

bool URanNetBridgeSubsystem::RequestCharacterList()
{
	if (!IsConnected()) return false;
	CharacterIds.Reset();
	SetStatus(TEXT("Requesting character list from AgentServer..."));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_REQ_CHA_BAINFO, nullptr, 0);
}

bool URanNetBridgeSubsystem::JoinGameWithCharacter(int32 CharacterId)
{
	if (!IsConnected()) return false;
	ResetQuickbarState(true);
	SetStatus(FString::Printf(TEXT("Sending GameJoin for Character ID %d..."), CharacterId));
	uint8 Body[4];
	FMemory::Memcpy(Body, &CharacterId, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_LOBBY_GAME_JOIN, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendCreateCharacter(int32 ClassIdx, int32 SchoolIdx, int32 SexIdx, int32 HairIdx, int32 FaceIdx, const FString& CharName, int32 InHairColor)
{
	if (!IsConnected() || CharName.TrimStartAndEnd().IsEmpty()) return false;

	// Exact MSVC x64 layout of NET_NEW_CHA body (56 bytes):
	// [0..3] int nIndex, [4..5] WORD wSchool, [6..7] WORD wFace, [8..9] WORD wHair,
	// [10..11] WORD wHairColor, [12..13] WORD wSex, [14..15] pad, [16..19] float fScaleRange, [20..53] char szChaName[34]
	uint8 Body[56] = {};
	const int32 Idx = FMath::Clamp(ClassIdx, 0, 15);
	const uint16 School = static_cast<uint16>(FMath::Clamp(SchoolIdx, 0, 2));
	const uint16 Face = static_cast<uint16>(FMath::Clamp(FaceIdx, 0, 31));
	const uint16 Hair = static_cast<uint16>(FMath::Clamp(HairIdx, 0, 31));
	const uint16 HairColor = static_cast<uint16>(FMath::Clamp(InHairColor, 0, 65535));
	const uint16 Sex = static_cast<uint16>(FMath::Clamp(SexIdx, 0, 1));
	const float ScaleRange = 1.0f;

	FMemory::Memcpy(Body + 0, &Idx, 4);
	FMemory::Memcpy(Body + 4, &School, 2);
	FMemory::Memcpy(Body + 6, &Face, 2);
	FMemory::Memcpy(Body + 8, &Hair, 2);
	FMemory::Memcpy(Body + 10, &HairColor, 2);
	FMemory::Memcpy(Body + 12, &Sex, 2);
	FMemory::Memcpy(Body + 16, &ScaleRange, 4);

	// Encode ASCII / Windows-874 (TIS-620) for Thai/English character names
	const FString Clean = CharName.TrimStartAndEnd();
	int32 OutPos = 0;
	for (int32 i = 0; i < Clean.Len() && OutPos < 32; ++i)
	{
		const TCHAR Ch = Clean[i];
		if (Ch < 0x80) Body[20 + OutPos++] = static_cast<uint8>(Ch);
		else if (Ch >= 0x0E01 && Ch <= 0x0E5B) Body[20 + OutPos++] = static_cast<uint8>((Ch - 0x0E00) + 0xA0);
	}
	Body[20 + OutPos] = 0;

	SetStatus(FString::Printf(TEXT("Sending NET_MSG_CHA_NEW for '%s' (Class=%d School=%d)..."), *Clean, Idx, School));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_CHA_NEW, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendDeleteCharacter(int32 CharacterId, const FString& Pass2)
{
	if (!IsConnected() || CharacterId <= 0) return false;

	// Exact MSVC x64 layout of NET_CHA_DEL body (28 bytes): [0..3] int nChaNum, [4..24] char szPass2[21]
	uint8 Body[28] = {};
	FMemory::Memcpy(Body + 0, &CharacterId, 4);
	FTCHARToUTF8 Utf8(*Pass2);
	const int32 Len = FMath::Min(Utf8.Length(), 20);
	if (Len > 0) FMemory::Memcpy(Body + 4, Utf8.Get(), Len);
	TeaEncryptField(reinterpret_cast<char*>(Body + 4), 21);

	SetStatus(FString::Printf(TEXT("Sending NET_MSG_CHA_DEL for Character ID %d..."), CharacterId));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_CHA_DEL, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendGrindingRequest(int32 InvenPosX, int32 InvenPosY)
{
	if (!IsFieldConnected()) return false;
	uint8 Body[8] = {};
	const uint16 X = static_cast<uint16>(FMath::Max(0, InvenPosX));
	const uint16 Y = static_cast<uint16>(FMath::Max(0, InvenPosY));
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_INVEN_GRINDING, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendActiveVehicle(bool bActive)
{
	if (!IsFieldConnected()) return false;
	uint8 Body[4] = {};
	Body[0] = bActive ? 1 : 0;
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_ACTIVE_VEHICLE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendQuestAction(int32 QuestID, bool bComplete)
{
	if (!IsFieldConnected()) return false;
	uint8 Body[8] = {};
	const uint32 QID = static_cast<uint32>(FMath::Max(0, QuestID));
	FMemory::Memcpy(Body + 0, &QID, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex,
		bComplete ? RAN_MSG_GCTRL_REQ_QUEST_COMPLETE : RAN_MSG_GCTRL_REQ_QUEST_START, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTyrannyRegister(int32 CharID, int32 Level)
{
	if (!IsConnected()) return false;
	uint8 Body[16] = {};
	const uint32 CID = static_cast<uint32>(FMath::Max(0, CharID));
	const uint16 Lv = static_cast<uint16>(FMath::Clamp(Level, 1, 999));
	FMemory::Memcpy(Body + 0, &CID, 4);
	FMemory::Memcpy(Body + 4, &Lv, 2);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_TYRANNY_C2A_REGISTER, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendFieldReady()
{
	if (!IsFieldConnected()) return false;
	SetStatus(TEXT("Sending NET_MSG_GCTRL_REQ_LANDIN + REQ_READY to FieldServer..."));
	const bool bLand = SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_LANDIN, nullptr, 0);
	const bool bReady = SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_READY, nullptr, 0);
	return bLand && bReady;
}

bool URanNetBridgeSubsystem::SendMoveTo(FVector TargetRanPos, int32 ActState)
{
	if (!IsFieldConnected()) return false;

	// SNETPC_GOTO (#pragma pack(1)) body (28 bytes):
	// [0..3] DWORD dwActState, [4..15] float vCurPos[3], [16..27] float vTarPos[3]
	uint8 Body[28] = {};
	const uint32 Act = static_cast<uint32>(ActState);
	const float CurX = static_cast<float>(LastRanWorldPos.X);
	const float CurY = static_cast<float>(LastRanWorldPos.Y);
	const float CurZ = static_cast<float>(LastRanWorldPos.Z);
	const float TarX = static_cast<float>(TargetRanPos.X);
	const float TarY = static_cast<float>(TargetRanPos.Y);
	const float TarZ = static_cast<float>(TargetRanPos.Z);

	FMemory::Memcpy(Body + 0, &Act, 4);
	FMemory::Memcpy(Body + 4, &CurX, 4);
	FMemory::Memcpy(Body + 8, &CurY, 4);
	FMemory::Memcpy(Body + 12, &CurZ, 4);
	FMemory::Memcpy(Body + 16, &TarX, 4);
	FMemory::Memcpy(Body + 20, &TarY, 4);
	FMemory::Memcpy(Body + 24, &TarZ, 4);

	SetStatus(FString::Printf(TEXT("Sending GOTO: (%.1f,%.1f,%.1f) -> (%.1f,%.1f,%.1f)"),
		CurX, CurY, CurZ, TarX, TarY, TarZ));
	LastRanWorldPos = TargetRanPos;
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_GOTO, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendNormalChat(const FString& CharName, const FString& Message)
{
	if (!IsConnected() || Message.IsEmpty()) return false;

	// Exact MSVC x64 layout of NET_CHAT body (excluding 8-byte NET_MSG_GENERIC)
	struct FRanItemLinkRaw
	{
		bool bUSE = false;
		uint16 sNativeMain = 0xFFFF, sNativeSub = 0xFFFF;
		uint16 nidDisguiseMain = 0xFFFF, nidDisguiseSub = 0xFFFF;
		int64 tBORNTIME = 0;
		int64 tDISGUISE = 0;
		int64 lnGenNum = 0;
		uint16 wTurnNum = 1;
		uint8 cGenType = 0, cChnID = 0, cFieldID = 0;
		uint8 cDAMAGE = 0, cDEFENSE = 0, cRESIST_FIRE = 0, cRESIST_ICE = 0, cRESIST_ELEC = 0, cRESIST_POISON = 0, cRESIST_SPIRIT = 0;
		uint8 cOptTYPE1 = 0, cOptTYPE2 = 0, cOptTYPE3 = 0, cOptTYPE4 = 0;
		int16 nOptVALUE1 = 0, nOptVALUE2 = 0, nOptVALUE3 = 0, nOptVALUE4 = 0;
		uint32 dwPetID = 0, dwVehicleID = 0;
		bool bVietnamGainItem = false;
		uint16 wColor1 = 32767, wColor2 = 32767;
		uint16 wReformUseCount = 0, wSetItemID = 0;
		char szName[100] = {};
	};

	struct FRanNetChatBody
	{
		int32 emType = 2; // CHAT_TYPE_NORMAL
		char szName[34] = {};
		char szChatMsg[100] = {};
		FRanItemLinkRaw sItemLink;
	};

	FRanNetChatBody Body;
	{
		FTCHARToUTF8 NameUtf8(*CharName);
		const int32 NLen = FMath::Min(NameUtf8.Length(), 33);
		if (NLen > 0) FMemory::Memcpy(Body.szName, NameUtf8.Get(), NLen);
	}
	{
		FTCHARToUTF8 MsgUtf8(*Message);
		const int32 MLen = FMath::Min(MsgUtf8.Length(), 99);
		if (MLen > 0) FMemory::Memcpy(Body.szChatMsg, MsgUtf8.Get(), MLen);
	}

	SetStatus(FString::Printf(TEXT("Chat Sent: %s"), *Message));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_CHAT, reinterpret_cast<const uint8*>(&Body), sizeof(Body));
}

bool URanNetBridgeSubsystem::SendAttack(int32 TargetCrowType, int32 TargetID)
{
	if (!IsFieldConnected()) return false;

	// #pragma pack(1) SNETPC_ATTACK body (16 bytes): emTarCrow(4), dwTarID(4), dwAniSel(4), dwFlags(4)
	uint8 Body[16] = {};
	const uint32 TarID = static_cast<uint32>(TargetID);
	FMemory::Memcpy(Body + 0, &TargetCrowType, 4);
	FMemory::Memcpy(Body + 4, &TarID, 4);

	SetStatus(FString::Printf(TEXT("Sending ATTACK -> CrowType=%d TargetID=%d"), TargetCrowType, TargetID));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_ATTACK, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPickupField(int32 CrowType, int32 GlobID)
{
	if (!IsFieldConnected()) return false;

	// #pragma pack(1) SNETPC_REQ_FIELD_TO_INVEN body (9 bytes): emCrow(4), dwID(4), bPet(1)
	uint8 Body[9] = {};
	const uint32 TargetGlobID = static_cast<uint32>(GlobID);
	FMemory::Memcpy(Body + 0, &CrowType, 4);
	FMemory::Memcpy(Body + 4, &TargetGlobID, 4);
	Body[8] = 0; // bPet = false

	SetStatus(FString::Printf(TEXT("Sending PICKUP -> CrowType=%d GlobID=%u"), CrowType, TargetGlobID));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_FIELD_TO_INVEN, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendUseSkill(int32 SkillMainID, int32 SkillSubID, int32 TargetCrowType, int32 TargetID, FVector TargetRanPos, const FString& SkillHash)
{
	if (!IsFieldConnected()) return false;

	// #pragma pack(1) SNETPC_REQ_SKILL body (270 bytes):
	// [0..1]=MainID, [2..3]=SubID, [4..7]=dwFlags, [8]=bDefenseSkill,
	// [9..12]=fAttVelo, [13..16]=fAttVeloItem, [17..49]=szHash[33],
	// [50..61]=vTARGET_POS_MAIN, [62..73]=vTARGET_POS_SUB,
	// [74..75]=wTARGET_NUM_MAIN, [76..77]=wTARGET_NUM_SUB,
	// [78..173]=sTARGET_IDS_MAIN[24], [174..269]=sTARGET_IDS_SUB[24]
	uint8 Body[270] = {};
	const uint16 MainID = static_cast<uint16>(SkillMainID);
	const uint16 SubID = static_cast<uint16>(SkillSubID);
	const float AttVelo = 1.0f;
	const float AttVeloItem = 1.0f;
	const float TX = static_cast<float>(TargetRanPos.X);
	const float TY = static_cast<float>(TargetRanPos.Y);
	const float TZ = static_cast<float>(TargetRanPos.Z);

	FMemory::Memcpy(Body + 0, &MainID, 2);
	FMemory::Memcpy(Body + 2, &SubID, 2);
	FMemory::Memcpy(Body + 9, &AttVelo, 4);
	FMemory::Memcpy(Body + 13, &AttVeloItem, 4);

	const FString ResolvedHash = SkillHash.IsEmpty() ? GetSkillHash(SkillMainID, SkillSubID) : SkillHash;
	if (!ResolvedHash.IsEmpty())
	{
		FTCHARToUTF8 HashUtf8(*ResolvedHash);
		const int32 Len = FMath::Min(HashUtf8.Length(), 32);
		if (Len > 0) FMemory::Memcpy(Body + 17, HashUtf8.Get(), Len);
	}

	FMemory::Memcpy(Body + 50, &TX, 4);
	FMemory::Memcpy(Body + 54, &TY, 4);
	FMemory::Memcpy(Body + 58, &TZ, 4);

	if (TargetID > 0 && TargetCrowType >= 0)
	{
		const uint16 NumMain = 1;
		const uint16 CrowW = static_cast<uint16>(TargetCrowType);
		const uint16 IdW = static_cast<uint16>(TargetID);
		FMemory::Memcpy(Body + 74, &NumMain, 2);
		FMemory::Memcpy(Body + 78, &CrowW, 2);
		FMemory::Memcpy(Body + 80, &IdW, 2);
	}

	SetStatus(FString::Printf(TEXT("Casting Skill (%u,%u) -> Target(%d,#%d)"), MainID, SubID, TargetCrowType, TargetID));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_SKILL, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendUsePotion(int32 PosX, int32 PosY)
{
	if (!IsFieldConnected()) return false;

	// #pragma pack(1) SNETPC_REQ_INVENDRUG body (4 bytes): wPosX(2), wPosY(2)
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);

	SetStatus(FString::Printf(TEXT("Using Potion at Inventory (%u,%u)"), X, Y));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_INVENDRUG, Body, sizeof(Body));
}

void URanNetBridgeSubsystem::ResetQuickbarState(bool bBroadcast)
{
	bHasHoldItem = false;
	HoldMainID = -1;
	HoldSubID = -1;
	ActionBindState = ERanActionBindState::Idle;
	PendingActionBindSlot = -1;
	bGotActionFB = false;
	bGotHoldRelease = false;
	bGotInvenReturn = false;
	ActionBindArmTimeSec = 0.0;
	PendingSwap.Reset();

	bQuickbarSyncedFromServer = false;
	CachedSkillQuickActive = 0;
	CachedSkillQuick.Init(FRanQuickbarSkillSlot(), 40);
	CachedActionQuick.Init(FRanQuickbarActionSlot(), 6);
	LastCharJoinPacketSize = 0;
	LastCharJoinNumInven = 0;
	LastCharJoinNumSkill = 0;
	CachedInventory.Reset();

	if (bBroadcast)
	{
		OnQuickbarReset.Broadcast();
	}
}

void URanNetBridgeSubsystem::UpsertCachedInventoryItem(const FRanInvenItemInfo& Item)
{
	if (Item.PosX < 0 || Item.PosY < 0) return;
	CachedInventory.Add(MakeNativeKey(Item.PosX, Item.PosY), Item);
}

void URanNetBridgeSubsystem::RemoveCachedInventoryItem(int32 PosX, int32 PosY)
{
	if (PosX < 0 || PosY < 0) return;
	CachedInventory.Remove(MakeNativeKey(PosX, PosY));
}

bool URanNetBridgeSubsystem::FindCachedInventoryItemByID(int32 MainID, int32 SubID, FRanInvenItemInfo& OutItem) const
{
	if (MainID < 0 || SubID < 0) return false;
	for (const auto& Pair : CachedInventory)
	{
		if (Pair.Value.MainID == MainID && Pair.Value.SubID == SubID && Pair.Value.TurnNum > 0)
		{
			OutItem = Pair.Value;
			return true;
		}
	}
	return false;
}

bool URanNetBridgeSubsystem::FindCachedInventoryItemAtPos(int32 PosX, int32 PosY, FRanInvenItemInfo& OutItem) const
{
	if (PosX < 0 || PosY < 0) return false;
	if (const FRanInvenItemInfo* Found = CachedInventory.Find(MakeNativeKey(PosX, PosY)))
	{
		OutItem = *Found;
		return true;
	}
	return false;
}

int32 URanNetBridgeSubsystem::GetCachedInventoryCountByID(int32 MainID, int32 SubID) const
{
	if (MainID < 0 || SubID < 0) return 0;
	int32 Total = 0;
	for (const auto& Pair : CachedInventory)
	{
		if (Pair.Value.MainID == MainID && Pair.Value.SubID == SubID && Pair.Value.TurnNum > 0)
		{
			Total += Pair.Value.TurnNum;
		}
	}
	return Total;
}

void URanNetBridgeSubsystem::CheckActionBindTimeout()
{
	if (ActionBindState == ERanActionBindState::Idle) return;
	const double Elapsed = FPlatformTime::Seconds() - ActionBindArmTimeSec;
	if (Elapsed < 2.0) return;

	if (ActionBindState == ERanActionBindState::AwaitingActionFBAndRelease && bGotActionFB && bHasHoldItem)
	{
		const FString Msg = TEXT("[QuickBar] กระเป๋าเต็ม — คลิกช่องว่างในกระเป๋าเพื่อวางไอเท็มกลับ");
		UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] ActionBind full-bag recovery (2.0s timeout, Hold=(%d,%d))"), HoldMainID, HoldSubID);
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
	}
	else
	{
		const FString Msg = TEXT("[QuickBar] หมดเวลารอการตอบกลับการผูกช่อง Action Quickbar");
		UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] ActionBind timed out in state=%d (Slot=%d bHasHold=%d)"),
			static_cast<int32>(ActionBindState), PendingActionBindSlot, bHasHoldItem ? 1 : 0);
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
	}

	ActionBindState = ERanActionBindState::Idle;
	PendingActionBindSlot = -1;
	bGotActionFB = false;
	bGotHoldRelease = false;
	bGotInvenReturn = false;
	PendingSwap.Reset();
}

void URanNetBridgeSubsystem::TryCompleteActionBind()
{
	if (ActionBindState != ERanActionBindState::AwaitingActionFBAndRelease) return;
	if (!bGotActionFB || !bGotHoldRelease || !bGotInvenReturn || bHasHoldItem) return;

	ActionBindState = ERanActionBindState::Idle;
	PendingActionBindSlot = -1;
	bGotActionFB = false;
	bGotHoldRelease = false;
	bGotInvenReturn = false;

	if (PendingSwap.bActive)
	{
		const FPendingActionSwap Swap = PendingSwap;
		PendingSwap.Reset();

		if (!Swap.bIsSwap)
		{
			SendActionQuickReset(Swap.SrcSlot);
		}
		else
		{
			FRanInvenItemInfo FreshDstItem;
			if (FindCachedInventoryItemByID(Swap.DstMainID, Swap.DstSubID, FreshDstItem))
			{
				SendActionQuickBindFromInven(Swap.SrcSlot, FreshDstItem.PosX, FreshDstItem.PosY);
			}
			else
			{
				const FString Msg = TEXT("[QuickBar] สลับช่อง Action ไม่สมบูรณ์: ไม่พบไอเท็มปลายทางในกระเป๋า");
				SetStatus(Msg);
				OnQuickbarNotice.Broadcast(Msg);
			}
		}
	}
}

bool URanNetBridgeSubsystem::SendSkillQuickActive(int32 Slot)
{
	if (!IsFieldConnected() || Slot < 0 || Slot >= 40) return false;

	uint8 Body[2] = {};
	const uint16 WSlot = static_cast<uint16>(Slot);
	FMemory::Memcpy(Body, &WSlot, 2);
	CachedSkillQuickActive = Slot;
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_SKILLQ_ACTIVE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendSkillQuickSet(int32 Slot, int32 MainID, int32 SubID)
{
	if (!IsFieldConnected() || Slot < 0 || Slot >= 40 || MainID < 0 || SubID < 0) return false;

	uint8 Body[6] = {};
	const uint16 WSlot = static_cast<uint16>(Slot);
	const uint16 MID = static_cast<uint16>(MainID);
	const uint16 SID = static_cast<uint16>(SubID);
	FMemory::Memcpy(Body + 0, &WSlot, 2);
	FMemory::Memcpy(Body + 2, &MID, 2);
	FMemory::Memcpy(Body + 4, &SID, 2);

	SetStatus(FString::Printf(TEXT("Setting SkillQuick[%d] = (%u,%u)"), Slot, MID, SID));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_SKILLQ_SET, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendSkillQuickReset(int32 Slot)
{
	if (!IsFieldConnected() || Slot < 0 || Slot >= 40) return false;

	uint8 Body[2] = {};
	const uint16 WSlot = static_cast<uint16>(Slot);
	FMemory::Memcpy(Body, &WSlot, 2);

	SetStatus(FString::Printf(TEXT("Resetting SkillQuick[%d]"), Slot));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_SKILLQ_RESET, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendActionQuickBindFromInven(int32 Slot, int32 InvenPosX, int32 InvenPosY)
{
	CheckActionBindTimeout();
	if (!IsFieldConnected() || Slot < 0 || Slot >= 6 || InvenPosX < 0 || InvenPosY < 0) return false;

	if (bHasHoldItem)
	{
		const FString Msg = TEXT("[QuickBar] มีไอเท็มค้างอยู่ในมือ (SLOT_HOLD) — คลิกช่องว่างในกระเป๋าเพื่อวางคืนก่อน");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}

	if (ActionBindState != ERanActionBindState::Idle)
	{
		const FString Msg = TEXT("[QuickBar] กำลังบันทึกช่อง Action Quickbar อยู่ กรุณารอสักครู่");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}

	FRanInvenItemInfo InvItem;
	if (!FindCachedInventoryItemAtPos(InvenPosX, InvenPosY, InvItem) || InvItem.TurnNum <= 0)
	{
		const FString Msg = TEXT("[QuickBar] ไม่พบไอเท็มในช่องกระเป๋าที่เลือก");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}

	FString DummyStem;
	int32 IX = 0, IY = 0, ItemType = -1;
	const bool bHasType = GetItemIconInfo(InvItem.MainID, InvItem.SubID, DummyStem, IX, IY, ItemType);
	const bool bAllowedType = (ItemType == 2 || ItemType == 4 || ItemType == 26 || ItemType == 35 || ItemType == 51);
	if (!bHasType || !bAllowedType)
	{
		const FString Msg = TEXT("[QuickBar] ไอเท็มชนิดนี้ไม่สามารถลากวางในช่อง Q W E A S D ได้");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}

	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(InvenPosX);
	const uint16 Y = static_cast<uint16>(InvenPosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);

	ActionBindState = ERanActionBindState::AwaitingPutOnHold;
	PendingActionBindSlot = Slot;
	bGotActionFB = false;
	bGotHoldRelease = false;
	bGotInvenReturn = false;
	ActionBindArmTimeSec = FPlatformTime::Seconds();

	if (!SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_INVEN_TO_HOLD, Body, sizeof(Body)))
	{
		ActionBindState = ERanActionBindState::Idle;
		PendingActionBindSlot = -1;
		return false;
	}

	SetStatus(FString::Printf(TEXT("Binding ActionQuick[%d] from Inventory (%u,%u) Item=(%d,%d)"),
		Slot, X, Y, InvItem.MainID, InvItem.SubID));
	return true;
}

bool URanNetBridgeSubsystem::SendActionQuickSwap(int32 SrcSlot, int32 DstSlot, int32 SrcInvenPosX, int32 SrcInvenPosY, int32 DstInvenPosX, int32 DstInvenPosY)
{
	CheckActionBindTimeout();
	if (!IsFieldConnected() || SrcSlot < 0 || SrcSlot >= 6 || DstSlot < 0 || DstSlot >= 6 || SrcSlot == DstSlot)
	{
		return false;
	}
	if (bHasHoldItem || ActionBindState != ERanActionBindState::Idle || PendingSwap.bActive)
	{
		const FString Msg = TEXT("[QuickBar] ไม่สามารถสลับช่อง Action ได้ในขณะนี้");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}
	if (!CachedActionQuick.IsValidIndex(SrcSlot) || !CachedActionQuick[SrcSlot].IsValid())
	{
		return false;
	}

	const FRanQuickbarActionSlot& SrcEntry = CachedActionQuick[SrcSlot];
	FRanInvenItemInfo SrcItem;
	bool bFoundSrc = false;
	if (SrcInvenPosX >= 0 && SrcInvenPosY >= 0 && FindCachedInventoryItemAtPos(SrcInvenPosX, SrcInvenPosY, SrcItem))
	{
		if (SrcItem.MainID == SrcEntry.MainID && SrcItem.SubID == SrcEntry.SubID && SrcItem.TurnNum > 0)
		{
			bFoundSrc = true;
		}
	}
	if (!bFoundSrc)
	{
		bFoundSrc = FindCachedInventoryItemByID(SrcEntry.MainID, SrcEntry.SubID, SrcItem);
	}
	if (!bFoundSrc)
	{
		const FString Msg = TEXT("[QuickBar] ย้ายช่องไม่ได้: ไม่มีไอเท็มต้นทางเหลืออยู่ในกระเป๋า");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}

	PendingSwap.Reset();
	PendingSwap.bActive = true;
	PendingSwap.SrcSlot = SrcSlot;
	PendingSwap.DstSlot = DstSlot;
	PendingSwap.SrcMainID = SrcEntry.MainID;
	PendingSwap.SrcSubID = SrcEntry.SubID;

	if (CachedActionQuick.IsValidIndex(DstSlot) && CachedActionQuick[DstSlot].IsValid())
	{
		const FRanQuickbarActionSlot& DstEntry = CachedActionQuick[DstSlot];
		if (DstEntry.MainID == SrcEntry.MainID && DstEntry.SubID == SrcEntry.SubID)
		{
			PendingSwap.Reset();
			return true;
		}

		FRanInvenItemInfo DstItem;
		bool bFoundDst = false;
		if (DstInvenPosX >= 0 && DstInvenPosY >= 0 && FindCachedInventoryItemAtPos(DstInvenPosX, DstInvenPosY, DstItem))
		{
			if (DstItem.MainID == DstEntry.MainID && DstItem.SubID == DstEntry.SubID && DstItem.TurnNum > 0)
			{
				bFoundDst = true;
			}
		}
		if (!bFoundDst)
		{
			bFoundDst = FindCachedInventoryItemByID(DstEntry.MainID, DstEntry.SubID, DstItem);
		}
		if (!bFoundDst)
		{
			PendingSwap.Reset();
			const FString Msg = TEXT("[QuickBar] สลับช่องไม่ได้: ไม่มีไอเท็มปลายทางเหลืออยู่ในกระเป๋า");
			SetStatus(Msg);
			OnQuickbarNotice.Broadcast(Msg);
			return false;
		}

		PendingSwap.bIsSwap = true;
		PendingSwap.DstMainID = DstEntry.MainID;
		PendingSwap.DstSubID = DstEntry.SubID;
	}
	else
	{
		PendingSwap.bIsSwap = false;
	}

	if (!SendActionQuickBindFromInven(DstSlot, SrcItem.PosX, SrcItem.PosY))
	{
		PendingSwap.Reset();
		return false;
	}
	return true;
}

bool URanNetBridgeSubsystem::SendActionQuickReset(int32 Slot)
{
	if (!IsFieldConnected() || Slot < 0 || Slot >= 6) return false;

	uint8 Body[2] = {};
	const uint16 WSlot = static_cast<uint16>(Slot);
	FMemory::Memcpy(Body, &WSlot, 2);

	SetStatus(FString::Printf(TEXT("Resetting ActionQuick[%d]"), Slot));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_ACTIONQ_RESET, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendHoldToInven(int32 PosX, int32 PosY)
{
	if (!IsFieldConnected() || PosX < 0 || PosY < 0) return false;

	// #pragma pack(1) SNETPC_REQ_HOLD_TO_INVEN: 8B header + 8B body (wPosX[2], wPosY[2], bUseVietnamInven[4]) = 16B
	uint8 Body[8] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	const int32 bUseVietnamInven = 0;
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	FMemory::Memcpy(Body + 4, &bUseVietnamInven, 4);

	SetStatus(FString::Printf(TEXT("Placing Hold Item into Inventory (%u,%u)"), X, Y));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_HOLD_TO_INVEN, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendUseRecall(int32 PosX, int32 PosY)
{
	if (!IsFieldConnected() || PosX < 0 || PosY < 0) return false;

	// #pragma pack(1) SNETPC_REQ_INVEN_RECALL: 8B header + 4B body (wPosX[2], wPosY[2]) = 12B
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);

	SetStatus(FString::Printf(TEXT("Using Recall Item at Inventory (%u,%u)"), X, Y));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_RECALL, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendUseTeleport(int32 PosX, int32 PosY)
{
	if (!IsFieldConnected() || PosX < 0 || PosY < 0) return false;

	// #pragma pack(1) SNETPC_REQ_INVEN_TELEPORT: 8B header + 4B body (wPosX[2], wPosY[2]) = 12B
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);

	SetStatus(FString::Printf(TEXT("Using Teleport Card at Inventory (%u,%u)"), X, Y));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_TELEPORT, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendGateOut(int32 GateID, int32 ToIndex)
{
	if (!IsFieldConnected()) return false;

	// #pragma pack(1) SNETREQ_GATEOUT_REQ body (8 bytes): dwGateID(4), dwToIndex(4)
	uint8 Body[8] = {};
	const uint32 Gate = static_cast<uint32>(GateID);
	const uint32 Idx = static_cast<uint32>(ToIndex);
	FMemory::Memcpy(Body + 0, &Gate, 4);
	FMemory::Memcpy(Body + 4, &Idx, 4);

	SetStatus(FString::Printf(TEXT("Requesting Gate Warp -> GateID=%u ToIndex=%u"), Gate, Idx));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_GATEOUT_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendStatUp(int32 StatType)
{
	if (!IsFieldConnected() || StatType < 0 || StatType > 5) return false;

	// SNETPC_REQ_STATSUP body (4 bytes): EMSTATS emStats (int32)
	uint8 Body[4] = {};
	FMemory::Memcpy(Body, &StatType, 4);

	static const TCHAR* StatNames[] = { TEXT("POW"), TEXT("STR"), TEXT("SPI"), TEXT("DEX"), TEXT("INT"), TEXT("STA") };
	SetStatus(FString::Printf(TEXT("Requesting Stat Upgrade -> %s"), StatNames[StatType]));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_STATSUP, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendSkillUp(int32 SkillMainID, int32 SkillSubID)
{
	if (!IsFieldConnected()) return false;

	// SNETPC_REQ_SKILLUP body (4 bytes): SNATIVEID skill_id (uint16 wMainID, uint16 wSubID)
	uint8 Body[4] = {};
	const uint16 MainW = static_cast<uint16>(SkillMainID);
	const uint16 SubW = static_cast<uint16>(SkillSubID);
	FMemory::Memcpy(Body + 0, &MainW, 2);
	FMemory::Memcpy(Body + 2, &SubW, 2);

	SetStatus(FString::Printf(TEXT("Requesting Skill Upgrade -> (%u,%u)"), MainW, SubW));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_SKILLUP, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendEquipInvenToSlot(int32 PosX, int32 PosY, int32 TargetSlot)
{
	if (!IsFieldConnected()) return false;

	// SNETPC_REQ_INVEN_TO_SLOT body (8 bytes): WORD wPosX, WORD wPosY, EMSLOT emToSlot (int32)
	uint8 Body[8] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	FMemory::Memcpy(Body + 4, &TargetSlot, 4);

	SetStatus(FString::Printf(TEXT("Equipping Inventory(%u,%u) -> Slot %d"), X, Y, TargetSlot));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_INVEN_TO_SLOT, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendUnequipSlot(int32 SlotIndex)
{
	if (!IsFieldConnected()) return false;

	// SNETPC_REQ_SLOT_TO_HOLD body (4 bytes): EMSLOT emSlot (int32)
	uint8 Body[4] = {};
	FMemory::Memcpy(Body, &SlotIndex, 4);

	SetStatus(FString::Printf(TEXT("Unequipping Slot %d"), SlotIndex));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_SLOT_TO_HOLD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendBuyFromNpc(int32 NpcMainID, int32 NpcSubID, int32 NpcGlobID, int32 Channel, int32 PosX, int32 PosY, int32 BuyNum)
{
	if (!IsFieldConnected()) return false;

	// SNETPC_REQ_BUY_FROM_NPC body (18 bytes #pragma pack(1)):
	// [0..1]=sNID.wMainID, [2..3]=sNID.wSubID, [4..7]=dwChannel, [8..11]=dwNPCID,
	// [12..13]=wPosX, [14..15]=wPosY, [16..17]=wBuyNum
	uint8 Body[18] = {};
	const uint16 NpcM = static_cast<uint16>(NpcMainID);
	const uint16 NpcS = static_cast<uint16>(NpcSubID);
	const uint32 Ch = static_cast<uint32>(Channel);
	const uint32 NpcId = static_cast<uint32>(NpcGlobID);
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	const uint16 Num = static_cast<uint16>(FMath::Max(1, BuyNum));
	FMemory::Memcpy(Body + 0, &NpcM, 2);
	FMemory::Memcpy(Body + 2, &NpcS, 2);
	FMemory::Memcpy(Body + 4, &Ch, 4);
	FMemory::Memcpy(Body + 8, &NpcId, 4);
	FMemory::Memcpy(Body + 12, &X, 2);
	FMemory::Memcpy(Body + 14, &Y, 2);
	FMemory::Memcpy(Body + 16, &Num, 2);

	SetStatus(FString::Printf(TEXT("Buying from NPC #%u Tab %u Slot(%u,%u) x%u"), NpcId, Ch, X, Y, Num));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_BUY_FROM_NPC, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendSellToNpc(int32 NpcMainID, int32 NpcSubID, int32 NpcGlobID)
{
	if (!IsFieldConnected()) return false;

	// SNETPC_REQ_SALE_TO_NPC body (8 bytes): SNATIVEID sNID(4), DWORD dwNPCID(4)
	uint8 Body[8] = {};
	const uint16 NpcM = static_cast<uint16>(NpcMainID);
	const uint16 NpcS = static_cast<uint16>(NpcSubID);
	const uint32 NpcId = static_cast<uint32>(NpcGlobID);
	FMemory::Memcpy(Body + 0, &NpcM, 2);
	FMemory::Memcpy(Body + 2, &NpcS, 2);
	FMemory::Memcpy(Body + 4, &NpcId, 4);

	SetStatus(FString::Printf(TEXT("Selling item to NPC #%u"), NpcId));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_SALE_TO_NPC, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPartyInvite(int32 TargetGaeaID)
{
	if (!IsConnected()) return false;

	// SNET_PARTY_LURE body (16 bytes -> AgentServer):
	// [0..3]=dwGaeaID, [4..15]=SPARTY_OPT (emGET_ITEM=0, emGET_MONEY=0, bPrivateParty=false)
	uint8 Body[16] = {};
	const uint32 TarId = static_cast<uint32>(TargetGaeaID);
	FMemory::Memcpy(Body + 0, &TarId, 4);

	SetStatus(FString::Printf(TEXT("Sending Party Invite -> GaeaID=%u"), TarId));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_PARTY_LURE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPartyAnswer(int32 AnswerCode, int32 PartyID, int32 MasterID)
{
	if (!IsConnected()) return false;

	// SNET_PARTY_LURE_TAR_ANS body (24 bytes -> AgentServer):
	// [0..3]=emAnswer, [4..7]=dwPartyID, [8..11]=dwMasterID, [12..23]=SPARTY_OPT
	uint8 Body[24] = {};
	const uint32 PId = static_cast<uint32>(PartyID);
	const uint32 MId = static_cast<uint32>(MasterID);
	FMemory::Memcpy(Body + 0, &AnswerCode, 4);
	FMemory::Memcpy(Body + 4, &PId, 4);
	FMemory::Memcpy(Body + 8, &MId, 4);

	SetStatus(FString::Printf(TEXT("Answering Party Invite #%u -> Code=%d"), PId, AnswerCode));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_PARTY_LURE_TAR_ANS, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPartyLeave(int32 PartyID, int32 MemberGaeaID)
{
	if (!IsConnected()) return false;

	// SNET_PARTY_SECEDE body (8 bytes -> AgentServer): DWORD dwPartyID, DWORD dwGaeaID
	uint8 Body[8] = {};
	const uint32 PId = static_cast<uint32>(PartyID);
	const uint32 GId = (MemberGaeaID < 0) ? LocalGaeaID : static_cast<uint32>(MemberGaeaID);
	FMemory::Memcpy(Body + 0, &PId, 4);
	FMemory::Memcpy(Body + 4, &GId, 4);

	SetStatus(FString::Printf(TEXT("Leaving Party #%u (GaeaID=%u)"), PId, GId));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_PARTY_SECEDE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendWhisperChat(const FString& TargetName, const FString& Message)
{
	if (!IsConnected() || TargetName.IsEmpty() || Message.IsEmpty()) return false;

	// Exact MSVC x64 default-aligned NET_CHAT body (328B; +8B NET_MSG_GENERIC = 336B)
	struct FRanItemLinkRaw
	{
		bool bUSE = false;
		uint16 sNativeMain = 0xFFFF, sNativeSub = 0xFFFF;
		uint16 nidDisguiseMain = 0xFFFF, nidDisguiseSub = 0xFFFF;
		int64 tBORNTIME = 0;
		int64 tDISGUISE = 0;
		int64 lnGenNum = 0;
		uint16 wTurnNum = 1;
		uint8 cGenType = 0, cChnID = 0, cFieldID = 0;
		uint8 cDAMAGE = 0, cDEFENSE = 0, cRESIST_FIRE = 0, cRESIST_ICE = 0, cRESIST_ELEC = 0, cRESIST_POISON = 0, cRESIST_SPIRIT = 0;
		uint8 cOptTYPE1 = 0, cOptTYPE2 = 0, cOptTYPE3 = 0, cOptTYPE4 = 0;
		int16 nOptVALUE1 = 0, nOptVALUE2 = 0, nOptVALUE3 = 0, nOptVALUE4 = 0;
		uint32 dwPetID = 0, dwVehicleID = 0;
		bool bVietnamGainItem = false;
		uint16 wColor1 = 32767, wColor2 = 32767;
		uint16 wReformUseCount = 0, wSetItemID = 0;
		char szName[100] = {};
	};

	struct FRanNetChatBody
	{
		int32 emType = 4; // CHAT_TYPE_PRIVATE
		char szName[34] = {};
		char szChatMsg[100] = {};
		FRanItemLinkRaw sItemLink;
	};

	FRanNetChatBody Body;
	{
		FTCHARToUTF8 NameUtf8(*TargetName);
		const int32 NLen = FMath::Min(NameUtf8.Length(), 33);
		if (NLen > 0) FMemory::Memcpy(Body.szName, NameUtf8.Get(), NLen);
	}
	{
		FTCHARToUTF8 MsgUtf8(*Message);
		const int32 MLen = FMath::Min(MsgUtf8.Length(), 99);
		if (MLen > 0) FMemory::Memcpy(Body.szChatMsg, MsgUtf8.Get(), MLen);
	}

	SetStatus(FString::Printf(TEXT("Whisper -> %s: %s"), *TargetName, *Message));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_CHAT, reinterpret_cast<const uint8*>(&Body), sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTradeRequest(int32 TargetGaeaID)
{
	if (!IsFieldConnected() || TargetGaeaID <= 0) return false;

	// #pragma pack(1) SNET_TRADE body (4B): DWORD dwTargetID
	uint8 Body[4] = {};
	const uint32 TarId = static_cast<uint32>(TargetGaeaID);
	FMemory::Memcpy(Body, &TarId, 4);

	SetStatus(FString::Printf(TEXT("Sending Trade Request -> GaeaID=%u"), TarId));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TRADE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTradeAnswer(int32 TargetGaeaID, int32 AnswerCode)
{
	if (!IsFieldConnected()) return false;

	// #pragma pack(1) SNET_TRADE_TAR_ANS body (8B): DWORD dwMasterID (+0), EMTRADE_ANS emAns (+4)
	uint8 Body[8] = {};
	const uint32 MasterId = static_cast<uint32>(TargetGaeaID);
	FMemory::Memcpy(Body + 0, &MasterId, 4);
	FMemory::Memcpy(Body + 4, &AnswerCode, 4);

	SetStatus(FString::Printf(TEXT("Answering Trade from GaeaID=%u -> Ans=%d"), MasterId, AnswerCode));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TRADE_TAR_ANS, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTradeCancel()
{
	if (!IsFieldConnected()) return false;

	SetStatus(TEXT("Cancelling Trade"));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TRADE_CANCEL, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendPrivateMarketOpen(const FString& Title)
{
	if (!IsFieldConnected()) return false;

	// 1. SNETPC_PMARKET_TITLE body (101B): char szPMarketTitle[101]
	uint8 TitleBody[101] = {};
	const FString SafeTitle = Title.IsEmpty() ? TEXT("UEZEST Shop") : Title;
	{
		FTCHARToUTF8 TitleUtf8(*SafeTitle);
		const int32 Len = FMath::Min(TitleUtf8.Length(), 100);
		if (Len > 0) FMemory::Memcpy(TitleBody, TitleUtf8.Get(), Len);
	}
	SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_PMARKET_TITLE, TitleBody, sizeof(TitleBody));

	// 2. SNETPC_PMARKET_OPEN body (4B): WORD wPosX, WORD wPosY
	uint8 OpenBody[4] = {};
	SetStatus(FString::Printf(TEXT("Opening Private Market: %s"), *SafeTitle));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_PMARKET_OPEN, OpenBody, sizeof(OpenBody));
}

bool URanNetBridgeSubsystem::SendPrivateMarketClose()
{
	if (!IsFieldConnected()) return false;

	SetStatus(TEXT("Closing Private Market"));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_PMARKET_CLOSE, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendRequestStorage(int32 NpcGlobID, int32 Channel)
{
	if (!IsFieldConnected()) return false;

	// #pragma pack(1) SNETPC_REQ_GETSTORAGE body (8B): DWORD dwChannel (+0), DWORD dwNPCID (+4)
	uint8 Body[8] = {};
	const uint32 Ch = static_cast<uint32>(FMath::Max(0, Channel));
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, NpcGlobID));
	FMemory::Memcpy(Body + 0, &Ch, 4);
	FMemory::Memcpy(Body + 4, &NpcId, 4);

	SetStatus(FString::Printf(TEXT("Requesting Storage Ch=%u from NPC #%u"), Ch, NpcId));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_GETSTORAGE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubCreate(int32 NpcGlobID, const FString& ClubName)
{
	if (!IsFieldConnected() || ClubName.IsEmpty()) return false;

	// #pragma pack(1) SNET_CLUB_NEW body (37B): DWORD dwNpcID (+0), char szClubName[33] (+4)
	uint8 Body[37] = {};
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, NpcGlobID));
	FMemory::Memcpy(Body + 0, &NpcId, 4);
	{
		FTCHARToUTF8 NameUtf8(*ClubName);
		const int32 Len = FMath::Min(NameUtf8.Length(), 32);
		if (Len > 0) FMemory::Memcpy(Body + 4, NameUtf8.Get(), Len);
	}

	SetStatus(FString::Printf(TEXT("Creating Club '%s' via NPC #%u"), *ClubName, NpcId));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_NEW, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubInvite(int32 TargetGaeaID)
{
	if (!IsFieldConnected() || TargetGaeaID <= 0) return false;

	// #pragma pack(1) SNET_CLUB_MEMBER_REQ body (4B): DWORD dwGaeaID (+0)
	uint8 Body[4] = {};
	const uint32 TarId = static_cast<uint32>(TargetGaeaID);
	FMemory::Memcpy(Body + 0, &TarId, 4);

	SetStatus(FString::Printf(TEXT("Inviting GaeaID=%u to Club"), TarId));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_MEMBER_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubLeave()
{
	if (!IsConnected()) return false;

	// #pragma pack(1) SNET_CLUB_MEMBER_SECEDE (8B header only -> AgentServer)
	SetStatus(TEXT("Leaving Club"));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_MEMBER_SECEDE, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendRequestCharLobbyInfo(int32 CharacterId)
{
	if (!IsConnected() || CharacterId <= 0) return false;
	// NET_CHA_BA_INFO body (4B): int nChaNum -> AgentServer
	uint8 Body[4] = {};
	FMemory::Memcpy(Body, &CharacterId, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_REQ_CHA_BINFO, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPrivateMarketRegItem(int32 InvenPosX, int32 InvenPosY, int64 Price, int32 Num)
{
	if (!IsFieldConnected()) return false;
	// #pragma pack(1) SNETPC_PMARKET_REGITEM body (16B): WORD wPosX, WORD wPosY, LONGLONG llMoney, DWORD dwNum
	uint8 Body[16] = {};
	const uint16 PX = static_cast<uint16>(FMath::Max(0, InvenPosX));
	const uint16 PY = static_cast<uint16>(FMath::Max(0, InvenPosY));
	const int64 SafePrice = FMath::Max<int64>(1, Price);
	const uint32 SafeNum = static_cast<uint32>(FMath::Max(1, Num));
	FMemory::Memcpy(Body + 0, &PX, 2);
	FMemory::Memcpy(Body + 2, &PY, 2);
	FMemory::Memcpy(Body + 4, &SafePrice, 8);
	FMemory::Memcpy(Body + 12, &SafeNum, 4);
	SetStatus(FString::Printf(TEXT("PMarket RegItem (%u,%u) Price=%lld x%u"), PX, PY, SafePrice, SafeNum));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_PMARKET_REGITEM, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPrivateMarketDisItem(int32 SalePosX, int32 SalePosY)
{
	if (!IsFieldConnected()) return false;
	// #pragma pack(1) SNETPC_PMARKET_DISITEM body (4B): SNATIVEID sSALEPOS (wMainID, wSubID)
	uint8 Body[4] = {};
	const uint16 SX = static_cast<uint16>(FMath::Max(0, SalePosX));
	const uint16 SY = static_cast<uint16>(FMath::Max(0, SalePosY));
	FMemory::Memcpy(Body + 0, &SX, 2);
	FMemory::Memcpy(Body + 2, &SY, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_PMARKET_DISITEM, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPrivateMarketRequestItems(int32 SellerGaeaID)
{
	if (!IsFieldConnected() || SellerGaeaID <= 0) return false;
	// #pragma pack(1) SNETPC_PMARKET_ITEM_INFO body (4B): DWORD dwGaeaID
	uint8 Body[4] = {};
	const uint32 Sid = static_cast<uint32>(SellerGaeaID);
	FMemory::Memcpy(Body, &Sid, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_PMARKET_ITEM_INFO, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPrivateMarketBuy(int32 SellerGaeaID, int32 SalePosX, int32 SalePosY, int32 Num)
{
	if (!IsFieldConnected() || SellerGaeaID <= 0) return false;
	// #pragma pack(1) SNETPC_PMARKET_BUY body (12B): DWORD dwGaeaID, SNATIVEID sSALEPOS, DWORD dwNum
	uint8 Body[12] = {};
	const uint32 Sid = static_cast<uint32>(SellerGaeaID);
	const uint16 SX = static_cast<uint16>(FMath::Max(0, SalePosX));
	const uint16 SY = static_cast<uint16>(FMath::Max(0, SalePosY));
	const uint32 SafeNum = static_cast<uint32>(FMath::Max(1, Num));
	FMemory::Memcpy(Body + 0, &Sid, 4);
	FMemory::Memcpy(Body + 4, &SX, 2);
	FMemory::Memcpy(Body + 6, &SY, 2);
	FMemory::Memcpy(Body + 8, &SafeNum, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_PMARKET_BUY, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTradeInsertItem(int32 TradePosX, int32 TradePosY, int32 InvenPosX, int32 InvenPosY)
{
	if (!IsFieldConnected()) return false;
	// #pragma pack(1) SNET_TRADE_ITEM_REGIST body (8B): WORD wPosX, wPosY, wInvenX, wInvenY
	uint8 Body[8] = {};
	const uint16 TX = static_cast<uint16>(FMath::Max(0, TradePosX));
	const uint16 TY = static_cast<uint16>(FMath::Max(0, TradePosY));
	const uint16 IX = static_cast<uint16>(FMath::Max(0, InvenPosX));
	const uint16 IY = static_cast<uint16>(FMath::Max(0, InvenPosY));
	FMemory::Memcpy(Body + 0, &TX, 2);
	FMemory::Memcpy(Body + 2, &TY, 2);
	FMemory::Memcpy(Body + 4, &IX, 2);
	FMemory::Memcpy(Body + 6, &IY, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TRADE_ITEM_REGIST, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTradeMoney(int64 GoldAmount)
{
	if (!IsFieldConnected()) return false;
	// #pragma pack(1) SNET_TRADE_MONEY body (8B): LONGLONG lnMoney
	uint8 Body[8] = {};
	const int64 SafeGold = FMath::Max<int64>(0, GoldAmount);
	FMemory::Memcpy(Body, &SafeGold, 8);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TRADE_MONEY, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTradeLock()
{
	if (!IsFieldConnected()) return false;
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TRADE_LOCK, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendTradeAgree()
{
	if (!IsFieldConnected()) return false;
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TRADE_AGREE, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendStorageDepositItem(int32 Channel, int32 PosX, int32 PosY)
{
	if (!IsFieldConnected()) return false;
	// #pragma pack(1) SNETPC_REQ_HOLD_TO_STORAGE body (12B): DWORD dwChannel, WORD wPosX, WORD wPosY, DWORD dwNPCID
	uint8 Body[12] = {};
	const uint32 Ch = static_cast<uint32>(FMath::Max(0, Channel));
	const uint16 PX = static_cast<uint16>(FMath::Max(0, PosX));
	const uint16 PY = static_cast<uint16>(FMath::Max(0, PosY));
	FMemory::Memcpy(Body + 0, &Ch, 4);
	FMemory::Memcpy(Body + 4, &PX, 2);
	FMemory::Memcpy(Body + 6, &PY, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_HOLD_TO_STORAGE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendStorageWithdrawItem(int32 Channel, int32 PosX, int32 PosY)
{
	if (!IsFieldConnected()) return false;
	// #pragma pack(1) SNETPC_REQ_STORAGE_TO_HOLD body (12B): DWORD dwChannel, WORD wPosX, WORD wPosY, DWORD dwNPCID
	uint8 Body[12] = {};
	const uint32 Ch = static_cast<uint32>(FMath::Max(0, Channel));
	const uint16 PX = static_cast<uint16>(FMath::Max(0, PosX));
	const uint16 PY = static_cast<uint16>(FMath::Max(0, PosY));
	FMemory::Memcpy(Body + 0, &Ch, 4);
	FMemory::Memcpy(Body + 4, &PX, 2);
	FMemory::Memcpy(Body + 6, &PY, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_STORAGE_TO_HOLD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendStorageSaveMoney(int64 GoldAmount, int32 NpcGlobID)
{
	if (!IsFieldConnected() || GoldAmount <= 0) return false;
	// #pragma pack(1) SNETPC_REQ_STORAGE_SAVE_MONEY body (12B): LONGLONG lnMoney, DWORD dwNPCID
	uint8 Body[12] = {};
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, NpcGlobID));
	FMemory::Memcpy(Body + 0, &GoldAmount, 8);
	FMemory::Memcpy(Body + 8, &NpcId, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_STORAGE_SAVE_MONEY, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendStorageDrawMoney(int64 GoldAmount, int32 NpcGlobID)
{
	if (!IsFieldConnected() || GoldAmount <= 0) return false;
	// #pragma pack(1) SNETPC_REQ_STORAGE_DRAW_MONEY body (12B): LONGLONG lnMoney, DWORD dwNPCID
	uint8 Body[12] = {};
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, NpcGlobID));
	FMemory::Memcpy(Body + 0, &GoldAmount, 8);
	FMemory::Memcpy(Body + 8, &NpcId, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_STORAGE_DRAW_MONEY, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubNotice(const FString& NoticeText)
{
	if (!IsConnected()) return false;
	// SNET_CLUB_NOTICE_REQ body (501B): char szNotice[501]
	uint8 Body[501] = {};
	FTCHARToUTF8 Utf8(*NoticeText);
	const int32 Len = FMath::Min(Utf8.Length(), 500);
	if (Len > 0) FMemory::Memcpy(Body, Utf8.Get(), Len);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_NOTICE_REQ, Body, sizeof(Body));
}

FString URanNetBridgeSubsystem::GetRanMapName(int32 MapMainID, int32 MapSubID)
{
	if (const FRanMapRegistryEntry* Found = GRanMapRegistryCache.Find(MakeNativeKey(MapMainID, MapSubID)))
	{
		if (!Found->DisplayName.IsEmpty())
		{
			return Found->DisplayName;
		}
	}
	if (MapMainID == 2 && MapSubID == 0) return TEXT("Sacred Gate Campus");
	if (MapMainID == 2 && MapSubID == 1) return TEXT("Sacred Gate Dormitory");
	if (MapMainID == 2 && MapSubID == 2) return TEXT("Sacred Gate Main Hall");
	if (MapMainID == 5 && MapSubID == 0) return TEXT("Mystic Peak Campus");
	if (MapMainID == 8 && MapSubID == 0) return TEXT("Phoenix Campus");
	if (MapMainID == 22 && MapSubID == 0) return TEXT("Market Place");
	if (MapMainID == 3 && MapSubID == 0) return TEXT("Sacred Gate Field");
	if (MapMainID == 6 && MapSubID == 0) return TEXT("Mystic Peak Field");
	if (MapMainID == 9 && MapSubID == 0) return TEXT("Phoenix Field");
	if (MapMainID == 10) return TEXT("สถาบัน Tiger");
	if (MapMainID == 11) return TEXT("Leonine Campus");
	if (MapMainID == 33) return TEXT("ห้องทดลอง (Prison Boss)");
	if (MapMainID == 16) return TEXT("ศูนย์การค้า");
	return FString::Printf(TEXT("RAN Map (%d,%d)"), MapMainID, MapSubID);
}

bool URanNetBridgeSubsystem::SendRawPacket(FSocket* TargetSocket, int32 MsgType, const uint8* BodyData, int32 BodySize)
{
	if (!TargetSocket || TargetSocket->GetConnectionState() != SCS_Connected) return false;

	const uint32 TotalSize = static_cast<uint32>(8 + BodySize);
	TArray<uint8> Packet;
	Packet.SetNumUninitialized(TotalSize);
	FMemory::Memcpy(Packet.GetData() + 0, &TotalSize, 4);
	FMemory::Memcpy(Packet.GetData() + 4, &MsgType, 4);
	if (BodyData && BodySize > 0)
	{
		FMemory::Memcpy(Packet.GetData() + 8, BodyData, BodySize);
	}

	int32 BytesSent = 0;
	const bool bOk = TargetSocket->Send(Packet.GetData(), Packet.Num(), BytesSent);
	if (!bOk || BytesSent != Packet.Num())
	{
		SetStatus(FString::Printf(TEXT("Error: Raw send failed for MsgType %d"), MsgType));
		return false;
	}
	return true;
}

bool URanNetBridgeSubsystem::SendWhitelistRequest()
{
	if (!IsConnected() || bIsAgentConnection || EncryptKey.IsEmpty()) return false;

	// NET_REQ_GAME_SVR_WHILELIST: NET_MSG_GENERIC (8) + szEnCrypt[13] + 3 bytes padding = 24 bytes (16-byte body)
	uint8 Body[16] = {};
	FTCHARToUTF8 Utf8(*EncryptKey);
	const int32 Len = FMath::Min(Utf8.Length(), 12);
	if (Len > 0) FMemory::Memcpy(Body, Utf8.Get(), Len);
	TeaEncryptField(reinterpret_cast<char*>(Body), 13);

	SetStatus(TEXT("Sending dmk14 IP Whitelist handshake to LoginServer..."));
	return SendRawPacket(Socket, RAN_MSG_REQ_GAME_SVR_WHITELIST, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendGarbageWrappedPacket(FSocket* TargetSocket, int32& InOutGarbageIndex, int32 MsgType, const uint8* BodyData, int32 BodySize)
{
	if (!TargetSocket || TargetSocket->GetConnectionState() != SCS_Connected) return false;

	const char* Garbage = GRanGarbageTokens[InOutGarbageIndex % GRanGarbageCount];
	InOutGarbageIndex++;
	const int32 GarbageLen = FCStringAnsi::Strlen(Garbage);
	const uint32 TotalSize = static_cast<uint32>(8 + GarbageLen + BodySize);

	TArray<uint8> Packet;
	Packet.SetNumUninitialized(TotalSize);
	FMemory::Memcpy(Packet.GetData() + 0, &TotalSize, 4);
	FMemory::Memcpy(Packet.GetData() + 4, &MsgType, 4);
	FMemory::Memcpy(Packet.GetData() + 8, Garbage, GarbageLen);
	if (BodyData && BodySize > 0)
	{
		FMemory::Memcpy(Packet.GetData() + 8 + GarbageLen, BodyData, BodySize);
	}

	int32 BytesSent = 0;
	const bool bOk = TargetSocket->Send(Packet.GetData(), Packet.Num(), BytesSent);
	if (!bOk || BytesSent != Packet.Num())
	{
		SetStatus(FString::Printf(TEXT("Error: Send failed for MsgType %d"), MsgType));
		return false;
	}
	return true;
}

void URanNetBridgeSubsystem::SendHeartbeatAnswer(bool bToField)
{
	uint8 Body[13] = {};
	if (!bToField && !EncryptKey.IsEmpty())
	{
		FTCHARToUTF8 Utf8(*EncryptKey);
		const int32 Len = FMath::Min(Utf8.Length(), 12);
		FMemory::Memcpy(Body, Utf8.Get(), Len);
		TeaEncryptField(reinterpret_cast<char*>(Body), 13);
	}
	if (bToField)
	{
		SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_HEARTBEAT_CLIENT_ANS, Body, sizeof(Body));
	}
	else
	{
		SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_HEARTBEAT_CLIENT_ANS, Body, sizeof(Body));
	}
}

bool URanNetBridgeSubsystem::SendAgentLoginPacket()
{
	if (bLoginSent || !IsConnected()) return false;
	bLoginSent = true;

	uint8 Body[232] = {};
	FMemory::Memcpy(Body + 0, &PendingChannel, 4);

	auto CopyAnsi = [](uint8* Dest, int32 MaxLen, const FString& Src)
	{
		FTCHARToUTF8 Utf8(*Src);
		const int32 Len = FMath::Min(Utf8.Length(), MaxLen - 1);
		if (Len > 0) FMemory::Memcpy(Dest, Utf8.Get(), Len);
		Dest[Len] = 0;
	};

	CopyAnsi(Body + 4, 7, PendingRandomPass);
	CopyAnsi(Body + 11, 21, PendingPassword);
	CopyAnsi(Body + 32, 21, PendingUserId);
	CopyAnsi(Body + 53, 13, EncryptKey);
	CopyAnsi(Body + 68, 65, TEXT("UEZEST-UE5-HWID-TEST"));
	CopyAnsi(Body + 133, 65, TEXT("UEZEST-UE5-MAC-TEST"));

	TeaEncryptField(reinterpret_cast<char*>(Body + 4), 7);
	TeaEncryptField(reinterpret_cast<char*>(Body + 11), 21);
	TeaEncryptField(reinterpret_cast<char*>(Body + 32), 21);
	TeaEncryptField(reinterpret_cast<char*>(Body + 53), 13);
	TeaEncryptField(reinterpret_cast<char*>(Body + 68), 65);
	TeaEncryptField(reinterpret_cast<char*>(Body + 133), 65);

	SetStatus(FString::Printf(TEXT("Sending TEA-encrypted Login for '%s' (RandPass=%s)..."), *PendingUserId, *PendingRandomPass));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_LOGIN_2, Body, sizeof(Body));
}

void URanNetBridgeSubsystem::PumpSocket(FSocket* InSocket, TArray<uint8>& InBuffer, bool bFromField)
{
	if (!InSocket) return;
	uint32 PendingSize = 0;
	if (!bFromField && bIsAgentConnection && !bLoginSent)
	{
		// Detect immediate remote EOF (e.g. AgentServer channel 0 closing connection)
		if (InSocket->Wait(ESocketWaitConditions::WaitForRead, FTimespan::Zero()))
		{
			uint8 ProbeByte = 0;
			int32 ProbeRead = 0;
			const bool bOk = InSocket->Recv(&ProbeByte, 1, ProbeRead, ESocketReceiveFlags::Peek);
			if (!bOk || ProbeRead == 0)
			{
				bIsAgentConnection = false;
				SetStatus(TEXT("AgentServer ปิดการเชื่อมต่อ (Channel เต็มหรือรีสตาร์ท) — กำลังสลับ Channel หรือกดเข้าเล่นออฟไลน์"));
				OnLoginResult.Broadcast(false, -100);
				return;
			}
		}
	}
	while (InSocket && InSocket->HasPendingData(PendingSize) && PendingSize > 0)
	{
		const int32 ReadSize = FMath::Min<int32>(PendingSize, 16384);
		const int32 OldLen = InBuffer.Num();
		InBuffer.SetNumUninitialized(OldLen + ReadSize);

		int32 BytesRead = 0;
		if (InSocket->Recv(InBuffer.GetData() + OldLen, ReadSize, BytesRead) && BytesRead > 0)
		{
			InBuffer.SetNum(OldLen + BytesRead, EAllowShrinking::No);
		}
		else
		{
			InBuffer.SetNum(OldLen, EAllowShrinking::No);
			break;
		}
	}
	ProcessBuffer(InBuffer, bFromField);
}

bool URanNetBridgeSubsystem::TickSocket(float DeltaTime)
{
	PumpSocket(Socket, RecvBuffer, false);
	PumpSocket(FieldSocket, FieldRecvBuffer, true);
	CheckActionBindTimeout();
	return true;
}

void URanNetBridgeSubsystem::ProcessBuffer(TArray<uint8>& Buffer, bool bFromField)
{
	while (Buffer.Num() >= 8)
	{
		uint32 PacketSize = 0;
		int32 MsgType = 0;
		FMemory::Memcpy(&PacketSize, Buffer.GetData() + 0, 4);
		FMemory::Memcpy(&MsgType, Buffer.GetData() + 4, 4);

		if (PacketSize < 8 || PacketSize > 65536)
		{
			SetStatus(FString::Printf(TEXT("Protocol error (%s): invalid packet size %u"), bFromField ? TEXT("Field") : TEXT("Main"), PacketSize));
			Buffer.Reset();
			return;
		}

		if (static_cast<uint32>(Buffer.Num()) < PacketSize) return;

		TArray<uint8> OnePacket;
		OnePacket.Append(Buffer.GetData(), PacketSize);
		Buffer.RemoveAt(0, PacketSize, EAllowShrinking::No);

		HandlePacket(MsgType, OnePacket.GetData(), PacketSize, bFromField);
	}
}

void URanNetBridgeSubsystem::HandlePacket(int32 MsgType, const uint8* PacketData, int32 PacketSize, bool bFromField)
{
	if (MsgType == RAN_MSG_COMPRESS && PacketSize > 12)
	{
		const bool bCompressed = PacketData[8] != 0;
		const uint8* Payload = PacketData + 12;
		const int32 PayloadLen = PacketSize - 12;

		TArray<uint8> Unpacked;
		if (bCompressed)
		{
			if (!Lzo1xDecompressSafe(Payload, PayloadLen, Unpacked))
			{
				SetStatus(FString::Printf(TEXT("LZO decompress failed (size=%d)"), PayloadLen));
				return;
			}
		}
		else
		{
			Unpacked.Append(Payload, PayloadLen);
		}

		ProcessBuffer(Unpacked, bFromField);
		return;
	}

	if (MsgType == RAN_MSG_HEARTBEAT_CLIENT_REQ)
	{
		SendHeartbeatAnswer(bFromField);
		return;
	}

	if (MsgType == RAN_MSG_VERSION_INFO && PacketSize >= 16)
	{
		int32 ServerPatchVer = 0, ServerGameVer = 0;
		FMemory::Memcpy(&ServerPatchVer, PacketData + 8, 4);
		FMemory::Memcpy(&ServerGameVer, PacketData + 12, 4);

		SetStatus(FString::Printf(TEXT("Version OK: Server Patch=%d Game=%d"), ServerPatchVer, ServerGameVer));
		OnVersionVerified.Broadcast(ServerPatchVer, ServerGameVer);

		if (!bIsAgentConnection && !bRequestedServerList)
		{
			RequestServerList();
		}
	}
	else if (MsgType == RAN_MSG_SND_ENCRYPT_KEY && PacketSize > 8)
	{
		const int32 KeyLen = FMath::Min(PacketSize - 8, 12);
		char KeyBuf[16] = {};
		FMemory::Memcpy(KeyBuf, PacketData + 8, KeyLen);
		EncryptKey = ANSI_TO_TCHAR(KeyBuf);
		SetStatus(FString::Printf(TEXT("EncryptKey received (%d chars)"), EncryptKey.Len()));
	}
	else if (MsgType == RAN_MSG_SND_GAME_SVR && PacketSize >= 56)
	{
		char IpBuf[24] = {};
		FMemory::Memcpy(IpBuf, PacketData + 8, 21);

		FRanGameServerInfo Info;
		Info.ServerIP = ANSI_TO_TCHAR(IpBuf);
		FMemory::Memcpy(&Info.ServicePort, PacketData + 32, 4);
		FMemory::Memcpy(&Info.ServerGroup, PacketData + 36, 4);
		FMemory::Memcpy(&Info.ServerNumber, PacketData + 40, 4);
		FMemory::Memcpy(&Info.CurrentUsers, PacketData + 44, 4);
		FMemory::Memcpy(&Info.MaxUsers, PacketData + 48, 4);
		Info.bPK = PacketData[52] != 0;

		ServerList.Add(Info);
		SetStatus(FString::Printf(TEXT("Found GameServer [Grp %d Ch %d] %s:%d (%d/%d users)"),
			Info.ServerGroup, Info.ServerNumber, *Info.ServerIP, Info.ServicePort, Info.CurrentUsers, Info.MaxUsers));
	}
	else if (MsgType == RAN_MSG_SND_GAME_SVR_END)
	{
		// Critical for Juver2010 dmk14 whitelist: send TEA-encrypted EncryptKey (raw, no garbage)
		// to LoginServer so SessionServer broadcasts our IP to AgentServer & FieldServer!
		SendWhitelistRequest();
		SetStatus(FString::Printf(TEXT("ServerList complete: %d server(s) — IP Whitelist sent"), ServerList.Num()));
		OnServerListReceived.Broadcast(ServerList);
	}
	else if (MsgType == RAN_MSG_SND_CRYPT_KEY && PacketSize >= 12)
	{
		FMemory::Memcpy(&CryptKeyDir, PacketData + 8, 2);
		FMemory::Memcpy(&CryptKeyVal, PacketData + 10, 2);
		SetStatus(FString::Printf(TEXT("AgentServer CryptKey received (Dir=%u Key=%u)"), CryptKeyDir, CryptKeyVal));
	}
	else if (MsgType == RAN_MSG_RANDOM_NUM && PacketSize >= 12)
	{
		int32 RandNum = 0;
		FMemory::Memcpy(&RandNum, PacketData + 8, 4);
		PendingRandomPass = FString::Printf(TEXT("%d"), RandNum);
		SetStatus(FString::Printf(TEXT("AgentServer RandomNum=%d received"), RandNum));
		if (bIsAgentConnection && !bLoginSent)
		{
			SendAgentLoginPacket();
		}
	}
	else if (MsgType == RAN_MSG_LOGIN_FB && PacketSize >= 52)
	{
		uint16 ResultCode = 0;
		FMemory::Memcpy(&ResultCode, PacketData + 50, 2);
		const bool bOk = (ResultCode == 0);
		SetStatus(FString::Printf(TEXT("AgentServer LOGIN_FB: %s (Code=%d)"), bOk ? TEXT("SUCCESS!") : TEXT("FAILED/OTHER"), ResultCode));
		OnLoginResult.Broadcast(bOk, static_cast<int32>(ResultCode));

		if (bOk)
		{
			RequestCharacterList();
		}
	}
	else if (MsgType == RAN_MSG_CHA_BAINFO && PacketSize >= 12)
	{
		int32 ChaCount = 0;
		FMemory::Memcpy(&ChaCount, PacketData + 8, 4);
		ChaCount = FMath::Clamp(ChaCount, 0, (PacketSize - 12) / 4);

		CharacterIds.Reset();
		FString IdListStr;
		for (int32 i = 0; i < ChaCount; ++i)
		{
			int32 ChaNum = 0;
			FMemory::Memcpy(&ChaNum, PacketData + 12 + i * 4, 4);
			CharacterIds.Add(ChaNum);
			if (i > 0) IdListStr += TEXT(", ");
			IdListStr += FString::FromInt(ChaNum);
		}
		SetStatus(FString::Printf(TEXT("Character List Received: %d character(s) [IDs: %s]"), ChaCount, *IdListStr));
		OnCharacterIdsReceived.Broadcast(CharacterIds);

		// Step 4: Automatically request detailed SCHARINFO_LOBBY (Name/Level/Class/PutOn) for each character!
		for (int32 ChaId : CharacterIds)
		{
			SendRequestCharLobbyInfo(ChaId);
		}
	}
	else if (MsgType == RAN_MSG_LOBBY_CHAR_SEL && PacketSize >= 96)
	{
		// SNETLOBBY_CHARINFO: [0..7]=nmg, [8..]=SCHARINFO_LOBBY
		const uint8* D = PacketData + 8;
		const int32 DLen = PacketSize - 8;
		FRanLobbyCharInfo Info;
		uint32 ChaID = 0;
		FMemory::Memcpy(&ChaID, D + 0, 4);
		Info.CharID = static_cast<int32>(ChaID);

		// Decode TIS-620 Thai/ASCII m_szName[33] at D+4
		for (int32 i = 0; i < 32; ++i)
		{
			const uint8 Ch = D[4 + i];
			if (Ch == 0) break;
			if (Ch >= 0xA1 && Ch <= 0xFB) Info.CharName.AppendChar(static_cast<TCHAR>(0x0E00 + (Ch - 0xA0)));
			else if (Ch >= 0x20 && Ch < 0x7F) Info.CharName.AppendChar(static_cast<TCHAR>(Ch));
		}

		// Standard MSVC default-aligned SCHARINFO_LOBBY offsets (verify if packed vs aligned)
		uint32 ClassVal = 0;
		uint16 SchoolVal = 0, HairVal = 0, FaceVal = 0, HairColorVal = 0, HPNow = 100, HPMax = 100, LvVal = 1;
		FMemory::Memcpy(&ClassVal, D + 40, 4);
		FMemory::Memcpy(&SchoolVal, D + 44, 2);
		FMemory::Memcpy(&HairVal, D + 46, 2);
		FMemory::Memcpy(&FaceVal, D + 48, 2);
		FMemory::Memcpy(&HairColorVal, D + 52, 2);
		FMemory::Memcpy(&HPNow, D + 54, 2);
		FMemory::Memcpy(&HPMax, D + 56, 2);
		FMemory::Memcpy(&LvVal, D + 84, 2);
		// Fallback check if server sent #pragma pack(1) SCHARINFO_LOBBY (ClassVal==0 at +40)
		if (ClassVal == 0 && DLen >= 80)
		{
			FMemory::Memcpy(&ClassVal, D + 37, 4);
			FMemory::Memcpy(&SchoolVal, D + 41, 2);
			FMemory::Memcpy(&HairVal, D + 43, 2);
			FMemory::Memcpy(&FaceVal, D + 45, 2);
			FMemory::Memcpy(&HairColorVal, D + 49, 2);
			FMemory::Memcpy(&HPNow, D + 51, 2);
			FMemory::Memcpy(&HPMax, D + 53, 2);
			FMemory::Memcpy(&LvVal, D + 75, 2);
		}
		Info.ClassFlags = static_cast<int32>(ClassVal);
		Info.School = static_cast<int32>(SchoolVal);
		Info.HairIdx = static_cast<int32>(HairVal);
		Info.FaceIdx = static_cast<int32>(FaceVal);
		Info.HairColor = static_cast<int32>(HairColorVal);
		Info.HPNow = HPNow;
		Info.HPMax = FMath::Max<int32>(1, HPMax);
		Info.Level = FMath::Clamp<int32>(LvVal, 1, 500);

		// Extract PutOnItems[0..15] sNativeID (wMainID, wSubID)
		Info.PutOnMainIDs.Init(-1, 16);
		Info.PutOnSubIDs.Init(-1, 16);
		const int32 PutOnStart = (DLen >= 104 + 16 * 48) ? 104 : ((DLen >= 92 + 16 * 44) ? 92 : -1);
		const int32 ItemStride = (PutOnStart == 104) ? 48 : 44;
		if (PutOnStart > 0)
		{
			for (int32 s = 0; s < 16; ++s)
			{
				const int32 Off = PutOnStart + s * ItemStride;
				if (Off + 4 <= DLen)
				{
					uint16 MID = 0xFFFF, SID = 0xFFFF;
					FMemory::Memcpy(&MID, D + Off, 2);
					FMemory::Memcpy(&SID, D + Off + 2, 2);
					if (MID != 0xFFFF && SID != 0xFFFF)
					{
						Info.PutOnMainIDs[s] = MID;
						Info.PutOnSubIDs[s] = SID;
					}
				}
			}
		}

		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] LOBBY_CHAR_SEL (size=%d): ID=%d Name='%s' Lv=%d Class=0x%X School=%d"),
			PacketSize, Info.CharID, *Info.CharName, Info.Level, Info.ClassFlags, Info.School);
		OnLobbyCharInfoReceived.Broadcast(Info);
	}
	else if (MsgType == RAN_MSG_CHA_NEW_FB && PacketSize >= 16)
	{
		int32 Res = -1, NewChaNum = 0;
		FMemory::Memcpy(&Res, PacketData + 8, 4);
		FMemory::Memcpy(&NewChaNum, PacketData + 12, 4);
		const bool bOk = (Res == 0);
		const FString Msg = bOk
			? FString::Printf(TEXT("สร้างตัวละครใหม่สำเร็จ! (ID #%d)"), NewChaNum)
			: FString::Printf(TEXT("สร้างตัวละครไม่สำเร็จ (Code=%d — ชื่อซ้ำหรือช่องเต็ม)"), Res);
		SetStatus(Msg);
		OnCharActionFeedback.Broadcast(bOk, Msg);
		if (bOk) RequestCharacterList();
	}
	else if (MsgType == RAN_MSG_CHA_DEL_FB_OK)
	{
		const FString Msg = TEXT("ลบตัวละครสำเร็จแล้ว");
		SetStatus(Msg);
		OnCharActionFeedback.Broadcast(true, Msg);
		RequestCharacterList();
	}
	else if (MsgType == RAN_MSG_CHA_DEL_FB_ERROR || MsgType == RAN_MSG_CHA_DEL_FB || MsgType == RAN_MSG_CHA_DEL_FB_CLUB)
	{
		const FString Msg = (MsgType == RAN_MSG_CHA_DEL_FB_CLUB)
			? TEXT("ไม่สามารถลบได้: ตัวละครเป็นหัวหน้าคลับ")
			: TEXT("ลบตัวละครไม่สำเร็จ (รหัสผ่านลบตัวละครไม่ถูกต้อง)");
		SetStatus(Msg);
		OnCharActionFeedback.Broadcast(false, Msg);
	}
	else if (MsgType == RAN_MSG_CONNECT_CLIENT_FIELD && PacketSize >= 45)
	{
		int32 EmType = 0, FieldPort = 0;
		uint32 GaeaID = 0, SlotFieldAgent = 0;
		FMemory::Memcpy(&EmType, PacketData + 8, 4);
		FMemory::Memcpy(&GaeaID, PacketData + 12, 4);
		FMemory::Memcpy(&SlotFieldAgent, PacketData + 16, 4);
		FMemory::Memcpy(&FieldPort, PacketData + 20, 4);
		char IpBuf[24] = {};
		FMemory::Memcpy(IpBuf, PacketData + 24, 21);
		const FString FieldIp = ANSI_TO_TCHAR(IpBuf);

		SetStatus(FString::Printf(TEXT("Connecting to FieldServer %s:%d (GaeaID=%u Slot=%u)..."), *FieldIp, FieldPort, GaeaID, SlotFieldAgent));
		DisconnectField();
		FieldSocket = CreateAndConnectTcp(FieldIp, FieldPort, TEXT("RanFieldSocket"));
		if (FieldSocket)
		{
			uint8 IdBody[16] = {};
			FMemory::Memcpy(IdBody + 0, &EmType, 4);
			FMemory::Memcpy(IdBody + 4, &GaeaID, 4);
			FMemory::Memcpy(IdBody + 8, &SlotFieldAgent, 4);
			FMemory::Memcpy(IdBody + 12, &CryptKeyDir, 2);
			FMemory::Memcpy(IdBody + 14, &CryptKeyVal, 2);
			SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_JOIN_FIELD_IDENTITY, IdBody, sizeof(IdBody));
			SetStatus(FString::Printf(TEXT("Sent Field Identity to %s:%d — waiting for CHAR_JOIN..."), *FieldIp, FieldPort));
		}
	}
	else if (MsgType == RAN_MSG_LOBBY_CHAR_JOIN && PacketSize >= 53)
	{
		// #pragma pack(1) SNETLOBBY_CHARJOIN:
		// [0..7]=nmg, [8..28]=szUserID[21], [29..32]=dwClientID, [33..36]=dwGaeaID,
		// [37..38]=sMapID.wMainID, [39..40]=sMapID.wSubID, [41..44]=vPos.x, [45..48]=vPos.y, [49..52]=vPos.z
		uint32 ClientID = 0;
		uint16 MapMain = 0, MapSub = 0;
		float PosX = 0.f, PosY = 0.f, PosZ = 0.f;
		FMemory::Memcpy(&ClientID, PacketData + 29, 4);
		FMemory::Memcpy(&LocalGaeaID, PacketData + 33, 4);
		FMemory::Memcpy(&MapMain, PacketData + 37, 2);
		FMemory::Memcpy(&MapSub, PacketData + 39, 2);
		FMemory::Memcpy(&PosX, PacketData + 41, 4);
		FMemory::Memcpy(&PosY, PacketData + 45, 4);
		FMemory::Memcpy(&PosZ, PacketData + 49, 4);

		LastRanWorldPos = FVector(PosX, PosY, PosZ);
		SetStatus(FString::Printf(TEXT("JOINED WORLD! GaeaID=%u ClientID=%u Map=(%u,%u) RanPos=(%.2f, %.2f, %.2f)"),
			LocalGaeaID, ClientID, MapMain, MapSub, PosX, PosY, PosZ));
		OnJoinedWorld.Broadcast(static_cast<int32>(LocalGaeaID), static_cast<int32>(MapMain), static_cast<int32>(MapSub), LastRanWorldPos);

		// Parse SCHARDATA (starts at offset 53 inside #pragma pack(1) SNETLOBBY_CHARJOIN)
		if (PacketSize >= 53 + 292)
		{
			const uint8* CD = PacketData + 53;
			FRanCharProfile Prof;

			// Decode TIS-620 / Windows-874 Thai or ASCII m_szName[33] at CD + 80
			FString DecodedName;
			for (int32 i = 0; i < 32; ++i)
			{
				const uint8 Ch = CD[80 + i];
				if (Ch == 0) break;
				if (Ch >= 0xA1 && Ch <= 0xFB)
				{
					DecodedName.AppendChar(static_cast<TCHAR>(0x0E00 + (Ch - 0xA0)));
				}
				else if (Ch >= 0x20 && Ch < 0x7F)
				{
					DecodedName.AppendChar(static_cast<TCHAR>(Ch));
				}
			}
			Prof.CharName = DecodedName;

			uint32 ClassVal = 0, SkillPt = 0;
			uint16 SchoolVal = 0, HairVal = 0, HairColorVal = 0, FaceVal = 0, LvVal = 1, StatsPt = 0, APVal = 0, DPVal = 0;
			uint16 StatsArr[6] = { 0 };
			int64 MoneyVal = 0, ExpNowVal = 0, ExpMaxVal = 100;

			FMemory::Memcpy(&ClassVal, CD + 120, 4);
			FMemory::Memcpy(&SchoolVal, CD + 124, 2);
			FMemory::Memcpy(&HairVal, CD + 128, 2);
			FMemory::Memcpy(&HairColorVal, CD + 130, 2);
			FMemory::Memcpy(&FaceVal, CD + 132, 2);
			FMemory::Memcpy(&LvVal, CD + 144, 2);
			FMemory::Memcpy(&MoneyVal, CD + 152, 8);
			FMemory::Memcpy(StatsArr, CD + 240, 12);
			FMemory::Memcpy(&StatsPt, CD + 252, 2);
			FMemory::Memcpy(&APVal, CD + 254, 2);
			FMemory::Memcpy(&DPVal, CD + 256, 2);
			FMemory::Memcpy(&ExpNowVal, CD + 264, 8);
			FMemory::Memcpy(&ExpMaxVal, CD + 272, 8);
			FMemory::Memcpy(&SkillPt, CD + 288, 4);

			Prof.ClassFlags = static_cast<int32>(ClassVal);
			Prof.School = static_cast<int32>(SchoolVal);
			Prof.HairIdx = static_cast<int32>(HairVal);
			Prof.FaceIdx = static_cast<int32>(FaceVal);
			Prof.HairColor = static_cast<int32>(HairColorVal);
			Prof.Level = FMath::Max<int32>(1, static_cast<int32>(LvVal));
			Prof.Money = MoneyVal;
			Prof.Pow = StatsArr[0];
			Prof.Str = StatsArr[1];
			Prof.Spi = StatsArr[2];
			Prof.Dex = StatsArr[3];
			Prof.IntStat = StatsArr[4];
			Prof.Sta = StatsArr[5];
			Prof.StatsPoint = StatsPt;
			Prof.SkillPoint = static_cast<int32>(SkillPt);
			Prof.AP = APVal;
			Prof.DP = DPVal;
			Prof.ExpNow = ExpNowVal;
			Prof.ExpMax = FMath::Max<int64>(1, ExpMaxVal);

			UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CHAR_PROFILE: Name='%s' Lv=%d School=%d POW=%d STR=%d SPI=%d DEX=%d STM=%d StatPt=%d SkillPt=%d Money=%lld"),
				*Prof.CharName, Prof.Level, Prof.School, Prof.Pow, Prof.Str, Prof.Spi, Prof.Dex, Prof.Sta, Prof.StatsPoint, Prof.SkillPoint, Prof.Money);
			OnCharProfileReceived.Broadcast(Prof);
		}

		// Step 6: Parse initial Quickbars (wSKILLQUICK_ACT, sSKILLQUICK[40], sACTIONQUICK[6]) + tail cross-check
		const int32 QuickBase = (PacketSize == 1006) ? 701 : (53 + (PacketSize - 358));
		if (QuickBase >= 53 + 292 && QuickBase + 222 <= PacketSize)
		{
			uint16 ActiveSlot = 0;
			uint32 NumInven = 0, NumVNInven = 0, NumSkill = 0;
			FMemory::Memcpy(&ActiveSlot, PacketData + QuickBase + 0, 2);
			FMemory::Memcpy(&NumInven, PacketData + QuickBase + 210, 4);
			FMemory::Memcpy(&NumVNInven, PacketData + QuickBase + 214, 4);
			FMemory::Memcpy(&NumSkill, PacketData + QuickBase + 218, 4);

			const bool bTailValid = (PacketSize == 1006) || (NumInven <= 500 && NumSkill <= 500);
			if (bTailValid)
			{
				CachedSkillQuick.Init(FRanQuickbarSkillSlot(), 40);
				int32 BoundSkills = 0;
				for (int32 i = 0; i < 40; ++i)
				{
					const int32 Off = QuickBase + 2 + i * 4;
					uint16 MID = 0xFFFF, SID = 0xFFFF;
					FMemory::Memcpy(&MID, PacketData + Off + 0, 2);
					FMemory::Memcpy(&SID, PacketData + Off + 2, 2);
					if (MID != 0xFFFF && SID != 0xFFFF)
					{
						CachedSkillQuick[i].MainID = static_cast<int32>(MID);
						CachedSkillQuick[i].SubID = static_cast<int32>(SID);
						BoundSkills++;
					}
				}

				CachedActionQuick.Init(FRanQuickbarActionSlot(), 6);
				int32 BoundActions = 0;
				for (int32 i = 0; i < 6; ++i)
				{
					// SACTION_SLOT (8B): +0=wACT, +2..3=pad, +4=wMainID, +6=wSubID
					const int32 Off = QuickBase + 162 + i * 8;
					uint16 Act = 0, MID = 0xFFFF, SID = 0xFFFF;
					FMemory::Memcpy(&Act, PacketData + Off + 0, 2);
					FMemory::Memcpy(&MID, PacketData + Off + 4, 2);
					FMemory::Memcpy(&SID, PacketData + Off + 6, 2);
					if (Act != 0 && MID != 0xFFFF && SID != 0xFFFF)
					{
						CachedActionQuick[i].Act = static_cast<int32>(Act);
						CachedActionQuick[i].MainID = static_cast<int32>(MID);
						CachedActionQuick[i].SubID = static_cast<int32>(SID);
						BoundActions++;
					}
				}

				CachedSkillQuickActive = (ActiveSlot < 40) ? static_cast<int32>(ActiveSlot) : 0;
				LastCharJoinPacketSize = PacketSize;
				LastCharJoinNumInven = static_cast<int32>(NumInven);
				LastCharJoinNumSkill = static_cast<int32>(NumSkill);
				bQuickbarSyncedFromServer = true;

				UE_LOG(LogRanNetBridge, Display,
					TEXT("[RanNetBridge] CHARJOIN_QUICKBAR: Size=%d QuickBase=%d ActiveSlot=%u NumInven=%u NumSkill=%u BoundSkills=%d BoundActions=%d"),
					PacketSize, QuickBase, ActiveSlot, NumInven, NumSkill, BoundSkills, BoundActions);

				OnQuickbarSynced.Broadcast(CachedSkillQuickActive, CachedSkillQuick, CachedActionQuick);
			}
			else
			{
				UE_LOG(LogRanNetBridge, Warning,
					TEXT("[RanNetBridge] CHARJOIN_QUICKBAR skipped: Size=%d QuickBase=%d failed tail sanity (NumInven=%u NumSkill=%u)"),
					PacketSize, QuickBase, NumInven, NumSkill);
			}
		}

		// Tell FieldServer we're ready to receive nearby PCs/Monsters and send movement!
		SendFieldReady();
	}
	else if (MsgType == RAN_MSG_LOBBY_CHAR_PUTON_EX && PacketSize >= 16)
	{
		// #pragma pack(1) SNETLOBBY_CHARPUTON_EX: [0..7]=nmg, [8..11]=int nSlot, [12..13]=MainID, [14..15]=SubID
		int32 SlotIdx = -1;
		uint16 MainID = 0xFFFF, SubID = 0xFFFF;
		FMemory::Memcpy(&SlotIdx, PacketData + 8, 4);
		FMemory::Memcpy(&MainID, PacketData + 12, 2);
		FMemory::Memcpy(&SubID, PacketData + 14, 2);
		if (SlotIdx == 20 && MainID != 0xFFFF && SubID != 0xFFFF)
		{
			bHasHoldItem = true;
			HoldMainID = static_cast<int32>(MainID);
			HoldSubID = static_cast<int32>(SubID);
			OnHoldItemChanged.Broadcast(true, HoldMainID, HoldSubID);
		}
		if (SlotIdx >= 0 && SlotIdx < 24 && MainID != 0xFFFF && SubID != 0xFFFF)
		{
			OnPutOnItemReceived.Broadcast(SlotIdx, static_cast<int32>(MainID), static_cast<int32>(SubID));
		}
	}
	else if (MsgType == RAN_MSG_LOBBY_CHAR_SKILL && PacketSize >= 12)
	{
		uint32 NumSkills = 0;
		FMemory::Memcpy(&NumSkills, PacketData + 8, 4);
		TArray<FRanSkillInfo> Skills;
		if (NumSkills > 0 && PacketSize > 12)
		{
			const int32 Stride = FMath::Max<int32>(18, (PacketSize - 12) / static_cast<int32>(NumSkills));
			const int32 MaxCount = FMath::Min<int32>(NumSkills, (PacketSize - 12) / Stride);
			for (int32 i = 0; i < MaxCount; ++i)
			{
				const int32 Base = 12 + i * Stride;
				uint16 MainID = 0, SubID = 0, Level = 0;
				FMemory::Memcpy(&MainID, PacketData + Base + 0, 2);
				FMemory::Memcpy(&SubID, PacketData + Base + 2, 2);
				FMemory::Memcpy(&Level, PacketData + Base + 8, 2);
				if (MainID != 0xFFFF && SubID != 0xFFFF)
				{
					FRanSkillInfo S;
					S.MainID = MainID;
					S.SubID = SubID;
					S.Level = Level;
					Skills.Add(S);
				}
			}
		}
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] LOBBY_CHAR_SKILL: %d learned skill(s) received"), Skills.Num());
		if (Skills.Num() > 0)
		{
			OnSkillsReceived.Broadcast(Skills);
		}
	}
	else if (MsgType == RAN_MSG_LOBBY_CHAR_ITEM && PacketSize >= 50)
	{
		// SNETLOBBY_INVENITEM (104B): [8..9]=wPosX, [10..11]=wPosY, [12..15]=align pad, [16..17]=MainID, [18..19]=SubID, [48..49]=wTurnNum
		uint16 PosX = 0, PosY = 0, MainID = 0xFFFF, SubID = 0xFFFF, TurnNum = 1;
		FMemory::Memcpy(&PosX, PacketData + 8, 2);
		FMemory::Memcpy(&PosY, PacketData + 10, 2);
		FMemory::Memcpy(&MainID, PacketData + 16, 2);
		FMemory::Memcpy(&SubID, PacketData + 18, 2);
		FMemory::Memcpy(&TurnNum, PacketData + 48, 2);
		if (MainID != 0xFFFF && SubID != 0xFFFF && PosX < 64 && PosY < 64)
		{
			FRanInvenItemInfo Item;
			Item.PosX = PosX;
			Item.PosY = PosY;
			Item.MainID = MainID;
			Item.SubID = SubID;
			Item.TurnNum = FMath::Max<int32>(TurnNum, 1);
			UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] LOBBY_CHAR_ITEM: Slot(%u,%u) Item=(%u,%u) x%d"),
				PosX, PosY, MainID, SubID, Item.TurnNum);
			UpsertCachedInventoryItem(Item);
			OnInvenItemReceived.Broadcast(Item);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_INVEN_DRUG_UPDATE && PacketSize >= 18)
	{
		// SNETPC_INVEN_DRUG_UPDATE (18B): [8..9]=wPosX, [10..11]=wPosY, [12..15]=BOOL bVietnamInven, [16..17]=wTurnNum
		uint16 PosX = 0, PosY = 0, TurnNum = 0;
		int32 bVietnamInven = 0;
		FMemory::Memcpy(&PosX, PacketData + 8, 2);
		FMemory::Memcpy(&PosY, PacketData + 10, 2);
		FMemory::Memcpy(&bVietnamInven, PacketData + 12, 4);
		FMemory::Memcpy(&TurnNum, PacketData + 16, 2);
		if (bVietnamInven == 0)
		{
			if (TurnNum == 0)
			{
				RemoveCachedInventoryItem(PosX, PosY);
			}
			else if (FRanInvenItemInfo* Found = CachedInventory.Find(MakeNativeKey(PosX, PosY)))
			{
				Found->TurnNum = TurnNum;
			}
			OnDrugCountUpdated.Broadcast(PosX, PosY, TurnNum);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_INVEN_INSERT && PacketSize >= 109)
	{
		// SNETPC_INVEN_INSERT: [8..9]=wPosX, [10..11]=wPosY, [16..17]=MainID, [18..19]=SubID, [48..49]=wTurnNum, [104..107]=BOOL bVietnamInven
		uint16 PosX = 0, PosY = 0, MainID = 0xFFFF, SubID = 0xFFFF, TurnNum = 1;
		int32 bVietnamInven = 0;
		FMemory::Memcpy(&PosX, PacketData + 8, 2);
		FMemory::Memcpy(&PosY, PacketData + 10, 2);
		FMemory::Memcpy(&MainID, PacketData + 16, 2);
		FMemory::Memcpy(&SubID, PacketData + 18, 2);
		FMemory::Memcpy(&TurnNum, PacketData + 48, 2);
		FMemory::Memcpy(&bVietnamInven, PacketData + 104, 4);
		if (bVietnamInven == 0 && MainID != 0xFFFF && SubID != 0xFFFF && PosX < 64 && PosY < 64)
		{
			FRanInvenItemInfo Item;
			Item.PosX = PosX;
			Item.PosY = PosY;
			Item.MainID = MainID;
			Item.SubID = SubID;
			Item.TurnNum = FMath::Max<int32>(TurnNum, 1);
			UpsertCachedInventoryItem(Item);
			OnInvenItemReceived.Broadcast(Item);
			if (ActionBindState == ERanActionBindState::AwaitingActionFBAndRelease)
			{
				bGotInvenReturn = true;
				TryCompleteActionBind();
			}
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_INVEN_DELETE && PacketSize >= 16)
	{
		// SNETPC_INVEN_DELETE: [8..9]=wPosX, [10..11]=wPosY, [12..15]=BOOL bVietnamInven
		uint16 PosX = 0, PosY = 0;
		int32 bVietnamInven = 0;
		FMemory::Memcpy(&PosX, PacketData + 8, 2);
		FMemory::Memcpy(&PosY, PacketData + 10, 2);
		FMemory::Memcpy(&bVietnamInven, PacketData + 12, 4);
		if (bVietnamInven == 0)
		{
			RemoveCachedInventoryItem(PosX, PosY);
			OnInvenItemRemoved.Broadcast(static_cast<int32>(PosX), static_cast<int32>(PosY));
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_INVEN_DEL_INSERT && PacketSize >= 112)
	{
		// SNETPC_INVEN_DEL_AND_INSERT: [8..9]=wDelX, [10..11]=wDelY, [12..15]=BOOL bVietnamInven, [16..111]=SINVENITEM sInsert
		uint16 DelX = 0, DelY = 0, InsX = 0, InsY = 0, MainID = 0xFFFF, SubID = 0xFFFF, TurnNum = 1;
		int32 bVietnamInven = 0;
		FMemory::Memcpy(&DelX, PacketData + 8, 2);
		FMemory::Memcpy(&DelY, PacketData + 10, 2);
		FMemory::Memcpy(&bVietnamInven, PacketData + 12, 4);
		FMemory::Memcpy(&InsX, PacketData + 16, 2);
		FMemory::Memcpy(&InsY, PacketData + 18, 2);
		FMemory::Memcpy(&MainID, PacketData + 24, 2);
		FMemory::Memcpy(&SubID, PacketData + 26, 2);
		FMemory::Memcpy(&TurnNum, PacketData + 56, 2);
		if (bVietnamInven == 0)
		{
			RemoveCachedInventoryItem(DelX, DelY);
			OnInvenItemRemoved.Broadcast(static_cast<int32>(DelX), static_cast<int32>(DelY));
			if (MainID != 0xFFFF && SubID != 0xFFFF && InsX < 64 && InsY < 64)
			{
				FRanInvenItemInfo Item;
				Item.PosX = InsX;
				Item.PosY = InsY;
				Item.MainID = MainID;
				Item.SubID = SubID;
				Item.TurnNum = FMath::Max<int32>(TurnNum, 1);
				UpsertCachedInventoryItem(Item);
				OnInvenItemReceived.Broadcast(Item);
				if (ActionBindState == ERanActionBindState::AwaitingActionFBAndRelease)
				{
					bGotInvenReturn = true;
					TryCompleteActionBind();
				}
			}
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_INVEN_ITEM_UPDATE && PacketSize >= 97)
	{
		// SNET_INVEN_ITEM_UPDATE: [8..9]=wPosX, [10..11]=wPosY, [12..91]=SITEMCUSTOM, [92..95]=BOOL bVietnamInven, [96]=bool bChangeID
		uint16 PosX = 0, PosY = 0, MainID = 0xFFFF, SubID = 0xFFFF, TurnNum = 0;
		int32 bVietnamInven = 0;
		FMemory::Memcpy(&PosX, PacketData + 8, 2);
		FMemory::Memcpy(&PosY, PacketData + 10, 2);
		FMemory::Memcpy(&MainID, PacketData + 12, 2);
		FMemory::Memcpy(&SubID, PacketData + 14, 2);
		FMemory::Memcpy(&TurnNum, PacketData + 44, 2);
		FMemory::Memcpy(&bVietnamInven, PacketData + 92, 4);
		const bool bChangeID = (PacketData[96] != 0);
		if (bVietnamInven == 0 && PosX < 64 && PosY < 64)
		{
			FRanInvenItemInfo* Existing = CachedInventory.Find(MakeNativeKey(PosX, PosY));
			if (TurnNum == 0)
			{
				RemoveCachedInventoryItem(PosX, PosY);
				OnInvenItemRemoved.Broadcast(static_cast<int32>(PosX), static_cast<int32>(PosY));
			}
			else if (bChangeID || !Existing)
			{
				if (MainID != 0xFFFF && SubID != 0xFFFF)
				{
					FRanInvenItemInfo Item;
					Item.PosX = PosX;
					Item.PosY = PosY;
					Item.MainID = MainID;
					Item.SubID = SubID;
					Item.TurnNum = FMath::Max<int32>(TurnNum, 1);
					UpsertCachedInventoryItem(Item);
					OnInvenItemReceived.Broadcast(Item);
				}
			}
			else
			{
				Existing->TurnNum = TurnNum;
				OnDrugCountUpdated.Broadcast(static_cast<int32>(PosX), static_cast<int32>(PosY), static_cast<int32>(TurnNum));
			}
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_PUTON_RELEASE && PacketSize >= 13)
	{
		// SNETPC_PUTON_RELEASE: [8..11]=int32 emSlot, [12]=bool bRefresh
		int32 SlotIdx = -1;
		FMemory::Memcpy(&SlotIdx, PacketData + 8, 4);
		if (SlotIdx == 20)
		{
			bHasHoldItem = false;
			HoldMainID = -1;
			HoldSubID = -1;
			OnHoldItemChanged.Broadcast(false, -1, -1);
			if (ActionBindState == ERanActionBindState::AwaitingActionFBAndRelease)
			{
				bGotHoldRelease = true;
				TryCompleteActionBind();
			}
		}
		else if (SlotIdx >= 0 && SlotIdx < 20)
		{
			OnPutOnItemReleased.Broadcast(SlotIdx);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_PUTON_UPDATE && PacketSize >= 96)
	{
		// SNETPC_PUTON_UPDATE: [8..11]=emSlotRelease, [12..15]=emSlot, [16..95]=SITEMCUSTOM ([16..17]=MainID, [18..19]=SubID)
		int32 ReleaseSlot = -1, SlotIdx = -1;
		uint16 MainID = 0xFFFF, SubID = 0xFFFF;
		FMemory::Memcpy(&ReleaseSlot, PacketData + 8, 4);
		FMemory::Memcpy(&SlotIdx, PacketData + 12, 4);
		FMemory::Memcpy(&MainID, PacketData + 16, 2);
		FMemory::Memcpy(&SubID, PacketData + 18, 2);

		if (ReleaseSlot == 20 && SlotIdx != 20)
		{
			bHasHoldItem = false;
			HoldMainID = -1;
			HoldSubID = -1;
			OnHoldItemChanged.Broadcast(false, -1, -1);
		}
		else if (ReleaseSlot >= 0 && ReleaseSlot < 20 && ReleaseSlot != SlotIdx)
		{
			OnPutOnItemReleased.Broadcast(ReleaseSlot);
		}

		if (SlotIdx == 20)
		{
			const bool bValidHold = (MainID != 0xFFFF && SubID != 0xFFFF);
			bHasHoldItem = bValidHold;
			HoldMainID = bValidHold ? static_cast<int32>(MainID) : -1;
			HoldSubID = bValidHold ? static_cast<int32>(SubID) : -1;
			OnHoldItemChanged.Broadcast(bHasHoldItem, HoldMainID, HoldSubID);

			if (bValidHold && ActionBindState == ERanActionBindState::AwaitingPutOnHold)
			{
				if (PendingActionBindSlot >= 0 && PendingActionBindSlot < 6)
				{
					ActionBindState = ERanActionBindState::AwaitingActionFBAndRelease;
					bGotActionFB = false;
					bGotHoldRelease = false;
					bGotInvenReturn = false;
					ActionBindArmTimeSec = FPlatformTime::Seconds();

					uint8 Body[4] = {};
					const uint16 WSlot = static_cast<uint16>(PendingActionBindSlot);
					const uint16 WAct = 1; // EMACT_SLOT_DRUG
					FMemory::Memcpy(Body + 0, &WSlot, 2);
					FMemory::Memcpy(Body + 2, &WAct, 2);
					if (!SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_ACTIONQ_SET, Body, sizeof(Body)))
					{
						ActionBindState = ERanActionBindState::Idle;
						PendingActionBindSlot = -1;
						PendingSwap.Reset();
					}
				}
				else
				{
					ActionBindState = ERanActionBindState::Idle;
					PendingActionBindSlot = -1;
					PendingSwap.Reset();
				}
			}
		}
		else if (SlotIdx >= 0 && SlotIdx < 20)
		{
			if (MainID != 0xFFFF && SubID != 0xFFFF)
			{
				OnPutOnItemReceived.Broadcast(SlotIdx, static_cast<int32>(MainID), static_cast<int32>(SubID));
			}
			else
			{
				OnPutOnItemReleased.Broadcast(SlotIdx);
			}
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_HOLD_FB && PacketSize >= 16)
	{
		// SNETPC_REQ_HOLD_FB: [8..11]=emHoldMsg, [12..15]=emHoldFB
		int32 HoldMsg = 0, HoldFB = 0;
		FMemory::Memcpy(&HoldMsg, PacketData + 8, 4);
		FMemory::Memcpy(&HoldFB, PacketData + 12, 4);
		if (HoldMsg == RAN_MSG_GCTRL_REQ_INVEN_TO_HOLD && HoldFB != 1)
		{
			if (ActionBindState == ERanActionBindState::AwaitingPutOnHold)
			{
				UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] REQ_HOLD_FB cancelled ActionBind: Msg=%d FB=%d"), HoldMsg, HoldFB);
				ActionBindState = ERanActionBindState::Idle;
				PendingActionBindSlot = -1;
				bGotActionFB = false;
				bGotHoldRelease = false;
				bGotInvenReturn = false;
				PendingSwap.Reset();
				const FString Msg = TEXT("[QuickBar] ไม่สามารถหยิบไอเท็มขึ้นมือได้");
				SetStatus(Msg);
				OnQuickbarNotice.Broadcast(Msg);
			}
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_SKILLQ_FB && PacketSize >= 14)
	{
		// SNETPC_REQ_SKILLQUICK_FB: [8..9]=wSLOT, [10..11]=MainID, [12..13]=SubID
		uint16 WSlot = 0, MainID = 0xFFFF, SubID = 0xFFFF;
		FMemory::Memcpy(&WSlot, PacketData + 8, 2);
		FMemory::Memcpy(&MainID, PacketData + 10, 2);
		FMemory::Memcpy(&SubID, PacketData + 12, 2);

		const int32 Slot = static_cast<int32>(WSlot);
		const bool bValidSkill = (MainID != 0xFFFF && SubID != 0xFFFF);
		const int32 MID = bValidSkill ? static_cast<int32>(MainID) : -1;
		const int32 SID = bValidSkill ? static_cast<int32>(SubID) : -1;
		if (CachedSkillQuick.IsValidIndex(Slot))
		{
			CachedSkillQuick[Slot].MainID = MID;
			CachedSkillQuick[Slot].SubID = SID;
		}
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] REQ_SKILLQ_FB: Slot=%d Skill=(%d,%d)"), Slot, MID, SID);
		OnSkillQuickUpdated.Broadcast(Slot, MID, SID);
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_ACTIONQ_FB && PacketSize >= 18)
	{
		// SNETPC_REQ_ACTIONQUICK_FB: [8..9]=wSLOT, [10..11]=wACT, [12..13]=pad, [14..15]=MainID, [16..17]=SubID
		uint16 WSlot = 0, WAct = 0, MainID = 0xFFFF, SubID = 0xFFFF;
		FMemory::Memcpy(&WSlot, PacketData + 8, 2);
		FMemory::Memcpy(&WAct, PacketData + 10, 2);
		FMemory::Memcpy(&MainID, PacketData + 14, 2);
		FMemory::Memcpy(&SubID, PacketData + 16, 2);

		const int32 Slot = static_cast<int32>(WSlot);
		const bool bValidAction = (WAct != 0 && MainID != 0xFFFF && SubID != 0xFFFF);
		const int32 Act = bValidAction ? static_cast<int32>(WAct) : 0;
		const int32 MID = bValidAction ? static_cast<int32>(MainID) : -1;
		const int32 SID = bValidAction ? static_cast<int32>(SubID) : -1;
		if (CachedActionQuick.IsValidIndex(Slot))
		{
			CachedActionQuick[Slot].Act = Act;
			CachedActionQuick[Slot].MainID = MID;
			CachedActionQuick[Slot].SubID = SID;
		}
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] REQ_ACTIONQ_FB: Slot=%d Act=%d Item=(%d,%d)"), Slot, Act, MID, SID);
		OnActionQuickUpdated.Broadcast(Slot, Act, MID, SID);

		if (ActionBindState == ERanActionBindState::AwaitingActionFBAndRelease)
		{
			bGotActionFB = true;
			TryCompleteActionBind();
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_SKILL_FB && PacketSize >= 12)
	{
		int32 FbCode = 0;
		char NameBuf[34] = {};
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		if (PacketSize >= 45) FMemory::Memcpy(NameBuf, PacketData + 12, 33);
		OnSkillFeedback.Broadcast(FbCode, ANSI_TO_TCHAR(NameBuf));
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_SKILL_BRD && PacketSize >= 34)
	{
		int32 CasterCrow = 0;
		uint32 CasterID = 0;
		uint16 SkillMain = 0, SkillSub = 0;
		float TX = 0.f, TY = 0.f, TZ = 0.f;
		FMemory::Memcpy(&CasterCrow, PacketData + 8, 4);
		FMemory::Memcpy(&CasterID, PacketData + 12, 4);
		FMemory::Memcpy(&SkillMain, PacketData + 16, 2);
		FMemory::Memcpy(&SkillSub, PacketData + 18, 2);
		FMemory::Memcpy(&TX, PacketData + 22, 4);
		FMemory::Memcpy(&TY, PacketData + 26, 4);
		FMemory::Memcpy(&TZ, PacketData + 30, 4);
		OnSkillBroadcast.Broadcast(CasterCrow, static_cast<int32>(CasterID), SkillMain, SkillSub, FVector(TX, TY, TZ));
	}
	else if ((MsgType == RAN_MSG_GCTRL_REQ_GATEOUT_FB || MsgType == RAN_MSG_GCTRL_REQ_RECALL_FB) && PacketSize >= 28)
	{
		// #pragma pack(1) SNETREQ_GATEOUT_FB / SNETPC_REQ_RECALL_FB:
		// [8..11]=emFB (0=OK), [12..13]=MapMain, [14..15]=MapSub, [16..27]=vPos(x,y,z)
		int32 FbCode = 0;
		uint16 NewMapMain = 0, NewMapSub = 0;
		float NX = 0.f, NY = 0.f, NZ = 0.f;
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		FMemory::Memcpy(&NewMapMain, PacketData + 12, 2);
		FMemory::Memcpy(&NewMapSub, PacketData + 14, 2);
		FMemory::Memcpy(&NX, PacketData + 16, 4);
		FMemory::Memcpy(&NY, PacketData + 20, 4);
		FMemory::Memcpy(&NZ, PacketData + 24, 4);

		const FVector NewRanPos(NX, NY, NZ);
		if (FbCode == 0)
		{
			NearbyCrowCount = 0;
			NearbyPlayerCount = 0;
			RemotePlayers.Empty();
			LastRanWorldPos = NewRanPos;
			SetStatus(FString::Printf(TEXT("MAP WARP OK -> %s (%u,%u) Pos=(%.1f, %.1f, %.1f)"),
				*GetRanMapName(NewMapMain, NewMapSub), NewMapMain, NewMapSub, NX, NY, NZ));
			OnMapChanged.Broadcast(static_cast<int32>(NewMapMain), static_cast<int32>(NewMapSub), NewRanPos, FbCode);
			// Notify FieldServer we landed on the new map so new entities stream in immediately!
			SendFieldReady();
		}
		else
		{
			SetStatus(FString::Printf(TEXT("Gate Warp Feedback: code=%d"), FbCode));
			OnMapChanged.Broadcast(static_cast<int32>(NewMapMain), static_cast<int32>(NewMapSub), NewRanPos, FbCode);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_DROP_CROW && PacketSize >= 36)
	{
		// SNETDROP_CROW -> SDROP_CROW at offset 8:
		// [8..9]=NativeMain, [10..11]=NativeSub, [12..15]=MapID, [16..19]=dwCeID, [20..23]=dwGlobID, [24..35]=vPos
		// [80..83]=dwNowHP, [84..85]=wNowMP
		uint16 NatMain = 0, NatSub = 0;
		uint32 GlobID = 0;
		float CX = 0.f, CY = 0.f, CZ = 0.f;
		uint32 NowHP = 0;
		uint16 NowMP = 0;
		FMemory::Memcpy(&NatMain, PacketData + 8, 2);
		FMemory::Memcpy(&NatSub, PacketData + 10, 2);
		FMemory::Memcpy(&GlobID, PacketData + 20, 4);
		FMemory::Memcpy(&CX, PacketData + 24, 4);
		FMemory::Memcpy(&CY, PacketData + 28, 4);
		FMemory::Memcpy(&CZ, PacketData + 32, 4);
		if (PacketSize >= 86)
		{
			FMemory::Memcpy(&NowHP, PacketData + 80, 4);
			FMemory::Memcpy(&NowMP, PacketData + 84, 2);
		}

		FRanCrowInfo Crow;
		Crow.GlobID = static_cast<int32>(GlobID);
		Crow.NativeMainID = static_cast<int32>(NatMain);
		Crow.NativeSubID = static_cast<int32>(NatSub);
		Crow.RanPos = FVector(CX, CY, CZ);
		Crow.NowHP = static_cast<int32>(NowHP);
		Crow.NowMP = static_cast<int32>(NowMP);

		NearbyCrowCount++;
		if (NearbyCrowCount <= 10)
		{
			SetStatus(FString::Printf(TEXT("DROP_CROW #%d: Native=(%u,%u) GlobID=%u HP=%u Pos=(%.1f, %.1f, %.1f)"),
				NearbyCrowCount, NatMain, NatSub, GlobID, NowHP, CX, CY, CZ));
		}
		OnCrowSpawned.Broadcast(Crow);
	}
	else if (MsgType == RAN_MSG_GCTRL_DROP_PC && PacketSize >= 191)
	{
		// SNETDROP_PC: [0..7]=NET_MSG_GENERIC, [8..]=SDROP_CHAR
		// ServerField x64 MSVC default: sizeof(SEventState)=48 (alignof(CTime)=8) -> PacketSize=1872 (>= 1868)
		// ServerField x86 MSVC default: sizeof(SEventState)=40 (alignof(CTime)=4) -> PacketSize=1864 (>= 1856)
		// Packed (#pragma pack(1)): PacketSize=1778 (< 1850)
		const bool bX64Default = (PacketSize >= 1868);
		const bool bX86Default = (PacketSize >= 1856 && PacketSize < 1868);
		const bool bDefaultAligned = (bX64Default || bX86Default);
		const TCHAR* AlignModeStr = bX64Default
			? TEXT("MSVC_x64_Default")
			: (bX86Default ? TEXT("MSVC_x86_Default") : TEXT("Pack1"));
		auto ReadVal = [&](int32 Off, auto& OutVal) -> bool
		{
			if (Off >= 0 && Off + static_cast<int32>(sizeof(OutVal)) <= PacketSize)
			{
				FMemory::Memcpy(&OutVal, PacketData + Off, sizeof(OutVal));
				return true;
			}
			return false;
		};
		auto DecodeRanStr = [&](int32 Off, int32 MaxBytes) -> FString
		{
			FString S;
			for (int32 i = 0; i < MaxBytes && (Off + i) < PacketSize; ++i)
			{
				const uint8 Ch = PacketData[Off + i];
				if (Ch == 0) break;
				if (Ch >= 0xA1 && Ch <= 0xFB) S.AppendChar(static_cast<TCHAR>(0x0E00 + (Ch - 0xA0)));
				else if (Ch >= 0x20 && Ch < 0x7F) S.AppendChar(static_cast<TCHAR>(Ch));
			}
			return S;
		};

		const int32 OffName        = 8;
		const int32 OffClass       = bDefaultAligned ? 48 : 45;
		const int32 OffSchool      = bDefaultAligned ? 52 : 49;
		const int32 OffHair        = bDefaultAligned ? 54 : 51;
		const int32 OffHairColor   = bDefaultAligned ? 56 : 53;
		const int32 OffFace        = bDefaultAligned ? 58 : 55;
		const int32 OffSex         = bDefaultAligned ? 60 : 57;
		const int32 OffLevel       = bDefaultAligned ? 72 : 67;
		const int32 OffGuild       = bDefaultAligned ? 80 : 73;
		const int32 OffClubName    = bDefaultAligned ? 88 : 81;
		const int32 OffGuildMark   = bDefaultAligned ? 124 : 114;
		const int32 OffParty       = bDefaultAligned ? 168 : 155;
		const int32 OffHP          = bDefaultAligned ? 176 : 163;
		const int32 OffGaeaID      = bDefaultAligned ? 180 : 167;
		const int32 OffPos         = bDefaultAligned ? 192 : 179;
		const int32 OffAction      = bDefaultAligned ? 216 : 203;
		const int32 OffActState    = bDefaultAligned ? 220 : 207;
		const int32 OffPutOn       = bX64Default ? 800  : (bX86Default ? 792  : 746);
		const int32 PutOnStride    = bDefaultAligned ? 28 : 27;
		const int32 OffVehicle     = bX64Default ? 1360 : (bX86Default ? 1352 : 1286);
		const int32 OffVehicleType = bX64Default ? 1364 : (bX86Default ? 1356 : 1290);
		const int32 OffItemShop    = bX64Default ? 1596 : (bX86Default ? 1588 : 1515);
		const int32 OffUseArmSub   = bX64Default ? 1600 : (bX86Default ? 1592 : 1516);
		const int32 OffAniSubType  = bX64Default ? 1736 : (bX86Default ? 1728 : 1648);
		const int32 OffScaleRange  = bX64Default ? 1740 : (bX86Default ? 1732 : 1652);

		uint32 ClassVal = 0, GuildVal = 0, GuildMarkVal = 0, PartyVal = 0xFFFFFFFFu, GaeaID = 0, ActStateVal = 0, AniSubVal = 0;
		uint16 SchoolVal = 0, HairVal = 0, HairColorVal = 0, FaceVal = 0, SexVal = 1, Level = 1, HPNow = 100, HPMax = 100;
		int32 ActionVal = 0, VehicleBool = 0, VehicleTypeVal = -1, UseArmSubVal = 0;
		float PX = 0.f, PY = 0.f, PZ = 0.f, ScaleVal = 1.0f;
		uint8 ItemShopOpenByte = 0;

		ReadVal(OffClass, ClassVal);
		ReadVal(OffSchool, SchoolVal);
		ReadVal(OffHair, HairVal);
		ReadVal(OffHairColor, HairColorVal);
		ReadVal(OffFace, FaceVal);
		ReadVal(OffSex, SexVal);
		ReadVal(OffLevel, Level);
		ReadVal(OffGuild, GuildVal);
		ReadVal(OffGuildMark, GuildMarkVal);
		ReadVal(OffParty, PartyVal);
		ReadVal(OffHP, HPNow);
		ReadVal(OffHP + 2, HPMax);
		ReadVal(OffGaeaID, GaeaID);
		ReadVal(OffPos + 0, PX);
		ReadVal(OffPos + 4, PY);
		ReadVal(OffPos + 8, PZ);
		ReadVal(OffAction, ActionVal);
		ReadVal(OffActState, ActStateVal);
		ReadVal(OffVehicle, VehicleBool);
		ReadVal(OffVehicleType, VehicleTypeVal);
		ReadVal(OffItemShop, ItemShopOpenByte);
		ReadVal(OffUseArmSub, UseArmSubVal);
		ReadVal(OffAniSubType, AniSubVal);
		ReadVal(OffScaleRange, ScaleVal);

		FRanRemotePlayerInfo Info;
		Info.GaeaID = static_cast<int32>(GaeaID);
		Info.PlayerName = DecodeRanStr(OffName, 32);
		Info.Level = FMath::Max<int32>(1, static_cast<int32>(Level));
		Info.RanPos = FVector(PX, PY, PZ);
		Info.ClassFlags = static_cast<int32>(ClassVal);
		if (Info.ClassFlags == 0 && SexVal == 0)
		{
			Info.ClassFlags = 0x0080; // Fallback female flag if emClass was zero
		}
		Info.School = static_cast<int32>(SchoolVal);
		Info.HairIdx = static_cast<int32>(HairVal);
		Info.HairColor = static_cast<int32>(HairColorVal);
		Info.FaceIdx = static_cast<int32>(FaceVal);
		Info.ClubID = static_cast<int32>(GuildVal);
		Info.ClubName = DecodeRanStr(OffClubName, 32);
		Info.ClubMarkVer = static_cast<int32>(GuildMarkVal);
		Info.PartyID = (PartyVal == 0xFFFFFFFFu) ? -1 : static_cast<int32>(PartyVal);
		Info.HPNow = static_cast<int32>(HPNow);
		Info.HPMax = FMath::Max<int32>(1, static_cast<int32>(HPMax));
		Info.Action = ActionVal;
		Info.ActState = static_cast<int32>(ActStateVal);
		Info.AniSubType = static_cast<int32>(AniSubVal);
		Info.bVehicle = (VehicleBool != 0);
		Info.VehicleType = VehicleTypeVal;
		Info.bUseArmSub = (UseArmSubVal != 0);
		Info.bPrivateMarketOpen = (ItemShopOpenByte != 0);
		if (Info.bPrivateMarketOpen)
		{
			Info.MarketTitle = Info.PlayerName.IsEmpty() ? TEXT("ร้านตั้งแผง") : FString::Printf(TEXT("ร้านของ %s"), *Info.PlayerName);
		}
		Info.ScaleRange = (ScaleVal >= 0.5f && ScaleVal <= 1.8f) ? ScaleVal : 1.0f;

		FString EquippedSummary;
		for (int32 s = 0; s < 20; ++s)
		{
			const int32 Base = OffPutOn + s * PutOnStride;
			if (Base + PutOnStride > PacketSize) break;
			uint16 MID = 0xFFFF, SID = 0xFFFF, DisM = 0xFFFF, DisS = 0xFFFF;
			uint8 Grade = PacketData[Base + 20];
			FMemory::Memcpy(&MID, PacketData + Base + 0, 2);
			FMemory::Memcpy(&SID, PacketData + Base + 2, 2);
			FMemory::Memcpy(&DisM, PacketData + Base + 4, 2);
			FMemory::Memcpy(&DisS, PacketData + Base + 6, 2);
			Info.PutOnMainIDs[s] = (MID != 0xFFFF && SID != 0xFFFF) ? static_cast<int32>(MID) : -1;
			Info.PutOnSubIDs[s] = (MID != 0xFFFF && SID != 0xFFFF) ? static_cast<int32>(SID) : -1;
			Info.PutOnDisguiseMainIDs[s] = (DisM != 0xFFFF && DisS != 0xFFFF) ? static_cast<int32>(DisM) : -1;
			Info.PutOnDisguiseSubIDs[s] = (DisM != 0xFFFF && DisS != 0xFFFF) ? static_cast<int32>(DisS) : -1;
			Info.PutOnGrades[s] = static_cast<int32>(Grade);
			if (Info.PutOnMainIDs[s] >= 0 || Info.PutOnDisguiseMainIDs[s] >= 0)
			{
				EquippedSummary += FString::Printf(TEXT("[%d:(%d,%d)/D(%d,%d)+%d] "),
					s, Info.PutOnMainIDs[s], Info.PutOnSubIDs[s], Info.PutOnDisguiseMainIDs[s], Info.PutOnDisguiseSubIDs[s], Info.PutOnGrades[s]);
			}
		}

		RemotePlayers.Add(Info.GaeaID, Info);
		NearbyPlayerCount++;

		if (!bLoggedFirstDropPc)
		{
			bLoggedFirstDropPc = true;
			FString HexHead;
			const int32 DumpLen = FMath::Min(PacketSize, 72);
			for (int32 i = 0; i < DumpLen; ++i)
			{
				HexHead += FString::Printf(TEXT("%02X"), PacketData[i]);
				if ((i & 3) == 3 && i + 1 < DumpLen) HexHead += TEXT(" ");
			}
			UE_LOG(LogRanNetBridge, Display,
				TEXT("[RanNetBridge] FIRST DROP_PC Diagnostic: Size=%d Mode=%s GaeaID=%d Name='%s' emClass=0x%X Female=%d School=%d Hair=%d Face=%d HairColor=%d Lv=%d HP=%d/%d bVehicle=%d VehType=%d bItemShopOpen=%d AniSub=%d Scale=%.2f Club='%s'(%d) PutOn=%s"),
				PacketSize, AlignModeStr,
				Info.GaeaID, *Info.PlayerName, Info.ClassFlags, Info.IsFemale() ? 1 : 0,
				Info.School, Info.HairIdx, Info.FaceIdx, Info.HairColor, Info.Level, Info.HPNow, Info.HPMax,
				Info.bVehicle ? 1 : 0, Info.VehicleType, Info.bPrivateMarketOpen ? 1 : 0,
				Info.AniSubType, Info.ScaleRange, *Info.ClubName, Info.ClubID,
				EquippedSummary.IsEmpty() ? TEXT("None") : *EquippedSummary);
			UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] FIRST DROP_PC Hex[0..%d]: %s"), DumpLen - 1, *HexHead);
		}

		SetStatus(FString::Printf(TEXT("DROP_PC #%d: '%s' (Lv.%d, GaeaID=%d, Class=0x%X, Female=%d) Pos=(%.1f,%.1f,%.1f)"),
			NearbyPlayerCount, *Info.PlayerName, Info.Level, Info.GaeaID, Info.ClassFlags, Info.IsFemale() ? 1 : 0, PX, PY, PZ));
		OnPlayerSpawned.Broadcast(Info.PlayerName);
		OnRemotePlayerSpawned.Broadcast(Info);
	}
	else if (MsgType == RAN_MSG_GCTRL_CROW_MOVETO && PacketSize >= 40)
	{
		// #pragma pack(1) SNETCROW_MOVETO: [8..11]=dwGlobID, [16..27]=vCurPos, [28..39]=vTarPos
		uint32 GlobID = 0;
		float CX = 0.f, CY = 0.f, CZ = 0.f, TX = 0.f, TY = 0.f, TZ = 0.f;
		FMemory::Memcpy(&GlobID, PacketData + 8, 4);
		FMemory::Memcpy(&CX, PacketData + 16, 4);
		FMemory::Memcpy(&CY, PacketData + 20, 4);
		FMemory::Memcpy(&CZ, PacketData + 24, 4);
		FMemory::Memcpy(&TX, PacketData + 28, 4);
		FMemory::Memcpy(&TY, PacketData + 32, 4);
		FMemory::Memcpy(&TZ, PacketData + 36, 4);

		OnCrowMoved.Broadcast(static_cast<int32>(GlobID), FVector(CX, CY, CZ), FVector(TX, TY, TZ));
	}
	else if ((MsgType == RAN_MSG_GCTRL_CROW_ATTACK || MsgType == RAN_MSG_GCTRL_CROW_SKILL) && PacketSize >= 20)
	{
		// #pragma pack(1) SNETCROW_ATTACK: [8..11]=dwGlobID, [12..15]=emTarCrow, [16..19]=dwTarID, [20..23]=dwAType
		uint32 GlobID = 0, TarID = 0, AType = (MsgType == RAN_MSG_GCTRL_CROW_SKILL) ? 1u : 0u;
		int32 TarCrow = 0;
		FMemory::Memcpy(&GlobID, PacketData + 8, 4);
		FMemory::Memcpy(&TarCrow, PacketData + 12, 4);
		FMemory::Memcpy(&TarID, PacketData + 16, 4);
		if (PacketSize >= 24 && MsgType == RAN_MSG_GCTRL_CROW_ATTACK)
		{
			FMemory::Memcpy(&AType, PacketData + 20, 4);
		}
		OnCrowAttacked.Broadcast(static_cast<int32>(GlobID), TarCrow, static_cast<int32>(TarID), static_cast<int32>(AType));
	}
	else if (MsgType == RAN_MSG_CHAT_FB && PacketSize >= 147)
	{
		// NET_CHAT_FB: [8..11]=emType, [12..45]=szName[34], [46..146]=szChatMsg[101]
		int32 ChatType = 0;
		char NameBuf[35] = {};
		char MsgBuf[102] = {};
		FMemory::Memcpy(&ChatType, PacketData + 8, 4);
		FMemory::Memcpy(NameBuf, PacketData + 12, 34);
		FMemory::Memcpy(MsgBuf, PacketData + 46, 101);

		const FString Sender = UTF8_TO_TCHAR(NameBuf);
		const FString ChatText = UTF8_TO_TCHAR(MsgBuf);
		SetStatus(FString::Printf(TEXT("[Chat] %s: %s"), *Sender, *ChatText));
		OnChatReceived.Broadcast(ChatType, Sender, ChatText);
	}
	else if (MsgType == RAN_MSG_GCTRL_ATTACK_DAMAGE && PacketSize >= 20)
	{
		// #pragma pack(1) SNETPC_ATTACK_DAMAGE: [8..11]=emTarCrow, [12..15]=dwTarID, [16..19]=nDamage, [20..23]=dwDamageFlag
		int32 CrowType = 0, Damage = 0, DamageFlag = 0;
		uint32 TarID = 0;
		FMemory::Memcpy(&CrowType, PacketData + 8, 4);
		FMemory::Memcpy(&TarID, PacketData + 12, 4);
		FMemory::Memcpy(&Damage, PacketData + 16, 4);
		if (PacketSize >= 24)
		{
			FMemory::Memcpy(&DamageFlag, PacketData + 20, 4);
		}
		SetStatus(FString::Printf(TEXT("HIT! Target(%d,#%u) Damage=%d Flag=0x%X"), CrowType, TarID, Damage, DamageFlag));
		OnDamageReceived.Broadcast(CrowType, static_cast<int32>(TarID), Damage);
		OnDamageFlagReceived.Broadcast(CrowType, static_cast<int32>(TarID), Damage, DamageFlag);
	}
	else if (MsgType == RAN_MSG_GCTRL_ATTACK_DAMAGE_BRD && PacketSize >= 24)
	{
		// #pragma pack(1) SNETPC_ATTACK_DAMAGE_BRD: [8..11]=dwGaeaID, [12..15]=emTarCrow, [16..19]=dwTarID, [20..23]=nDamage, [24..27]=dwDamageFlag
		int32 CrowType = 0, Damage = 0, DamageFlag = 0;
		uint32 TarID = 0;
		FMemory::Memcpy(&CrowType, PacketData + 12, 4);
		FMemory::Memcpy(&TarID, PacketData + 16, 4);
		FMemory::Memcpy(&Damage, PacketData + 20, 4);
		if (PacketSize >= 28)
		{
			FMemory::Memcpy(&DamageFlag, PacketData + 24, 4);
		}
		OnDamageReceived.Broadcast(CrowType, static_cast<int32>(TarID), Damage);
		OnDamageFlagReceived.Broadcast(CrowType, static_cast<int32>(TarID), Damage, DamageFlag);
	}
	else if (MsgType == RAN_MSG_GCTRL_ATTACK_AVOID && PacketSize >= 16)
	{
		int32 CrowType = 0;
		uint32 TarID = 0;
		FMemory::Memcpy(&CrowType, PacketData + 8, 4);
		FMemory::Memcpy(&TarID, PacketData + 12, 4);
		OnAttackAvoided.Broadcast(CrowType, static_cast<int32>(TarID));
	}
	else if (MsgType == RAN_MSG_GCTRL_ATTACK_AVOID_BRD && PacketSize >= 20)
	{
		int32 CrowType = 0;
		uint32 TarID = 0;
		FMemory::Memcpy(&CrowType, PacketData + 12, 4);
		FMemory::Memcpy(&TarID, PacketData + 16, 4);
		OnAttackAvoided.Broadcast(CrowType, static_cast<int32>(TarID));
	}
	else if (MsgType == RAN_MSG_GCTRL_CROW_DAMAGE && PacketSize >= 28)
	{
		// #pragma pack(1) SNETCROW_DAMAGE: [8..11]=dwGlobID, [12..15]=emTarCrow, [16..19]=dwTarID, [20..23]=nDamage, [24..27]=dwNowHP, [28..31]=dwDamageFlag
		uint32 CrowGlobID = 0, TarID = 0, NowHP = 0, DmgFlag = 0;
		int32 TarCrow = 0, Damage = 0;
		FMemory::Memcpy(&CrowGlobID, PacketData + 8, 4);
		FMemory::Memcpy(&TarCrow, PacketData + 12, 4);
		FMemory::Memcpy(&TarID, PacketData + 16, 4);
		FMemory::Memcpy(&Damage, PacketData + 20, 4);
		FMemory::Memcpy(&NowHP, PacketData + 24, 4);
		if (PacketSize >= 32)
		{
			FMemory::Memcpy(&DmgFlag, PacketData + 28, 4);
		}
		OnCrowDamaged.Broadcast(static_cast<int32>(CrowGlobID), Damage, static_cast<int32>(NowHP), static_cast<int32>(DmgFlag));
	}
	else if (MsgType == RAN_MSG_GCTRL_CROW_AVOID && PacketSize >= 20)
	{
		int32 TarCrow = 0;
		uint32 TarID = 0;
		FMemory::Memcpy(&TarCrow, PacketData + 12, 4);
		FMemory::Memcpy(&TarID, PacketData + 16, 4);
		OnAttackAvoided.Broadcast(TarCrow, static_cast<int32>(TarID));
	}
	else if (MsgType == RAN_MSG_GCTRL_UPDATE_STATE && PacketSize >= 24)
	{
		// #pragma pack(1) SNETPC_UPDATE_STATE (plain unencoded in Juver2010):
		// [8..11]=sHP(wNow,wMax), [12..15]=sMP, [16..19]=sSP, [20..23]=sCP, [24]=bSafeTime
		uint16 HPNow = 0, HPMax = 100, MPNow = 0, MPMax = 100, SPNow = 0, SPMax = 100, CPNow = 0, CPMax = 100;
		FMemory::Memcpy(&HPNow, PacketData + 8, 2);
		FMemory::Memcpy(&HPMax, PacketData + 10, 2);
		FMemory::Memcpy(&MPNow, PacketData + 12, 2);
		FMemory::Memcpy(&MPMax, PacketData + 14, 2);
		FMemory::Memcpy(&SPNow, PacketData + 16, 2);
		FMemory::Memcpy(&SPMax, PacketData + 18, 2);
		FMemory::Memcpy(&CPNow, PacketData + 20, 2);
		FMemory::Memcpy(&CPMax, PacketData + 22, 2);

		FRanPlayerVitals Vitals;
		Vitals.HP = HPNow;
		Vitals.MaxHP = FMath::Max<int32>(HPMax, 1);
		Vitals.MP = MPNow;
		Vitals.MaxMP = FMath::Max<int32>(MPMax, 1);
		Vitals.SP = SPNow;
		Vitals.MaxSP = FMath::Max<int32>(SPMax, 1);
		Vitals.CP = CPNow;
		Vitals.MaxCP = FMath::Max<int32>(CPMax, 1);
		Vitals.bSafeTime = (PacketSize >= 25) ? (PacketData[24] != 0) : false;

		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] UPDATE_STATE: HP=%d/%d MP=%d/%d SP=%d/%d CP=%d/%d"),
			Vitals.HP, Vitals.MaxHP, Vitals.MP, Vitals.MaxMP, Vitals.SP, Vitals.MaxSP, Vitals.CP, Vitals.MaxCP);
		OnVitalsUpdated.Broadcast(Vitals);
	}
	else if (MsgType == RAN_MSG_GCTRL_UPDATE_STATE_BRD && PacketSize >= 16)
	{
		uint32 TargetGaeaID = 0;
		uint16 HPNow = 0, HPMax = 100;
		FMemory::Memcpy(&TargetGaeaID, PacketData + 8, 4);
		FMemory::Memcpy(&HPNow, PacketData + 12, 2);
		FMemory::Memcpy(&HPMax, PacketData + 14, 2);
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(TargetGaeaID)))
		{
			RP->HPNow = HPNow;
			RP->HPMax = FMath::Max<int32>(HPMax, 1);
		}
		OnRemotePlayerHPUpdated.Broadcast(static_cast<int32>(TargetGaeaID), HPNow, FMath::Max<int32>(HPMax, 1));
	}
	else if (MsgType == RAN_MSG_GCTRL_ATTACK_BRD && PacketSize >= 24)
	{
		// #pragma pack(1) SNETPC_ATTACK_BRD: [8..11]=dwGaeaID, [12..15]=emTarCrow, [16..19]=dwTarID, [20..23]=dwAniSel
		uint32 AttackerGaeaID = 0, TarID = 0, AniSel = 0;
		int32 TarCrow = 2;
		FMemory::Memcpy(&AttackerGaeaID, PacketData + 8, 4);
		FMemory::Memcpy(&TarCrow, PacketData + 12, 4);
		FMemory::Memcpy(&TarID, PacketData + 16, 4);
		FMemory::Memcpy(&AniSel, PacketData + 20, 4);
		OnRemotePlayerAttacked.Broadcast(static_cast<int32>(AttackerGaeaID), TarCrow, static_cast<int32>(TarID), static_cast<int32>(AniSel));
	}
	else if (MsgType == RAN_MSG_GCTRL_PUTON_RELEASE_BRD && PacketSize >= 16)
	{
		// #pragma pack(1) SNETPC_PUTON_RELEASE_BRD: [8..11]=dwGaeaID, [12..15]=EMSLOT emSlot
		uint32 TargetGaeaID = 0;
		int32 SlotIdx = -1;
		FMemory::Memcpy(&TargetGaeaID, PacketData + 8, 4);
		FMemory::Memcpy(&SlotIdx, PacketData + 12, 4);
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(TargetGaeaID)))
		{
			if (SlotIdx >= 0 && SlotIdx < 20)
			{
				RP->PutOnMainIDs[SlotIdx] = -1;
				RP->PutOnSubIDs[SlotIdx] = -1;
				RP->PutOnDisguiseMainIDs[SlotIdx] = -1;
				RP->PutOnDisguiseSubIDs[SlotIdx] = -1;
				RP->PutOnGrades[SlotIdx] = 0;
			}
		}
		OnRemotePlayerPutOnReleased.Broadcast(static_cast<int32>(TargetGaeaID), SlotIdx);
	}
	else if (MsgType == RAN_MSG_GCTRL_PUTON_UPDATE_BRD && PacketSize >= 44)
	{
		// #pragma pack(1) SNETPC_PUTON_UPDATE_BRD: [8..11]=dwGaeaID, [12..15]=emSlotRelease, [16..19]=emSlot, [20..47]=SITEMCLIENT
		uint32 TargetGaeaID = 0;
		int32 ReleaseSlot = -1, SlotIdx = -1;
		uint16 MainID = 0xFFFF, SubID = 0xFFFF, DisM = 0xFFFF, DisS = 0xFFFF;
		uint8 Grade = (PacketSize >= 41) ? PacketData[40] : 0;
		FMemory::Memcpy(&TargetGaeaID, PacketData + 8, 4);
		FMemory::Memcpy(&ReleaseSlot, PacketData + 12, 4);
		FMemory::Memcpy(&SlotIdx, PacketData + 16, 4);
		FMemory::Memcpy(&MainID, PacketData + 20, 2);
		FMemory::Memcpy(&SubID, PacketData + 22, 2);
		FMemory::Memcpy(&DisM, PacketData + 24, 2);
		FMemory::Memcpy(&DisS, PacketData + 26, 2);
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(TargetGaeaID)))
		{
			if (ReleaseSlot >= 0 && ReleaseSlot < 20)
			{
				RP->PutOnMainIDs[ReleaseSlot] = -1;
				RP->PutOnSubIDs[ReleaseSlot] = -1;
				RP->PutOnDisguiseMainIDs[ReleaseSlot] = -1;
				RP->PutOnDisguiseSubIDs[ReleaseSlot] = -1;
				RP->PutOnGrades[ReleaseSlot] = 0;
			}
			if (SlotIdx >= 0 && SlotIdx < 20)
			{
				RP->PutOnMainIDs[SlotIdx] = (MainID != 0xFFFF && SubID != 0xFFFF) ? static_cast<int32>(MainID) : -1;
				RP->PutOnSubIDs[SlotIdx] = (MainID != 0xFFFF && SubID != 0xFFFF) ? static_cast<int32>(SubID) : -1;
				RP->PutOnDisguiseMainIDs[SlotIdx] = (DisM != 0xFFFF && DisS != 0xFFFF) ? static_cast<int32>(DisM) : -1;
				RP->PutOnDisguiseSubIDs[SlotIdx] = (DisM != 0xFFFF && DisS != 0xFFFF) ? static_cast<int32>(DisS) : -1;
				RP->PutOnGrades[SlotIdx] = static_cast<int32>(Grade);
			}
		}
		OnRemotePlayerPutOnUpdated.Broadcast(static_cast<int32>(TargetGaeaID), SlotIdx, ReleaseSlot);
	}
	else if (MsgType == RAN_MSG_GCTRL_PUTON_CHANGE_BRD && PacketSize >= 16)
	{
		// #pragma pack(1) SNETPC_PUTON_CHANGE_BRD: [8..11]=dwGaeaID, [12..15]=BOOL bUseArmSub
		uint32 TargetGaeaID = 0;
		int32 UseArmSub = 0;
		FMemory::Memcpy(&TargetGaeaID, PacketData + 8, 4);
		FMemory::Memcpy(&UseArmSub, PacketData + 12, 4);
		const bool bArmSub = (UseArmSub != 0);
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(TargetGaeaID)))
		{
			RP->bUseArmSub = bArmSub;
		}
		OnRemotePlayerPutOnChanged.Broadcast(static_cast<int32>(TargetGaeaID), bArmSub);
	}
	else if (MsgType == RAN_MSG_GCTRL_ACTIVE_VEHICLE_BRD && PacketSize >= 13)
	{
		// #pragma pack(1) SNETPC_ACTIVE_VEHICLE_BRD: [8..11]=dwGaeaID, [12]=bool bActive
		uint32 TargetGaeaID = 0;
		FMemory::Memcpy(&TargetGaeaID, PacketData + 8, 4);
		const bool bActive = (PacketData[12] != 0);
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(TargetGaeaID)))
		{
			RP->bVehicle = bActive;
		}
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] ACTIVE_VEHICLE_BRD: GaeaID=%u bActive=%d"), TargetGaeaID, bActive ? 1 : 0);
		OnRemoteVehicleChanged.Broadcast(static_cast<int32>(TargetGaeaID), bActive);
	}
	else if (MsgType == RAN_MSG_GCTRL_UPDATE_EXP && PacketSize >= 16)
	{
		int64 NowExp = 0;
		FMemory::Memcpy(&NowExp, PacketData + 8, 8);
		OnExpUpdated.Broadcast(NowExp);
	}
	else if (MsgType == RAN_MSG_GCTRL_UPDATE_MONEY && PacketSize >= 16)
	{
		int64 TotalMoney = 0;
		FMemory::Memcpy(&TotalMoney, PacketData + 8, 8);
		OnMoneyUpdated.Broadcast(TotalMoney, 0);
	}
	else if (MsgType == RAN_MSG_GCTRL_PICKUP_MONEY && PacketSize >= 24)
	{
		int64 TotalMoney = 0, PickUp = 0;
		FMemory::Memcpy(&TotalMoney, PacketData + 8, 8);
		FMemory::Memcpy(&PickUp, PacketData + 16, 8);
		SetStatus(FString::Printf(TEXT("Picked up %lld Gold! (Total: %lld)"), PickUp, TotalMoney));
		OnMoneyUpdated.Broadcast(TotalMoney, PickUp);
	}
	else if (MsgType == RAN_MSG_GCTRL_PICKUP_ITEM && PacketSize >= 14)
	{
		// #pragma pack(1) SNETPC_PICKUP_ITEM -> SITEMLINK (outside pack(1)): [8]=bUSE, [9]=pad, [10..11]=wMainID, [12..13]=wSubID
		uint16 MainID = 0, SubID = 0;
		FMemory::Memcpy(&MainID, PacketData + 10, 2);
		FMemory::Memcpy(&SubID, PacketData + 12, 2);
		SetStatus(FString::Printf(TEXT("Picked up Item (%u,%u)!"), MainID, SubID));
		OnItemPickedUp.Broadcast(static_cast<int32>(MainID), static_cast<int32>(SubID));
	}
	else if (MsgType == RAN_MSG_GCTRL_DROP_ITEM && PacketSize >= 52)
	{
		// SNETDROP_ITEM -> SDROP_CLIENT_ITEM at offset 8:
		// SITEMCLIENT (28 bytes default alignment): [8..9]=MainID, [10..11]=SubID, [28]=cGrade, [30..31]=wTurnNum
		// [36..39]=dwGlobID, [40..51]=vPos(x,y,z)
		uint16 MainID = 0, SubID = 0, TurnNum = 1;
		uint8 Grade = PacketData[28];
		uint32 GlobID = 0;
		float IX = 0.f, IY = 0.f, IZ = 0.f;
		FMemory::Memcpy(&MainID, PacketData + 8, 2);
		FMemory::Memcpy(&SubID, PacketData + 10, 2);
		FMemory::Memcpy(&TurnNum, PacketData + 30, 2);
		FMemory::Memcpy(&GlobID, PacketData + 36, 4);
		FMemory::Memcpy(&IX, PacketData + 40, 4);
		FMemory::Memcpy(&IY, PacketData + 44, 4);
		FMemory::Memcpy(&IZ, PacketData + 48, 4);

		FRanDropItemInfo ItemInfo;
		ItemInfo.GlobID = static_cast<int32>(GlobID);
		ItemInfo.NativeMainID = MainID;
		ItemInfo.NativeSubID = SubID;
		ItemInfo.TurnNum = FMath::Max<int32>(TurnNum, 1);
		ItemInfo.Grade = Grade;
		ItemInfo.RanPos = FVector(IX, IY, IZ);

		SetStatus(FString::Printf(TEXT("DROP_ITEM: (%u,%u) x%d GlobID=%u Pos=(%.1f,%.1f,%.1f)"),
			MainID, SubID, ItemInfo.TurnNum, GlobID, IX, IY, IZ));
		OnDropItemSpawned.Broadcast(ItemInfo);
	}
	else if (MsgType == RAN_MSG_GCTRL_DROP_MONEY && PacketSize >= 36)
	{
		// #pragma pack(1) SNETDROP_MONEY: [8..11]=fAge, [12..15]=dwGlobID, [16..27]=vPos, [28..35]=lnAmount
		uint32 GlobID = 0;
		float MX = 0.f, MY = 0.f, MZ = 0.f;
		int64 Amount = 0;
		FMemory::Memcpy(&GlobID, PacketData + 12, 4);
		FMemory::Memcpy(&MX, PacketData + 16, 4);
		FMemory::Memcpy(&MY, PacketData + 20, 4);
		FMemory::Memcpy(&MZ, PacketData + 24, 4);
		FMemory::Memcpy(&Amount, PacketData + 28, 8);

		FRanDropMoneyInfo MoneyInfo;
		MoneyInfo.GlobID = static_cast<int32>(GlobID);
		MoneyInfo.Amount = Amount;
		MoneyInfo.RanPos = FVector(MX, MY, MZ);

		SetStatus(FString::Printf(TEXT("DROP_MONEY: %lld Gold GlobID=%u Pos=(%.1f,%.1f,%.1f)"),
			Amount, GlobID, MX, MY, MZ));
		OnDropMoneySpawned.Broadcast(MoneyInfo);
	}
	else if (MsgType == RAN_MSG_GCTRL_DROP_OUT && PacketSize >= 10)
	{
		// #pragma pack(1) SNETDROP_OUT: [8]=cNUM, [9]=cCUR, [10..]=STARID[cNUM] (each: uint16 wCrow, uint16 wID)
		const uint8 Num = PacketData[8];
		const int32 MaxEntries = FMath::Min<int32>(Num, (PacketSize - 10) / 4);
		for (int32 i = 0; i < MaxEntries; ++i)
		{
			uint16 CrowType = 0, EntityID = 0;
			FMemory::Memcpy(&CrowType, PacketData + 10 + i * 4, 2);
			FMemory::Memcpy(&EntityID, PacketData + 12 + i * 4, 2);
			if (CrowType == 0)
			{
				RemotePlayers.Remove(static_cast<int32>(EntityID));
			}
			OnEntityRemoved.Broadcast(static_cast<int32>(CrowType), static_cast<int32>(EntityID));
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_GOTO_BRD && PacketSize >= 40)
	{
		// #pragma pack(1) SNETPC_GOTO_BRD: [8..11]=GaeaID, [12..15]=ActState, [16..27]=vCurPos, [28..39]=vTarPos
		uint32 MoveGaeaID = 0;
		float CX = 0.f, CY = 0.f, CZ = 0.f, TX = 0.f, TY = 0.f, TZ = 0.f;
		FMemory::Memcpy(&MoveGaeaID, PacketData + 8, 4);
		FMemory::Memcpy(&CX, PacketData + 16, 4);
		FMemory::Memcpy(&CY, PacketData + 20, 4);
		FMemory::Memcpy(&CZ, PacketData + 24, 4);
		FMemory::Memcpy(&TX, PacketData + 28, 4);
		FMemory::Memcpy(&TY, PacketData + 32, 4);
		FMemory::Memcpy(&TZ, PacketData + 36, 4);

		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(MoveGaeaID)))
		{
			RP->RanPos = FVector(TX, TY, TZ);
		}
		SetStatus(FString::Printf(TEXT("GOTO_BRD GaeaID=%u: (%.1f,%.1f,%.1f) -> (%.1f,%.1f,%.1f)"),
			MoveGaeaID, CX, CY, CZ, TX, TY, TZ));
		OnPlayerMoved.Broadcast(static_cast<int32>(MoveGaeaID), FVector(CX, CY, CZ), FVector(TX, TY, TZ));
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_STATSUP_FB && PacketSize >= 14)
	{
		// SNETPC_REQ_STATSUP_FB: [8..11]=emStats(int32), [12..13]=wStatsPoint(uint16)
		int32 StatType = 0;
		uint16 RemPoints = 0;
		FMemory::Memcpy(&StatType, PacketData + 8, 4);
		FMemory::Memcpy(&RemPoints, PacketData + 12, 2);
		SetStatus(FString::Printf(TEXT("STATSUP_FB: Stat=%d RemainingPoints=%u"), StatType, RemPoints));
		OnStatUpFeedback.Broadcast(StatType, static_cast<int32>(RemPoints));
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_SKILLUP_FB && PacketSize >= 18)
	{
		// SNETPC_REQ_SKILLUP_FB: [8..9]=MainID, [10..11]=SubID, [12..13]=wLevel, [14..17]=emCHECK
		uint16 SkillMain = 0, SkillSub = 0, NewLv = 0;
		int32 CheckCode = 0;
		FMemory::Memcpy(&SkillMain, PacketData + 8, 2);
		FMemory::Memcpy(&SkillSub, PacketData + 10, 2);
		FMemory::Memcpy(&NewLv, PacketData + 12, 2);
		const int32 CheckOffset = (PacketSize >= 20) ? 16 : 14;
		FMemory::Memcpy(&CheckCode, PacketData + CheckOffset, 4);
		SetStatus(FString::Printf(TEXT("SKILLUP_FB: (%u,%u) Lv.%u Check=%d"), SkillMain, SkillSub, NewLv, CheckCode));
		OnSkillUpFeedback.Broadcast(SkillMain, SkillSub, NewLv, CheckCode);
	}
	else if (MsgType == RAN_MSG_GCTRL_PARTY_LURE_TAR && PacketSize >= 28)
	{
		// SNET_PARTY_LURE_TAR: [8..11]=dwPartyID, [12..15]=dwMasterID, [16..27]=SPARTY_OPT(12), [28..]=szCharName
		uint32 PartyId = 0, MasterId = 0;
		char NameBuf[34] = {};
		FMemory::Memcpy(&PartyId, PacketData + 8, 4);
		FMemory::Memcpy(&MasterId, PacketData + 12, 4);
		const int32 NameLen = FMath::Min(33, PacketSize - 28);
		if (NameLen > 0) FMemory::Memcpy(NameBuf, PacketData + 28, NameLen);
		const FString Inviter = UTF8_TO_TCHAR(NameBuf);
		SetStatus(FString::Printf(TEXT("PARTY_INVITE from '%s' (Party #%u)"), *Inviter, PartyId));
		OnPartyInviteReceived.Broadcast(static_cast<int32>(PartyId), static_cast<int32>(MasterId), Inviter);
	}
	else if (MsgType == RAN_MSG_GCTRL_PARTY_LURE_FB && PacketSize >= 53)
	{
		// SNET_PARTY_LURE_FB: [8..11]=dwGaeaID, [12..15]=dwCharID, [16..48]=szCharName[33], [49..52] or [52..55]=emAnswer
		char NameBuf[34] = {};
		int32 AnswerCode = 0;
		FMemory::Memcpy(NameBuf, PacketData + 16, 33);
		const int32 AnsOffset = (PacketSize >= 56) ? 52 : 49;
		FMemory::Memcpy(&AnswerCode, PacketData + AnsOffset, 4);
		const FString TargetName = UTF8_TO_TCHAR(NameBuf);
		SetStatus(FString::Printf(TEXT("PARTY_FB: %s -> Code=%d"), *TargetName, AnswerCode));
		OnPartyFeedback.Broadcast(AnswerCode, TargetName);
	}
	else if (MsgType == RAN_MSG_CHAT_PRIVATE_FAIL)
	{
		SetStatus(TEXT("Whisper failed: player offline or not found."));
		OnChatReceived.Broadcast(64, TEXT("System"), TEXT("ส่งกระซิบไม่สำเร็จ: ไม่พบผู้เล่นหรือผู้เล่นออฟไลน์"));
	}
	else if (MsgType == RAN_MSG_GCTRL_TRADE_TAR && PacketSize >= 12)
	{
		// #pragma pack(1) SNET_TRADE_TAR: [8..11]=DWORD dwMasterID
		uint32 MasterId = 0;
		FMemory::Memcpy(&MasterId, PacketData + 8, 4);
		SetStatus(FString::Printf(TEXT("TRADE_TAR from GaeaID=%u"), MasterId));
		OnTradeInviteReceived.Broadcast(static_cast<int32>(MasterId));
	}
	else if ((MsgType == RAN_MSG_GCTRL_CLUB_NEW_FB || MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_REQ_FB || MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_SECEDE_FB) && PacketSize >= 12)
	{
		int32 FbCode = 0;
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		SetStatus(FString::Printf(TEXT("CLUB_FB Msg=%d Code=%d"), MsgType, FbCode));
		OnClubFeedback.Broadcast(MsgType, FbCode);
	}
	else if ((MsgType == RAN_MSG_GCTRL_PARTY_MBR_DETAIL || MsgType == RAN_MSG_GCTRL_PARTY_MBR_POINT) && PacketSize >= 20)
	{
		FRanPartyMemberInfo M;
		uint32 GId = 0;
		FMemory::Memcpy(&GId, PacketData + 8, 4);
		M.GaeaID = static_cast<int32>(GId);
		const int32 HpOff = (MsgType == RAN_MSG_GCTRL_PARTY_MBR_DETAIL) ? 24 : 12;
		if (PacketSize >= HpOff + 8)
		{
			uint16 HN = 100, HM = 100, MN = 100, MM = 100;
			FMemory::Memcpy(&HN, PacketData + HpOff + 0, 2);
			FMemory::Memcpy(&HM, PacketData + HpOff + 2, 2);
			FMemory::Memcpy(&MN, PacketData + HpOff + 4, 2);
			FMemory::Memcpy(&MM, PacketData + HpOff + 6, 2);
			M.HP = HN; M.MaxHP = FMath::Max<int32>(1, HM);
			M.MP = MN; M.MaxMP = FMath::Max<int32>(1, MM);
			if (MsgType == RAN_MSG_GCTRL_PARTY_MBR_DETAIL && PacketSize >= HpOff + 10)
			{
				uint16 Lv = 1;
				FMemory::Memcpy(&Lv, PacketData + HpOff + 8, 2);
				M.Level = FMath::Max<int32>(1, Lv);
			}
			OnPartyMemberUpdated.Broadcast(M);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_PARTY_ADD && PacketSize >= 52)
	{
		FRanPartyMemberInfo M;
		uint32 GId = 0;
		FMemory::Memcpy(&GId, PacketData + 12, 4);
		M.GaeaID = static_cast<int32>(GId);
		for (int32 i = 0; i < 32; ++i)
		{
			const uint8 Ch = PacketData[16 + i];
			if (Ch == 0) break;
			if (Ch >= 0xA1 && Ch <= 0xFB) M.MemberName.AppendChar(static_cast<TCHAR>(0x0E00 + (Ch - 0xA0)));
			else if (Ch >= 0x20 && Ch < 0x7F) M.MemberName.AppendChar(static_cast<TCHAR>(Ch));
		}
		OnPartyMemberUpdated.Broadcast(M);
	}
	else if (MsgType == RAN_MSG_GCTRL_PARTY_DEL && PacketSize >= 16)
	{
		uint32 DelId = 0;
		FMemory::Memcpy(&DelId, PacketData + 12, 4);
		OnPartyMemberRemoved.Broadcast(static_cast<int32>(DelId));
	}
	else if (MsgType == RAN_MSG_GCTRL_PARTY_DISSOLVE)
	{
		OnPartyDissolved.Broadcast();
	}
	else if (MsgType == RAN_MSG_GCTRL_STORAGE_INSERT && PacketSize >= 20)
	{
		FRanStorageItemInfo SItem;
		uint32 Ch = 0;
		uint16 PX = 0, PY = 0, MID = 0, SID = 0, Turn = 1;
		FMemory::Memcpy(&Ch, PacketData + 8, 4);
		FMemory::Memcpy(&PX, PacketData + 12, 2);
		FMemory::Memcpy(&PY, PacketData + 14, 2);
		FMemory::Memcpy(&MID, PacketData + 16, 2);
		FMemory::Memcpy(&SID, PacketData + 18, 2);
		if (PacketSize >= 56) FMemory::Memcpy(&Turn, PacketData + 48, 2);
		SItem.Channel = static_cast<int32>(Ch);
		SItem.PosX = PX; SItem.PosY = PY;
		SItem.MainID = MID; SItem.SubID = SID;
		SItem.TurnNum = FMath::Max<int32>(1, Turn);
		OnStorageItemReceived.Broadcast(SItem);
	}
	else if (MsgType == RAN_MSG_GCTRL_STORAGE_UPDATE_MONEY && PacketSize >= 16)
	{
		int64 StorageGold = 0;
		FMemory::Memcpy(&StorageGold, PacketData + 8, 8);
		OnStorageMoneyUpdated.Broadcast(StorageGold);
	}
	else if (MsgType == RAN_MSG_GCTRL_PMARKET_OPEN_BRD && PacketSize >= 16)
	{
		uint32 SellerId = 0;
		FMemory::Memcpy(&SellerId, PacketData + 8, 4);
		FString Title;
		for (int32 i = 12; i < FMath::Min(PacketSize, 112); ++i)
		{
			const uint8 Ch = PacketData[i];
			if (Ch == 0) break;
			if (Ch >= 0xA1 && Ch <= 0xFB) Title.AppendChar(static_cast<TCHAR>(0x0E00 + (Ch - 0xA0)));
			else if (Ch >= 0x20 && Ch < 0x7F) Title.AppendChar(static_cast<TCHAR>(Ch));
		}
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(SellerId)))
		{
			RP->bPrivateMarketOpen = true;
			RP->MarketTitle = Title;
		}
		OnPMarketStateChanged.Broadcast(static_cast<int32>(SellerId), true, Title);
	}
	else if (MsgType == RAN_MSG_GCTRL_PMARKET_CLOSE_BRD && PacketSize >= 12)
	{
		uint32 SellerId = 0;
		FMemory::Memcpy(&SellerId, PacketData + 8, 4);
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(SellerId)))
		{
			RP->bPrivateMarketOpen = false;
			RP->MarketTitle.Reset();
		}
		OnPMarketStateChanged.Broadcast(static_cast<int32>(SellerId), false, TEXT(""));
	}
	else if (MsgType == RAN_MSG_GCTRL_PMARKET_ITEM_INFO_BRD && PacketSize >= 28)
	{
		FRanPMarketItemInfo MItem;
		uint32 SellerId = 0;
		uint16 SX = 0, SY = 0, MID = 0, SID = 0;
		FMemory::Memcpy(&SellerId, PacketData + 8, 4);
		FMemory::Memcpy(&SX, PacketData + 12, 2);
		FMemory::Memcpy(&SY, PacketData + 14, 2);
		FMemory::Memcpy(&MID, PacketData + 20, 2);
		FMemory::Memcpy(&SID, PacketData + 22, 2);
		MItem.SellerGaeaID = static_cast<int32>(SellerId);
		MItem.SaleX = SX; MItem.SaleY = SY;
		MItem.MainID = MID; MItem.SubID = SID;
		if (PacketSize >= 13)
		{
			int64 Price = 0;
			uint32 Num = 1;
			if (PacketSize >= 12 + 13)
			{
				const int32 Tail = PacketSize - 13;
				FMemory::Memcpy(&Price, PacketData + Tail, 8);
				FMemory::Memcpy(&Num, PacketData + Tail + 8, 4);
				MItem.bSold = (PacketData[Tail + 12] != 0);
				MItem.Price = FMath::Max<int64>(0, Price);
				MItem.TurnNum = FMath::Max<int32>(1, static_cast<int32>(Num));
			}
		}
		OnPMarketItemReceived.Broadcast(MItem);
	}
	else if (MsgType == RAN_MSG_GCTRL_TRADE_MONEY_TAR && PacketSize >= 16)
	{
		int64 PartnerGold = 0;
		FMemory::Memcpy(&PartnerGold, PacketData + 8, 8);
		OnTradeStateUpdated.Broadcast(1, PartnerGold, 0, 0); // 1=PartnerMoney
	}
	else if (MsgType == RAN_MSG_GCTRL_TRADE_LOCK_TAR)
	{
		OnTradeStateUpdated.Broadcast(2, 1, 0, 0); // 2=PartnerLock
	}
	else if (MsgType == RAN_MSG_GCTRL_TRADE_AGREE_TAR)
	{
		OnTradeStateUpdated.Broadcast(3, 1, 0, 0); // 3=PartnerAgree
	}
	else if (MsgType == RAN_MSG_GCTRL_TRADE_COMPLETE_TAR)
	{
		OnTradeStateUpdated.Broadcast(4, 1, 0, 0); // 4=Complete
	}
	else if (MsgType == RAN_MSG_GCTRL_TRADE_CANCEL_TAR)
	{
		OnTradeStateUpdated.Broadcast(5, 0, 0, 0); // 5=Cancelled
	}
	else if (MsgType == RAN_MSG_GCTRL_TRADE_ITEM_REGIST_TAR && PacketSize >= 16)
	{
		uint16 TX = 0, TY = 0, MID = 0, SID = 0;
		FMemory::Memcpy(&TX, PacketData + 8, 2);
		FMemory::Memcpy(&TY, PacketData + 10, 2);
		FMemory::Memcpy(&MID, PacketData + 12, 2);
		FMemory::Memcpy(&SID, PacketData + 14, 2);
		OnTradeStateUpdated.Broadcast(6, (static_cast<int64>(TX) << 16) | TY, MID, SID); // 6=PartnerItem
	}
	else if ((MsgType == RAN_MSG_GCTRL_CLUB_INFO_2CLT || MsgType == RAN_MSG_LOBBY_CLUB_INFO) && PacketSize >= 120)
	{
		FRanClubInfo Club;
		uint32 CId = 0, RankVal = 0;
		FMemory::Memcpy(&CId, PacketData + 8, 4);
		Club.ClubID = static_cast<int32>(CId);
		auto ReadRanStr = [&](int32 Offset, int32 MaxLen) -> FString
		{
			FString S;
			for (int32 i = 0; i < MaxLen && (Offset + i) < PacketSize; ++i)
			{
				const uint8 Ch = PacketData[Offset + i];
				if (Ch == 0) break;
				if (Ch >= 0xA1 && Ch <= 0xFB) S.AppendChar(static_cast<TCHAR>(0x0E00 + (Ch - 0xA0)));
				else if (Ch >= 0x20 && Ch < 0x7F) S.AppendChar(static_cast<TCHAR>(Ch));
			}
			return S;
		};
		Club.ClubName = ReadRanStr(12, 32);
		Club.MasterName = ReadRanStr(82, 32);
		if (PacketSize >= 126) FMemory::Memcpy(&RankVal, PacketData + 122, 4);
		Club.Rank = static_cast<int32>(RankVal);
		if (PacketSize >= 160) Club.Notice = ReadRanStr(146, 200);
		OnClubInfoReceived.Broadcast(Club);
	}
	else
	{
		UE_LOG(LogRanNetBridge, Verbose, TEXT("[RanNetBridge] (%s) Recv MsgType=%d Size=%d"),
			bFromField ? TEXT("Field") : TEXT("Main"), MsgType, PacketSize);
	}
}
