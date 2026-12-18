#include "RanNetBridgeSubsystem.h"
#include "RanCharacterAppearance.h"
#include "Engine/Texture2D.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "IPAddress.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogRanNetBridge, Log, All);

namespace
{
	const char* GRanGarbageTokens[] = { "K9IHANA", "L8IDUL", "M7HSET", "N6GNET", "O5FDASEOT" };
	constexpr int32 GRanGarbageCount = UE_ARRAY_COUNT(GRanGarbageTokens);
	const char* GRanTeaKeyStr = "XAtMVealQjDSGUIuWinhsbrv";
	TMap<uint32, FRanMapRegistryEntry> GRanMapRegistryCache;

	int32 ParseIntFlexible(const FString& Raw)
	{
		const FString S = Raw.TrimStartAndEnd();
		if (S.IsEmpty()) return 0;
		if (S.StartsWith(TEXT("0x"), ESearchCase::IgnoreCase))
		{
			return static_cast<int32>(FCString::Strtoui64(*S + 2, nullptr, 16));
		}
		return FCString::Atoi(*S);
	}

	FString NormalizeRanStem(const FString& Raw, const TCHAR* OptionalExt = nullptr)
	{
		FString Clean = FPaths::GetCleanFilename(Raw.TrimStartAndEnd()).ToLower();
		if (Clean.StartsWith(TEXT("-")))
		{
			Clean.RightChopInline(1);
		}
		if (OptionalExt && *OptionalExt && Clean.EndsWith(OptionalExt))
		{
			Clean.LeftChopInline(FCString::Strlen(OptionalExt));
		}
		if (Clean.Equals(TEXT("none")) || Clean.Equals(TEXT("null")) || Clean.Equals(TEXT("-")))
		{
			return FString();
		}
		return Clean;
	}

	FString NormalizeEffectCharStem(const FString& Raw)
	{
		FString Clean = NormalizeRanStem(Raw);
		if (Clean.EndsWith(TEXT(".effskin_a")))
		{
			Clean.LeftChopInline(10);
		}
		else if (Clean.EndsWith(TEXT(".effskin")))
		{
			Clean.LeftChopInline(8);
		}
		else if (Clean.EndsWith(TEXT(".egp")))
		{
			Clean.LeftChopInline(4);
		}
		return Clean;
	}

	FString NormalizeAnimSkeletonStem(const FString& Raw)
	{
		FString Clean = NormalizeRanStem(Raw);
		if (Clean.EndsWith(TEXT(".mxf")))
		{
			Clean.LeftChopInline(4);
		}
		else if (Clean.EndsWith(TEXT(".x")))
		{
			Clean.LeftChopInline(2);
		}
		return Clean;
	}

	FString NormalizeWldStem(const FString& Raw)
	{
		FString Clean = FPaths::GetCleanFilename(Raw.TrimStartAndEnd()).ToLower();
		if (Clean.EndsWith(TEXT(".wld0")))
		{
			Clean.LeftChopInline(5);
		}
		else if (Clean.EndsWith(TEXT(".wld2")))
		{
			Clean.LeftChopInline(5);
		}
		else if (Clean.EndsWith(TEXT(".wld")))
		{
			Clean.LeftChopInline(4);
		}
		return Clean;
	}

	FString NormalizeRegistryAssetPathOrStem(const FString& Raw)
	{
		FString Clean = Raw.TrimStartAndEnd();
		if (Clean.IsEmpty()
			|| Clean.Equals(TEXT("-"))
			|| Clean.Equals(TEXT("none"), ESearchCase::IgnoreCase)
			|| Clean.Equals(TEXT("null"), ESearchCase::IgnoreCase))
		{
			return FString();
		}
		if (Clean.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase)
			|| Clean.StartsWith(TEXT("\\Game\\"), ESearchCase::IgnoreCase))
		{
			Clean.ReplaceInline(TEXT("\\"), TEXT("/"));
			while (Clean.EndsWith(TEXT("/")))
			{
				Clean.LeftChopInline(1);
			}
			if (Clean.StartsWith(TEXT("/game/")))
			{
				Clean = TEXT("/Game/") + Clean.RightChop(6);
			}
			int32 LastSlash = INDEX_NONE;
			Clean.FindLastChar(TEXT('/'), LastSlash);
			const FString Tail = (LastSlash != INDEX_NONE) ? Clean.Mid(LastSlash + 1) : Clean;
			if (!Tail.IsEmpty() && !Tail.Contains(TEXT(".")))
			{
				Clean = FString::Printf(TEXT("%s.%s"), *Clean, *Tail);
			}
		}
		return Clean;
	}

	float ParseRegistryScaleScalar(const FString& Raw)
	{
		const FString Clean = Raw.TrimStartAndEnd();
		if (Clean.IsEmpty())
		{
			return 1.0f;
		}
		if (Clean.Contains(TEXT(",")))
		{
			TArray<FString> Parts;
			Clean.ParseIntoArray(Parts, TEXT(","), true);
			float Sum = 0.0f;
			int32 Count = 0;
			for (const FString& P : Parts)
			{
				const FString PT = P.TrimStartAndEnd();
				if (!PT.IsEmpty())
				{
					Sum += FCString::Atof(*PT);
					++Count;
				}
			}
			const float Avg = (Count > 0) ? (Sum / static_cast<float>(Count)) : 1.0f;
			return FMath::IsNearlyZero(Avg) ? 1.0f : Avg;
		}
		const float Val = FCString::Atof(*Clean);
		return FMath::IsNearlyZero(Val) ? 1.0f : Val;
	}

	FVector ParseRegistryVec3(const FString& Raw)
	{
		const FString Clean = Raw.TrimStartAndEnd();
		if (Clean.IsEmpty())
		{
			return FVector::ZeroVector;
		}
		TArray<FString> Parts;
		Clean.ParseIntoArray(Parts, TEXT(","), true);
		if (Parts.Num() >= 3)
		{
			return FVector(
				FCString::Atof(*Parts[0].TrimStartAndEnd()),
				FCString::Atof(*Parts[1].TrimStartAndEnd()),
				FCString::Atof(*Parts[2].TrimStartAndEnd()));
		}
		return FVector::ZeroVector;
	}

	FRotator ParseRegistryRotPYR(const FString& Raw)
	{
		const FString Clean = Raw.TrimStartAndEnd();
		if (Clean.IsEmpty())
		{
			return FRotator::ZeroRotator;
		}
		TArray<FString> Parts;
		Clean.ParseIntoArray(Parts, TEXT(","), true);
		if (Parts.Num() >= 3)
		{
			return FRotator(
				FCString::Atof(*Parts[0].TrimStartAndEnd()),
				FCString::Atof(*Parts[1].TrimStartAndEnd()),
				FCString::Atof(*Parts[2].TrimStartAndEnd()));
		}
		return FRotator::ZeroRotator;
	}

	void ParseSkillEffectSlotSpec(const FString& RawSpec, int32 InTime, int32 InPos, FRanSkillEffectSlot& OutSlot)
	{
		OutSlot.EffectTime = InTime;
		OutSlot.EffectPos = InPos;
		OutSlot.RawSpec = RawSpec.TrimStartAndEnd();
		OutSlot.ElementStems.Init(FString(), 9);
		OutSlot.DefaultStem.Reset();
		if (OutSlot.RawSpec.IsEmpty())
		{
			return;
		}

		FString BasePart = OutSlot.RawSpec;
		FString OverridePart;
		if (OutSlot.RawSpec.Contains(TEXT("|")))
		{
			OutSlot.RawSpec.Split(TEXT("|"), &BasePart, &OverridePart);
		}

		OutSlot.ElementStems[0] = NormalizeRanStem(BasePart, TEXT(".egp"));
		if (!OverridePart.IsEmpty())
		{
			TArray<FString> Pairs;
			OverridePart.ParseIntoArray(Pairs, TEXT(","), true);
			for (const FString& Pair : Pairs)
			{
				FString IdxStr, StemStr;
				if (Pair.Split(TEXT(":"), &IdxStr, &StemStr))
				{
					const int32 ElemIdx = FCString::Atoi(*IdxStr.TrimStartAndEnd());
					if (ElemIdx >= 0 && ElemIdx < 9)
					{
						OutSlot.ElementStems[ElemIdx] = NormalizeRanStem(StemStr, TEXT(".egp"));
					}
				}
			}
		}

		OutSlot.DefaultStem = OutSlot.ElementStems[0];
		if (OutSlot.DefaultStem.IsEmpty())
		{
			for (const FString& Candidate : OutSlot.ElementStems)
			{
				if (!Candidate.IsEmpty())
				{
					OutSlot.DefaultStem = Candidate;
					break;
				}
			}
		}
	}

#pragma pack(push, 1)
	struct FRanSNetPcReqTaxi
	{
		uint32 dwSize;
		uint32 nType;
		uint16 wPosX;
		uint16 wPosY;
		uint32 dwSelectMap;
		uint32 dwSelectStop;
		uint32 dwGaeaID;
		float vPos[3];
	};
#pragma pack(pop)
	static_assert(sizeof(FRanSNetPcReqTaxi) == 36, "SNETPC_REQ_TAXI must be 36 bytes (8B header + 28B body)");

	FString DecodeRanBytes(const uint8* Bytes, int32 MaxBytes)
	{
		FString Out;
		if (!Bytes || MaxBytes <= 0) return Out;
		for (int32 i = 0; i < MaxBytes; ++i)
		{
			const uint8 Ch = Bytes[i];
			if (Ch == 0) break;
			if (Ch >= 0xA1 && Ch <= 0xFB) Out.AppendChar(static_cast<TCHAR>(0x0E00 + (Ch - 0xA0)));
			else if (Ch >= 0x20 && Ch < 0x7F) Out.AppendChar(static_cast<TCHAR>(Ch));
		}
		return Out;
	}

	void EncodeRanBytes(const FString& Src, uint8* Dest, int32 MaxBytesWithNull)
	{
		if (!Dest || MaxBytesWithNull <= 0) return;
		FMemory::Memzero(Dest, MaxBytesWithNull);
		const FString Clean = Src.TrimStartAndEnd();
		int32 OutPos = 0;
		const int32 MaxChars = MaxBytesWithNull - 1;
		for (int32 i = 0; i < Clean.Len() && OutPos < MaxChars; ++i)
		{
			const TCHAR Ch = Clean[i];
			if (Ch >= 0x20 && Ch < 0x7F)
			{
				Dest[OutPos++] = static_cast<uint8>(Ch);
			}
			else if (Ch >= 0x0E01 && Ch <= 0x0E5B)
			{
				Dest[OutPos++] = static_cast<uint8>((Ch - 0x0E00) + 0xA0);
			}
		}
		Dest[OutPos] = 0;
	}

	void InitDefaultConfrontOption16(uint8 OutOpt[16])
	{
		FMemory::Memzero(OutOpt, 16);
		OutOpt[0] = 0; // bSCHOOL = false
		OutOpt[1] = 1; // bBOUND = true
		const uint16 RecoverMax = 0xFFFF;
		const float Rate = 1.0f;
		FMemory::Memcpy(OutOpt + 2, &RecoverMax, 2); // wRECOVER = USHRT_MAX
		FMemory::Memcpy(OutOpt + 4, &Rate, 4);       // fHP_RATE = 1.0f
		FMemory::Memcpy(OutOpt + 8, &Rate, 4);       // fTAR_HP_RATE = 1.0f
	}

	template<typename TItemStruct>
	void DecodeSItemCustom80(const uint8* Custom80, TItemStruct& OutItem)
	{
		if (!Custom80) return;
		uint16 MID = 0xFFFF, SID = 0xFFFF, DisM = 0xFFFF, DisS = 0xFFFF;
		uint16 TurnNum = 1, Color1 = 32767, Color2 = 32767, SetID = 0;
		FMemory::Memcpy(&MID, Custom80 + 0, 2);
		FMemory::Memcpy(&SID, Custom80 + 2, 2);
		FMemory::Memcpy(&DisM, Custom80 + 4, 2);
		FMemory::Memcpy(&DisS, Custom80 + 6, 2);
		FMemory::Memcpy(&TurnNum, Custom80 + 32, 2);
		FMemory::Memcpy(&Color1, Custom80 + 66, 2);
		FMemory::Memcpy(&Color2, Custom80 + 68, 2);
		FMemory::Memcpy(&SetID, Custom80 + 72, 2);

		OutItem.MainID = (MID != 0xFFFF && SID != 0xFFFF) ? static_cast<int32>(MID) : -1;
		OutItem.SubID = (MID != 0xFFFF && SID != 0xFFFF) ? static_cast<int32>(SID) : -1;
		OutItem.DisguiseMainID = (DisM != 0xFFFF && DisS != 0xFFFF) ? static_cast<int32>(DisM) : -1;
		OutItem.DisguiseSubID = (DisM != 0xFFFF && DisS != 0xFFFF) ? static_cast<int32>(DisS) : -1;
		OutItem.TurnNum = FMath::Max<int32>(1, static_cast<int32>(TurnNum));

		OutItem.cDAMAGE = static_cast<int32>(Custom80[37]);
		OutItem.cDEFENSE = static_cast<int32>(Custom80[38]);
		OutItem.cRESIST_FIRE = static_cast<int32>(Custom80[39]);
		OutItem.cRESIST_ICE = static_cast<int32>(Custom80[40]);
		OutItem.cRESIST_ELEC = static_cast<int32>(Custom80[41]);
		OutItem.cRESIST_POISON = static_cast<int32>(Custom80[42]);
		OutItem.cRESIST_SPIRIT = static_cast<int32>(Custom80[43]);

		OutItem.OptType.SetNum(4);
		OutItem.OptValue.SetNum(4);
		for (int32 i = 0; i < 4; ++i)
		{
			OutItem.OptType[i] = static_cast<int32>(Custom80[44 + i]);
			int16 Val = 0;
			FMemory::Memcpy(&Val, Custom80 + 48 + i * 2, 2);
			OutItem.OptValue[i] = static_cast<int32>(Val);
		}

		OutItem.Color1 = static_cast<int32>(Color1);
		OutItem.Color2 = static_cast<int32>(Color2);
		OutItem.SetItemID = static_cast<int32>(SetID);
	}

	bool DecodeQuestStepStreamBytes(const uint8* Data, int32 Len, int32& InOutOff, FRanQuestProgressInfo& InOutInfo)
	{
		auto ReadVal = [&](auto& OutVal) -> bool
		{
			const int32 Sz = static_cast<int32>(sizeof(OutVal));
			if (InOutOff + Sz > Len) return false;
			FMemory::Memcpy(&OutVal, Data + InOutOff, Sz);
			InOutOff += Sz;
			return true;
		};
		uint32 StepVer = 0;
		if (!ReadVal(StepVer)) return false;
		uint8 bTalk = 1, bQItem = 1, bMobAll = 1, bGuardDeath = 0, bReach = 1, bDefBegin = 1, bDefComp = 1, bLv = 1;
		uint32 NumMob = 0;
		float DefTimer = 0.0f;
		if (!ReadVal(bTalk) || !ReadVal(bQItem) || !ReadVal(bMobAll) || !ReadVal(NumMob)
			|| !ReadVal(bGuardDeath) || !ReadVal(bReach) || !ReadVal(bDefBegin) || !ReadVal(bDefComp) || !ReadVal(DefTimer))
		{
			return false;
		}
		if (StepVer >= 0x0002)
		{
			ReadVal(bLv);
		}
		InOutInfo.bTalk = (bTalk != 0);
		InOutInfo.bQItem = (bQItem != 0);
		InOutInfo.bMobKillAll = (bMobAll != 0);
		InOutInfo.NumMobKill = static_cast<int32>(NumMob);
		InOutInfo.bReachZone = (bReach != 0);
		InOutInfo.bLevel = (bLv != 0);
		return true;
	}

	bool DecodeQuestProgStreamBytes(const uint8* Data, int32 Len, FRanQuestProgressInfo& OutInfo)
	{
		if (!Data || Len < 32) return false;
		int32 Off = 0;
		auto ReadVal = [&](auto& OutVal) -> bool
		{
			const int32 Sz = static_cast<int32>(sizeof(OutVal));
			if (Off + Sz > Len) return false;
			FMemory::Memcpy(&OutVal, Data + Off, Sz);
			Off += Sz;
			return true;
		};
		uint32 Ver = 0, QuestID = 0, EditVer = 0, Flags = 0, Count = 0, Step = 0;
		uint8 bComplete = 0;
		float LapsTime = 0.0f;
		int64 StartTime = 0, EndTime = 0;
		if (!ReadVal(Ver) || !ReadVal(QuestID) || !ReadVal(EditVer) || !ReadVal(Flags)
			|| !ReadVal(Count) || !ReadVal(bComplete) || !ReadVal(LapsTime) || !ReadVal(Step))
		{
			return false;
		}
		if (Ver >= 0x0002)
		{
			if (!ReadVal(StartTime)) return false;
		}
		if (Ver >= 0x0200)
		{
			if (!ReadVal(EndTime)) return false;
		}
		OutInfo.QuestID = static_cast<int32>(QuestID);
		OutInfo.EditVer = static_cast<int32>(EditVer);
		OutInfo.Flags = static_cast<int32>(Flags);
		OutInfo.AttemptCount = static_cast<int32>(Count);
		OutInfo.bComplete = (bComplete != 0);
		OutInfo.LapsTime = LapsTime;
		OutInfo.CurrentStep = static_cast<int32>(Step);
		OutInfo.StartTime = StartTime;
		OutInfo.EndTime = EndTime;
		DecodeQuestStepStreamBytes(Data, Len, Off, OutInfo);
		return true;
	}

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
	if (CopyLen < MaxLength)
	{
		FMemory::Memzero(Buffer + CopyLen, MaxLength - CopyLen);
	}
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
	FMemory::Memzero(EncryptKeyHeartBytes, sizeof(EncryptKeyHeartBytes));
	CachedSkillQuick.Init(FRanQuickbarSkillSlot(), 40);
	CachedActionQuick.Init(FRanQuickbarActionSlot(), 6);
	EquippedPutOnItems.SetNum(20);
	for (int32 i = 0; i < 20; ++i)
	{
		EquippedPutOnItems[i].SlotIndex = i;
		EquippedPutOnItems[i].Reset();
	}
	LoadRanStringTables();
	InitDefaultConfrontOption16(PendingConfrontOption);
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

	// Step 9: Load synced cVer.bin metadata from Content/RanData/client_sync_meta.json (safe fallback to 83 / 1051)
	SyncedPatchVer = 83;
	SyncedGameVer = 1051;
	{
		const FString MetaPath = FPaths::Combine(DataDir, TEXT("client_sync_meta.json"));
		FString JsonStr;
		if (FFileHelper::LoadFileToString(JsonStr, *MetaPath))
		{
			TSharedPtr<FJsonObject> RootObj;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
			if (FJsonSerializer::Deserialize(Reader, RootObj) && RootObj.IsValid())
			{
				int32 ParsedPatch = 0;
				int32 ParsedGame = 0;
				const bool bHasPatch = RootObj->TryGetNumberField(TEXT("patchVer"), ParsedPatch);
				const bool bHasGame = RootObj->TryGetNumberField(TEXT("gameVer"), ParsedGame);
				if (bHasPatch && bHasGame && ParsedPatch > 0 && ParsedGame > 0)
				{
					SyncedPatchVer = ParsedPatch;
					SyncedGameVer = ParsedGame;
					UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] Loaded client_sync_meta.json: PatchVer=%d GameVer=%d"), SyncedPatchVer, SyncedGameVer);
				}
				else
				{
					UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] Invalid patchVer/gameVer in '%s'; using fallback %d/%d"), *MetaPath, SyncedPatchVer, SyncedGameVer);
				}
			}
			else
			{
				UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] Failed to parse '%s'; using fallback %d/%d"), *MetaPath, SyncedPatchVer, SyncedGameVer);
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] client_sync_meta.json not present at '%s'; using fallback PatchVer=%d GameVer=%d"), *MetaPath, SyncedPatchVer, SyncedGameVer);
		}
	}

	LoadTsvTable(FPaths::Combine(DataDir, TEXT("CrowNames.tsv")), CrowNameMap);
	// Load 1:1 Crow (MainID,SubID) -> Real CHF 3D Asset Name, RiggedAssetPath & SkeletonStem (CrowChfMap.tsv)
	CrowChfAssetMap.Reset();
	CrowRigAssetMap.Reset();
	CrowSkeletonMap.Reset();
	CrowChfStemToSkeletonMap.Reset();
	CrowTypeMap.Reset();
	TotalCrowChfRowCount = 0;
	{
		TArray<FString> ChfLines;
		if (FFileHelper::LoadFileToStringArray(ChfLines, *FPaths::Combine(DataDir, TEXT("CrowChfMap.tsv"))))
		{
			for (const FString& RawL : ChfLines)
			{
				FString L = RawL;
				L.ReplaceInline(TEXT("\r"), TEXT(""));
				if (L.TrimStartAndEnd().IsEmpty()) continue;
				TArray<FString> Cols;
				L.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 3) continue;
				FString MainS, SubS;
				if (Cols[0].TrimStartAndEnd().Split(TEXT(","), &MainS, &SubS) && MainS.IsNumeric() && SubS.IsNumeric())
				{
					++TotalCrowChfRowCount;
					const uint32 Key = MakeNativeKey(FCString::Atoi(*MainS), FCString::Atoi(*SubS));
					const FString ChfStem = NormalizeRanStem(Cols[1], TEXT(".chf"));
					const FString ChfAsset = Cols[2].TrimStartAndEnd();
					if (!ChfAsset.IsEmpty())
					{
						CrowChfAssetMap.Add(Key, ChfAsset);
					}
					if (Cols.Num() >= 4)
					{
						const FString RigAsset = NormalizeRegistryAssetPathOrStem(Cols[3]);
						if (!RigAsset.IsEmpty())
						{
							CrowRigAssetMap.Add(Key, RigAsset);
						}
					}
					if (Cols.Num() >= 5)
					{
						const FString SkelStem = NormalizeAnimSkeletonStem(Cols[4]);
						if (!SkelStem.IsEmpty())
						{
							CrowSkeletonMap.Add(Key, SkelStem);
							if (!ChfStem.IsEmpty())
							{
								CrowChfStemToSkeletonMap.FindOrAdd(ChfStem) = SkelStem;
							}
						}
					}
					if (Cols.Num() >= 6)
					{
						const FString TypeStr = Cols[5].TrimStartAndEnd();
						if (!TypeStr.IsEmpty())
						{
							CrowTypeMap.Add(Key, FCString::Atoi(*TypeStr));
						}
					}
				}
			}
		}
	}
	// Load 1:1 Item (MainID,SubID) -> Modular CPS filename, 3D Asset Name, Category & Female/Left variants (ItemCpsMap.tsv)
	ItemCpsAssetMap.Reset();
	ItemCpsFileMap.Reset();
	ItemCpsCategoryMap.Reset();
	ItemCpsFemaleFileMap.Reset();
	ItemCpsFemaleAssetMap.Reset();
	ItemCpsLeftFileMap.Reset();
	ItemCpsLeftAssetMap.Reset();
	TotalItemCpsRowCount = 0;
	{
		TArray<FString> ItemCpsLines;
		if (FFileHelper::LoadFileToStringArray(ItemCpsLines, *FPaths::Combine(DataDir, TEXT("ItemCpsMap.tsv"))))
		{
			for (const FString& RawL : ItemCpsLines)
			{
				FString L = RawL;
				L.ReplaceInline(TEXT("\r"), TEXT(""));
				if (L.TrimStartAndEnd().IsEmpty()) continue;
				TArray<FString> Cols;
				L.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 2) continue;
				FString MainS, SubS;
				if (Cols[0].TrimStartAndEnd().Split(TEXT(","), &MainS, &SubS) && MainS.IsNumeric() && SubS.IsNumeric())
				{
					++TotalItemCpsRowCount;
					const uint32 Key = MakeNativeKey(FCString::Atoi(*MainS), FCString::Atoi(*SubS));
					const FString CpsFile = Cols[1].TrimStartAndEnd();
					if (!CpsFile.IsEmpty())
					{
						ItemCpsFileMap.Add(Key, CpsFile);
					}
					if (Cols.Num() >= 3)
					{
						const FString AssetName = NormalizeRegistryAssetPathOrStem(Cols[2]);
						if (!AssetName.IsEmpty())
						{
							ItemCpsAssetMap.Add(Key, AssetName);
						}
					}
					if (Cols.Num() >= 4)
					{
						const FString Category = Cols[3].TrimStartAndEnd().ToUpper();
						if (!Category.IsEmpty())
						{
							ItemCpsCategoryMap.Add(Key, Category);
						}
					}
					if (Cols.Num() >= 5)
					{
						const FString FemFile = Cols[4].TrimStartAndEnd();
						if (!FemFile.IsEmpty())
						{
							ItemCpsFemaleFileMap.Add(Key, FemFile);
						}
					}
					if (Cols.Num() >= 6)
					{
						const FString FemAsset = NormalizeRegistryAssetPathOrStem(Cols[5]);
						if (!FemAsset.IsEmpty())
						{
							ItemCpsFemaleAssetMap.Add(Key, FemAsset);
						}
					}
					if (Cols.Num() >= 7)
					{
						const FString LeftFile = Cols[6].TrimStartAndEnd();
						if (!LeftFile.IsEmpty())
						{
							ItemCpsLeftFileMap.Add(Key, LeftFile);
						}
					}
					if (Cols.Num() >= 8)
					{
						const FString LeftAsset = NormalizeRegistryAssetPathOrStem(Cols[7]);
						if (!LeftAsset.IsEmpty())
						{
							ItemCpsLeftAssetMap.Add(Key, LeftAsset);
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
				if (Cols.Num() >= 16)
				{
					Entry.MinimapTex = Cols[5].TrimStartAndEnd();
					Entry.MapSizeX = FCString::Atof(*Cols[6].TrimStartAndEnd());
					Entry.MapStartX = FCString::Atof(*Cols[7].TrimStartAndEnd());
					Entry.MapSizeY = FCString::Atof(*Cols[8].TrimStartAndEnd());
					Entry.MapStartY = FCString::Atof(*Cols[9].TrimStartAndEnd());
					Entry.TexW = FCString::Atof(*Cols[10].TrimStartAndEnd());
					Entry.TexH = FCString::Atof(*Cols[11].TrimStartAndEnd());
					Entry.PosL = FCString::Atof(*Cols[12].TrimStartAndEnd());
					Entry.PosT = FCString::Atof(*Cols[13].TrimStartAndEnd());
					Entry.PosW = FCString::Atof(*Cols[14].TrimStartAndEnd());
					Entry.PosH = FCString::Atof(*Cols[15].TrimStartAndEnd());
					Entry.bHasAxisInfo = (Entry.MapSizeX > 0.0f && Entry.MapSizeY > 0.0f && Entry.TexW > 0.0f && Entry.TexH > 0.0f);
				}
				if (Cols.Num() >= 19)
				{
					Entry.bBossMap = (FCString::Atoi(*Cols[16].TrimStartAndEnd()) != 0);
					Entry.bUseAutoPotion = (FCString::Atoi(*Cols[17].TrimStartAndEnd()) != 0);
					Entry.bUseAutoPilot = (FCString::Atoi(*Cols[18].TrimStartAndEnd()) != 0);
				}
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

	// Load AudioRegistry.tsv (LogicalKey\tCategory\tAssetPath\tSourceFile[\tWavID\tCategoryID])
	AudioRegistryMap.Reset();
	AudioStemAliasMap.Reset();
	AudioWavIdMap.Reset();
	{
		TArray<FString> AudioLines;
		const FString AudioRegPath = FPaths::Combine(DataDir, TEXT("AudioRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(AudioLines, *AudioRegPath))
		{
			for (const FString& RawLine : AudioLines)
			{
				FString Line = RawLine;
				Line.ReplaceInline(TEXT("\r"), TEXT(""));
				if (Line.TrimStartAndEnd().IsEmpty()) continue;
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
					const FString KeyLower = KeyRaw.ToLower();
					AudioRegistryMap.Add(KeyLower, AssetPath);

					const FString AssetShortLower = FPackageName::GetShortName(AssetPath).ToLower();
					if (!AssetShortLower.IsEmpty())
					{
						AudioStemAliasMap.FindOrAdd(AssetShortLower) = AssetPath;
					}
					if (Cols.Num() >= 4)
					{
						const FString SrcLower = Cols[3].TrimStartAndEnd().ToLower();
						if (!SrcLower.IsEmpty())
						{
							AudioStemAliasMap.FindOrAdd(SrcLower) = AssetPath;
							const FString CleanFile = FPaths::GetCleanFilename(SrcLower);
							if (!CleanFile.IsEmpty())
							{
								AudioStemAliasMap.FindOrAdd(CleanFile) = AssetPath;
							}
							const FString StemOnly = FPaths::GetBaseFilename(SrcLower);
							if (!StemOnly.IsEmpty())
							{
								if (KeyLower.Equals(TEXT("sfx_") + StemOnly) || KeyLower.Equals(TEXT("bgm_") + StemOnly))
								{
									AudioStemAliasMap.Add(StemOnly, AssetPath);
								}
								else
								{
									AudioStemAliasMap.FindOrAdd(StemOnly) = AssetPath;
								}
							}
						}
					}
					if (Cols.Num() >= 5)
					{
						const FString WavIdStr = Cols[4].TrimStartAndEnd();
						if (WavIdStr.IsNumeric())
						{
							const int32 WavID = FCString::Atoi(*WavIdStr);
							if (WavID > 0)
							{
								AudioWavIdMap.FindOrAdd(WavID) = AssetPath;
							}
						}
					}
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

	// Step 7: Load ItemStats.tsv
	ItemStatsMap.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("ItemStats.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			ItemStatsMap.Reserve(Lines.Num());
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 27) continue;
				const FString MainS = Cols[0].TrimStartAndEnd();
				if (!MainS.IsNumeric()) continue;

				FRanItemStatMeta M;
				M.MainID = FCString::Atoi(*MainS);
				M.SubID = FCString::Atoi(*Cols[1].TrimStartAndEnd());
				M.ItemType = FCString::Atoi(*Cols[2].TrimStartAndEnd());
				M.SuitType = FCString::Atoi(*Cols[3].TrimStartAndEnd());
				M.Grade = FCString::Atoi(*Cols[4].TrimStartAndEnd());
				M.ReqClassFlags = ParseIntFlexible(Cols[5]);
				M.ReqLevel = FCString::Atoi(*Cols[6].TrimStartAndEnd());
				M.ReqPow = FCString::Atoi(*Cols[7].TrimStartAndEnd());
				M.ReqDex = FCString::Atoi(*Cols[8].TrimStartAndEnd());
				M.ReqInt = FCString::Atoi(*Cols[9].TrimStartAndEnd());
				M.ReqStr = FCString::Atoi(*Cols[10].TrimStartAndEnd());
				M.ReqSpi = FCString::Atoi(*Cols[11].TrimStartAndEnd());
				M.ReqStm = FCString::Atoi(*Cols[12].TrimStartAndEnd());
				M.AttackLow = FCString::Atoi(*Cols[13].TrimStartAndEnd());
				M.AttackHigh = FCString::Atoi(*Cols[14].TrimStartAndEnd());
				M.Defense = FCString::Atoi(*Cols[15].TrimStartAndEnd());
				M.ResistFire = FCString::Atoi(*Cols[16].TrimStartAndEnd());
				M.ResistIce = FCString::Atoi(*Cols[17].TrimStartAndEnd());
				M.ResistElec = FCString::Atoi(*Cols[18].TrimStartAndEnd());
				M.ResistPoison = FCString::Atoi(*Cols[19].TrimStartAndEnd());
				M.ResistSpirit = FCString::Atoi(*Cols[20].TrimStartAndEnd());
				M.BuyPrice = FCString::Atoi64(*Cols[21].TrimStartAndEnd());
				M.SellPrice = FCString::Atoi64(*Cols[22].TrimStartAndEnd());
				M.TurnNum = FCString::Atoi(*Cols[23].TrimStartAndEnd());
				M.MaxPile = FCString::Atoi(*Cols[24].TrimStartAndEnd());
				M.Weight = FCString::Atoi(*Cols[25].TrimStartAndEnd());
				M.FlagsMask = ParseIntFlexible(Cols[26]);
				if (Cols.Num() >= 29)
				{
					M.SkillBookMainID = FCString::Atoi(*Cols[27].TrimStartAndEnd());
					M.SkillBookSubID = FCString::Atoi(*Cols[28].TrimStartAndEnd());
				}
				if (Cols.Num() >= 30)
				{
					M.BoxItems = Cols[29].TrimStartAndEnd();
				}
				if (Cols.Num() >= 31)
				{
					M.AttackType = FCString::Atoi(*Cols[30].TrimStartAndEnd());
				}
				if (Cols.Num() >= 32)
				{
					M.HandFlags = ParseIntFlexible(Cols[31]);
				}
				if (Cols.Num() >= 33)
				{
					M.FieldFile = Cols[32].TrimStartAndEnd().ToLower();
				}
				if (Cols.Num() >= 35)
				{
					M.HitRate = FCString::Atoi(*Cols[33].TrimStartAndEnd());
					M.AvoidRate = FCString::Atoi(*Cols[34].TrimStartAndEnd());
				}
				if (Cols.Num() >= 36)
				{
					M.Addons = Cols[35].TrimStartAndEnd();
				}
				ItemStatsMap.Add(MakeNativeKey(M.MainID, M.SubID), M);
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] ItemStats.tsv not present yet at '%s'"), *Path);
		}
	}

	// Step 7: Load SkillMeta.tsv
	SkillMetaMap.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("SkillMeta.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			SkillMetaMap.Reserve(Lines.Num());
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 29) continue;
				const FString MainS = Cols[0].TrimStartAndEnd();
				if (!MainS.IsNumeric()) continue;

				FRanSkillMeta M;
				M.MainID = FCString::Atoi(*MainS);
				M.SubID = FCString::Atoi(*Cols[1].TrimStartAndEnd());
				M.SkillClassIdx = FCString::Atoi(*Cols[2].TrimStartAndEnd());
				M.RoleType = FCString::Atoi(*Cols[3].TrimStartAndEnd());
				M.Grade = FCString::Atoi(*Cols[4].TrimStartAndEnd());
				M.MaxLevel = FCString::Atoi(*Cols[5].TrimStartAndEnd());
				M.ActionType = FCString::Atoi(*Cols[6].TrimStartAndEnd());
				M.TargetType = FCString::Atoi(*Cols[7].TrimStartAndEnd());
				M.TargetRange = FCString::Atoi(*Cols[8].TrimStartAndEnd());
				M.ApplyRange = FCString::Atoi(*Cols[9].TrimStartAndEnd());
				M.ImpactSide = FCString::Atoi(*Cols[10].TrimStartAndEnd());
				M.LearnReqLevel = FCString::Atoi(*Cols[11].TrimStartAndEnd());
				M.LearnReqSkillPoint = FCString::Atoi(*Cols[12].TrimStartAndEnd());
				M.LearnReqMainID = FCString::Atoi(*Cols[13].TrimStartAndEnd());
				M.LearnReqSubID = FCString::Atoi(*Cols[14].TrimStartAndEnd());
				M.LearnReqSkillLevel = FCString::Atoi(*Cols[15].TrimStartAndEnd());
				M.LearnReqPow = FCString::Atoi(*Cols[16].TrimStartAndEnd());
				M.LearnReqDex = FCString::Atoi(*Cols[17].TrimStartAndEnd());
				M.LearnReqInt = FCString::Atoi(*Cols[18].TrimStartAndEnd());
				M.LearnReqStr = FCString::Atoi(*Cols[19].TrimStartAndEnd());
				M.LearnReqSpi = FCString::Atoi(*Cols[20].TrimStartAndEnd());
				M.LearnReqStm = FCString::Atoi(*Cols[21].TrimStartAndEnd());
				M.UseSp = FCString::Atoi(*Cols[22].TrimStartAndEnd());
				M.UseMp = FCString::Atoi(*Cols[23].TrimStartAndEnd());
				M.UseHp = FCString::Atoi(*Cols[24].TrimStartAndEnd());
				M.CooldownSec = FCString::Atof(*Cols[25].TrimStartAndEnd());
				M.DurationSec = FCString::Atof(*Cols[26].TrimStartAndEnd());
				M.BasicValLv0 = FCString::Atof(*Cols[27].TrimStartAndEnd());
				M.BasicValLvMax = FCString::Atof(*Cols[28].TrimStartAndEnd());
				if (Cols.Num() >= 31)
				{
					M.IconMain = FCString::Atoi(*Cols[29].TrimStartAndEnd());
					M.IconSub = FCString::Atoi(*Cols[30].TrimStartAndEnd());
				}
				if (Cols.Num() >= 32)
				{
					M.Desc = Cols[31].TrimStartAndEnd();
				}
				if (Cols.Num() >= 33)
				{
					const FString SkinStr = Cols[32].TrimStartAndEnd();
					M.TransformSkinID = SkinStr.IsEmpty() ? -1 : FCString::Atoi(*SkinStr);
				}

				auto ParseCommaInts = [](const FString& CsvStr, TArray<int32>& OutArr)
				{
					OutArr.Reset();
					const FString Clean = CsvStr.TrimStartAndEnd();
					if (Clean.IsEmpty()) return;
					TArray<FString> Parts;
					Clean.ParseIntoArray(Parts, TEXT(","), false);
					OutArr.Reserve(Parts.Num());
					for (const FString& P : Parts)
					{
						const FString TP = P.TrimStartAndEnd();
						OutArr.Add(TP.IsEmpty() ? 0 : FCString::Atoi(*TP));
					}
				};
				auto ParseCommaFloats = [](const FString& CsvStr, TArray<float>& OutArr)
				{
					OutArr.Reset();
					const FString Clean = CsvStr.TrimStartAndEnd();
					if (Clean.IsEmpty()) return;
					TArray<FString> Parts;
					Clean.ParseIntoArray(Parts, TEXT(","), false);
					OutArr.Reserve(Parts.Num());
					for (const FString& P : Parts)
					{
						const FString TP = P.TrimStartAndEnd();
						OutArr.Add(TP.IsEmpty() ? 0.0f : FCString::Atof(*TP));
					}
				};

				if (Cols.Num() >= 34)
				{
					const FString WStr = Cols[33].TrimStartAndEnd();
					M.NeedWeaponL = WStr.IsEmpty() ? 25 : FCString::Atoi(*WStr);
				}
				if (Cols.Num() >= 35)
				{
					const FString WStr = Cols[34].TrimStartAndEnd();
					M.NeedWeaponR = WStr.IsEmpty() ? 25 : FCString::Atoi(*WStr);
				}
				if (Cols.Num() >= 36) ParseCommaInts(Cols[35], M.ReqArrow);
				if (Cols.Num() >= 37) ParseCommaInts(Cols[36], M.ReqBullet);
				if (Cols.Num() >= 38) ParseCommaInts(Cols[37], M.ReqCharm);
				if (Cols.Num() >= 39) ParseCommaInts(Cols[38], M.UseMpLvl);
				if (Cols.Num() >= 40) ParseCommaInts(Cols[39], M.UseSpLvl);
				if (Cols.Num() >= 41) ParseCommaInts(Cols[40], M.UseHpLvl);
				if (Cols.Num() >= 42) ParseCommaFloats(Cols[41], M.CooldownLvl);
				if (Cols.Num() >= 43)
				{
					const FString HwStr = Cols[42].TrimStartAndEnd();
					M.bHiddenWeapon = !HwStr.IsEmpty() && (FCString::Atoi(*HwStr) != 0);
				}

				SkillMetaMap.Add(MakeNativeKey(M.MainID, M.SubID), M);
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] SkillMeta.tsv not present yet at '%s'"), *Path);
		}
	}

	// v4.9.4: Load ClassConstRegistry.tsv extended BEGIN/LVLUP AP/DP/PA/SA fields (cols 20..27)
	ClassConstExtMap.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("ClassConstRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 28) continue;
				const FString IdxStr = Cols[0].TrimStartAndEnd();
				if (!IdxStr.IsNumeric()) continue;
				const int32 ClassIdx = FCString::Atoi(*IdxStr);
				FRanClassConstExt Ext;
				Ext.BeginAP = FCString::Atof(*Cols[20].TrimStartAndEnd());
				Ext.BeginDP = FCString::Atof(*Cols[21].TrimStartAndEnd());
				Ext.BeginPA = FCString::Atof(*Cols[22].TrimStartAndEnd());
				Ext.BeginSA = FCString::Atof(*Cols[23].TrimStartAndEnd());
				Ext.LvlUpAP = FCString::Atof(*Cols[24].TrimStartAndEnd());
				Ext.LvlUpDP = FCString::Atof(*Cols[25].TrimStartAndEnd());
				Ext.LvlUpPA = FCString::Atof(*Cols[26].TrimStartAndEnd());
				Ext.LvlUpSA = FCString::Atof(*Cols[27].TrimStartAndEnd());
				ClassConstExtMap.Add(ClassIdx, Ext);
			}
		}
	}

	// Step 7: Load QuestRegistry.tsv
	QuestMetaMap.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("QuestRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			QuestMetaMap.Reserve(Lines.Num());
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 3) continue;
				const FString QIdStr = Cols[0].TrimStartAndEnd();
				if (!QIdStr.IsNumeric()) continue;

				FRanQuestMeta Q;
				Q.QuestID = FCString::Atoi(*QIdStr);
				Q.QuestFile = Cols[1].TrimStartAndEnd();
				Q.Title = Cols[2].TrimStartAndEnd();
				if (Cols.Num() >= 4) Q.Desc = Cols[3].TrimStartAndEnd();
				if (Cols.Num() >= 5) Q.LimitTime = FCString::Atoi(*Cols[4].TrimStartAndEnd());
				if (Cols.Num() >= 6) Q.LimitParty = FCString::Atoi(*Cols[5].TrimStartAndEnd());
				if (Cols.Num() >= 7) Q.bRepeat = (FCString::Atoi(*Cols[6].TrimStartAndEnd()) != 0) || Cols[6].TrimStartAndEnd().Equals(TEXT("true"), ESearchCase::IgnoreCase);
				if (Cols.Num() >= 8) Q.bGiveUp = (FCString::Atoi(*Cols[7].TrimStartAndEnd()) != 0) || Cols[7].TrimStartAndEnd().Equals(TEXT("true"), ESearchCase::IgnoreCase);
				if (Cols.Num() >= 10)
				{
					Q.StartMapMain = FCString::Atoi(*Cols[8].TrimStartAndEnd());
					Q.StartMapSub = FCString::Atoi(*Cols[9].TrimStartAndEnd());
				}
				if (Cols.Num() >= 12)
				{
					Q.StartNpcMain = FCString::Atoi(*Cols[10].TrimStartAndEnd());
					Q.StartNpcSub = FCString::Atoi(*Cols[11].TrimStartAndEnd());
				}
				if (Cols.Num() >= 13) Q.StepCount = FCString::Atoi(*Cols[12].TrimStartAndEnd());
				if (Cols.Num() >= 14) Q.StepTitles = Cols[13].TrimStartAndEnd();
				if (Cols.Num() >= 15) Q.StepObjectives = Cols[14].TrimStartAndEnd();
				if (Cols.Num() >= 16) Q.RewardExp = FCString::Atoi64(*Cols[15].TrimStartAndEnd());
				if (Cols.Num() >= 17) Q.RewardMoney = FCString::Atoi64(*Cols[16].TrimStartAndEnd());
				if (Cols.Num() >= 18) Q.RewardSkillPoints = FCString::Atoi(*Cols[17].TrimStartAndEnd());
				if (Cols.Num() >= 19) Q.RewardStats = FCString::Atoi(*Cols[18].TrimStartAndEnd());
				if (Cols.Num() >= 20) Q.RewardItems = Cols[19].TrimStartAndEnd();
				QuestMetaMap.Add(Q.QuestID, Q);
			}
		}
	}

	// Step 7: Load NpcTalkRegistry.tsv
	NpcDialogueMap.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("NpcTalkRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 8) continue;
				const FString TalkFile = FPaths::GetCleanFilename(Cols[0].TrimStartAndEnd()).ToLower();
				if (TalkFile.IsEmpty() || TalkFile.Equals(TEXT("talkfile"))) continue;

				const int32 BasicMask = ParseIntFlexible(Cols[1]);
				const int32 DialogID = FCString::Atoi(*Cols[2].TrimStartAndEnd());
				const FString TalkText = Cols[3].TrimStartAndEnd();

				TMap<int32, FRanNpcDialoguePage>& Pages = NpcDialogueMap.FindOrAdd(TalkFile);
				FRanNpcDialoguePage& Page = Pages.FindOrAdd(DialogID);
				Page.TalkFile = TalkFile;
				Page.BasicFlagsMask = BasicMask;
				Page.DialogID = DialogID;
				if (!TalkText.IsEmpty() && Page.TalkText.IsEmpty())
				{
					Page.TalkText = TalkText;
				}

				FRanNpcTalkAnswer Ans;
				Ans.AnswerIdx = FCString::Atoi(*Cols[4].TrimStartAndEnd());
				Ans.GlobID = FCString::Atoi(*Cols[5].TrimStartAndEnd());
				Ans.ActionType = FCString::Atoi(*Cols[6].TrimStartAndEnd());
				Ans.ActionNo = FCString::Atoi(*Cols[7].TrimStartAndEnd());
				if (Cols.Num() >= 9) Ans.ActionParam1 = FCString::Atoi(*Cols[8].TrimStartAndEnd());
				if (Cols.Num() >= 10) Ans.ActionParam2 = FCString::Atoi(*Cols[9].TrimStartAndEnd());
				if (Cols.Num() >= 11) Ans.BusFile = Cols[10].TrimStartAndEnd();
				if (Cols.Num() >= 12) Ans.NeedItems = Cols[11].TrimStartAndEnd();
				if (Cols.Num() >= 13) Ans.ResultItems = Cols[12].TrimStartAndEnd();
				if (Cols.Num() >= 14) Ans.QuestStartIDs = Cols[13].TrimStartAndEnd();
				if (Cols.Num() >= 15) Ans.QuestStepID = FCString::Atoi(*Cols[14].TrimStartAndEnd());
				if (Cols.Num() >= 16) Ans.RandomPageIDs = Cols[15].TrimStartAndEnd();
				if (Cols.Num() >= 17) Ans.AnswerText = Cols[16].TrimStartAndEnd();
				if (!Ans.AnswerText.IsEmpty() || Ans.ActionType != 0 || Ans.ActionNo != 0)
				{
					Page.Answers.Add(Ans);
				}
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] NpcTalkRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	// Step 7: Load CrowSaleRegistry.tsv
	CrowSaleMetaMap.Reset();
	CrowSaleItemsByFile.Reset();
	NpcShopItemsByFile.Reset();
	ExchangeRecipesByFile.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("CrowSaleRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 5) continue;
				const FString CrowMainS = Cols[0].TrimStartAndEnd();
				if (CrowMainS.Equals(TEXT("CrowMain"), ESearchCase::IgnoreCase)) continue;

				const int32 CrowMain = FCString::Atoi(*CrowMainS);
				const int32 CrowSub = FCString::Atoi(*Cols[1].TrimStartAndEnd());
				const FString Kind = Cols[2].TrimStartAndEnd().ToUpper();
				const FString SaleFileRaw = Cols[3].TrimStartAndEnd();
				const FString SaleFileLower = FPaths::GetCleanFilename(SaleFileRaw).ToLower();
				const int32 TabIdx = FCString::Atoi(*Cols[4].TrimStartAndEnd());
				const FString TabName = (Cols.Num() >= 6) ? Cols[5].TrimStartAndEnd() : FString();

				if (Kind == TEXT("CROW_META") && CrowMain >= 0 && CrowSub >= 0)
				{
					FRanCrowSaleMeta& Meta = CrowSaleMetaMap.FindOrAdd(MakeNativeKey(CrowMain, CrowSub));
					Meta.CrowMain = CrowMain;
					Meta.CrowSub = CrowSub;

					// Support single-file or delimited multi-file tokens in SaleFile (and optional TabName/ReqItems)
					TArray<FString> Tokens;
					SaleFileRaw.ParseIntoArray(Tokens, TEXT("|"), true);
					if (Tokens.Num() == 1 && SaleFileRaw.Contains(TEXT(",")))
					{
						SaleFileRaw.ParseIntoArray(Tokens, TEXT(","), true);
					}
					if (!TabName.IsEmpty() && (TabName.Contains(TEXT(".")) || TabName.Contains(TEXT("|"))))
					{
						TArray<FString> Extra;
						TabName.ParseIntoArray(Extra, TEXT("|"), true);
						Tokens.Append(Extra);
					}
					for (const FString& TokRaw : Tokens)
					{
						const FString Tok = FPaths::GetCleanFilename(TokRaw.TrimStartAndEnd()).ToLower();
						if (Tok.IsEmpty()) continue;
						if (Tok.EndsWith(TEXT(".ntk")))
						{
							Meta.TalkFile = Tok;
						}
						else if (Tok.EndsWith(TEXT(".crowsale")))
						{
							Meta.CrowSaleFiles.AddUnique(Tok);
						}
						else if (Tok.EndsWith(TEXT(".npcshop")))
						{
							Meta.NpcShopFile = Tok;
						}
						else if (Tok.EndsWith(TEXT(".npcex")))
						{
							Meta.ExchangeFile = Tok;
						}
						else if (Tok.EndsWith(TEXT(".cshop")))
						{
							Meta.CurrencyShopFile = Tok;
						}
						else if (Tok.EndsWith(TEXT(".cpshop")))
						{
							Meta.ContributionShopFile = Tok;
						}
					}
					if (Cols.Num() >= 23)
					{
						const FString CShopTail = FPaths::GetCleanFilename(Cols[22].TrimStartAndEnd()).ToLower();
						if (!CShopTail.IsEmpty())
						{
							Meta.CurrencyShopFile = CShopTail;
						}
					}
					if (Cols.Num() >= 24)
					{
						const FString CPShopTail = FPaths::GetCleanFilename(Cols[23].TrimStartAndEnd()).ToLower();
						if (!CPShopTail.IsEmpty())
						{
							Meta.ContributionShopFile = CPShopTail;
						}
					}
				}
				else if (Kind == TEXT("CROWSALE") && Cols.Num() >= 20)
				{
					FRanCrowSaleItemEntry Item;
					Item.SaleFile = SaleFileLower;
					Item.TabIdx = TabIdx;
					Item.TabName = TabName;
					Item.PosX = FCString::Atoi(*Cols[6].TrimStartAndEnd());
					Item.PosY = FCString::Atoi(*Cols[7].TrimStartAndEnd());
					Item.MainID = FCString::Atoi(*Cols[8].TrimStartAndEnd());
					Item.SubID = FCString::Atoi(*Cols[9].TrimStartAndEnd());
					Item.TurnNum = FMath::Max(1, FCString::Atoi(*Cols[10].TrimStartAndEnd()));
					Item.cDmg = FCString::Atoi(*Cols[11].TrimStartAndEnd());
					Item.cDef = FCString::Atoi(*Cols[12].TrimStartAndEnd());
					Item.cResF = FCString::Atoi(*Cols[13].TrimStartAndEnd());
					Item.cResI = FCString::Atoi(*Cols[14].TrimStartAndEnd());
					Item.cResE = FCString::Atoi(*Cols[15].TrimStartAndEnd());
					Item.cResP = FCString::Atoi(*Cols[16].TrimStartAndEnd());
					Item.cResS = FCString::Atoi(*Cols[17].TrimStartAndEnd());
					Item.NpcSellValue = FCString::Atoi64(*Cols[18].TrimStartAndEnd());
					Item.Price = FCString::Atoi64(*Cols[19].TrimStartAndEnd());
					if (!SaleFileLower.IsEmpty())
					{
						CrowSaleItemsByFile.FindOrAdd(SaleFileLower).Add(Item);
					}
					if (CrowMain >= 0 && CrowSub >= 0)
					{
						FRanCrowSaleMeta& Meta = CrowSaleMetaMap.FindOrAdd(MakeNativeKey(CrowMain, CrowSub));
						Meta.CrowMain = CrowMain;
						Meta.CrowSub = CrowSub;
						if (!SaleFileLower.IsEmpty()) Meta.CrowSaleFiles.AddUnique(SaleFileLower);
						Meta.CrowSaleItems.Add(Item);
					}
				}
				else if (Kind == TEXT("NPCSHOP") && Cols.Num() >= 20)
				{
					FRanNpcShopItemEntry Item;
					Item.SaleFile = SaleFileLower;
					Item.ShopType = TabIdx;
					Item.CategoryName = TabName;
					Item.MainID = FCString::Atoi(*Cols[8].TrimStartAndEnd());
					Item.SubID = FCString::Atoi(*Cols[9].TrimStartAndEnd());
					Item.TurnNum = FMath::Max(1, FCString::Atoi(*Cols[10].TrimStartAndEnd()));
					Item.Price = FCString::Atoi64(*Cols[19].TrimStartAndEnd());
					Item.ShopOption = (Cols.Num() >= 22) ? FCString::Atoi(*Cols[21].TrimStartAndEnd()) : 0;
					if (!SaleFileLower.IsEmpty())
					{
						NpcShopItemsByFile.FindOrAdd(SaleFileLower).Add(Item);
					}
					if (CrowMain >= 0 && CrowSub >= 0)
					{
						FRanCrowSaleMeta& Meta = CrowSaleMetaMap.FindOrAdd(MakeNativeKey(CrowMain, CrowSub));
						Meta.CrowMain = CrowMain;
						Meta.CrowSub = CrowSub;
						if (!SaleFileLower.IsEmpty() && Meta.NpcShopFile.IsEmpty()) Meta.NpcShopFile = SaleFileLower;
						Meta.NpcShopItems.Add(Item);
					}
				}
				else if (Kind == TEXT("EXCHANGE") && Cols.Num() >= 21)
				{
					FRanExchangeRecipeEntry Rec;
					Rec.SaleFile = SaleFileLower;
					Rec.TradeID = (TabIdx > 0) ? TabIdx : FCString::Atoi(*Cols[6].TrimStartAndEnd());
					Rec.ResMain = FCString::Atoi(*Cols[8].TrimStartAndEnd());
					Rec.ResSub = FCString::Atoi(*Cols[9].TrimStartAndEnd());
					Rec.ResNum = FMath::Max(1, FCString::Atoi(*Cols[10].TrimStartAndEnd()));
					Rec.Price = FCString::Atoi64(*Cols[19].TrimStartAndEnd());
					Rec.ReqItems = Cols[20].TrimStartAndEnd();
					if (!SaleFileLower.IsEmpty())
					{
						ExchangeRecipesByFile.FindOrAdd(SaleFileLower).Add(Rec);
					}
					if (CrowMain >= 0 && CrowSub >= 0)
					{
						FRanCrowSaleMeta& Meta = CrowSaleMetaMap.FindOrAdd(MakeNativeKey(CrowMain, CrowSub));
						Meta.CrowMain = CrowMain;
						Meta.CrowSub = CrowSub;
						if (!SaleFileLower.IsEmpty() && Meta.ExchangeFile.IsEmpty()) Meta.ExchangeFile = SaleFileLower;
						Meta.ExchangeRecipes.Add(Rec);
					}
				}
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] CrowSaleRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	// Step 7: Load CrowSpawnRegistry.tsv
	CrowSpawnMap.Reset();
	TotalCrowSpawnCount = 0;
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("CrowSpawnRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 9) continue;
				const FString StemLower = Cols[0].TrimStartAndEnd().ToLower();
				if (StemLower.IsEmpty() || StemLower.Equals(TEXT("wldstem"))) continue;

				FRanCrowSpawnEntry S;
				S.WldStem = StemLower;
				S.CrowMain = FCString::Atoi(*Cols[1].TrimStartAndEnd());
				S.CrowSub = FCString::Atoi(*Cols[2].TrimStartAndEnd());
				S.CrowType = FCString::Atoi(*Cols[3].TrimStartAndEnd());
				S.bIsBoss = (FCString::Atoi(*Cols[4].TrimStartAndEnd()) != 0) || Cols[4].TrimStartAndEnd().Equals(TEXT("true"), ESearchCase::IgnoreCase);
				S.RanPos = FVector(
					FCString::Atof(*Cols[5].TrimStartAndEnd()),
					FCString::Atof(*Cols[6].TrimStartAndEnd()),
					FCString::Atof(*Cols[7].TrimStartAndEnd()));
				S.RegenSec = FCString::Atof(*Cols[8].TrimStartAndEnd());
				if (Cols.Num() >= 10) S.Label = Cols[9].TrimStartAndEnd();
				CrowSpawnMap.FindOrAdd(StemLower).Add(S);
				TotalCrowSpawnCount++;
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] CrowSpawnRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	UE_LOG(LogRanNetBridge, Display,
		TEXT("[RanNetBridge] Step 7 Tables: ItemStats=%d SkillMeta=%d Quests=%d NpcTalkFiles=%d CrowSaleMeta=%d CrowSpawns=%d"),
		ItemStatsMap.Num(), SkillMetaMap.Num(), QuestMetaMap.Num(), NpcDialogueMap.Num(), CrowSaleMetaMap.Num(), TotalCrowSpawnCount);

	// Phase C (v4.5.0): Load MapEffectsRegistry.tsv (WldStem\tEffectName\tEgpStem\tRanX\tRanY\tRanZ\tYawDeg\tScale\tVal1\tVal2)
	MapEffectsRegistry.Reset();
	TotalMapEffectPlacementCount = 0;
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("MapEffectsRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 8) continue;
				const FString WldLower = Cols[0].TrimStartAndEnd().ToLower();
				if (WldLower.IsEmpty() || WldLower.Equals(TEXT("wldstem"))) continue;

				FRanMapEffectPlacement P;
				P.WldStem = WldLower;
				P.EffectName = Cols[1].TrimStartAndEnd();
				P.EgpStem = Cols[2].TrimStartAndEnd().ToLower();
				if (P.EgpStem.StartsWith(TEXT("-"))) P.EgpStem.RightChopInline(1);
				if (P.EgpStem.EndsWith(TEXT(".egp"))) P.EgpStem.LeftChopInline(4);
				if (P.EgpStem.IsEmpty()) continue;
				P.RanX = FCString::Atof(*Cols[3].TrimStartAndEnd());
				P.RanY = FCString::Atof(*Cols[4].TrimStartAndEnd());
				P.RanZ = FCString::Atof(*Cols[5].TrimStartAndEnd());
				P.YawDeg = FCString::Atof(*Cols[6].TrimStartAndEnd());
				P.Scale = FMath::Clamp(FCString::Atof(*Cols[7].TrimStartAndEnd()), 0.05f, 30.0f);
				P.Val1 = (Cols.Num() >= 9) ? FCString::Atof(*Cols[8].TrimStartAndEnd()) : 0.0f;
				P.Val2 = (Cols.Num() >= 10) ? FCString::Atof(*Cols[9].TrimStartAndEnd()) : 0.0f;

				MapEffectsRegistry.FindOrAdd(WldLower).Add(P);
				TotalMapEffectPlacementCount++;
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] MapEffectsRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	// Phase C (v4.5.0): Load EffectEgpRegistry.tsv
	// EgpStem\tLayerIdx\tTypeID\tTypeName\tTextureStem\tBlendMode\tColorR\tColorG\tColorB\tColorA\tSizeStart\tSizeEnd\tRate\tLifeTime\tLocalX\tLocalY\tLocalZ\tSfxStem\tFlags
	EffectEgpRegistry.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("EffectEgpRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 14) continue;
				FString EgpLower = Cols[0].TrimStartAndEnd().ToLower();
				if (EgpLower.IsEmpty() || EgpLower.Equals(TEXT("egpstem"))) continue;
				if (EgpLower.StartsWith(TEXT("-"))) EgpLower.RightChopInline(1);
				if (EgpLower.EndsWith(TEXT(".egp"))) EgpLower.LeftChopInline(4);

				FRanEffectEgpLayer L;
				L.EgpStem = EgpLower;
				L.LayerIdx = FCString::Atoi(*Cols[1].TrimStartAndEnd());
				L.TypeID = ParseIntFlexible(Cols[2]);
				L.TypeName = Cols[3].TrimStartAndEnd();
				L.TextureStem = Cols[4].TrimStartAndEnd().ToLower();
				L.BlendMode = FCString::Atoi(*Cols[5].TrimStartAndEnd());
				L.ColorR = FCString::Atof(*Cols[6].TrimStartAndEnd());
				L.ColorG = FCString::Atof(*Cols[7].TrimStartAndEnd());
				L.ColorB = FCString::Atof(*Cols[8].TrimStartAndEnd());
				L.ColorA = FCString::Atof(*Cols[9].TrimStartAndEnd());
				L.SizeStart = FCString::Atof(*Cols[10].TrimStartAndEnd());
				L.SizeEnd = FCString::Atof(*Cols[11].TrimStartAndEnd());
				L.Rate = FCString::Atof(*Cols[12].TrimStartAndEnd());
				L.LifeTime = FCString::Atof(*Cols[13].TrimStartAndEnd());
				L.LocalX = (Cols.Num() >= 15) ? FCString::Atof(*Cols[14].TrimStartAndEnd()) : 0.0f;
				L.LocalY = (Cols.Num() >= 16) ? FCString::Atof(*Cols[15].TrimStartAndEnd()) : 0.0f;
				L.LocalZ = (Cols.Num() >= 17) ? FCString::Atof(*Cols[16].TrimStartAndEnd()) : 0.0f;
				L.SfxStem = (Cols.Num() >= 18) ? Cols[17].TrimStartAndEnd().ToLower() : FString();
				L.Flags = (Cols.Num() >= 19) ? ParseIntFlexible(Cols[18]) : 0;

				EffectEgpRegistry.FindOrAdd(EgpLower).Add(L);
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] EffectEgpRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	// Phase C (v4.5.0): Load RankRegistry.tsv (RankIndex\tMinMMR\tRankName\tBadgeFile\tAssetPath\tAltAssetPath)
	RankRegistry.Reset();
	{
		static const struct { int32 MinMMR; const TCHAR* Name; } GDefaultRanks[10] = {
			{     0, TEXT("Beginner") },
			{  3000, TEXT("Trainee") },
			{  4800, TEXT("Amatuer") },
			{  6800, TEXT("Hustler") },
			{  9000, TEXT("Veterean") },
			{ 11400, TEXT("SemiPro") },
			{ 13400, TEXT("Professional") },
			{ 15600, TEXT("Master") },
			{ 17800, TEXT("Legend") },
			{ 20000, TEXT("Immortal") }
		};
		for (int32 i = 0; i < 10; ++i)
		{
			FRanRankEntry E;
			E.RankIndex = i;
			E.MinMMR = GDefaultRanks[i].MinMMR;
			E.RankName = GDefaultRanks[i].Name;
			E.BadgeFile = FString::Printf(TEXT("rank%d.png"), i + 1);
			E.AssetPath = FRanCharacterAppearance::ResolveRankBadgePath(i, false);
			E.AltAssetPath = FRanCharacterAppearance::ResolveRankBadgePath(i, true);
			RankRegistry.Add(E);
		}

		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("RankRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			TArray<FRanRankEntry> ParsedRanks;
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 5) continue;
				const FString First = Cols[0].TrimStartAndEnd();
				if (First.IsEmpty() || First.Equals(TEXT("RankIndex"), ESearchCase::IgnoreCase)) continue;

				FRanRankEntry E;
				E.RankIndex = FCString::Atoi(*First);
				E.MinMMR = FCString::Atoi(*Cols[1].TrimStartAndEnd());
				E.RankName = Cols[2].TrimStartAndEnd();
				E.BadgeFile = Cols[3].TrimStartAndEnd();
				E.AssetPath = Cols[4].TrimStartAndEnd();
				if (!E.AssetPath.IsEmpty() && !E.AssetPath.Contains(TEXT(".")))
				{
					const FString Leaf = FPackageName::GetShortName(E.AssetPath);
					E.AssetPath = FString::Printf(TEXT("%s.%s"), *E.AssetPath, *Leaf);
				}
				E.AltAssetPath = (Cols.Num() >= 6) ? Cols[5].TrimStartAndEnd() : FRanCharacterAppearance::ResolveRankBadgePath(E.RankIndex, true);
				if (!E.AltAssetPath.IsEmpty() && !E.AltAssetPath.Contains(TEXT(".")))
				{
					const FString Leaf = FPackageName::GetShortName(E.AltAssetPath);
					E.AltAssetPath = FString::Printf(TEXT("%s.%s"), *E.AltAssetPath, *Leaf);
				}
				ParsedRanks.Add(E);
			}
			if (ParsedRanks.Num() > 0)
			{
				ParsedRanks.Sort([](const FRanRankEntry& A, const FRanRankEntry& B)
				{
					return (A.MinMMR != B.MinMMR) ? (A.MinMMR < B.MinMMR) : (A.RankIndex < B.RankIndex);
				});
				RankRegistry = MoveTemp(ParsedRanks);
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] RankRegistry.tsv not present yet at '%s'; using 10-tier Rank.ini fallback"), *Path);
		}
	}

	// Phase D (v4.6.0): Load MapPropsRegistry.tsv (WldStem\tPropAsset\tRanX\tRanY\tRanZ\tPitchDeg\tYawDeg\tRollDeg\tScaleX\tScaleY\tScaleZ\tIsMasked)
	MapPropsRegistry.Reset();
	TotalMapPropPlacementCount = 0;
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("MapPropsRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 11) continue;
				const FString WldLower = Cols[0].TrimStartAndEnd().ToLower();
				if (WldLower.IsEmpty() || WldLower.Equals(TEXT("wldstem"))) continue;
				const FString PropAsset = Cols[1].TrimStartAndEnd();
				if (PropAsset.IsEmpty()) continue;

				FRanMapPropPlacement P;
				P.WldStem = WldLower;
				P.PropAsset = PropAsset;
				P.RanX = FCString::Atof(*Cols[2].TrimStartAndEnd());
				P.RanY = FCString::Atof(*Cols[3].TrimStartAndEnd());
				P.RanZ = FCString::Atof(*Cols[4].TrimStartAndEnd());
				P.PitchDeg = FCString::Atof(*Cols[5].TrimStartAndEnd());
				P.YawDeg = FCString::Atof(*Cols[6].TrimStartAndEnd());
				P.RollDeg = FCString::Atof(*Cols[7].TrimStartAndEnd());
				P.ScaleX = FCString::Atof(*Cols[8].TrimStartAndEnd());
				P.ScaleY = FCString::Atof(*Cols[9].TrimStartAndEnd());
				P.ScaleZ = FCString::Atof(*Cols[10].TrimStartAndEnd());
				if (FMath::IsNearlyZero(P.ScaleX)) P.ScaleX = 1.0f;
				if (FMath::IsNearlyZero(P.ScaleY)) P.ScaleY = 1.0f;
				if (FMath::IsNearlyZero(P.ScaleZ)) P.ScaleZ = 1.0f;
				P.bIsMasked = (Cols.Num() >= 12)
					&& (FCString::Atoi(*Cols[11].TrimStartAndEnd()) != 0 || Cols[11].TrimStartAndEnd().Equals(TEXT("true"), ESearchCase::IgnoreCase));

				MapPropsRegistry.FindOrAdd(WldLower).Add(P);
				++TotalMapPropPlacementCount;
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] MapPropsRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	UE_LOG(LogRanNetBridge, Display,
		TEXT("[RanNetBridge] Phase C/D Tables: MapEffectStems=%d MapEffectPlacements=%d EgpStems=%d Ranks=%d MapPropStems=%d MapPropPlacements=%d ItemCpsRows=%d"),
		MapEffectsRegistry.Num(), TotalMapEffectPlacementCount, EffectEgpRegistry.Num(), RankRegistry.Num(), MapPropsRegistry.Num(), TotalMapPropPlacementCount, ItemCpsCategoryMap.Num());

	// Phase E (v4.7.0): Load SkillEffectsRegistry.tsv
	SkillEffectsMap.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("SkillEffectsRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			SkillEffectsMap.Reserve(Lines.Num());
			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine;
				Line.ReplaceInline(TEXT("\r"), TEXT(""));
				if (Line.TrimStartAndEnd().IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 10) continue;
				const FString MainS = Cols[0].TrimStartAndEnd();
				if (!MainS.IsNumeric()) continue;

				auto ColStr = [&Cols](int32 Idx) -> FString
				{
					return Cols.IsValidIndex(Idx) ? Cols[Idx].TrimStartAndEnd() : FString();
				};
				auto ColInt = [&Cols](int32 Idx) -> int32
				{
					return Cols.IsValidIndex(Idx) ? FCString::Atoi(*Cols[Idx].TrimStartAndEnd()) : 0;
				};

				FRanSkillEffectsEntry E;
				E.MainID = FCString::Atoi(*MainS);
				E.SubID = ColInt(1);
				E.AnimMain = ColInt(2);
				E.AnimSub = ColInt(3);
				E.Delay4Damage = Cols.IsValidIndex(4) ? FCString::Atof(*Cols[4].TrimStartAndEnd()) : 0.0f;
				E.TargTime = ColInt(5);
				E.TargPosA = ColInt(6);
				E.TargPosB = ColInt(7);
				const FString TargOneStr = ColStr(8);
				E.bTargOne = (FCString::Atoi(*TargOneStr) != 0) || TargOneStr.Equals(TEXT("true"), ESearchCase::IgnoreCase);
				ParseSkillEffectSlotSpec(ColStr(9), E.TargTime, E.TargPosA, E.TargSlot);
				E.TargEgp = E.TargSlot.DefaultStem;

				ParseSkillEffectSlotSpec(ColStr(12), ColInt(10), ColInt(11), E.SelfZones[0]);
				ParseSkillEffectSlotSpec(ColStr(15), ColInt(13), ColInt(14), E.SelfZones[1]);
				ParseSkillEffectSlotSpec(ColStr(18), ColInt(16), ColInt(17), E.SelfZones[2]);

				ParseSkillEffectSlotSpec(ColStr(21), ColInt(19), ColInt(20), E.TargZones[0]);
				ParseSkillEffectSlotSpec(ColStr(24), ColInt(22), ColInt(23), E.TargZones[1]);
				ParseSkillEffectSlotSpec(ColStr(27), ColInt(25), ColInt(26), E.TargZones[2]);

				ParseSkillEffectSlotSpec(ColStr(29), ColInt(28), 0, E.SelfBodySlot);
				E.SelfBodyEgp = E.SelfBodySlot.DefaultStem;

				ParseSkillEffectSlotSpec(ColStr(31), ColInt(30), 0, E.TargBodies[0]);
				ParseSkillEffectSlotSpec(ColStr(33), ColInt(32), 0, E.TargBodies[1]);

				ParseSkillEffectSlotSpec(ColStr(34), 3, 0, E.HoldoutSlot);
				E.HoldoutEgp = E.HoldoutSlot.DefaultStem;

				SkillEffectsMap.Add(MakeNativeKey(E.MainID, E.SubID), E);
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] SkillEffectsRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	// Phase E (v4.7.0): Load EffectCharRegistry.tsv
	// FileName\tIsArray\tPieceType\tLayerIdx\tEffTypeID\tEffTypeName\tEgpRef\tTextureStem\tColorRGBA\tIntensity\tFlags
	EffectCharMap.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("EffectCharRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine;
				Line.ReplaceInline(TEXT("\r"), TEXT(""));
				if (Line.TrimStartAndEnd().IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 9) continue;
				const FString RawFile = Cols[0].TrimStartAndEnd();
				if (RawFile.IsEmpty() || RawFile.Equals(TEXT("FileName"), ESearchCase::IgnoreCase)) continue;
				const FString FileKey = NormalizeRanStem(RawFile);
				if (FileKey.IsEmpty()) continue;

				FRanEffectCharLayer Layer;
				Layer.FileName = FileKey;
				const FString ArrStr = Cols[1].TrimStartAndEnd();
				Layer.bIsArray = (FCString::Atoi(*ArrStr) != 0) || ArrStr.Equals(TEXT("true"), ESearchCase::IgnoreCase);
				Layer.PieceType = FCString::Atoi(*Cols[2].TrimStartAndEnd());
				Layer.LayerIdx = FCString::Atoi(*Cols[3].TrimStartAndEnd());
				Layer.EffTypeID = ParseIntFlexible(Cols[4]);
				Layer.EffTypeName = Cols[5].TrimStartAndEnd();
				Layer.EgpRef = NormalizeRanStem(Cols[6], TEXT(".egp"));
				Layer.TextureStem = NormalizeRanStem(Cols[7]);

				const FString ColorStr = Cols[8].TrimStartAndEnd();
				if (!ColorStr.IsEmpty())
				{
					TArray<FString> RgbaParts;
					ColorStr.ParseIntoArray(RgbaParts, TEXT(","), true);
					if (RgbaParts.Num() >= 3)
					{
						Layer.ColorR = FCString::Atof(*RgbaParts[0].TrimStartAndEnd());
						Layer.ColorG = FCString::Atof(*RgbaParts[1].TrimStartAndEnd());
						Layer.ColorB = FCString::Atof(*RgbaParts[2].TrimStartAndEnd());
						Layer.ColorA = (RgbaParts.Num() >= 4) ? FCString::Atof(*RgbaParts[3].TrimStartAndEnd()) : 1.0f;
					}
				}
				Layer.Color = FLinearColor(Layer.ColorR, Layer.ColorG, Layer.ColorB, Layer.ColorA);
				Layer.Intensity = Cols.IsValidIndex(9) && !Cols[9].TrimStartAndEnd().IsEmpty()
					? FCString::Atof(*Cols[9].TrimStartAndEnd())
					: 1.0f;
				Layer.Flags = Cols.IsValidIndex(10) ? ParseIntFlexible(Cols[10]) : 0;

				EffectCharMap.FindOrAdd(FileKey).Add(Layer);
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] EffectCharRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	// Phase E (v4.7.0): Load AnimCfgRegistry.tsv
	// CfgStem\tSkeletonStem\tMainType\tSubType\tFlag\tUnitTime\tSTime\tETime\tStrikeEvents\tSoundEvents
	AnimCfgMap.Reset();
	AnimCfgActionIndex.Reset();
	TotalAnimCfgStrikeCount = 0;
	TotalAnimCfgSoundCount = 0;
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("AnimCfgRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			AnimCfgMap.Reserve(Lines.Num());
			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine;
				Line.ReplaceInline(TEXT("\r"), TEXT(""));
				if (Line.TrimStartAndEnd().IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 8) continue;
				const FString CfgRaw = Cols[0].TrimStartAndEnd();
				if (CfgRaw.IsEmpty() || CfgRaw.Equals(TEXT("CfgStem"), ESearchCase::IgnoreCase)) continue;
				const FString CfgStem = NormalizeRanStem(CfgRaw, TEXT(".cfg"));
				if (CfgStem.IsEmpty()) continue;

				FRanAnimCfgEntry Entry;
				Entry.CfgStem = CfgStem;
				Entry.SkeletonStem = NormalizeAnimSkeletonStem(Cols[1]);
				Entry.MainType = FCString::Atoi(*Cols[2].TrimStartAndEnd());
				Entry.SubType = FCString::Atoi(*Cols[3].TrimStartAndEnd());
				Entry.Flag = ParseIntFlexible(Cols[4]);
				Entry.UnitTime = FMath::Max(1, FCString::Atoi(*Cols[5].TrimStartAndEnd()));
				Entry.STime = FCString::Atoi(*Cols[6].TrimStartAndEnd());
				Entry.ETime = FCString::Atoi(*Cols[7].TrimStartAndEnd());

				if (Cols.IsValidIndex(8))
				{
					const FString StrikeSpec = Cols[8].TrimStartAndEnd();
					if (!StrikeSpec.IsEmpty())
					{
						TArray<FString> Tokens;
						StrikeSpec.ParseIntoArray(Tokens, TEXT(";"), true);
						for (const FString& Tok : Tokens)
						{
							TArray<FString> Parts;
							Tok.ParseIntoArray(Parts, TEXT(":"), false);
							if (Parts.Num() >= 3)
							{
								FRanAnimStrikeEvent Ev;
								Ev.Piece = FCString::Atoi(*Parts[0].TrimStartAndEnd());
								Ev.Effect = FCString::Atoi(*Parts[1].TrimStartAndEnd());
								Ev.Frame = FCString::Atoi(*Parts[2].TrimStartAndEnd());
								Entry.StrikeEvents.Add(Ev);
								++TotalAnimCfgStrikeCount;
							}
						}
					}
				}

				if (Cols.IsValidIndex(9))
				{
					const FString SoundSpec = Cols[9].TrimStartAndEnd();
					if (!SoundSpec.IsEmpty())
					{
						TArray<FString> Tokens;
						SoundSpec.ParseIntoArray(Tokens, TEXT(";"), true);
						for (const FString& Tok : Tokens)
						{
							TArray<FString> Parts;
							Tok.ParseIntoArray(Parts, TEXT(":"), false);
							if (Parts.Num() >= 2)
							{
								FRanAnimSoundEvent Ev;
								Ev.WavStem = NormalizeRanStem(Parts[0], TEXT(".wav"));
								Ev.Frame = FCString::Atoi(*Parts[1].TrimStartAndEnd());
								Ev.bLoop = Parts.IsValidIndex(2) && (FCString::Atoi(*Parts[2].TrimStartAndEnd()) != 0 || Parts[2].TrimStartAndEnd().Equals(TEXT("true"), ESearchCase::IgnoreCase));
								if (!Ev.WavStem.IsEmpty())
								{
									Entry.SoundEvents.Add(Ev);
									++TotalAnimCfgSoundCount;
								}
							}
						}
					}
				}

				AnimCfgMap.Add(CfgStem, Entry);
				if (!Entry.SkeletonStem.IsEmpty())
				{
					const FString ActionKey = FString::Printf(TEXT("%s|%d|%d"), *Entry.SkeletonStem, Entry.MainType, Entry.SubType);
					if (const FString* ExistingStem = AnimCfgActionIndex.Find(ActionKey))
					{
						// Prefer entry with strike/sound events if current indexed entry has none
						const FRanAnimCfgEntry* ExistingEntry = AnimCfgMap.Find(*ExistingStem);
						const bool bExistingEmpty = (!ExistingEntry || (ExistingEntry->StrikeEvents.Num() == 0 && ExistingEntry->SoundEvents.Num() == 0));
						const bool bNewHasEvents = (Entry.StrikeEvents.Num() > 0 || Entry.SoundEvents.Num() > 0);
						if (bExistingEmpty && bNewHasEvents)
						{
							AnimCfgActionIndex.Add(ActionKey, CfgStem);
						}
					}
					else
					{
						AnimCfgActionIndex.Add(ActionKey, CfgStem);
					}
				}
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] AnimCfgRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	// Phase E (v4.7.0): Load ExpTable.tsv (Level\tExpMax\tExpMax2nd\tExpPcBase)
	ExpTableRows.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("ExpTable.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			ExpTableRows.Reserve(Lines.Num());
			for (const FString& RawLine : Lines)
			{
				const FString Line = RawLine.TrimStartAndEnd();
				if (Line.IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 4) continue;
				const FString LvStr = Cols[0].TrimStartAndEnd();
				if (!LvStr.IsNumeric()) continue;

				FRanExpTableRow Row;
				Row.Level = FCString::Atoi(*LvStr);
				Row.ExpMax = FCString::Atoi64(*Cols[1].TrimStartAndEnd());
				Row.ExpMax2nd = FCString::Atoi64(*Cols[2].TrimStartAndEnd());
				Row.ExpPcBase = FCString::Atoi(*Cols[3].TrimStartAndEnd());
				ExpTableRows.Add(Row);
			}
			ExpTableRows.Sort([](const FRanExpTableRow& A, const FRanExpTableRow& B)
			{
				return A.Level < B.Level;
			});
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] ExpTable.tsv not present yet at '%s'"), *Path);
		}
	}

	// Phase E (v4.7.0): Load SetOptionRegistry.tsv (SetID\tSetName\tPartsMask\tPartsLabels\tStagesSpec\tGenSources)
	SetOptionMap.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("SetOptionRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine;
				Line.ReplaceInline(TEXT("\r"), TEXT(""));
				if (Line.TrimStartAndEnd().IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 5) continue;
				const FString IdStr = Cols[0].TrimStartAndEnd();
				if (!IdStr.IsNumeric()) continue;

				FRanSetOptionEntry Entry;
				Entry.SetID = FCString::Atoi(*IdStr);
				Entry.SetName = Cols[1].TrimStartAndEnd();
				Entry.PartsMask = ParseIntFlexible(Cols[2]);

				const FString LabelsRaw = Cols[3].TrimStartAndEnd();
				if (!LabelsRaw.IsEmpty())
				{
					TArray<FString> Tokens;
					if (LabelsRaw.Contains(TEXT(","))) LabelsRaw.ParseIntoArray(Tokens, TEXT(","), true);
					else if (LabelsRaw.Contains(TEXT(";"))) LabelsRaw.ParseIntoArray(Tokens, TEXT(";"), true);
					else LabelsRaw.ParseIntoArray(Tokens, TEXT("|"), true);
					for (const FString& Tok : Tokens)
					{
						const FString CleanTok = Tok.TrimStartAndEnd();
						if (!CleanTok.IsEmpty())
						{
							Entry.PartsLabels.Add(CleanTok);
						}
					}
				}

				const FString StagesRaw = Cols[4].TrimStartAndEnd();
				if (!StagesRaw.IsEmpty())
				{
					TArray<FString> StageTokens;
					StagesRaw.ParseIntoArray(StageTokens, TEXT(";"), true);
					for (const FString& STok : StageTokens)
					{
						TArray<FString> Parts;
						STok.ParseIntoArray(Parts, TEXT(":"), false);
						if (Parts.Num() >= 4)
						{
							FRanSetOptionStage Stage;
							Stage.PieceCount = FCString::Atoi(*Parts[0].TrimStartAndEnd());
							Stage.VarType = FCString::Atoi(*Parts[1].TrimStartAndEnd());
							Stage.VarName = Parts[2].TrimStartAndEnd();
							Stage.DisplayValue = FCString::Atof(*Parts[3].TrimStartAndEnd());
							Stage.bIsPercent = Parts.IsValidIndex(4) && (FCString::Atoi(*Parts[4].TrimStartAndEnd()) != 0 || Parts[4].TrimStartAndEnd().Equals(TEXT("true"), ESearchCase::IgnoreCase));
							if (Stage.VarType != 0 && Stage.PieceCount >= 2)
							{
								Entry.Stages.Add(Stage);
							}
						}
					}
				}

				Entry.GenSources = Cols.IsValidIndex(5) ? Cols[5].TrimStartAndEnd() : FString();
				SetOptionMap.Add(Entry.SetID, Entry);
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] SetOptionRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	// Phase E (v4.7.0): Load TransportRegistry.tsv
	// Kind\tSourceFile\tLinkID\tTaxiMapIdx\tTaxiStopIdx\tMapMain\tMapSub\tPosX\tPosY\tNpcMain\tNpcSub\tBasicCharge\tCharge\tProb\tMapName\tStopName
	TransportStops.Reset();
	CachedTaxiBasicCharge = 8000;
	{
		bool bFoundTaxiBasicCharge = false;
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("TransportRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			TransportStops.Reserve(Lines.Num());
			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine;
				Line.ReplaceInline(TEXT("\r"), TEXT(""));
				if (Line.TrimStartAndEnd().IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 16) continue;
				const FString KindUpper = Cols[0].TrimStartAndEnd().ToUpper();
				if (KindUpper.IsEmpty() || KindUpper.Equals(TEXT("KIND"))) continue;

				FRanTransportStop Stop;
				Stop.Kind = KindUpper;
				Stop.SourceFile = FPaths::GetCleanFilename(Cols[1].TrimStartAndEnd()).ToLower();
				Stop.LinkID = FCString::Atoi(*Cols[2].TrimStartAndEnd());
				Stop.TaxiMapIdx = FCString::Atoi(*Cols[3].TrimStartAndEnd());
				Stop.TaxiStopIdx = FCString::Atoi(*Cols[4].TrimStartAndEnd());
				Stop.MapMain = FCString::Atoi(*Cols[5].TrimStartAndEnd());
				Stop.MapSub = FCString::Atoi(*Cols[6].TrimStartAndEnd());
				Stop.PosX = FCString::Atoi(*Cols[7].TrimStartAndEnd());
				Stop.PosY = FCString::Atoi(*Cols[8].TrimStartAndEnd());
				Stop.NpcMain = FCString::Atoi(*Cols[9].TrimStartAndEnd());
				Stop.NpcSub = FCString::Atoi(*Cols[10].TrimStartAndEnd());
				Stop.BasicCharge = FCString::Atoi64(*Cols[11].TrimStartAndEnd());
				Stop.Charge = FCString::Atoi64(*Cols[12].TrimStartAndEnd());
				Stop.Prob = FCString::Atoi(*Cols[13].TrimStartAndEnd());
				Stop.MapName = Cols[14].TrimStartAndEnd();
				Stop.StopName = Cols[15].TrimStartAndEnd();

				if (!bFoundTaxiBasicCharge && Stop.Kind == TEXT("TAXI") && Stop.BasicCharge > 0)
				{
					CachedTaxiBasicCharge = Stop.BasicCharge;
					bFoundTaxiBasicCharge = true;
				}
				TransportStops.Add(Stop);
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] TransportRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	UE_LOG(LogRanNetBridge, Display,
		TEXT("[RanNetBridge] Phase E Tables: SkillEffects=%d EffectChar=%d AnimCfg=%d (Strikes=%d Sounds=%d) CrowSkels=%d ExpRows=%d SetOptions=%d TransportStops=%d"),
		SkillEffectsMap.Num(), EffectCharMap.Num(), AnimCfgMap.Num(), TotalAnimCfgStrikeCount, TotalAnimCfgSoundCount,
		CrowSkeletonMap.Num(), ExpTableRows.Num(), SetOptionMap.Num(), TransportStops.Num());

	// Phase F (v4.8.0): Load MapSoundsRegistry.tsv
	// WldStem\tSoundName\tWavStem\tMinRange\tMaxRange\tVolume\tLoopTime\tLoop\tRanX\tRanY\tRanZ
	MapAmbientSoundsRegistry.Reset();
	TotalMapAmbientSoundCount = 0;
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("MapSoundsRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine;
				Line.ReplaceInline(TEXT("\r"), TEXT(""));
				if (Line.TrimStartAndEnd().IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 11) continue;
				const FString WldKey = NormalizeWldStem(Cols[0]);
				if (WldKey.IsEmpty() || WldKey.Equals(TEXT("wldstem"))) continue;

				FRanMapAmbientSoundDef Def;
				Def.WldStem = WldKey;
				Def.SoundName = Cols[1].TrimStartAndEnd();
				Def.WavStem = NormalizeRanStem(Cols[2], TEXT(".wav"));
				if (Def.WavStem.IsEmpty()) continue;
				Def.MinRange = FCString::Atof(*Cols[3].TrimStartAndEnd());
				Def.MaxRange = FCString::Atof(*Cols[4].TrimStartAndEnd());
				const FString VolStr = Cols[5].TrimStartAndEnd();
				Def.Volume = VolStr.IsEmpty() ? 1.0f : FMath::Clamp(FCString::Atof(*VolStr), 0.0f, 1.0f);
				Def.LoopTime = FCString::Atof(*Cols[6].TrimStartAndEnd());
				const FString LoopStr = Cols[7].TrimStartAndEnd();
				Def.bLoop = (FCString::Atoi(*LoopStr) != 0) || LoopStr.Equals(TEXT("true"), ESearchCase::IgnoreCase);
				Def.RanPos = FVector(
					FCString::Atof(*Cols[8].TrimStartAndEnd()),
					FCString::Atof(*Cols[9].TrimStartAndEnd()),
					FCString::Atof(*Cols[10].TrimStartAndEnd()));

				MapAmbientSoundsRegistry.FindOrAdd(WldKey).Add(Def);
				++TotalMapAmbientSoundCount;
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] MapSoundsRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	// Phase F (v4.8.0): Load AnimClipRegistry.tsv
	// SkeletonStem\tMainType\tSubType\tCfgStem\tUEAssetPath\tDurationSec\tFlag
	AnimClipActionMap.Reset();
	AnimClipMainTypeMap.Reset();
	AnimClipSkelCfgMap.Reset();
	AnimClipCfgMap.Reset();
	TotalAnimClipCount = 0;
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("AnimClipRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine;
				Line.ReplaceInline(TEXT("\r"), TEXT(""));
				if (Line.TrimStartAndEnd().IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 5) continue;
				const FString RawSkel = Cols[0].TrimStartAndEnd();
				if (RawSkel.IsEmpty() || RawSkel.Equals(TEXT("SkeletonStem"), ESearchCase::IgnoreCase)) continue;
				const FString SkelKey = NormalizeAnimSkeletonStem(RawSkel);
				if (SkelKey.IsEmpty()) continue;

				const FString MainStr = Cols[1].TrimStartAndEnd();
				const FString SubStr = Cols[2].TrimStartAndEnd();
				if (MainStr.IsEmpty() || SubStr.IsEmpty()) continue;

				FRanAnimClipDef Def;
				Def.SkeletonStem = SkelKey;
				Def.MainType = FCString::Atoi(*MainStr);
				Def.SubType = FCString::Atoi(*SubStr);
				Def.CfgStem = NormalizeRanStem(Cols[3], TEXT(".cfg"));
				if (Def.CfgStem.EndsWith(TEXT(".bin")))
				{
					Def.CfgStem.LeftChopInline(4);
				}
				Def.UEAssetPath = NormalizeRegistryAssetPathOrStem(Cols[4]);
				if (Def.UEAssetPath.IsEmpty()) continue;
				Def.DurationSec = Cols.IsValidIndex(5) ? FCString::Atof(*Cols[5].TrimStartAndEnd()) : 0.0f;
				Def.Flag = Cols.IsValidIndex(6) ? ParseIntFlexible(Cols[6]) : 0;

				auto ScorePlayerBasicClip = [](const FString& SkelStem, int32 MType, int32 SType, const FString& CfgStem) -> int32
				{
					const bool bIsPlayerSkel = (SkelStem == TEXT("b_m") || SkelStem == TEXT("b_w") ||
						SkelStem == TEXT("b_m1") || SkelStem == TEXT("b_m2") ||
						SkelStem == TEXT("b_w1") || SkelStem == TEXT("b_w2"));
					const bool bIsPlayerBasic = bIsPlayerSkel &&
						(MType == 0 || MType == 2 || MType == 3 || MType == 4 || MType == 5 || (MType == 1 && SType == 17));
					if (!bIsPlayerBasic)
					{
						return 100;
					}
					const bool bFemale = SkelStem.StartsWith(TEXT("b_w"));
					const FString Prefix = bFemale ? TEXT("a_w_") : TEXT("a_m_");
					if (!CfgStem.StartsWith(Prefix))
					{
						// Reject NPC/monster overrides like a_km_stay, sundo_stay, cube_*, mob_ky_*
						return -1;
					}
					int32 Score = 10;
					if (SType == 6 && CfgStem.StartsWith(bFemale ? TEXT("a_w_10_") : TEXT("a_m_10_")))
					{
						Score = 200;
					}
					else if (SType == 2 && CfgStem.StartsWith(bFemale ? TEXT("a_w_06_") : TEXT("a_m_06_")))
					{
						Score = 200;
					}
					else if (SType == 0 && CfgStem.StartsWith(bFemale ? TEXT("a_w_00_") : TEXT("a_m_00_")))
					{
						Score = 200;
					}
					else if (SType == 17 && CfgStem.StartsWith(bFemale ? TEXT("a_w_board_") : TEXT("a_m_board_")))
					{
						Score = 200;
					}
					else if (CfgStem.Len() >= 7 && FChar::IsDigit(CfgStem[4]) && FChar::IsDigit(CfgStem[5]) && CfgStem[6] == TEXT('_'))
					{
						Score = 50;
					}
					// Action suffix sanity bonus so mis-tagged TSV rows (e.g. b_w 0 25 a_w_20_walk) do not beat a_w_20_stay
					switch (MType)
					{
					case 0:
					case 1:
						if (CfgStem.Contains(TEXT("_stay"))) Score += 20;
						else if (CfgStem.Contains(TEXT("_walk")) || CfgStem.Contains(TEXT("_run")) || CfgStem.Contains(TEXT("_att")) || CfgStem.Contains(TEXT("_strock"))) Score -= 15;
						break;
					case 2:
						if (CfgStem.Contains(TEXT("_walk"))) Score += 20;
						else if (CfgStem.Contains(TEXT("_stay")) || CfgStem.Contains(TEXT("_run"))) Score -= 15;
						break;
					case 3:
						if (CfgStem.Contains(TEXT("_run"))) Score += 20;
						else if (CfgStem.Contains(TEXT("_stay")) || CfgStem.Contains(TEXT("_walk"))) Score -= 15;
						break;
					case 4:
						if (CfgStem.Contains(TEXT("_att"))) Score += 20;
						break;
					case 5:
						if (CfgStem.Contains(TEXT("_strock"))) Score += 20;
						break;
					default:
						break;
					}
					return Score;
				};

				const int32 ClipScore = ScorePlayerBasicClip(Def.SkeletonStem, Def.MainType, Def.SubType, Def.CfgStem);
				const FString ActionKey = FString::Printf(TEXT("%s|%d|%d"), *Def.SkeletonStem, Def.MainType, Def.SubType);
				if (ClipScore >= 0)
				{
					const FRanAnimClipDef* Existing = AnimClipActionMap.Find(ActionKey);
					if (!Existing || ClipScore > ScorePlayerBasicClip(Existing->SkeletonStem, Existing->MainType, Existing->SubType, Existing->CfgStem))
					{
						AnimClipActionMap.Add(ActionKey, Def);
					}
				}
				const FString MainKey = FString::Printf(TEXT("%s|%d"), *Def.SkeletonStem, Def.MainType);
				if (ClipScore >= 0)
				{
					const FRanAnimClipDef* ExistingMain = AnimClipMainTypeMap.Find(MainKey);
					if (!ExistingMain || ClipScore > ScorePlayerBasicClip(ExistingMain->SkeletonStem, ExistingMain->MainType, ExistingMain->SubType, ExistingMain->CfgStem))
					{
						AnimClipMainTypeMap.Add(MainKey, Def);
					}
				}
				if (!Def.CfgStem.IsEmpty())
				{
					const FString SkelCfgKey = FString::Printf(TEXT("%s|%s"), *Def.SkeletonStem, *Def.CfgStem);
					if (!AnimClipSkelCfgMap.Contains(SkelCfgKey))
					{
						AnimClipSkelCfgMap.Add(SkelCfgKey, Def);
					}
					if (!AnimClipCfgMap.Contains(Def.CfgStem))
					{
						AnimClipCfgMap.Add(Def.CfgStem, Def);
					}
				}
				++TotalAnimClipCount;
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] AnimClipRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	// Phase F (v4.8.0): Load AttBoneRegistry.tsv
	// Key\tType\tSourceFile\tSkeletonStem\tAttachBone\tMaskFile\tPieceFiles\tScale\tOffsetXYZ\tRotPYR\tAssetPath
	AttBoneRegistryMap.Reset();
	{
		TArray<FString> Lines;
		const FString Path = FPaths::Combine(DataDir, TEXT("AttBoneRegistry.tsv"));
		if (FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			AttBoneRegistryMap.Reserve(Lines.Num());
			for (const FString& RawLine : Lines)
			{
				FString Line = RawLine;
				Line.ReplaceInline(TEXT("\r"), TEXT(""));
				if (Line.TrimStartAndEnd().IsEmpty()) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 11) continue;
				const FString Key = FPaths::GetCleanFilename(Cols[0].TrimStartAndEnd()).ToLower();
				if (Key.IsEmpty() || Key.Equals(TEXT("key"))) continue;

				FRanAttBoneDef Def;
				Def.Key = Key;
				Def.Type = Cols[1].TrimStartAndEnd().ToUpper();
				if (Def.Type.IsEmpty())
				{
					Def.Type = FPaths::GetExtension(Key).ToUpper();
				}
				Def.SourceFile = FPaths::GetCleanFilename(Cols[2].TrimStartAndEnd()).ToLower();
				Def.SkeletonStem = NormalizeAnimSkeletonStem(Cols[3]);
				Def.AttachBone = Cols[4].TrimStartAndEnd();
				Def.MaskFile = Cols[5].TrimStartAndEnd();
				Def.PieceFiles = Cols[6].TrimStartAndEnd();
				Def.Scale = ParseRegistryScaleScalar(Cols[7]);
				Def.Offset = ParseRegistryVec3(Cols[8]);
				Def.Rot = ParseRegistryRotPYR(Cols[9]);
				Def.AssetPath = NormalizeRegistryAssetPathOrStem(Cols[10]);

				AttBoneRegistryMap.Add(Key, Def);
			}
		}
		else
		{
			UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] AttBoneRegistry.tsv not present yet at '%s'"), *Path);
		}
	}

	UE_LOG(LogRanNetBridge, Display,
		TEXT("[RanNetBridge] Phase F Tables: MapSoundStems=%d MapSounds=%d AnimClips=%d AttBones=%d ItemCpsMapped=%d/%d CrowRigged=%d/%d"),
		MapAmbientSoundsRegistry.Num(), TotalMapAmbientSoundCount, TotalAnimClipCount, AttBoneRegistryMap.Num(),
		ItemCpsAssetMap.Num(), TotalItemCpsRowCount, CrowRigAssetMap.Num(), TotalCrowChfRowCount);

	LoadPhaseGTables(DataDir);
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

bool URanNetBridgeSubsystem::GetItemStatMeta(int32 MainID, int32 SubID, FRanItemStatMeta& OutMeta) const
{
	if (const FRanItemStatMeta* Found = ItemStatsMap.Find(MakeNativeKey(MainID, SubID)))
	{
		OutMeta = *Found;
		return true;
	}
	return false;
}

bool URanNetBridgeSubsystem::GetSkillMeta(int32 MainID, int32 SubID, FRanSkillMeta& OutMeta) const
{
	if (const FRanSkillMeta* Found = SkillMetaMap.Find(MakeNativeKey(MainID, SubID)))
	{
		OutMeta = *Found;
		return true;
	}
	return false;
}

TArray<FRanSkillMeta> URanNetBridgeSubsystem::GetSkillsForClassIndexRange(int32 MinClassIdx, int32 MaxClassIdx) const
{
	TArray<FRanSkillMeta> Out;
	for (const auto& Pair : SkillMetaMap)
	{
		if (Pair.Value.SkillClassIdx >= MinClassIdx && Pair.Value.SkillClassIdx <= MaxClassIdx)
		{
			Out.Add(Pair.Value);
		}
	}
	Out.Sort([](const FRanSkillMeta& A, const FRanSkillMeta& B)
	{
		if (A.Grade != B.Grade) return A.Grade < B.Grade;
		if (A.MainID != B.MainID) return A.MainID < B.MainID;
		return A.SubID < B.SubID;
	});
	return Out;
}

bool URanNetBridgeSubsystem::GetQuestMeta(int32 QuestID, FRanQuestMeta& OutMeta) const
{
	if (const FRanQuestMeta* Found = QuestMetaMap.Find(QuestID))
	{
		OutMeta = *Found;
		return true;
	}
	return false;
}

bool URanNetBridgeSubsystem::GetNpcDialoguePage(const FString& TalkFile, int32 DialogID, FRanNpcDialoguePage& OutPage) const
{
	const FString Key = FPaths::GetCleanFilename(TalkFile.TrimStartAndEnd()).ToLower();
	if (const TMap<int32, FRanNpcDialoguePage>* Pages = NpcDialogueMap.Find(Key))
	{
		if (const FRanNpcDialoguePage* Found = Pages->Find(DialogID))
		{
			OutPage = *Found;
			return true;
		}
	}
	return false;
}

bool URanNetBridgeSubsystem::GetCrowSaleData(int32 CrowMain, int32 CrowSub, FRanCrowSaleMeta& OutData) const
{
	if (const FRanCrowSaleMeta* Found = CrowSaleMetaMap.Find(MakeNativeKey(CrowMain, CrowSub)))
	{
		OutData = *Found;
		if (OutData.CrowSaleItems.Num() == 0 && OutData.CrowSaleFiles.Num() > 0)
		{
			for (int32 TabIdx = 0; TabIdx < OutData.CrowSaleFiles.Num(); ++TabIdx)
			{
				const FString& FileKey = OutData.CrowSaleFiles[TabIdx];
				if (const TArray<FRanCrowSaleItemEntry>* FileItems = CrowSaleItemsByFile.Find(FileKey))
				{
					for (FRanCrowSaleItemEntry Entry : *FileItems)
					{
						if (Entry.TabIdx == 0 && TabIdx > 0) Entry.TabIdx = TabIdx;
						OutData.CrowSaleItems.Add(Entry);
					}
				}
			}
		}
		if (OutData.NpcShopItems.Num() == 0 && !OutData.NpcShopFile.IsEmpty())
		{
			if (const TArray<FRanNpcShopItemEntry>* FoundShop = NpcShopItemsByFile.Find(OutData.NpcShopFile))
			{
				OutData.NpcShopItems = *FoundShop;
			}
		}
		if (OutData.ExchangeRecipes.Num() == 0 && !OutData.ExchangeFile.IsEmpty())
		{
			if (const TArray<FRanExchangeRecipeEntry>* FoundEx = ExchangeRecipesByFile.Find(OutData.ExchangeFile))
			{
				OutData.ExchangeRecipes = *FoundEx;
			}
		}
		return true;
	}
	return false;
}

bool URanNetBridgeSubsystem::HasCrowSaleOrShop(int32 MainID, int32 SubID) const
{
	FRanCrowSaleMeta Meta;
	if (!GetCrowSaleData(MainID, SubID, Meta))
	{
		return false;
	}
	return Meta.CrowSaleItems.Num() > 0 ||
		Meta.NpcShopItems.Num() > 0 ||
		Meta.ExchangeRecipes.Num() > 0 ||
		!Meta.CurrencyShopFile.IsEmpty() ||
		!Meta.ContributionShopFile.IsEmpty();
}

TArray<FRanCrowSaleItemEntry> URanNetBridgeSubsystem::GetCrowSaleItems(int32 CrowMain, int32 CrowSub) const
{
	FRanCrowSaleMeta Meta;
	if (GetCrowSaleData(CrowMain, CrowSub, Meta))
	{
		return Meta.CrowSaleItems;
	}
	return TArray<FRanCrowSaleItemEntry>();
}

TArray<FRanNpcShopItemEntry> URanNetBridgeSubsystem::GetCrowNpcShopItems(int32 CrowMain, int32 CrowSub) const
{
	FRanCrowSaleMeta Meta;
	if (GetCrowSaleData(CrowMain, CrowSub, Meta))
	{
		return Meta.NpcShopItems;
	}
	return TArray<FRanNpcShopItemEntry>();
}

TArray<FRanExchangeRecipeEntry> URanNetBridgeSubsystem::GetCrowExchangeRecipes(int32 CrowMain, int32 CrowSub) const
{
	FRanCrowSaleMeta Meta;
	if (GetCrowSaleData(CrowMain, CrowSub, Meta))
	{
		return Meta.ExchangeRecipes;
	}
	return TArray<FRanExchangeRecipeEntry>();
}

TArray<FRanCrowSpawnEntry> URanNetBridgeSubsystem::GetMapSpawnsForStem(const FString& WldStem) const
{
	const FString Key = WldStem.TrimStartAndEnd().ToLower();
	if (const TArray<FRanCrowSpawnEntry>* Found = CrowSpawnMap.Find(Key))
	{
		return *Found;
	}
	return TArray<FRanCrowSpawnEntry>();
}

bool URanNetBridgeSubsystem::GetMapAxisInfo(int32 MainID, int32 SubID, FRanMapRegistryEntry& OutEntry) const
{
	if (const FRanMapRegistryEntry* Found = MapRegistry.Find(MakeNativeKey(MainID, SubID)))
	{
		OutEntry = *Found;
		return true;
	}
	return false;
}

TArray<FRanMapEffectPlacement> URanNetBridgeSubsystem::GetMapEffectsForStem(const FString& WldStem) const
{
	const FString Key = WldStem.TrimStartAndEnd().ToLower();
	if (const TArray<FRanMapEffectPlacement>* Found = MapEffectsRegistry.Find(Key))
	{
		return *Found;
	}
	return TArray<FRanMapEffectPlacement>();
}

TArray<FRanMapPropPlacement> URanNetBridgeSubsystem::GetMapPropsForStem(const FString& WldStem) const
{
	const FString Key = WldStem.TrimStartAndEnd().ToLower();
	if (const TArray<FRanMapPropPlacement>* Found = MapPropsRegistry.Find(Key))
	{
		return *Found;
	}
	return TArray<FRanMapPropPlacement>();
}

TArray<FRanEffectEgpLayer> URanNetBridgeSubsystem::GetEffectEgpLayers(const FString& EgpStem) const
{
	FString Key = EgpStem.TrimStartAndEnd().ToLower();
	if (Key.StartsWith(TEXT("-"))) Key.RightChopInline(1);
	if (Key.EndsWith(TEXT(".egp"))) Key.LeftChopInline(4);
	if (const TArray<FRanEffectEgpLayer>* Found = EffectEgpRegistry.Find(Key))
	{
		return *Found;
	}
	return TArray<FRanEffectEgpLayer>();
}

int32 URanNetBridgeSubsystem::GetRankIndexFromMMR(int32 MMR) const
{
	if (RankRegistry.Num() == 0)
	{
		return 0;
	}
	int32 BestIdx = RankRegistry[0].RankIndex;
	for (const FRanRankEntry& Entry : RankRegistry)
	{
		if (MMR >= Entry.MinMMR)
		{
			BestIdx = Entry.RankIndex;
		}
	}
	return FMath::Clamp(BestIdx, 0, FMath::Max(0, RankRegistry.Num() - 1));
}

bool URanNetBridgeSubsystem::GetRankInfoForMMR(int32 MMR, int32& OutRankIdx, FString& OutRankName, FString& OutBadgeAssetPath) const
{
	if (RankRegistry.Num() == 0)
	{
		OutRankIdx = 0;
		OutRankName = TEXT("Beginner");
		OutBadgeAssetPath = FRanCharacterAppearance::ResolveRankBadgePath(0, false);
		return false;
	}

	const FRanRankEntry* Best = &RankRegistry[0];
	for (const FRanRankEntry& Entry : RankRegistry)
	{
		if (MMR >= Entry.MinMMR)
		{
			Best = &Entry;
		}
	}
	OutRankIdx = Best->RankIndex;
	OutRankName = Best->RankName;
	OutBadgeAssetPath = !Best->AssetPath.IsEmpty()
		? Best->AssetPath
		: FRanCharacterAppearance::ResolveRankBadgePath(Best->RankIndex, false);
	return true;
}

FString URanNetBridgeSubsystem::GetRankBadgePathForMMR(int32 MMR, bool bAltStyle) const
{
	const int32 Idx = GetRankIndexFromMMR(MMR);
	for (const FRanRankEntry& Entry : RankRegistry)
	{
		if (Entry.RankIndex == Idx)
		{
			const FString& Chosen = bAltStyle ? Entry.AltAssetPath : Entry.AssetPath;
			if (!Chosen.IsEmpty())
			{
				return Chosen;
			}
		}
	}
	return FRanCharacterAppearance::ResolveRankBadgePath(Idx, bAltStyle);
}

UTexture2D* URanNetBridgeSubsystem::LoadOrGetCachedRankTexture(const FString& AssetPath)
{
	const FString Clean = AssetPath.TrimStartAndEnd();
	if (Clean.IsEmpty())
	{
		return nullptr;
	}
	if (const TObjectPtr<UTexture2D>* Cached = CachedRankTextures.Find(Clean))
	{
		if (Cached->Get() != nullptr)
		{
			return Cached->Get();
		}
	}
	UTexture2D* Loaded = LoadObject<UTexture2D>(nullptr, *Clean);
	if (Loaded)
	{
		CachedRankTextures.Add(Clean, Loaded);
	}
	return Loaded;
}

int32 URanNetBridgeSubsystem::PreloadAllRankTextures()
{
	int32 LoadedCount = 0;
	for (const FRanRankEntry& Entry : RankRegistry)
	{
		if (!Entry.AssetPath.IsEmpty() && LoadOrGetCachedRankTexture(Entry.AssetPath) != nullptr)
		{
			++LoadedCount;
		}
	}
	LoadOrGetCachedRankTexture(FRanCharacterAppearance::GetRankGuiMmrIconPath());
	return LoadedCount;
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
	if (const FString* FoundAlias = AudioStemAliasMap.Find(KeyLower))
	{
		return *FoundAlias;
	}
	const FString Stem = FPaths::GetBaseFilename(KeyLower);
	if (!Stem.IsEmpty())
	{
		if (const FString* FoundStem = AudioRegistryMap.Find(Stem))
		{
			return *FoundStem;
		}
		if (const FString* FoundSfx = AudioRegistryMap.Find(TEXT("sfx_") + Stem))
		{
			return *FoundSfx;
		}
		if (const FString* FoundBgm = AudioRegistryMap.Find(TEXT("bgm_") + Stem))
		{
			return *FoundBgm;
		}
		if (const FString* FoundAliasStem = AudioStemAliasMap.Find(Stem))
		{
			return *FoundAliasStem;
		}
		if (Stem.IsNumeric())
		{
			const int32 WavID = FCString::Atoi(*Stem);
			if (const FString* FoundById = AudioWavIdMap.Find(WavID))
			{
				return *FoundById;
			}
			if (const FString* FoundWt = AudioRegistryMap.Find(TEXT("sfx_wt_") + Stem))
			{
				return *FoundWt;
			}
		}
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

FString URanNetBridgeSubsystem::GetCrowSkeletonStem(int32 MainID, int32 SubID) const
{
	if (const FString* Found = CrowSkeletonMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetCrowSkeletonStemByChf(const FString& ChfStem) const
{
	const FString Key = NormalizeRanStem(ChfStem, TEXT(".chf"));
	if (Key.IsEmpty())
	{
		return FString();
	}
	if (const FString* Found = CrowChfStemToSkeletonMap.Find(Key))
	{
		return *Found;
	}
	return FString();
}

int32 URanNetBridgeSubsystem::GetCrowTypeFromRegistry(int32 MainID, int32 SubID) const
{
	return CrowTypeMap.FindRef(MakeNativeKey(MainID, SubID));
}

bool URanNetBridgeSubsystem::GetSkillEffectsEntry(int32 MainID, int32 SubID, FRanSkillEffectsEntry& OutEntry) const
{
	if (const FRanSkillEffectsEntry* Found = SkillEffectsMap.Find(MakeNativeKey(MainID, SubID)))
	{
		OutEntry = *Found;
		return true;
	}
	return false;
}

TArray<FRanEffectCharLayer> URanNetBridgeSubsystem::GetEffectCharLayers(const FString& FileName) const
{
	const FString CleanKey = NormalizeRanStem(FileName);
	if (CleanKey.IsEmpty())
	{
		return TArray<FRanEffectCharLayer>();
	}
	if (const TArray<FRanEffectCharLayer>* FoundExact = EffectCharMap.Find(CleanKey))
	{
		return *FoundExact;
	}
	const FString Stem = NormalizeEffectCharStem(CleanKey);
	if (!Stem.IsEmpty())
	{
		if (const TArray<FRanEffectCharLayer>* FoundArr = EffectCharMap.Find(Stem + TEXT(".effskin_a")))
		{
			return *FoundArr;
		}
		if (const TArray<FRanEffectCharLayer>* FoundSingle = EffectCharMap.Find(Stem + TEXT(".effskin")))
		{
			return *FoundSingle;
		}
	}
	return TArray<FRanEffectCharLayer>();
}

bool URanNetBridgeSubsystem::GetAnimCfgEntry(const FString& CfgStem, FRanAnimCfgEntry& OutEntry) const
{
	const FString Key = NormalizeRanStem(CfgStem, TEXT(".cfg"));
	if (Key.IsEmpty())
	{
		return false;
	}
	if (const FRanAnimCfgEntry* Found = AnimCfgMap.Find(Key))
	{
		OutEntry = *Found;
		return true;
	}
	return false;
}

bool URanNetBridgeSubsystem::FindAnimCfgByAction(const FString& SkeletonStem, int32 MainType, int32 SubType, FRanAnimCfgEntry& OutEntry) const
{
	const FString SkelKey = NormalizeAnimSkeletonStem(SkeletonStem);
	if (SkelKey.IsEmpty())
	{
		return false;
	}
	if (SubType >= 0)
	{
		const FString ActionKey = FString::Printf(TEXT("%s|%d|%d"), *SkelKey, MainType, SubType);
		if (const FString* CfgStemPtr = AnimCfgActionIndex.Find(ActionKey))
		{
			if (const FRanAnimCfgEntry* Found = AnimCfgMap.Find(*CfgStemPtr))
			{
				OutEntry = *Found;
				return true;
			}
		}
		return false;
	}
	for (const auto& Pair : AnimCfgMap)
	{
		if (Pair.Value.SkeletonStem == SkelKey && Pair.Value.MainType == MainType)
		{
			OutEntry = Pair.Value;
			return true;
		}
	}
	return false;
}

int64 URanNetBridgeSubsystem::GetExpMaxForLevel(int32 Level, bool bIs2nd) const
{
	if (ExpTableRows.Num() == 0)
	{
		return 0;
	}
	const int32 ClampedLv = FMath::Clamp(Level, 0, 259);
	if (ExpTableRows.IsValidIndex(ClampedLv) && ExpTableRows[ClampedLv].Level == ClampedLv)
	{
		const FRanExpTableRow& Row = ExpTableRows[ClampedLv];
		return bIs2nd ? Row.ExpMax2nd : Row.ExpMax;
	}
	for (const FRanExpTableRow& Row : ExpTableRows)
	{
		if (Row.Level == ClampedLv)
		{
			return bIs2nd ? Row.ExpMax2nd : Row.ExpMax;
		}
	}
	return 0;
}

int64 URanNetBridgeSubsystem::GetLocalExpMax() const
{
	const int32 EffectiveLevel = FMath::Max(1, LocalCharProfile.Level);
	const bool bIs2nd = (LocalCharProfile.ClassFlags & 0x0030) != 0;
	if (!IsConnected() || LocalCharProfile.ExpMax <= 0 || (LocalCharProfile.ExpMax == 100 && EffectiveLevel <= 1))
	{
		const int64 TableExpMax = GetExpMaxForLevel(EffectiveLevel, bIs2nd);
		if (TableExpMax > 0)
		{
			return TableExpMax;
		}
	}
	return LocalCharProfile.ExpMax;
}

int32 URanNetBridgeSubsystem::GetExpPcBaseForLevel(int32 Level) const
{
	if (ExpTableRows.Num() == 0)
	{
		return 0;
	}
	const int32 ClampedLv = FMath::Clamp(Level, 0, 299);
	if (ExpTableRows.IsValidIndex(ClampedLv) && ExpTableRows[ClampedLv].Level == ClampedLv)
	{
		return ExpTableRows[ClampedLv].ExpPcBase;
	}
	for (const FRanExpTableRow& Row : ExpTableRows)
	{
		if (Row.Level == ClampedLv)
		{
			return Row.ExpPcBase;
		}
	}
	return 0;
}

bool URanNetBridgeSubsystem::GetSetOption(int32 SetID, FRanSetOptionEntry& OutEntry) const
{
	if (const FRanSetOptionEntry* Found = SetOptionMap.Find(SetID))
	{
		OutEntry = *Found;
		return true;
	}
	return false;
}

TArray<FRanTransportStop> URanNetBridgeSubsystem::GetBusStopsForSource(const FString& SourceFile) const
{
	TArray<FRanTransportStop> Out;
	const FString Key = FPaths::GetCleanFilename(SourceFile.TrimStartAndEnd()).ToLower();
	for (const FRanTransportStop& Stop : TransportStops)
	{
		if (Stop.Kind == TEXT("BUS") && (Key.IsEmpty() || Stop.SourceFile == Key))
		{
			Out.Add(Stop);
		}
	}
	return Out;
}

TArray<FRanTransportStop> URanNetBridgeSubsystem::GetTaxiStops() const
{
	TArray<FRanTransportStop> Out;
	for (const FRanTransportStop& Stop : TransportStops)
	{
		if (Stop.Kind == TEXT("TAXI"))
		{
			Out.Add(Stop);
		}
	}
	return Out;
}

int64 URanNetBridgeSubsystem::GetCalcTaxiCharge(int32 SelectMapIdx, int32 SelectStopIdx, int32 CurrentMapMain, int32 CurrentMapSub) const
{
	for (const FRanTransportStop& Stop : TransportStops)
	{
		if (Stop.Kind == TEXT("TAXI") && Stop.TaxiMapIdx == SelectMapIdx && Stop.TaxiStopIdx == SelectStopIdx)
		{
			const int64 Base = (Stop.BasicCharge > 0) ? Stop.BasicCharge : CachedTaxiBasicCharge;
			const bool bSameMap = (Stop.MapMain == CurrentMapMain && Stop.MapSub == CurrentMapSub);
			return Base + (bSameMap ? 0 : Stop.Charge);
		}
	}
	return CachedTaxiBasicCharge;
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

FString URanNetBridgeSubsystem::GetItemCpsAssetForGender(int32 MainID, int32 SubID, bool bFemale) const
{
	const uint32 Key = MakeNativeKey(MainID, SubID);
	auto IsMaleSkelAsset = [](const FString& P) -> bool
	{
		return P.Contains(TEXT("/Armor/"), ESearchCase::IgnoreCase) || P.Contains(TEXT("SKM_Armor_"), ESearchCase::IgnoreCase);
	};
	auto IsFemaleSkelAsset = [](const FString& P) -> bool
	{
		return P.Contains(TEXT("/ArmorFemale/"), ESearchCase::IgnoreCase) || P.Contains(TEXT("SKM_FArmor_"), ESearchCase::IgnoreCase);
	};

	if (bFemale)
	{
		if (const FString* Fem = ItemCpsFemaleAssetMap.Find(Key))
		{
			if (!Fem->IsEmpty() && !IsMaleSkelAsset(*Fem))
			{
				return *Fem;
			}
		}
		if (const FString* Prim = ItemCpsAssetMap.Find(Key))
		{
			if (!Prim->IsEmpty() && !IsMaleSkelAsset(*Prim))
			{
				return *Prim;
			}
		}
		return FString();
	}

	if (const FString* Prim = ItemCpsAssetMap.Find(Key))
	{
		if (!Prim->IsEmpty() && !IsFemaleSkelAsset(*Prim))
		{
			return *Prim;
		}
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetItemCpsFileNameForGender(int32 MainID, int32 SubID, bool bFemale) const
{
	const uint32 Key = MakeNativeKey(MainID, SubID);
	if (bFemale)
	{
		if (const FString* Fem = ItemCpsFemaleFileMap.Find(Key))
		{
			if (!Fem->IsEmpty())
			{
				return *Fem;
			}
		}
	}
	if (const FString* Prim = ItemCpsFileMap.Find(Key))
	{
		return *Prim;
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetItemCpsLeftAsset(int32 MainID, int32 SubID) const
{
	if (const FString* Found = ItemCpsLeftAssetMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetItemCpsLeftFileName(int32 MainID, int32 SubID) const
{
	if (const FString* Found = ItemCpsLeftFileMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetItemCpsLeftFileNameForGender(int32 MainID, int32 SubID, bool bFemale) const
{
	const FString RawLeft = GetItemCpsLeftFileName(MainID, SubID);
	if (RawLeft.IsEmpty() || !bFemale)
	{
		return RawLeft;
	}
	// Map Male left-hand weapon .abl/.cps to its Female counterpart if present in AttBoneRegistry / ArmorFemale
	TArray<FString> FemaleCands;
	FString Base = FPaths::GetCleanFilename(RawLeft);
	FString Lower = Base.ToLower();
	if (Lower.StartsWith(TEXT("m_")))
	{
		FemaleCands.Add(TEXT("w_") + Base.Mid(2));
	}
	if (Lower.Contains(TEXT("_ml.")))
	{
		FString Swap = Base;
		Swap.ReplaceInline(TEXT("_ml."), TEXT("_wl."), ESearchCase::IgnoreCase);
		FemaleCands.Add(Swap);
	}
	if (Lower.Contains(TEXT("_m_")))
	{
		FString Swap = Base;
		Swap.ReplaceInline(TEXT("_m_"), TEXT("_w_"), ESearchCase::IgnoreCase);
		FemaleCands.Add(Swap);
	}
	for (const FString& Cand : FemaleCands)
	{
		FRanAttBoneDef DummyDef;
		if (ResolveAttBoneAsset(Cand, DummyDef))
		{
			return Cand;
		}
	}
	return RawLeft;
}

FString URanNetBridgeSubsystem::GetItemCpsLeftAssetForGender(int32 MainID, int32 SubID, bool bFemale) const
{
	const FString LeftFile = GetItemCpsLeftFileNameForGender(MainID, SubID, bFemale);
	if (bFemale && !LeftFile.IsEmpty())
	{
		FRanAttBoneDef Def;
		if (ResolveAttBoneAsset(LeftFile, Def) && !Def.AssetPath.IsEmpty())
		{
			// Return the .abl filename so ResolveAttBoneForSlot picks the exact Female AttBone row!
			if (LeftFile.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
			{
				return LeftFile;
			}
			return Def.AssetPath;
		}
		// Check female skeletal .cps variant (e.g. w_infi_basic_gl.cps)
		const FString RawOrig = GetItemCpsLeftFileName(MainID, SubID);
		if (!RawOrig.IsEmpty() && !LeftFile.Equals(RawOrig, ESearchCase::IgnoreCase))
		{
			const FString Stem = FPaths::GetBaseFilename(LeftFile);
			const FString FemSkel = FString::Printf(TEXT("/Game/RanChars/ArmorFemale/SKM_FArmor_Cps_%s/SKM_FArmor_Cps_%s.SKM_FArmor_Cps_%s"), *Stem, *Stem, *Stem);
			if (FPackageName::DoesPackageExist(FemSkel))
			{
				return FemSkel;
			}
		}
	}
	// Prefer .abl filename when the left weapon is an AttBone link so ResolveAttBoneForSlot matches its exact AttachBone + Offset + Rot!
	if (!LeftFile.IsEmpty() && LeftFile.EndsWith(TEXT(".abl"), ESearchCase::IgnoreCase))
	{
		FRanAttBoneDef Def;
		if (ResolveAttBoneAsset(LeftFile, Def) && !Def.AssetPath.IsEmpty())
		{
			return LeftFile;
		}
	}
	const FString RawAsset = GetItemCpsLeftAsset(MainID, SubID);
	if (bFemale && RawAsset.Contains(TEXT("/RanChars/Armor/SKM_Armor_Cps_")))
	{
		// Avoid attaching Male skeletal mesh onto Female skeleton
		return FString();
	}
	return RawAsset;
}

bool URanNetBridgeSubsystem::IsAmmoItem(int32 MainID, int32 SubID) const
{
	if (MainID < 0 || SubID < 0)
	{
		return false;
	}
	FRanItemStatMeta Meta;
	if (GetItemStatMeta(MainID, SubID, Meta))
	{
		// GLItemDef.h: ITEM_ARROW=1, ITEM_CHARM=7, ITEM_BULLET=57
		if (Meta.ItemType == 1 || Meta.ItemType == 7 || Meta.ItemType == 57)
		{
			return true;
		}
	}
	return false;
}

int32 URanNetBridgeSubsystem::ComputeWeaponAniSubType(int32 RMainID, int32 RSubID, int32 LMainID, int32 LSubID) const
{
	// 1:1 Juver2010 GLogicCommon.cpp::CHECK_ANISUB(pRHAND, pLHAND)
	if (RMainID < 0 || RSubID < 0)
	{
		return 0; // AN_SUB_NONE
	}
	FRanItemStatMeta RMeta;
	if (!GetItemStatMeta(RMainID, RSubID, RMeta))
	{
		return -1;
	}
	int32 LAtt = 0;
	if (LMainID >= 0 && LSubID >= 0)
	{
		FRanItemStatMeta LMeta;
		if (GetItemStatMeta(LMainID, LSubID, LMeta))
		{
			LAtt = LMeta.AttackType;
		}
	}
	switch (RMeta.AttackType)
	{
	case 0:  return 0;  // ITEMATT_NOTHING -> AN_SUB_NONE
	case 1:  // ITEMATT_SWORD
		if (RMeta.IsBothHand()) return RMeta.IsBigWeapon() ? 9 : 2; // AN_SUB_BIGHSWORD : AN_SUB_TWOHSWORD
		return (LAtt == 1) ? 3 : 1; // AN_SUB_EITHERSWORD : AN_SUB_ONEHSWORD
	case 2:  // ITEMATT_BLADE
		if (RMeta.IsBothHand()) return RMeta.IsBigWeapon() ? 13 : 12; // AN_SUB_BIGBLADE : AN_SUB_TWOBLADE
		return (LAtt == 1 || LAtt == 2) ? 14 : 11; // AN_SUB_EITHERBLADE : AN_SUB_ONEBLADE
	case 3:  return 4;  // ITEMATT_DAGGER -> AN_SUB_DAGGER
	case 4:  return 5;  // ITEMATT_SPEAR -> AN_SUB_SPEAR
	case 5:  return 10; // ITEMATT_STICK -> AN_SUB_STICK
	case 6:  return 15; // ITEMATT_GAUNT -> AN_SUB_GAUNT
	case 7:  return 6;  // ITEMATT_BOW -> AN_SUB_BOW
	case 8:  return 7;  // ITEMATT_THROW -> AN_SUB_THROW
	case 9:  return 18; // ITEMATT_GUN -> AN_SUB_DUALGUN
	case 10: // ITEMATT_RAILGUN
	case 11: // ITEMATT_PORTALGUN
		return 19; // AN_SUB_GUN
	case 12: return 20; // ITEMATT_SCYTHE -> AN_SUB_SCYTHE
	case 13: return 21; // ITEMATT_DUALSPEAR -> AN_SUB_DUALSPEAR
	case 14: return 22; // ITEMATT_SHURIKEN -> AN_SUB_SHURIKEN
	case 15: return 23; // ITEMATT_EXTREME_GLOVE -> AN_SUB_EXTREME_FIST
	default: return -1;
	}
}

FString URanNetBridgeSubsystem::GetItemDropMeshPath(int32 MainID, int32 SubID, bool& bOutIsRareDrop) const
{
	bOutIsRareDrop = false;
	FRanItemStatMeta Meta;
	const bool bHasMeta = GetItemStatMeta(MainID, SubID, Meta);
	FString Stem;
	if (bHasMeta && !Meta.FieldFile.IsEmpty())
	{
		FString FF = Meta.FieldFile.TrimStartAndEnd().ToLower();
		if (FF.EndsWith(TEXT(".x")))
		{
			Stem = FF.LeftChop(2);
		}
		else if (FF.Equals(TEXT("q.egp")))
		{
			Stem = TEXT("drop_qbox01");
			bOutIsRareDrop = true;
		}
		else if (FF.Contains(TEXT("drop_rare_armor")))
		{
			Stem = TEXT("nd_cloth");
			bOutIsRareDrop = true;
		}
		else if (FF.Contains(TEXT("drop_unique_")) || FF.Contains(TEXT("drop_rare_")))
		{
			Stem = TEXT("nd_amulet");
			bOutIsRareDrop = true;
		}
	}

	if (bHasMeta && Meta.Grade >= 3)
	{
		bOutIsRareDrop = true;
	}

	if (Stem.IsEmpty())
	{
		if (bHasMeta)
		{
			if (Meta.ItemType == 3)      Stem = TEXT("d_isc0001"); // Skill book
			else if (Meta.ItemType == 6) Stem = TEXT("d_ron0001"); // Grind stone
			else if (Meta.ItemType == 0) Stem = (Meta.SuitType == 5 || Meta.SuitType == 11) ? TEXT("nd_amulet") : TEXT("nd_cloth");
			else                         Stem = TEXT("nd_item");
		}
		else
		{
			Stem = TEXT("nd_item");
		}
	}

	// Sanitize to UE asset name characters
	FString SafeStem;
	SafeStem.Reserve(Stem.Len());
	for (TCHAR Ch : Stem)
	{
		SafeStem.AppendChar((FChar::IsAlnum(Ch) || Ch == TEXT('_')) ? Ch : TEXT('_'));
	}
	return FString::Printf(TEXT("/Game/RanChars/Drops/SM_Drop_%s.SM_Drop_%s"), *SafeStem, *SafeStem);
}

FString URanNetBridgeSubsystem::GetItemDropEgpStem(int32 MainID, int32 SubID) const
{
	FRanItemStatMeta Meta;
	if (!GetItemStatMeta(MainID, SubID, Meta) || Meta.FieldFile.IsEmpty())
	{
		return FString();
	}
	const FString CleanFile = FPaths::GetCleanFilename(Meta.FieldFile.TrimStartAndEnd()).ToLower();
	if (CleanFile.EndsWith(TEXT(".egp")) && CleanFile.Len() > 4)
	{
		return CleanFile.LeftChop(4);
	}
	return FString();
}

FString URanNetBridgeSubsystem::GetMoneyDropMeshPath(int64 Amount)
{
	if (Amount >= 10000)
	{
		return TEXT("/Game/RanChars/Drops/SM_Drop_money_3.SM_Drop_money_3");
	}
	if (Amount >= 1000)
	{
		return TEXT("/Game/RanChars/Drops/SM_Drop_money_2.SM_Drop_money_2");
	}
	return TEXT("/Game/RanChars/Drops/SM_Drop_money_1.SM_Drop_money_1");
}

FString URanNetBridgeSubsystem::GetItemCpsCategory(int32 MainID, int32 SubID) const
{
	if (const FString* Found = ItemCpsCategoryMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return *Found;
	}
	return FString();
}

void URanNetBridgeSubsystem::AuditItemCpsCoverage(FString& OutSummary, int32& OutTotalRows, int32& OutMappedRows, int32& OutFailedSamples) const
{
	OutTotalRows = 0;
	OutMappedRows = 0;
	OutFailedSamples = 0;

	TSet<uint32> AllKeys;
	AllKeys.Reserve(FMath::Max(ItemCpsFileMap.Num(), ItemCpsCategoryMap.Num()));
	for (const auto& P : ItemCpsFileMap) AllKeys.Add(P.Key);
	for (const auto& P : ItemCpsAssetMap) AllKeys.Add(P.Key);
	for (const auto& P : ItemCpsFemaleFileMap) AllKeys.Add(P.Key);
	for (const auto& P : ItemCpsFemaleAssetMap) AllKeys.Add(P.Key);
	for (const auto& P : ItemCpsCategoryMap) AllKeys.Add(P.Key);

	struct FCatStats
	{
		int32 Total = 0;
		int32 TsvMapped = 0;
		int32 Resolved = 0;
		TArray<FString> SampleObjPaths;
	};
	TMap<FString, FCatStats> Stats;
	static const TCHAR* Categories[5] = { TEXT("BODY"), TEXT("HEAD"), TEXT("WEAPON"), TEXT("WING"), TEXT("VEHICLE") };
	for (const TCHAR* C : Categories)
	{
		Stats.Add(C, FCatStats());
	}

	auto ResolveForCat = [](const FString& Cat, const FString& Asset, const FString& CpsFile) -> FString
	{
		if (Cat == TEXT("BODY"))
		{
			FString Path = FRanCharacterAppearance::ResolveCpsArmorMeshPath(CpsFile, false);
			if (Path.IsEmpty()) Path = FRanCharacterAppearance::ResolveCpsArmorMeshPath(CpsFile, true);
			if (Path.IsEmpty() && !Asset.IsEmpty())
			{
				const bool bLooksFemale = Asset.Contains(TEXT("FArmor"), ESearchCase::IgnoreCase);
				Path = FRanCharacterAppearance::ResolveCpsArmorMeshPath(Asset, bLooksFemale);
				if (Path.IsEmpty()) Path = FRanCharacterAppearance::ResolveCpsArmorMeshPath(Asset, !bLooksFemale);
			}
			return Path;
		}
		if (Cat == TEXT("HEAD"))
		{
			const FString Token = !Asset.IsEmpty() ? Asset : CpsFile;
			return FRanCharacterAppearance::ResolveHeadGearMeshPath(Token);
		}
		if (Cat == TEXT("WEAPON"))
		{
			const FString Token = !Asset.IsEmpty() ? Asset : CpsFile;
			return FRanCharacterAppearance::ResolveWeaponSkinMeshPath(Token);
		}
		if (Cat == TEXT("WING"))
		{
			if (Asset.IsEmpty() && CpsFile.IsEmpty()) return FString();
			const FString Token = !Asset.IsEmpty() ? Asset : CpsFile;
			const FString Path = FRanCharacterAppearance::ResolveWingMeshPath(Token);
			FString AssetPkg = Asset;
			int32 DotIdx = INDEX_NONE;
			if (AssetPkg.FindChar(TEXT('.'), DotIdx)) AssetPkg.LeftInline(DotIdx);
			const FString AssetLeaf = FPackageName::GetShortName(AssetPkg);
			if ((AssetLeaf.StartsWith(TEXT("SM_Wing_"), ESearchCase::IgnoreCase) || Asset.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
				&& Path.Contains(TEXT("SM_RanWings_Phoenix")))
			{
				return FString();
			}
			return Path;
		}
		if (Cat == TEXT("VEHICLE"))
		{
			if (Asset.IsEmpty() && CpsFile.IsEmpty()) return FString();
			const FString Token = !Asset.IsEmpty() ? Asset : CpsFile;
			const FString Path = FRanCharacterAppearance::ResolveVehicleMeshPath(Token, 1);
			FString AssetPkg = Asset;
			int32 DotIdx = INDEX_NONE;
			if (AssetPkg.FindChar(TEXT('.'), DotIdx)) AssetPkg.LeftInline(DotIdx);
			const FString AssetLeaf = FPackageName::GetShortName(AssetPkg);
			if ((AssetLeaf.StartsWith(TEXT("SM_Vehicle_"), ESearchCase::IgnoreCase) || Asset.StartsWith(TEXT("/Game/"), ESearchCase::IgnoreCase))
				&& (Path.Contains(TEXT("SM_RanVehicle_Bike")) || Path.Contains(TEXT("SM_RanVehicle_Board"))))
			{
				return FString();
			}
			return Path;
		}
		return FString();
	};

	TSet<FString> SeenMissingAssets;
	for (const uint32 Key : AllKeys)
	{
		++OutTotalRows;
		const FString CatRaw = ItemCpsCategoryMap.FindRef(Key);
		const FString Cat = CatRaw.IsEmpty() ? TEXT("OTHER") : CatRaw;
		const FString Asset = ItemCpsAssetMap.FindRef(Key);
		const FString CpsFile = ItemCpsFileMap.FindRef(Key);
		const FString FemAsset = ItemCpsFemaleAssetMap.FindRef(Key);
		const FString FemCpsFile = ItemCpsFemaleFileMap.FindRef(Key);
		const FString EffAsset = !Asset.IsEmpty() ? Asset : FemAsset;
		const FString EffCps = !CpsFile.IsEmpty() ? CpsFile : FemCpsFile;

		FCatStats& CS = Stats.FindOrAdd(Cat);
		++CS.Total;
		if (!EffAsset.IsEmpty())
		{
			++CS.TsvMapped;
		}

		const FString ResolvedPath = ResolveForCat(Cat, EffAsset, EffCps);
		if (!ResolvedPath.IsEmpty())
		{
			++CS.Resolved;
			++OutMappedRows;
			if (CS.SampleObjPaths.Num() < 5)
			{
				CS.SampleObjPaths.AddUnique(ResolvedPath);
			}
		}
		else if (!Asset.IsEmpty() && !SeenMissingAssets.Contains(Asset))
		{
			SeenMissingAssets.Add(Asset);
			++OutFailedSamples;
			UE_LOG(LogRanNetBridge, Warning, TEXT("[PhaseD][CpsCoverage] Mapped TSV asset missing on disk: Category=%s Asset='%s' Cps='%s'"),
				*Cat, *Asset, *CpsFile);
		}
	}

	int32 SamplesVerified = 0;
	for (const TCHAR* C : Categories)
	{
		const FCatStats& CS = Stats.FindChecked(C);
		for (const FString& ObjPath : CS.SampleObjPaths)
		{
			FString Pkg = ObjPath;
			int32 DotIdx = INDEX_NONE;
			if (Pkg.FindChar(TEXT('.'), DotIdx))
			{
				Pkg.LeftInline(DotIdx);
			}
			const bool bPkgOk = !Pkg.IsEmpty() && FPackageName::DoesPackageExist(Pkg);
			UObject* Loaded = bPkgOk ? LoadObject<UObject>(nullptr, *ObjPath) : nullptr;
			if (bPkgOk && Loaded != nullptr)
			{
				++SamplesVerified;
			}
			else
			{
				++OutFailedSamples;
				UE_LOG(LogRanNetBridge, Warning, TEXT("[PhaseD][CpsCoverage] Sample asset resolution FAILED for Category=%s Path='%s' (PkgOk=%d Loaded=%d)"),
					C, *ObjPath, bPkgOk ? 1 : 0, Loaded ? 1 : 0);
			}
		}
	}

	const FCatStats& BodyS = Stats.FindChecked(TEXT("BODY"));
	const FCatStats& HeadS = Stats.FindChecked(TEXT("HEAD"));
	const FCatStats& WeapS = Stats.FindChecked(TEXT("WEAPON"));
	const FCatStats& WingS = Stats.FindChecked(TEXT("WING"));
	const FCatStats& VehS  = Stats.FindChecked(TEXT("VEHICLE"));

	OutSummary = FString::Printf(
		TEXT("Total=%d Resolved=%d BODY=%d/%d(tsv:%d) HEAD=%d/%d(tsv:%d) WEAPON=%d/%d(tsv:%d) WING=%d/%d(tsv:%d) VEHICLE=%d/%d(tsv:%d) SamplesOK=%d Failed=%d"),
		OutTotalRows, OutMappedRows,
		BodyS.Resolved, BodyS.Total, BodyS.TsvMapped,
		HeadS.Resolved, HeadS.Total, HeadS.TsvMapped,
		WeapS.Resolved, WeapS.Total, WeapS.TsvMapped,
		WingS.Resolved, WingS.Total, WingS.TsvMapped,
		VehS.Resolved, VehS.Total, VehS.TsvMapped,
		SamplesVerified, OutFailedSamples);
}

TArray<FRanMapAmbientSoundDef> URanNetBridgeSubsystem::GetMapAmbientSounds(const FString& WldStem) const
{
	TArray<FRanMapAmbientSoundDef> Out;
	GetMapAmbientSounds(WldStem, Out);
	return Out;
}

void URanNetBridgeSubsystem::GetMapAmbientSounds(const FString& WldStem, TArray<FRanMapAmbientSoundDef>& OutSounds) const
{
	OutSounds.Reset();
	const FString Key = NormalizeWldStem(WldStem);
	if (Key.IsEmpty())
	{
		return;
	}
	if (const TArray<FRanMapAmbientSoundDef>* Found = MapAmbientSoundsRegistry.Find(Key))
	{
		OutSounds = *Found;
	}
}

bool URanNetBridgeSubsystem::GetAnimClipDef(const FString& SkeletonStem, int32 MainType, int32 SubType, FRanAnimClipDef& OutDef) const
{
	const FString SkelKey = NormalizeAnimSkeletonStem(SkeletonStem);
	if (SkelKey.IsEmpty())
	{
		return false;
	}

	auto TryLookup = [this, MainType, SubType, &OutDef](const FString& SKey) -> bool
	{
		if (SubType >= 0)
		{
			const FString ActionKey = FString::Printf(TEXT("%s|%d|%d"), *SKey, MainType, SubType);
			if (const FRanAnimClipDef* Found = AnimClipActionMap.Find(ActionKey))
			{
				OutDef = *Found;
				return true;
			}
			return false;
		}
		const FString MainKey = FString::Printf(TEXT("%s|%d"), *SKey, MainType);
		if (const FRanAnimClipDef* FoundMain = AnimClipMainTypeMap.Find(MainKey))
		{
			OutDef = *FoundMain;
			return true;
		}
		return false;
	};

	if (TryLookup(SkelKey))
	{
		return true;
	}
	if (SkelKey == TEXT("b_m1") || SkelKey == TEXT("b_m2"))
	{
		return TryLookup(TEXT("b_m"));
	}
	if (SkelKey == TEXT("b_w1") || SkelKey == TEXT("b_w2"))
	{
		return TryLookup(TEXT("b_w"));
	}
	return false;
}

FString URanNetBridgeSubsystem::ResolveAnimClipAssetPath(const FString& SkeletonStem, int32 MainType, int32 SubType, const FString& FallbackCfgStem) const
{
	const FString SkelKey = NormalizeAnimSkeletonStem(SkeletonStem);
	const bool bIsMalePlayerSkel = (SkelKey == TEXT("b_m") || SkelKey == TEXT("b_m1") || SkelKey == TEXT("b_m2"));
	const bool bIsFemalePlayerSkel = (SkelKey == TEXT("b_w") || SkelKey == TEXT("b_w1") || SkelKey == TEXT("b_w2"));
	const bool bIsPlayerBasicMain = (bIsMalePlayerSkel || bIsFemalePlayerSkel) &&
		(MainType == 0 || MainType == 2 || MainType == 3 || MainType == 4 || MainType == 5);
	const FString PlayerPrefix = bIsFemalePlayerSkel ? TEXT("a_w_") : TEXT("a_m_");
	const FString PlayerBaseSkel = bIsFemalePlayerSkel ? TEXT("b_w") : TEXT("b_m");

	auto IsAcceptedPlayerClip = [bIsPlayerBasicMain, SubType, bIsFemalePlayerSkel, &PlayerPrefix](const FString& CfgStem) -> bool
	{
		if (!bIsPlayerBasicMain)
		{
			return true;
		}
		if (!CfgStem.StartsWith(PlayerPrefix))
		{
			return false;
		}
		if (SubType == 6)
		{
			return CfgStem.StartsWith(bIsFemalePlayerSkel ? TEXT("a_w_10_") : TEXT("a_m_10_"));
		}
		if (SubType == 2)
		{
			return CfgStem.StartsWith(bIsFemalePlayerSkel ? TEXT("a_w_06_") : TEXT("a_m_06_"));
		}
		return true;
	};

	FRanAnimClipDef Def;
	if (GetAnimClipDef(SkeletonStem, MainType, SubType, Def) && !Def.UEAssetPath.IsEmpty() && IsAcceptedPlayerClip(Def.CfgStem))
	{
		return Def.UEAssetPath;
	}

	if (bIsPlayerBasicMain)
	{
		const TCHAR* ActionSuffix = TEXT("stay");
		switch (MainType)
		{
		case 0: ActionSuffix = TEXT("stay"); break;
		case 2: ActionSuffix = TEXT("walk"); break;
		case 3: ActionSuffix = TEXT("run"); break;
		case 4: ActionSuffix = TEXT("att01"); break;
		case 5: ActionSuffix = TEXT("strock"); break;
		default: break;
		}

		auto TryPlayerDirectCfg = [this, &PlayerBaseSkel, &PlayerPrefix, ActionSuffix](const TCHAR* CodeOrWord) -> FString
		{
			if (!CodeOrWord) return FString();
			const FString ExpectedCfg = FString::Printf(TEXT("%s%s_%s"), *PlayerPrefix, CodeOrWord, ActionSuffix);
			if (const FRanAnimClipDef* FoundDirect = AnimClipSkelCfgMap.Find(FString::Printf(TEXT("%s|%s"), *PlayerBaseSkel, *ExpectedCfg)))
			{
				if (!FoundDirect->UEAssetPath.IsEmpty())
				{
					return FoundDirect->UEAssetPath;
				}
			}
			return FString();
		};

		// AN_SUB_HOVERBOARD (17): stay clip is stored under MainType=1 (a_m_board_stay / a_w_board_stay)
		if (SubType == 17)
		{
			if (MainType == 0 && GetAnimClipDef(SkeletonStem, 1, 17, Def) && !Def.UEAssetPath.IsEmpty())
			{
				return Def.UEAssetPath;
			}
			const FString BoardDirect = TryPlayerDirectCfg(TEXT("board"));
			if (!BoardDirect.IsEmpty())
			{
				return BoardDirect;
			}
		}

		// Explicit SubType fallback pairs (EITHERSWORD=3 -> 2/1, EITHERBLADE=14 -> 12/11, SubType=25 -> a_*_20_*)
		auto TryFallbackSubType = [this, &SkeletonStem, MainType, &PlayerPrefix, &Def](int32 AltSub) -> FString
		{
			if (GetAnimClipDef(SkeletonStem, MainType, AltSub, Def) && !Def.UEAssetPath.IsEmpty() && Def.CfgStem.StartsWith(PlayerPrefix))
			{
				return Def.UEAssetPath;
			}
			return FString();
		};

		const TCHAR* WeaponCode = nullptr;
		switch (SubType)
		{
		case 0:  WeaponCode = TEXT("00"); break;
		case 1:  WeaponCode = TEXT("04"); break;
		case 2:  WeaponCode = TEXT("06"); break;
		case 6:  WeaponCode = TEXT("10"); break;
		case 25: WeaponCode = TEXT("20"); break;
		default: break;
		}
		if (WeaponCode != nullptr)
		{
			const FString DirectPath = TryPlayerDirectCfg(WeaponCode);
			if (!DirectPath.IsEmpty())
			{
				return DirectPath;
			}
		}

		if (SubType == 3) // AN_SUB_EITHERSWORD
		{
			FString Path = TryFallbackSubType(2);
			if (Path.IsEmpty()) Path = TryFallbackSubType(1);
			if (!Path.IsEmpty()) return Path;
		}
		else if (SubType == 14) // AN_SUB_EITHERBLADE
		{
			FString Path = TryFallbackSubType(12);
			if (Path.IsEmpty()) Path = TryFallbackSubType(11);
			if (!Path.IsEmpty()) return Path;
		}

		// Final player basic fallback: unarmed SubType=0 (a_m_00_* / a_w_00_*), never returning "" when base player clips exist
		if (SubType != 0)
		{
			const FString BasePath = TryFallbackSubType(0);
			if (!BasePath.IsEmpty())
			{
				return BasePath;
			}
		}
	}

	FString CleanCfg = NormalizeRanStem(FallbackCfgStem, TEXT(".cfg"));
	if (CleanCfg.EndsWith(TEXT(".bin")))
	{
		CleanCfg.LeftChopInline(4);
	}
	if (!CleanCfg.IsEmpty())
	{
		auto TrySkelCfg = [this, &CleanCfg](const FString& SKey) -> FString
		{
			if (SKey.IsEmpty())
			{
				return FString();
			}
			if (const FRanAnimClipDef* Found = AnimClipSkelCfgMap.Find(FString::Printf(TEXT("%s|%s"), *SKey, *CleanCfg)))
			{
				return Found->UEAssetPath;
			}
			return FString();
		};

		FString FoundPath = TrySkelCfg(SkelKey);
		if (FoundPath.IsEmpty() && (SkelKey == TEXT("b_m1") || SkelKey == TEXT("b_m2")))
		{
			FoundPath = TrySkelCfg(TEXT("b_m"));
		}
		else if (FoundPath.IsEmpty() && (SkelKey == TEXT("b_w1") || SkelKey == TEXT("b_w2")))
		{
			FoundPath = TrySkelCfg(TEXT("b_w"));
		}
		if (!FoundPath.IsEmpty())
		{
			return FoundPath;
		}
		if (const FRanAnimClipDef* FoundCfg = AnimClipCfgMap.Find(CleanCfg))
		{
			return FoundCfg->UEAssetPath;
		}
	}

	return FString();
}

bool URanNetBridgeSubsystem::ResolveAttBoneAsset(const FString& KeyOrStem, FRanAttBoneDef& OutDef) const
{
	const FString Clean = FPaths::GetCleanFilename(KeyOrStem.TrimStartAndEnd()).ToLower();
	if (Clean.IsEmpty())
	{
		return false;
	}
	if (const FRanAttBoneDef* FoundExact = AttBoneRegistryMap.Find(Clean))
	{
		OutDef = *FoundExact;
		return true;
	}
	if (FPaths::GetExtension(Clean).IsEmpty())
	{
		static const TCHAR* FallbackExts[] = { TEXT(".abl"), TEXT(".vcf"), TEXT(".abf"), TEXT(".aps"), TEXT(".vps") };
		for (const TCHAR* Ext : FallbackExts)
		{
			if (const FRanAttBoneDef* Found = AttBoneRegistryMap.Find(Clean + Ext))
			{
				OutDef = *Found;
				return true;
			}
		}
	}
	return false;
}

void URanNetBridgeSubsystem::AuditPhaseFCoverage(
	int32& OutItemCpsTotal,
	int32& OutItemCpsMapped,
	int32& OutAttBones,
	int32& OutAnimClips,
	int32& OutMapSounds,
	int32& OutCrowTotal,
	int32& OutCrowRigged) const
{
	TSet<uint32> AllItemKeys;
	AllItemKeys.Reserve(FMath::Max(ItemCpsFileMap.Num(), ItemCpsCategoryMap.Num()));
	for (const auto& P : ItemCpsFileMap) AllItemKeys.Add(P.Key);
	for (const auto& P : ItemCpsAssetMap) AllItemKeys.Add(P.Key);
	for (const auto& P : ItemCpsFemaleFileMap) AllItemKeys.Add(P.Key);
	for (const auto& P : ItemCpsFemaleAssetMap) AllItemKeys.Add(P.Key);
	for (const auto& P : ItemCpsCategoryMap) AllItemKeys.Add(P.Key);

	TSet<uint32> MappedItemKeys;
	MappedItemKeys.Reserve(ItemCpsAssetMap.Num());
	for (const auto& P : ItemCpsAssetMap) MappedItemKeys.Add(P.Key);
	for (const auto& P : ItemCpsFemaleAssetMap) MappedItemKeys.Add(P.Key);

	OutItemCpsTotal = FMath::Max(TotalItemCpsRowCount, AllItemKeys.Num());
	OutItemCpsMapped = MappedItemKeys.Num();
	OutAttBones = AttBoneRegistryMap.Num();
	OutAnimClips = TotalAnimClipCount;
	OutMapSounds = TotalMapAmbientSoundCount;

	TSet<uint32> AllCrowKeys;
	AllCrowKeys.Reserve(FMath::Max(CrowChfAssetMap.Num(), CrowSkeletonMap.Num()));
	for (const auto& P : CrowChfAssetMap) AllCrowKeys.Add(P.Key);
	for (const auto& P : CrowRigAssetMap) AllCrowKeys.Add(P.Key);
	for (const auto& P : CrowSkeletonMap) AllCrowKeys.Add(P.Key);

	OutCrowTotal = FMath::Max(TotalCrowChfRowCount, AllCrowKeys.Num());
	OutCrowRigged = CrowRigAssetMap.Num();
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
	CachedCrows.Empty();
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
	LocalCharProfile = FRanCharProfile();
	LastSyncedExpLevel = 0;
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
	FMemory::Memzero(EncryptKeyHeartBytes, sizeof(EncryptKeyHeartBytes));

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
	LocalCharID = CharacterId;
	LocalUserID = PendingUserId;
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
	// SNET_INVEN_GRINDING (12B): 8B header + 4B body (WORD wPosX, WORD wPosY)
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(FMath::Max(0, InvenPosX));
	const uint16 Y = static_cast<uint16>(FMath::Max(0, InvenPosY));
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_INVEN_GRINDING, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendActiveVehicle(bool bActive)
{
	if (!IsFieldConnected()) return false;
	// #pragma pack(1) SNETPC_ACTIVE_VEHICLE (9B total): 8B NET_MSG_GENERIC + 1B bool bActive
	uint8 Body[1] = {};
	Body[0] = bActive ? 1 : 0;
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_ACTIVE_VEHICLE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendQuestAction(int32 QuestID, bool bComplete, int32 NpcGlobID, int32 TalkID)
{
	if (bComplete)
	{
		return SendQuestComplete(QuestID);
	}
	return SendQuestStart(NpcGlobID, TalkID, QuestID);
}

bool URanNetBridgeSubsystem::SendQuestStart(int32 NpcGlobID, int32 TalkID, int32 QuestID)
{
	if (!IsFieldConnected()) return false;
	// SNETPC_REQ_QUEST_START (20B): 8B header + 12B body (dwNpcID, dwTalkID, dwQuestID)
	uint8 Body[12] = {};
	const uint32 NpcID = static_cast<uint32>(FMath::Max(0, NpcGlobID));
	const uint32 TID = static_cast<uint32>(FMath::Max(0, TalkID));
	const uint32 QID = static_cast<uint32>(FMath::Max(0, QuestID));
	FMemory::Memcpy(Body + 0, &NpcID, 4);
	FMemory::Memcpy(Body + 4, &TID, 4);
	FMemory::Memcpy(Body + 8, &QID, 4);
	SetStatus(FString::Printf(TEXT("Requesting Quest Start -> QID=%u NPC=%u Talk=%u"), QID, NpcID, TID));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_QUEST_START, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendQuestNpcTalk(int32 NpcGlobID, int32 TalkID, int32 QuestID)
{
	if (!IsFieldConnected()) return false;
	// SNET_QUEST_STEP_NPC_TALK (20B): 8B header + 12B body (dwNpcID, dwTalkID, dwQUESTID)
	uint8 Body[12] = {};
	const uint32 NpcID = static_cast<uint32>(FMath::Max(0, NpcGlobID));
	const uint32 TID = static_cast<uint32>(FMath::Max(0, TalkID));
	const uint32 QID = static_cast<uint32>(FMath::Max(0, QuestID));
	FMemory::Memcpy(Body + 0, &NpcID, 4);
	FMemory::Memcpy(Body + 4, &TID, 4);
	FMemory::Memcpy(Body + 8, &QID, 4);
	SetStatus(FString::Printf(TEXT("Sending Quest NPC Talk -> QID=%u NPC=%u Talk=%u"), QID, NpcID, TID));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_QUEST_PROG_NPCTALK, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendQuestAbandon(int32 QuestID)
{
	if (!IsFieldConnected()) return false;
	// SNET_QUEST_PROG_GIVEUP (12B): 8B header + 4B body (dwQUESTID)
	uint8 Body[4] = {};
	const uint32 QID = static_cast<uint32>(FMath::Max(0, QuestID));
	FMemory::Memcpy(Body + 0, &QID, 4);
	SetStatus(FString::Printf(TEXT("Abandoning Quest -> QID=%u"), QID));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_QUEST_PROG_GIVEUP, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendQuestComplete(int32 QuestID)
{
	if (!IsFieldConnected()) return false;
	// SNETPC_REQ_QUEST_COMPLETE (12B): 8B header + 4B body (dwQID)
	uint8 Body[4] = {};
	const uint32 QID = static_cast<uint32>(FMath::Max(0, QuestID));
	FMemory::Memcpy(Body + 0, &QID, 4);
	SetStatus(FString::Printf(TEXT("Completing Quest -> QID=%u"), QID));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_QUEST_COMPLETE, Body, sizeof(Body));
}

FString URanNetBridgeSubsystem::MakeTyrannyHash(int32 CharID)
{
	return FString::Printf(TEXT("UEZEST-TYRANNY-%d-%08X"), FMath::Max(0, CharID), static_cast<uint32>(CharID) * 2654435761u);
}

bool URanNetBridgeSubsystem::SendTyrannyRegister(int32 CharID, int32 Level, bool bRegister)
{
	if (!IsConnected()) return false;
	const int32 ResolvedCharID = (CharID > 0) ? CharID : LocalCharID;
	if (ResolvedCharID <= 0) return false;

	// #pragma pack(1) SNETPC_TYRANNY_C2A_REGISTER_REQ (146B total -> 138B body):
	// [0..3] DWORD dwCharID, [4..5] WORD wLevel, [6..9] BOOL bRegister, [10..137] char szHASH[128]
	uint8 Body[138] = {};
	const uint32 CID = static_cast<uint32>(ResolvedCharID);
	const uint16 Lv = static_cast<uint16>(FMath::Clamp(Level, 1, 999));
	const int32 RegFlag = bRegister ? 1 : 0;
	FMemory::Memcpy(Body + 0, &CID, 4);
	FMemory::Memcpy(Body + 4, &Lv, 2);
	FMemory::Memcpy(Body + 6, &RegFlag, 4);

	const FString HashStr = MakeTyrannyHash(ResolvedCharID);
	FTCHARToUTF8 HashUtf8(*HashStr);
	const int32 HashLen = FMath::Min(HashUtf8.Length(), 127);
	if (HashLen > 0) FMemory::Memcpy(Body + 10, HashUtf8.Get(), HashLen);

	SetStatus(FString::Printf(TEXT("Tyranny Register CharID=%u Lv=%u bReg=%d"), CID, Lv, RegFlag));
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

bool URanNetBridgeSubsystem::SendPickupField(int32 CrowType, int32 GlobID, bool bPet)
{
	if (!IsFieldConnected()) return false;

	// #pragma pack(1) SNETPC_REQ_FIELD_TO_INVEN body (9 bytes): emCrow(4), dwID(4), bPet(1)
	uint8 Body[9] = {};
	const uint32 TargetGlobID = static_cast<uint32>(GlobID);
	FMemory::Memcpy(Body + 0, &CrowType, 4);
	FMemory::Memcpy(Body + 4, &TargetGlobID, 4);
	Body[8] = bPet ? 1 : 0;

	SetStatus(FString::Printf(TEXT("Sending PICKUP -> CrowType=%d GlobID=%u bPet=%d"), CrowType, TargetGlobID, bPet ? 1 : 0));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_FIELD_TO_INVEN, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendUseSkill(int32 SkillMainID, int32 SkillSubID, int32 TargetCrowType, int32 TargetID, FVector TargetRanPos, const FString& SkillHash)
{
	TArray<FIntPoint> MainTargets;
	if (TargetID >= 0 && TargetCrowType >= 0)
	{
		MainTargets.Add(FIntPoint(TargetCrowType, TargetID));
	}
	const FRanCharDerivedStats Derived = GetLocalDerivedCharStats();
	const float AttVelo = (Derived.AttackSpeed > 0.0f) ? Derived.AttackSpeed : 1.0f;
	return SendUseSkillTargets(SkillMainID, SkillSubID, MainTargets, TArray<FIntPoint>(), TargetRanPos, TargetRanPos, AttVelo, 1.0f, SkillHash);
}

bool URanNetBridgeSubsystem::SendUseSkillTargets(
	int32 SkillMainID,
	int32 SkillSubID,
	const TArray<FIntPoint>& MainTargets,
	const TArray<FIntPoint>& SubTargets,
	FVector MainTargetRanPos,
	FVector SubTargetRanPos,
	float AttVelo,
	float AttVeloItem,
	const FString& SkillHash)
{
	if (!IsFieldConnected()) return false;

#pragma pack(push, 1)
	struct FRanStarIDWire
	{
		uint16 EmCrow;
		uint16 DwID;
	};
	struct FRanReqSkillBodyWire
	{
		uint16 MainID;
		uint16 SubID;
		uint32 Flags;
		uint8 bDefenseSkill;
		float AttVelo;
		float AttVeloItem;
		char Hash[33];
		float MainPosX, MainPosY, MainPosZ;
		float SubPosX, SubPosY, SubPosZ;
		uint16 NumMain;
		uint16 NumSub;
		FRanStarIDWire MainIDs[24];
		FRanStarIDWire SubIDs[24];
	};
#pragma pack(pop)
	static_assert(sizeof(FRanReqSkillBodyWire) == 270, "GLMSG::SNETPC_REQ_SKILL body must be 270 bytes");

	FRanReqSkillBodyWire Body = {};
	Body.MainID = static_cast<uint16>(SkillMainID);
	Body.SubID = static_cast<uint16>(SkillSubID);
	Body.Flags = 0;
	Body.bDefenseSkill = 0;
	Body.AttVelo = (AttVelo > 0.0f) ? AttVelo : 1.0f;
	Body.AttVeloItem = (AttVeloItem > 0.0f) ? AttVeloItem : 1.0f;

	const FString ResolvedHash = SkillHash.IsEmpty() ? GetSkillHash(SkillMainID, SkillSubID) : SkillHash;
	if (!ResolvedHash.IsEmpty())
	{
		FTCHARToUTF8 HashUtf8(*ResolvedHash);
		const int32 Len = FMath::Min(HashUtf8.Length(), 32);
		if (Len > 0) FMemory::Memcpy(Body.Hash, HashUtf8.Get(), Len);
	}

	FRanSkillMeta SkillMeta;
	const bool bHasSkillMeta = GetSkillMeta(SkillMainID, SkillSubID, SkillMeta);
	const bool bIsSelfTarget = bHasSkillMeta && (SkillMeta.TargetType == 0); // EMIMPACT_TAR::TAR_SELF

	FVector ResolvedMainPos = MainTargetRanPos;
	if (bIsSelfTarget && MainTargets.Num() == 0 && ResolvedMainPos.IsNearlyZero())
	{
		ResolvedMainPos = LastRanWorldPos;
	}
	Body.MainPosX = static_cast<float>(ResolvedMainPos.X);
	Body.MainPosY = static_cast<float>(ResolvedMainPos.Y);
	Body.MainPosZ = static_cast<float>(ResolvedMainPos.Z);
	Body.SubPosX = static_cast<float>(SubTargetRanPos.X);
	Body.SubPosY = static_cast<float>(SubTargetRanPos.Y);
	Body.SubPosZ = static_cast<float>(SubTargetRanPos.Z);

	int32 MainWriteIdx = 0;
	for (const FIntPoint& T : MainTargets)
	{
		if (MainWriteIdx >= 23) break; // FieldServer GLCharSkillCheck.cpp:65 rejects wTargetNum >= EMTARGET_NET (24)
		if (T.X >= 0 && T.Y >= 0) // GaeaID == 0 is valid Player slot 0 on FieldServer
		{
			Body.MainIDs[MainWriteIdx].EmCrow = static_cast<uint16>(T.X);
			Body.MainIDs[MainWriteIdx].DwID = static_cast<uint16>(T.Y);
			++MainWriteIdx;
		}
	}
	// GLMSG::SNETPC_REQ_SKILL TAR_SELF parity: populate {CROW_PC(0), LocalGaeaID} when caller leaves MainTargets empty
	if (MainWriteIdx == 0 && bIsSelfTarget && LocalGaeaID != 0xFFFFFFFFu)
	{
		Body.MainIDs[0].EmCrow = 0; // CROW_PC
		Body.MainIDs[0].DwID = static_cast<uint16>(LocalGaeaID);
		MainWriteIdx = 1;
	}
	Body.NumMain = static_cast<uint16>(MainWriteIdx);

	int32 SubWriteIdx = 0;
	for (const FIntPoint& T : SubTargets)
	{
		if (SubWriteIdx >= 23) break; // FieldServer GLCharSkillCheck.cpp:65 rejects wTargetNum >= EMTARGET_NET (24)
		if (T.X >= 0 && T.Y >= 0)
		{
			Body.SubIDs[SubWriteIdx].EmCrow = static_cast<uint16>(T.X);
			Body.SubIDs[SubWriteIdx].DwID = static_cast<uint16>(T.Y);
			++SubWriteIdx;
		}
	}
	Body.NumSub = static_cast<uint16>(SubWriteIdx);

	const bool bSent = SendGarbageWrappedPacket(
		FieldSocket,
		FieldGarbageIndex,
		RAN_MSG_GCTRL_REQ_SKILL,
		reinterpret_cast<const uint8*>(&Body),
		sizeof(Body));
	if (bSent)
	{
		const int32 Lv = FMath::Max(0, GetLearnedSkillLevel(SkillMainID, SkillSubID));
		const float Cd = GetSkillCooldownSec(SkillMainID, SkillSubID, Lv);
		if (Cd > 0.0f)
		{
			RecordSkillCooldown(SkillMainID, SkillSubID, Cd);
		}
		SetStatus(FString::Printf(TEXT("Casting Skill (%u,%u) -> MainTargets=%d SubTargets=%d"), Body.MainID, Body.SubID, MainWriteIdx, SubWriteIdx));
	}
	return bSent;
}

int32 URanNetBridgeSubsystem::GetSkillUseMp(int32 MainID, int32 SubID, int32 SkillLevel) const
{
	FRanSkillMeta Meta;
	if (!GetSkillMeta(MainID, SubID, Meta)) return 0;
	if (Meta.UseMpLvl.Num() > 0)
	{
		const int32 Idx = FMath::Clamp(SkillLevel, 0, Meta.UseMpLvl.Num() - 1);
		return Meta.UseMpLvl[Idx];
	}
	return Meta.UseMp;
}

int32 URanNetBridgeSubsystem::GetSkillUseSp(int32 MainID, int32 SubID, int32 SkillLevel) const
{
	FRanSkillMeta Meta;
	if (!GetSkillMeta(MainID, SubID, Meta)) return 0;
	if (Meta.UseSpLvl.Num() > 0)
	{
		const int32 Idx = FMath::Clamp(SkillLevel, 0, Meta.UseSpLvl.Num() - 1);
		return Meta.UseSpLvl[Idx];
	}
	return Meta.UseSp;
}

int32 URanNetBridgeSubsystem::GetSkillUseHp(int32 MainID, int32 SubID, int32 SkillLevel) const
{
	FRanSkillMeta Meta;
	if (!GetSkillMeta(MainID, SubID, Meta)) return 0;
	if (Meta.UseHpLvl.Num() > 0)
	{
		const int32 Idx = FMath::Clamp(SkillLevel, 0, Meta.UseHpLvl.Num() - 1);
		return Meta.UseHpLvl[Idx];
	}
	return Meta.UseHp;
}

float URanNetBridgeSubsystem::GetSkillCooldownSec(int32 MainID, int32 SubID, int32 SkillLevel) const
{
	FRanSkillMeta Meta;
	if (!GetSkillMeta(MainID, SubID, Meta)) return 0.0f;
	if (Meta.CooldownLvl.Num() > 0)
	{
		const int32 Idx = FMath::Clamp(SkillLevel, 0, Meta.CooldownLvl.Num() - 1);
		return Meta.CooldownLvl[Idx];
	}
	return Meta.CooldownSec;
}

float URanNetBridgeSubsystem::GetSkillCooldownRemainingSec(int32 MainID, int32 SubID) const
{
	if (MainID < 0 || SubID < 0) return 0.0f;
	if (const double* ExpireTime = SkillCooldownExpireMap.Find(MakeNativeKey(MainID, SubID)))
	{
		const double Rem = *ExpireTime - FPlatformTime::Seconds();
		return (Rem > 0.0) ? static_cast<float>(Rem) : 0.0f;
	}
	return 0.0f;
}

void URanNetBridgeSubsystem::RecordSkillCooldown(int32 MainID, int32 SubID, float CooldownSec)
{
	if (MainID < 0 || SubID < 0 || CooldownSec <= 0.0f) return;
	SkillCooldownExpireMap.Add(MakeNativeKey(MainID, SubID), FPlatformTime::Seconds() + static_cast<double>(CooldownSec));
}

void URanNetBridgeSubsystem::ClearSkillCooldown(int32 MainID, int32 SubID)
{
	if (MainID < 0 || SubID < 0) return;
	SkillCooldownExpireMap.Remove(MakeNativeKey(MainID, SubID));
}

TArray<FRanSkillInfo> URanNetBridgeSubsystem::GetCachedLearnedSkills() const
{
	TArray<FRanSkillInfo> Out;
	Out.Reserve(CachedLearnedSkillsMap.Num());
	for (const auto& Pair : CachedLearnedSkillsMap)
	{
		Out.Add(Pair.Value);
	}
	Out.Sort([](const FRanSkillInfo& A, const FRanSkillInfo& B)
	{
		if (A.MainID != B.MainID) return A.MainID < B.MainID;
		return A.SubID < B.SubID;
	});
	return Out;
}

int32 URanNetBridgeSubsystem::GetLearnedSkillLevel(int32 MainID, int32 SubID) const
{
	if (MainID < 0 || SubID < 0) return -1;
	if (const FRanSkillInfo* Found = CachedLearnedSkillsMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return Found->Level;
	}
	return -1;
}

ERanSkillCheckResult URanNetBridgeSubsystem::ValidateSkillUse(
	int32 SkillMainID,
	int32 SkillSubID,
	int32 TargetCrowType,
	int32 TargetID,
	float TargetDistanceRan,
	int32 SkillLevelOverride,
	bool bIgnoreCooldownCheck) const
{
	FRanSkillMeta Meta;
	if (!GetSkillMeta(SkillMainID, SkillSubID, Meta))
	{
		return ERanSkillCheckResult::NotLearned;
	}

	const int32 EffectiveLevel = (SkillLevelOverride >= 0) ? SkillLevelOverride : GetLearnedSkillLevel(SkillMainID, SkillSubID);
	if (EffectiveLevel < 0 || Meta.RoleType != 0) // EMROLE_NORMAL = 0
	{
		return ERanSkillCheckResult::NotLearned;
	}

	if (!bIgnoreCooldownCheck && GetSkillCooldownRemainingSec(SkillMainID, SkillSubID) > 0.0f)
	{
		return ERanSkillCheckResult::OnCooldown;
	}

	// CHECHSKILL_ITEM parity (D:\Juver2010\Source\Lib_Client\G-Logic\GLogicCommon.h:435-494)
	auto CheckSkillWeaponMatch = [](int32 ReqSkillAtt, int32 ItemAtt, bool bHiddenWeapon) -> bool
	{
		constexpr int32 SKILLATT_NOCARE = 25;
		constexpr int32 ITEMATT_EXTREME_GLOVE = 15;
		if (ReqSkillAtt == SKILLATT_NOCARE)
		{
			return true;
		}
		if (ItemAtt == ITEMATT_EXTREME_GLOVE && bHiddenWeapon)
		{
			return true;
		}
		switch (ReqSkillAtt)
		{
		case 0:  return ItemAtt == 0;  // SKILLATT_NOTHING -> ITEMATT_NOTHING
		case 1:  return ItemAtt == 1;  // SKILLATT_SWORD
		case 2:  return ItemAtt == 2;  // SKILLATT_BLADE
		case 3:  return ItemAtt == 1 || ItemAtt == 2; // SKILLATT_SWORDBLADE
		case 4:  return ItemAtt == 3;  // SKILLATT_DAGGER
		case 5:  return ItemAtt == 4;  // SKILLATT_SPEAR
		case 6:  return ItemAtt == 5;  // SKILLATT_STICK
		case 7:  return ItemAtt == 6;  // SKILLATT_GAUNT
		case 8:  return ItemAtt == 7;  // SKILLATT_BOW
		case 9:  return ItemAtt == 8;  // SKILLATT_THROW
		case 10: return ItemAtt == 9;  // SKILLATT_GUN
		case 11: return ItemAtt == 10; // SKILLATT_RAILGUN
		case 12: return ItemAtt == 11; // SKILLATT_PORTALGUN
		case 13: return ItemAtt == 9 || ItemAtt == 10 || ItemAtt == 11; // SKILLATT_SHOTGUN
		case 14: return ItemAtt == 10 || ItemAtt == 11; // SKILLATT_RAILPORTALGUN
		case 15: return ItemAtt == 12; // SKILLATT_SCYTHE
		case 16: return ItemAtt == 13; // SKILLATT_DUALSPEAR
		case 17: return ItemAtt == 14; // SKILLATT_SHURIKEN
		case 18: return ItemAtt == 15; // SKILLATT_EXTREME_FIST -> ITEMATT_EXTREME_GLOVE
		default: return false;
		}
	};

	auto GetSlotWeaponAtt = [this](int32 SlotIdx) -> int32
	{
		if (!EquippedPutOnItems.IsValidIndex(SlotIdx)) return 0;
		const FRanPutOnItemInfo& Item = EquippedPutOnItems[SlotIdx];
		if (!Item.IsValid()) return 0;
		FRanItemStatMeta ItemMeta;
		return GetItemStatMeta(Item.MainID, Item.SubID, ItemMeta) ? ItemMeta.AttackType : 0;
	};

	auto CheckArmWeaponsAndAmmo = [this, &Meta, EffectiveLevel, &CheckSkillWeaponMatch, &GetSlotWeaponAtt](bool bSubArm, ERanSkillCheckResult& OutFail) -> bool
	{
		const int32 RSlot = bSubArm ? 11 : 5;
		const int32 LSlot = bSubArm ? 12 : 6;
		const int32 RAtt = GetSlotWeaponAtt(RSlot);
		const int32 LAtt = GetSlotWeaponAtt(LSlot);
		if (!CheckSkillWeaponMatch(Meta.NeedWeaponR, RAtt, Meta.bHiddenWeapon) ||
			!CheckSkillWeaponMatch(Meta.NeedWeaponL, LAtt, Meta.bHiddenWeapon))
		{
			OutFail = ERanSkillCheckResult::WrongWeapon;
			return false;
		}

		const int32 ReqArrow = Meta.ReqArrow.IsValidIndex(EffectiveLevel) ? Meta.ReqArrow[EffectiveLevel] : (Meta.ReqArrow.Num() > 0 ? Meta.ReqArrow.Last() : 0);
		const int32 ReqBullet = Meta.ReqBullet.IsValidIndex(EffectiveLevel) ? Meta.ReqBullet[EffectiveLevel] : (Meta.ReqBullet.Num() > 0 ? Meta.ReqBullet.Last() : 0);
		const int32 ReqCharm = Meta.ReqCharm.IsValidIndex(EffectiveLevel) ? Meta.ReqCharm[EffectiveLevel] : (Meta.ReqCharm.Num() > 0 ? Meta.ReqCharm.Last() : 0);
		if (ReqArrow > 0 || ReqBullet > 0 || ReqCharm > 0)
		{
			if (!EquippedPutOnItems.IsValidIndex(LSlot) || !EquippedPutOnItems[LSlot].IsValid())
			{
				OutFail = ERanSkillCheckResult::NotEnoughAmmo;
				return false;
			}
			const FRanPutOnItemInfo& LItem = EquippedPutOnItems[LSlot];
			FRanItemStatMeta LMeta;
			if (!IsAmmoItem(LItem.MainID, LItem.SubID) || !GetItemStatMeta(LItem.MainID, LItem.SubID, LMeta) || LItem.TurnNum <= 0)
			{
				OutFail = ERanSkillCheckResult::NotEnoughAmmo;
				return false;
			}
			// GLCharLogicClient.cpp:3551-3581: requires equipped matching ammo type with TurnNum > 0
			if (ReqArrow > 0 && LMeta.ItemType != 1)
			{
				OutFail = ERanSkillCheckResult::NotEnoughAmmo;
				return false;
			}
			if (ReqBullet > 0 && LMeta.ItemType != 57)
			{
				OutFail = ERanSkillCheckResult::NotEnoughAmmo;
				return false;
			}
			if (ReqCharm > 0 && LMeta.ItemType != 7)
			{
				OutFail = ERanSkillCheckResult::NotEnoughAmmo;
				return false;
			}
		}
		return true;
	};

	const bool bIsExtreme = (LocalCharProfile.ClassFlags & 0x0030) != 0; // GLCC_EXTREME_M | GLCC_EXTREME_W
	ERanSkillCheckResult ArmFail = ERanSkillCheckResult::OK;
	if (!CheckArmWeaponsAndAmmo(bUseArmSub, ArmFail))
	{
		if (bIsExtreme)
		{
			ERanSkillCheckResult AltFail = ERanSkillCheckResult::OK;
			if (CheckArmWeaponsAndAmmo(!bUseArmSub, AltFail))
			{
				return ERanSkillCheckResult::NeedSwapWeapon;
			}
		}
		return ArmFail;
	}

	// Resource check at EffectiveLevel (MP / SP / HP) using latest server UPDATE_STATE vitals
	if (bHasCachedVitals)
	{
		const int32 CurHP = CachedVitals.HP;
		const int32 CurMP = CachedVitals.MP;
		const int32 CurSP = CachedVitals.SP;
		const int32 NeedMP = GetSkillUseMp(SkillMainID, SkillSubID, EffectiveLevel);
		const int32 NeedSP = GetSkillUseSp(SkillMainID, SkillSubID, EffectiveLevel);
		const int32 NeedHP = GetSkillUseHp(SkillMainID, SkillSubID, EffectiveLevel);
		if (NeedMP > 0 && CurMP < NeedMP)
		{
			return ERanSkillCheckResult::NotEnoughMP;
		}
		if (NeedSP > 0 && CurSP < NeedSP)
		{
			return ERanSkillCheckResult::NotEnoughSP;
		}
		if (NeedHP > 0 && CurHP <= NeedHP)
		{
			return ERanSkillCheckResult::NotEnoughHP;
		}
	}

	// Target & Range check (EMIMPACT_TAR: 0=TAR_SELF, 1=TAR_SPEC, 2=TAR_SELF_TOSPEC, 3=TAR_ZONE, 4=TAR_SPECIFIC)
	if (Meta.TargetType != 0)
	{
		if (Meta.TargetType != 3 && Meta.TargetType != 4 && (TargetCrowType < 0 || TargetID < 0))
		{
			return ERanSkillCheckResult::NoTarget;
		}
		if (Meta.TargetRange > 0 && TargetDistanceRan > static_cast<float>(Meta.TargetRange))
		{
			return ERanSkillCheckResult::OutOfRange;
		}
	}

	return ERanSkillCheckResult::OK;
}

FRanCharDerivedStats URanNetBridgeSubsystem::ComputeDerivedCharStats(
	const FRanCharProfile& Profile,
	const TArray<FRanPutOnItemInfo>& PutOnItems,
	bool bArmSub,
	const TArray<FRanSkillInfo>& LearnedSkills,
	const TArray<FRanActiveSkillFactSlot>& ActiveBuffs) const
{
	FRanCharDerivedStats Out;

	// Map EMCHARCLASS bitmask -> EMCHARINDEX (0..15) per GLCharDefine.cpp::CharClassToIndex
	int32 ClassIdx = 0;
	switch (Profile.ClassFlags)
	{
	case 0x0001: ClassIdx = 0; break;  // BRAWLER_M
	case 0x0002: ClassIdx = 1; break;  // SWORDSMAN_M
	case 0x0004: ClassIdx = 2; break;  // ARCHER_W
	case 0x0008: ClassIdx = 3; break;  // SHAMAN_W
	case 0x0010: ClassIdx = 4; break;  // EXTREME_M
	case 0x0020: ClassIdx = 5; break;  // EXTREME_W
	case 0x0040: ClassIdx = 6; break;  // BRAWLER_W
	case 0x0080: ClassIdx = 7; break;  // SWORDSMAN_W
	case 0x0100: ClassIdx = 8; break;  // ARCHER_M
	case 0x0200: ClassIdx = 9; break;  // SHAMAN_M
	case 0x0400: ClassIdx = 10; break; // GUNNER_M
	case 0x0800: ClassIdx = 11; break; // GUNNER_W
	case 0x1000: ClassIdx = 12; break; // ASSASSIN_M
	case 0x2000: ClassIdx = 13; break; // ASSASSIN_W
	case 0x4000: ClassIdx = 14; break; // TRICKER_M
	case 0x8000: ClassIdx = 15; break; // TRICKER_W
	default: ClassIdx = 0; break;
	}

	const FRanClassConstDef* ClassDef = nullptr;
	for (const FRanClassConstDef& D : ClassConstDefs)
	{
		if (D.ClassIdx == ClassIdx)
		{
			ClassDef = &D;
			break;
		}
	}
	const FRanClassConstExt* ClassExt = ClassConstExtMap.Find(ClassIdx);

	auto ParseSixStats = [](const FString& Csv, float OutArr[6])
	{
		for (int32 i = 0; i < 6; ++i) OutArr[i] = 0.0f;
		if (Csv.IsEmpty()) return;
		TArray<FString> Parts;
		Csv.ParseIntoArray(Parts, TEXT(","), false);
		for (int32 i = 0; i < FMath::Min(6, Parts.Num()); ++i)
		{
			OutArr[i] = FCString::Atof(*Parts[i].TrimStartAndEnd());
		}
	};

	float BeginStats[6] = { 0 };
	float LvlUpStats[6] = { 0 };
	if (ClassDef)
	{
		ParseSixStats(ClassDef->BeginStats, BeginStats);
		ParseSixStats(ClassDef->LvlUpStats, LvlUpStats);
	}

	const int32 ZeroBasedLevel = FMath::Max(0, Profile.Level - 1);
	int32 ItemPow = 0, ItemStr = 0, ItemSpi = 0, ItemDex = 0, ItemInt = 0, ItemSta = 0;
	int32 ItemDmgLow = 0, ItemDmgHigh = 0, ItemDef = 0, ItemHit = 0, ItemAvoid = 0;
	int32 ItemPA = 0, ItemSA = 0, ItemMA = 0;
	int32 ItemHP = 0, ItemMP = 0, ItemSP = 0;
	float ItemHPRate = 0.0f, ItemMPRate = 0.0f, ItemSPRate = 0.0f;
	float ItemAtkSpdPct = 0.0f;
	bool bIsLongRangeWeapon = false;

	// GLCONST_CHAR grind constants (D:\Juver2010\Source\Lib_Client\G-Logic\GLogicData.cpp:246-263)
	auto ComputeGrindDamageBonus = [](int32 EffectiveGrade, int32 BaseHighDmg) -> int32
	{
		constexpr int32 GradeMax = 9;
		constexpr int32 GradeNormal = 4;
		constexpr int32 DamageGradeVal = 3;
		constexpr float DamageGradePct = 10.0f;
		const int32 Grade = FMath::Clamp(EffectiveGrade, 0, GradeMax);
		if (Grade <= 0) return 0;
		const int32 FixedVal = DamageGradeVal * Grade;
		if (Grade > GradeNormal)
		{
			const int32 Over = Grade - GradeNormal;
			const int32 RateVal = static_cast<int32>(BaseHighDmg * DamageGradePct * Over * 0.01f) + (DamageGradeVal * GradeNormal);
			return FMath::Max(RateVal, FixedVal);
		}
		return FixedVal;
	};
	auto ComputeGrindDefenseBonus = [](int32 EffectiveGrade, int32 BaseDef) -> int32
	{
		constexpr int32 GradeMax = 9;
		constexpr int32 GradeNormal = 4;
		constexpr int32 DefenseGradeVal = 2;
		constexpr float DefenseGradePct = 5.0f;
		const int32 Grade = FMath::Clamp(EffectiveGrade, 0, GradeMax);
		if (Grade <= 0) return 0;
		const int32 FixedVal = DefenseGradeVal * Grade;
		if (Grade > GradeNormal)
		{
			const int32 Over = Grade - GradeNormal;
			const int32 RateVal = static_cast<int32>(BaseDef * DefenseGradePct * Over * 0.01f) + (DefenseGradeVal * GradeNormal);
			return FMath::Max(RateVal, FixedVal);
		}
		return FixedVal;
	};

	TMap<int32, int32> SetPieceCounts;
	const int32 SlotLimit = FMath::Min(PutOnItems.Num(), 20);
	for (int32 Slot = 0; Slot < SlotLimit; ++Slot)
	{
		// GLCHARLOGIC_CLIENT::SUM_ITEM active weapon arm selection
		if (!bArmSub && (Slot == 11 || Slot == 12)) continue;
		if (bArmSub && (Slot == 5 || Slot == 6)) continue;

		const FRanPutOnItemInfo& Item = PutOnItems[Slot];
		if (!Item.IsValid()) continue;

		FRanItemStatMeta ItemMeta;
		if (!GetItemStatMeta(Item.MainID, Item.SubID, ItemMeta)) continue;

		if (Slot == (bArmSub ? 11 : 5))
		{
			// Long range: BOW(7), THROW(8), GUN(9), RAILGUN(10), PORTALGUN(11)
			bIsLongRangeWeapon = (ItemMeta.AttackType >= 7 && ItemMeta.AttackType <= 11);
		}

		if (Item.SetItemID > 0)
		{
			SetPieceCounts.FindOrAdd(Item.SetItemID) += 1;
		}

		float OptDamagePct = 0.0f;
		float OptDefensePct = 0.0f;
		int32 OptGrindDmg = 0;
		int32 OptGrindDef = 0;
		int32 PlusDmg = 0;
		int32 PlusDef = 0;

		const int32 OptCount = FMath::Min(Item.OptType.Num(), Item.OptValue.Num());
		for (int32 k = 0; k < OptCount; ++k)
		{
			const int32 OType = Item.OptType[k];
			const int32 OVal = Item.OptValue[k];
			if (OType == 0 || OVal == 0) continue;
			switch (OType)
			{
			case 1:  OptDamagePct += OVal * 0.01f; break;  // EMR_OPT_DAMAGE
			case 2:  OptDefensePct += OVal * 0.01f; break; // EMR_OPT_DEFENSE
			case 3:  ItemHit += static_cast<int32>(OVal * 0.01f); break;   // EMR_OPT_HITRATE
			case 4:  ItemAvoid += static_cast<int32>(OVal * 0.01f); break; // EMR_OPT_AVOIDRATE
			case 5:  ItemHP += OVal; break;                // EMR_OPT_HP
			case 6:  ItemMP += OVal; break;                // EMR_OPT_MP
			case 7:  ItemSP += OVal; break;                // EMR_OPT_SP
			case 8:  ItemHPRate += OVal * 0.0001f; break;  // EMR_OPT_HP_INC
			case 9:  ItemMPRate += OVal * 0.0001f; break;  // EMR_OPT_MP_INC
			case 10: ItemSPRate += OVal * 0.0001f; break;  // EMR_OPT_SP_INC
			case 11: // EMR_OPT_HMS_INC
				ItemHPRate += OVal * 0.0001f;
				ItemMPRate += OVal * 0.0001f;
				ItemSPRate += OVal * 0.0001f;
				break;
			case 12: OptGrindDmg += OVal; break;           // EMR_OPT_GRIND_DAMAGE
			case 13: OptGrindDef += OVal; break;           // EMR_OPT_GRIND_DEFENSE
			case 18: PlusDmg += OVal; break;               // EMR_OPT_DAMAGE_PLUS
			case 19: PlusDef += OVal; break;               // EMR_OPT_DEFENSE_PLUS
			case 20: ItemHit += OVal; break;               // EMR_OPT_HITRATE_PLUS
			case 21: ItemAvoid += OVal; break;             // EMR_OPT_AVOIDRATE_PLUS
			case 22: ItemPow += OVal; break;               // EMR_OPT_POW_PLUS
			case 23: ItemStr += OVal; break;               // EMR_OPT_STR_PLUS
			case 24: ItemSpi += OVal; break;               // EMR_OPT_SPI_PLUS
			case 25: ItemDex += OVal; break;               // EMR_OPT_DEX_PLUS
			case 26: ItemSta += OVal; break;               // EMR_OPT_STA_PLUS
			case 27: ItemPA += OVal; break;                // EMR_OPT_PA_PLUS
			case 28: ItemSA += OVal; break;                // EMR_OPT_SA_PLUS
			case 29: ItemMA += OVal; break;                // EMR_OPT_MA_PLUS
			case 35: ItemAtkSpdPct += OVal * 0.01f * 0.01f; break; // EMR_OPT_EX_ATTACK_SPEED
			default: break;
			}
		}

		// SITEMCUSTOM::getdamage() -> GETDAMAGE()
		int32 DLow = ItemMeta.AttackLow;
		int32 DHigh = ItemMeta.AttackHigh;
		if (OptDamagePct != 0.0f)
		{
			DLow = static_cast<int32>(DLow * (100.0f + OptDamagePct) * 0.01f);
			DHigh = static_cast<int32>(DHigh * (100.0f + OptDamagePct) * 0.01f);
		}
		DLow += PlusDmg;
		DHigh += PlusDmg;
		const int32 EffDmgGrade = Item.cDAMAGE + OptGrindDmg;
		const int32 GrindDmgBonus = ComputeGrindDamageBonus(EffDmgGrade, FMath::Max(0, DHigh));
		ItemDmgLow += FMath::Max(0, DLow + GrindDmgBonus);
		ItemDmgHigh += FMath::Max(0, DHigh + GrindDmgBonus);

		// SITEMCUSTOM::GETHITRATE() / GETAVOIDRATE() + SSUIT::sADDON[0..3] (GLCharLogicClient.cpp:438-495, 582-583)
		ItemHit += ItemMeta.HitRate;
		ItemAvoid += ItemMeta.AvoidRate;
		if (!ItemMeta.Addons.IsEmpty())
		{
			TArray<FString> AddonPairs;
			ItemMeta.Addons.ParseIntoArray(AddonPairs, TEXT(","), true);
			for (const FString& PairStr : AddonPairs)
			{
				FString TypeS, ValS;
				if (PairStr.Split(TEXT(":"), &TypeS, &ValS))
				{
					const int32 AType = FCString::Atoi(*TypeS);
					const int32 AVal = FCString::Atoi(*ValS);
					switch (AType)
					{
					case 1:  ItemHit += AVal; break;                            // EMADD_HITRATE
					case 2:  ItemAvoid += AVal; break;                          // EMADD_AVOIDRATE
					case 3:  ItemDmgLow += AVal; ItemDmgHigh += AVal; break;    // EMADD_DAMAGE
					case 4:  ItemDef += AVal; break;                            // EMADD_DEFENSE
					case 5:  ItemHP += AVal; break;                             // EMADD_HP
					case 6:  ItemMP += AVal; break;                             // EMADD_MP
					case 7:  ItemSP += AVal; break;                             // EMADD_SP
					case 8:  ItemPow += AVal; break;                            // EMADD_STATS_POW
					case 9:  ItemStr += AVal; break;                            // EMADD_STATS_STR
					case 10: ItemSpi += AVal; break;                            // EMADD_STATS_SPI
					case 11: ItemDex += AVal; break;                            // EMADD_STATS_DEX
					case 12: ItemInt += AVal; break;                            // EMADD_STATS_INT
					case 13: ItemSta += AVal; break;                            // EMADD_STATS_STA
					case 14: ItemPA += AVal; break;                             // EMADD_PA
					case 15: ItemSA += AVal; break;                             // EMADD_SA
					case 16: ItemMA += AVal; break;                             // EMADD_MA
					default: break;
					}
				}
			}
		}

		// SITEMCUSTOM::getdefense() -> GETDEFENSE()
		int32 DefVal = ItemMeta.Defense;
		if (OptDefensePct != 0.0f)
		{
			DefVal = static_cast<int32>(DefVal * (100.0f + OptDefensePct) * 0.01f);
		}
		DefVal += PlusDef;
		const int32 EffDefGrade = Item.cDEFENSE + OptGrindDef;
		const int32 GrindDefBonus = ComputeGrindDefenseBonus(EffDefGrade, FMath::Max(0, DefVal));
		ItemDef += (DefVal + GrindDefBonus);
	}

	// Apply active SetOption stages matching equipped piece counts
	for (const auto& SetPair : SetPieceCounts)
	{
		FRanSetOptionEntry SetEntry;
		if (GetSetOption(SetPair.Key, SetEntry))
		{
			for (const FRanSetOptionStage& Stage : SetEntry.Stages)
			{
				if (SetPair.Value >= Stage.PieceCount)
				{
					const int32 Val = FMath::RoundToInt(Stage.DisplayValue);
					switch (Stage.VarType)
					{
					case 1:  ItemHit += Val; break;
					case 2:  ItemAvoid += Val; break;
					case 3:  ItemDmgLow += Val; ItemDmgHigh += Val; break;
					case 4:  ItemDef += Val; break;
					case 5:  ItemHP += Val; break;
					case 6:  ItemMP += Val; break;
					case 7:  ItemSP += Val; break;
					case 8:  ItemPow += Val; break;
					case 9:  ItemStr += Val; break;
					case 10: ItemSpi += Val; break;
					case 11: ItemDex += Val; break;
					case 12: ItemInt += Val; break;
					case 13: ItemSta += Val; break;
					case 14: ItemPA += Val; break;
					case 15: ItemSA += Val; break;
					case 16: ItemMA += Val; break;
					default: break;
					}
				}
			}
		}
	}

	// Passive skills & Active buffs are referenced cleanly (future TSV addon extension hook)
	(void)LearnedSkills;
	(void)ActiveBuffs;

	Out.SumPow = FMath::Max(0, static_cast<int32>(BeginStats[0]) + static_cast<int32>(LvlUpStats[0] * ZeroBasedLevel) + Profile.Pow + ItemPow);
	Out.SumStr = FMath::Max(0, static_cast<int32>(BeginStats[1]) + static_cast<int32>(LvlUpStats[1] * ZeroBasedLevel) + Profile.Str + ItemStr);
	Out.SumSpi = FMath::Max(0, static_cast<int32>(BeginStats[2]) + static_cast<int32>(LvlUpStats[2] * ZeroBasedLevel) + Profile.Spi + ItemSpi);
	Out.SumDex = FMath::Max(0, static_cast<int32>(BeginStats[3]) + static_cast<int32>(LvlUpStats[3] * ZeroBasedLevel) + Profile.Dex + ItemDex);
	const int32 SumInt = FMath::Max(0, static_cast<int32>(BeginStats[4]) + static_cast<int32>(LvlUpStats[4] * ZeroBasedLevel) + Profile.IntStat + ItemInt);
	Out.SumSta = FMath::Max(0, static_cast<int32>(BeginStats[5]) + static_cast<int32>(LvlUpStats[5] * ZeroBasedLevel) + Profile.Sta + ItemSta);

	const float ConvAP = ClassDef ? ClassDef->CONV_AP : 0.4f;
	const float ConvDP = ClassDef ? ClassDef->CONV_DP : 0.6f;
	const float ConvPA = ClassDef ? ClassDef->CONV_PA : 0.8f;
	const float ConvSA = ClassDef ? ClassDef->CONV_SA : 0.2f;
	// GLCharLogicClient.cpp:301-328: base AP/DP/PA/SA come strictly from ClassConst (Profile.PA/SA/MA already hold computed SCHARDATA totals)
	const int32 BaseAP = ClassExt ? static_cast<int32>((ClassExt->BeginAP + ClassExt->LvlUpAP * ZeroBasedLevel) * ConvAP) : 0;
	const int32 BaseDP = ClassExt ? static_cast<int32>((ClassExt->BeginDP + ClassExt->LvlUpDP * ZeroBasedLevel) * ConvDP) : 0;
	const int32 BasePA = ClassExt ? static_cast<int32>((ClassExt->BeginPA + ClassExt->LvlUpPA * ZeroBasedLevel) * ConvPA) : 0;
	const int32 BaseSA = ClassExt ? static_cast<int32>((ClassExt->BeginSA + ClassExt->LvlUpSA * ZeroBasedLevel) * ConvSA) : 0;

	Out.PA = FMath::Max(0, BasePA + (ClassDef ? static_cast<int32>(Out.SumPow * ClassDef->PA_POW + Out.SumDex * ClassDef->PA_DEX) : 0) + ItemPA);
	Out.SA = FMath::Max(0, BaseSA + (ClassDef ? static_cast<int32>(Out.SumPow * ClassDef->SA_POW + Out.SumDex * ClassDef->SA_DEX) : 0) + ItemSA);
	Out.MA = FMath::Max(0, (ClassDef ? static_cast<int32>(Out.SumDex * ClassDef->MA_DEX + Out.SumSpi * ClassDef->MA_SPI + SumInt * ClassDef->MA_INT) : 0) + ItemMA);

	Out.HitRate = FMath::Max(0, (ClassDef ? static_cast<int32>(Out.SumDex * ClassDef->HIT_DEX) : 0) + ItemHit);
	Out.AvoidRate = FMath::Max(0, (ClassDef ? static_cast<int32>(Out.SumDex * ClassDef->AVOID_DEX) : 0) + ItemAvoid);
	Out.Defense = FMath::Max(0, BaseDP + (ClassDef ? static_cast<int32>(Out.SumDex * ClassDef->DEFENSE_DEX) : 0) + ItemDef);

	const int32 PrimaryAtkStat = bIsLongRangeWeapon ? Out.SA : Out.PA;
	Out.DamageLow = FMath::Max(1, BaseAP + ItemDmgLow + PrimaryAtkStat);
	Out.DamageHigh = FMath::Max(Out.DamageLow, BaseAP + ItemDmgHigh + PrimaryAtkStat);
	Out.AttackSpeed = FMath::Max(0.1f, 1.0f + ItemAtkSpdPct);

	const int32 RawHP = static_cast<int32>((ClassDef ? (Out.SumStr * ClassDef->HP_STR) : (Out.SumStr * 2.0f)) + ItemHP);
	const int32 RawMP = static_cast<int32>((ClassDef ? (Out.SumSpi * ClassDef->MP_SPI) : (Out.SumSpi * 0.8f)) + ItemMP);
	const int32 RawSP = static_cast<int32>((ClassDef ? (Out.SumSta * ClassDef->SP_STA) : (Out.SumSta * 1.1f)) + ItemSP);
	Out.MaxHP = FMath::Max(1, static_cast<int32>(RawHP * (1.0f + ItemHPRate)));
	Out.MaxMP = FMath::Max(1, static_cast<int32>(RawMP * (1.0f + ItemMPRate)));
	Out.MaxSP = FMath::Max(1, static_cast<int32>(RawSP * (1.0f + ItemSPRate)));

	return Out;
}

FRanCharDerivedStats URanNetBridgeSubsystem::GetLocalDerivedCharStats() const
{
	return ComputeDerivedCharStats(LocalCharProfile, EquippedPutOnItems, bUseArmSub, GetCachedLearnedSkills(), LocalActiveBuffSlots);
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
	ClearCachedHoldItem(false);
	LastTradeRegistItem = FRanInvenItemInfo();
	LastTradeRegistItem.PosX = -1;
	LastTradeRegistItem.PosY = -1;
	LastTradeRegistItem.MainID = -1;
	LastTradeRegistItem.SubID = -1;
	LastTradeRegistItem.TurnNum = 0;
	bLastTradeRegistMine = false;
	bStorageChannelUnlocked[0] = true;
	bStorageChannelUnlocked[1] = true;
	bStorageChannelUnlocked[2] = true;
	bStorageChannelUnlocked[3] = false;
	bStorageChannelUnlocked[4] = false;
	bUseArmSub = false;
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

	HoldActionMode = ERanHoldActionMode::None;
	HoldPendingStep = 0;
	PendingHoldOrigPosX = -1;
	PendingHoldOrigPosY = -1;
	PendingSellNpcMainID = -1;
	PendingSellNpcSubID = -1;
	PendingSellNpcGlobID = 0;
	PendingGrindTargetPosX = -1;
	PendingGrindTargetPosY = -1;
	PendingStorageChannel = 0;
	PendingStoragePosX = -1;
	PendingStoragePosY = -1;
	PendingStorageNpcGlobID = 0;
	HoldArmTimeSec = 0.0;

	bStorageCardOpen = false;
	CachedStorageMoney = 0;
	CachedStorageByChannel.Reset();
	bClubStorageValid = false;
	CachedClubStorageMoney = 0;
	CachedClubStorageByChannel.Reset();
	CachedLearnedSkillsMap.Reset();
	CachedVitals = FRanPlayerVitals();
	bHasCachedVitals = false;
	SkillCooldownExpireMap.Reset();
	ActivePartyID = -1;
	PartyMasterID = 0;
	CachedPartyMembers.Reset();
	ActiveClubInfo = FRanClubInfo();
	CachedClubMembers.Reset();
	CachedClubAlliances.Reset();
	ClubMyNickName.Empty();
	bLocalVehicleActive = false;
	LocalVehicleType = -1;
	LocalVehicleGUID = -1;
	LocalVehicleMainID = -1;
	LocalVehicleSubID = -1;
	bPetActive = false;
	ActivePetGUID = -1;
	ActivePetID = -1;
	ActivePetType = -1;
	ActivePetMainID = -1;
	ActivePetSubID = -1;
	TyrannyState = FRanTyrannyStateInfo();
	TyrannyTowerSchools.Init(3, 3);
	TyrannyTowerClubs.Init(0, 3);
	TyrannyPlayerRankings.Reset();
	TyrannyClubRankings.Reset();
	ClubWarPlayerRankings.Reset();
	ClubWarClubRankings.Reset();

	PendingConfrontEmType = 1;
	PendingConfrontRequesterGaeaID = 0;
	InitDefaultConfrontOption16(PendingConfrontOption);
	ConfrontState = 0;
	ConfrontPartnerGaeaID = 0;

	EquippedPutOnItems.SetNum(20);
	for (int32 i = 0; i < 20; ++i)
	{
		EquippedPutOnItems[i].SlotIndex = i;
		EquippedPutOnItems[i].Reset();
	}
	CachedCrows.Reset();
	LastCharJoinNumQuestProc = 0;
	LastCharJoinNumQuestEnd = 0;
	LastCharJoinNumChargeItem = 0;
	ActiveQuests.Reset();
	CompletedQuests.Reset();
	FriendList.Reset();
	ChargedItems.Reset();
	NextChargedRowID = 1;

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
	if (HoldActionMode == ERanHoldActionMode::QuickbarBind)
	{
		HoldActionMode = ERanHoldActionMode::None;
		HoldPendingStep = 0;
		PendingHoldOrigPosX = -1;
		PendingHoldOrigPosY = -1;
	}
}

void URanNetBridgeSubsystem::CheckHoldActionTimeout()
{
	if (HoldActionMode != ERanHoldActionMode::NpcSell &&
		HoldActionMode != ERanHoldActionMode::InvenGrind &&
		HoldActionMode != ERanHoldActionMode::StorageDeposit &&
		HoldActionMode != ERanHoldActionMode::StorageWithdraw)
	{
		return;
	}
	const double Elapsed = FPlatformTime::Seconds() - HoldArmTimeSec;
	if (Elapsed < 2.0)
	{
		return;
	}

	const ERanHoldActionMode TimedOutMode = HoldActionMode;
	const int32 OrigX = PendingHoldOrigPosX;
	const int32 OrigY = PendingHoldOrigPosY;
	const int32 StorCh = PendingStorageChannel;
	const int32 StorX = PendingStoragePosX;
	const int32 StorY = PendingStoragePosY;
	const int32 StorNpc = PendingStorageNpcGlobID;

	HoldActionMode = ERanHoldActionMode::None;
	HoldPendingStep = 0;
	PendingHoldOrigPosX = -1;
	PendingHoldOrigPosY = -1;
	PendingSellNpcMainID = -1;
	PendingSellNpcSubID = -1;
	PendingSellNpcGlobID = 0;
	PendingGrindTargetPosX = -1;
	PendingGrindTargetPosY = -1;
	PendingStorageChannel = 0;
	PendingStoragePosX = -1;
	PendingStoragePosY = -1;
	PendingStorageNpcGlobID = 0;

	if (bHasHoldItem)
	{
		const FIntPoint NeedSize = GetItemGridFootprint(HoldMainID, HoldSubID);
		if (TimedOutMode == ERanHoldActionMode::StorageWithdraw)
		{
			int32 FreeX = -1, FreeY = -1;
			if (FindFirstFreeInventorySlot(FreeX, FreeY, NeedSize.X, NeedSize.Y))
			{
				RecoverHoldItemToInven(FreeX, FreeY);
			}
			else if (StorX >= 0 && StorY >= 0 && IsFieldConnected())
			{
				// Re-deposit into original storage slot if inventory is full
				uint8 Body[12] = {};
				const uint32 ChU = static_cast<uint32>(FMath::Max(0, StorCh));
				const uint32 NpcU = static_cast<uint32>(FMath::Max(0, StorNpc));
				const uint16 PX = static_cast<uint16>(StorX);
				const uint16 PY = static_cast<uint16>(StorY);
				FMemory::Memcpy(Body + 0, &ChU, 4);
				FMemory::Memcpy(Body + 4, &NpcU, 4);
				FMemory::Memcpy(Body + 8, &PX, 2);
				FMemory::Memcpy(Body + 10, &PY, 2);
				SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_HOLD_TO_STORAGE, Body, sizeof(Body));
			}
		}
		else
		{
			RecoverHoldItemToInven(OrigX, OrigY);
		}
	}

	FString Msg;
	if (TimedOutMode == ERanHoldActionMode::NpcSell)
	{
		Msg = TEXT("[Shop] ขายไอเท็มไม่สำเร็จ หรือห่างจาก NPC เกินไป — คืนไอเท็มกลับเข้ากระเป๋าแล้ว");
	}
	else if (TimedOutMode == ERanHoldActionMode::InvenGrind)
	{
		Msg = TEXT("[Upgrade] การตีบวกไม่สำเร็จหรือไม่ตรงเงื่อนไข — คืนหินตีบวกกลับเข้ากระเป๋าแล้ว");
	}
	else if (TimedOutMode == ERanHoldActionMode::StorageDeposit)
	{
		Msg = TEXT("[Storage] ฝากไอเท็มไม่สำเร็จหรือไม่พบคลังใกล้เคียง — คืนไอเท็มกลับเข้ากระเป๋าแล้ว");
	}
	else
	{
		Msg = TEXT("[Storage] ถอนไอเท็มไม่สำเร็จ — ยกเลิกธุรกรรมคลังแล้ว");
	}

	UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] HoldAction timeout mode=%d recovered Hold=(%d,%d)"),
		static_cast<int32>(TimedOutMode), HoldMainID, HoldSubID);
	SetStatus(Msg);
	OnQuickbarNotice.Broadcast(Msg);
	if (TimedOutMode == ERanHoldActionMode::NpcSell)
	{
		OnNpcSellResult.Broadcast(false, Msg);
	}
	else if (TimedOutMode == ERanHoldActionMode::InvenGrind)
	{
		OnGrindingResult.Broadcast(false, false, false, 0, 0);
	}
}

FIntPoint URanNetBridgeSubsystem::GetItemGridFootprintByType(int32 ItemType, int32 SuitType)
{
	// Verified against D:\Juver2010\Client_Slim_20261205\data\glogic\GLogic.rcc\item.isf:
	// all 17,419 / 17,419 items use 1x1 grid footprints (wInvenSizeX=1, wInvenSizeY=1).
	(void)ItemType;
	(void)SuitType;
	return FIntPoint(1, 1);
}

FIntPoint URanNetBridgeSubsystem::GetItemGridFootprint(int32 MainID, int32 SubID) const
{
	if (MainID < 0 || SubID < 0) return FIntPoint(1, 1);
	const uint32 Key = MakeNativeKey(MainID, SubID);
	if (const FRanItemStatMeta* Stat = ItemStatsMap.Find(Key))
	{
		return GetItemGridFootprintByType(Stat->ItemType, Stat->SuitType);
	}
	return FIntPoint(1, 1);
}

bool URanNetBridgeSubsystem::FindFirstFreeInventorySlot(int32& OutPosX, int32& OutPosY, int32 NeedW, int32 NeedH) const
{
	const int32 W = FMath::Clamp(NeedW, 1, 6);
	const int32 H = FMath::Clamp(NeedH, 1, 10);
	bool Occupied[6][10] = {};
	for (const auto& Pair : CachedInventory)
	{
		const FRanInvenItemInfo& Entry = Pair.Value;
		if (Entry.PosX < 0 || Entry.PosX >= 6 || Entry.PosY < 0 || Entry.PosY >= 10) continue;
		const FIntPoint Sz = GetItemGridFootprint(Entry.MainID, Entry.SubID);
		const int32 MaxX = FMath::Min(6, Entry.PosX + FMath::Max(1, Sz.X));
		const int32 MaxY = FMath::Min(10, Entry.PosY + FMath::Max(1, Sz.Y));
		for (int32 gx = Entry.PosX; gx < MaxX; ++gx)
		{
			for (int32 gy = Entry.PosY; gy < MaxY; ++gy)
			{
				Occupied[gx][gy] = true;
			}
		}
	}
	for (int32 r = 0; r <= 10 - H; ++r)
	{
		for (int32 c = 0; c <= 6 - W; ++c)
		{
			bool bFree = true;
			for (int32 dy = 0; dy < H && bFree; ++dy)
			{
				for (int32 dx = 0; dx < W; ++dx)
				{
					if (Occupied[c + dx][r + dy])
					{
						bFree = false;
						break;
					}
				}
			}
			if (bFree)
			{
				OutPosX = c;
				OutPosY = r;
				return true;
			}
		}
	}
	return false;
}

bool URanNetBridgeSubsystem::FindFirstFreeStorageSlot(int32 Channel, int32& OutPosX, int32& OutPosY, int32 NeedW, int32 NeedH) const
{
	const int32 W = FMath::Clamp(NeedW, 1, 6);
	const int32 H = FMath::Clamp(NeedH, 1, 8);
	bool Occupied[6][8] = {};
	if (const TArray<FRanStorageItemInfo>* List = CachedStorageByChannel.Find(Channel))
	{
		for (const FRanStorageItemInfo& Entry : *List)
		{
			if (Entry.PosX < 0 || Entry.PosX >= 6 || Entry.PosY < 0 || Entry.PosY >= 8) continue;
			const FIntPoint Sz = GetItemGridFootprint(Entry.MainID, Entry.SubID);
			const int32 MaxX = FMath::Min(6, Entry.PosX + FMath::Max(1, Sz.X));
			const int32 MaxY = FMath::Min(8, Entry.PosY + FMath::Max(1, Sz.Y));
			for (int32 gx = Entry.PosX; gx < MaxX; ++gx)
			{
				for (int32 gy = Entry.PosY; gy < MaxY; ++gy)
				{
					Occupied[gx][gy] = true;
				}
			}
		}
	}
	for (int32 r = 0; r <= 8 - H; ++r)
	{
		for (int32 c = 0; c <= 6 - W; ++c)
		{
			bool bFree = true;
			for (int32 dy = 0; dy < H && bFree; ++dy)
			{
				for (int32 dx = 0; dx < W; ++dx)
				{
					if (Occupied[c + dx][r + dy])
					{
						bFree = false;
						break;
					}
				}
			}
			if (bFree)
			{
				OutPosX = c;
				OutPosY = r;
				return true;
			}
		}
	}
	return false;
}

void URanNetBridgeSubsystem::UpsertCachedStorageItem(const FRanStorageItemInfo& Item)
{
	if (Item.Channel < 0 || Item.PosX < 0 || Item.PosY < 0) return;
	TArray<FRanStorageItemInfo>& List = CachedStorageByChannel.FindOrAdd(Item.Channel);
	for (FRanStorageItemInfo& Existing : List)
	{
		if (Existing.PosX == Item.PosX && Existing.PosY == Item.PosY)
		{
			Existing = Item;
			return;
		}
	}
	List.Add(Item);
}

void URanNetBridgeSubsystem::RemoveCachedStorageItem(int32 Channel, int32 PosX, int32 PosY)
{
	if (TArray<FRanStorageItemInfo>* List = CachedStorageByChannel.Find(Channel))
	{
		List->RemoveAll([PosX, PosY](const FRanStorageItemInfo& Entry)
		{
			return Entry.PosX == PosX && Entry.PosY == PosY;
		});
	}
}

TArray<FRanStorageItemInfo> URanNetBridgeSubsystem::GetCachedStorageItems(int32 Channel) const
{
	TArray<FRanStorageItemInfo> Result;
	if (Channel >= 0)
	{
		if (const TArray<FRanStorageItemInfo>* List = CachedStorageByChannel.Find(Channel))
		{
			Result = *List;
		}
	}
	else
	{
		for (const auto& Pair : CachedStorageByChannel)
		{
			Result.Append(Pair.Value);
		}
	}
	return Result;
}

int32 URanNetBridgeSubsystem::ResolveNearbyLockerNpcGlobID(float MaxDist) const
{
	int32 BestInRangeGlobID = 0;
	float BestInRangeDistSq = MaxDist * MaxDist;
	int32 BestFallbackGlobID = 0;
	float BestFallbackDistSq = FLT_MAX;

	for (const auto& Pair : CachedCrows)
	{
		const FRanCrowInfo& Crow = Pair.Value;
		bool bIsLockerNpc = false;

		if (const FRanCrowSaleMeta* Meta = CrowSaleMetaMap.Find(MakeNativeKey(Crow.NativeMainID, Crow.NativeSubID)))
		{
			if (!Meta->TalkFile.IsEmpty())
			{
				if (const TMap<int32, FRanNpcDialoguePage>* Pages = NpcDialogueMap.Find(Meta->TalkFile.ToLower()))
				{
					for (const auto& PagePair : *Pages)
					{
						if ((PagePair.Value.BasicFlagsMask & 0x01) != 0)
						{
							bIsLockerNpc = true;
							break;
						}
						for (const FRanNpcTalkAnswer& Ans : PagePair.Value.Answers)
						{
							if (Ans.ActionType == 2 && Ans.ActionNo == 0)
							{
								bIsLockerNpc = true;
								break;
							}
						}
						if (bIsLockerNpc) break;
					}
				}
			}
		}

		if (!bIsLockerNpc)
		{
			if (const FString* Name = CrowNameMap.Find(MakeNativeKey(Crow.NativeMainID, Crow.NativeSubID)))
			{
				if (Name->Contains(TEXT("locker"), ESearchCase::IgnoreCase) ||
					Name->Contains(TEXT("storage"), ESearchCase::IgnoreCase) ||
					Name->Contains(TEXT("คลัง")) ||
					Name->Contains(TEXT("ล็อกเกอร์")))
				{
					bIsLockerNpc = true;
				}
			}
		}

		if (!bIsLockerNpc) continue;

		const float DX = static_cast<float>(Crow.RanPos.X - LastRanWorldPos.X);
		const float DZ = static_cast<float>(Crow.RanPos.Z - LastRanWorldPos.Z);
		const float DistSq = DX * DX + DZ * DZ;
		if (DistSq <= BestInRangeDistSq)
		{
			BestInRangeDistSq = DistSq;
			BestInRangeGlobID = Crow.GlobID;
		}
		if (DistSq < BestFallbackDistSq)
		{
			BestFallbackDistSq = DistSq;
			BestFallbackGlobID = Crow.GlobID;
		}
	}

	return (BestInRangeGlobID > 0) ? BestInRangeGlobID : BestFallbackGlobID;
}

bool URanNetBridgeSubsystem::RecoverHoldItemToInven(int32 PreferredPosX, int32 PreferredPosY)
{
	if (!IsFieldConnected() || !bHasHoldItem) return false;
	const FIntPoint NeedSize = GetItemGridFootprint(HoldMainID, HoldSubID);
	int32 TargetX = PreferredPosX;
	int32 TargetY = PreferredPosY;
	bool bPreferredFree = (TargetX >= 0 && TargetY >= 0 && (TargetX + NeedSize.X) <= 6 && (TargetY + NeedSize.Y) <= 10);
	if (bPreferredFree)
	{
		for (const auto& Pair : CachedInventory)
		{
			const FRanInvenItemInfo& Entry = Pair.Value;
			const FIntPoint Sz = GetItemGridFootprint(Entry.MainID, Entry.SubID);
			const bool bOverlapX = (TargetX < Entry.PosX + Sz.X) && (TargetX + NeedSize.X > Entry.PosX);
			const bool bOverlapY = (TargetY < Entry.PosY + Sz.Y) && (TargetY + NeedSize.Y > Entry.PosY);
			if (bOverlapX && bOverlapY)
			{
				bPreferredFree = false;
				break;
			}
		}
	}
	if (!bPreferredFree)
	{
		if (!FindFirstFreeInventorySlot(TargetX, TargetY, NeedSize.X, NeedSize.Y))
		{
			const FString Msg = TEXT("[Inventory] กระเป๋าเต็ม ไม่สามารถคืนไอเท็มจากมือ (SLOT_HOLD) ได้อัตโนมัติ");
			SetStatus(Msg);
			OnQuickbarNotice.Broadcast(Msg);
			return false;
		}
	}
	return SendHoldToInvenInternal(TargetX, TargetY);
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
	if (HoldActionMode == ERanHoldActionMode::QuickbarBind)
	{
		HoldActionMode = ERanHoldActionMode::None;
		HoldPendingStep = 0;
		PendingHoldOrigPosX = -1;
		PendingHoldOrigPosY = -1;
	}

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
	CheckHoldActionTimeout();
	if (!IsFieldConnected() || Slot < 0 || Slot >= 6 || InvenPosX < 0 || InvenPosY < 0) return false;

	if (bHasHoldItem || HoldActionMode != ERanHoldActionMode::None)
	{
		const FString Msg = TEXT("[QuickBar] มีไอเท็มค้างอยู่ในมือ (SLOT_HOLD) หรือกำลังทำรายการอื่นอยู่");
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
	HoldActionMode = ERanHoldActionMode::QuickbarBind;
	HoldPendingStep = 1;
	PendingHoldOrigPosX = InvenPosX;
	PendingHoldOrigPosY = InvenPosY;
	PendingActionBindSlot = Slot;
	bGotActionFB = false;
	bGotHoldRelease = false;
	bGotInvenReturn = false;
	ActionBindArmTimeSec = FPlatformTime::Seconds();

	if (!SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_INVEN_TO_HOLD, Body, sizeof(Body)))
	{
		ActionBindState = ERanActionBindState::Idle;
		HoldActionMode = ERanHoldActionMode::None;
		HoldPendingStep = 0;
		PendingHoldOrigPosX = -1;
		PendingHoldOrigPosY = -1;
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

bool URanNetBridgeSubsystem::SendHoldToInvenInternal(int32 PosX, int32 PosY)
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

bool URanNetBridgeSubsystem::SendHoldToInven(int32 PosX, int32 PosY)
{
	if (IsHoldActionBusy())
	{
		UE_LOG(LogRanNetBridge, Log, TEXT("[RanNetBridge] Blocked SendHoldToInven(%d,%d) while HoldActionMode=%d is active"),
			PosX, PosY, static_cast<int32>(HoldActionMode));
		return false;
	}
	return SendHoldToInvenInternal(PosX, PosY);
}

TArray<FRanInvenItemInfo> URanNetBridgeSubsystem::GetCachedInventoryItems() const
{
	TArray<FRanInvenItemInfo> Out;
	Out.Reserve(CachedInventory.Num());
	for (const auto& Pair : CachedInventory)
	{
		Out.Add(Pair.Value);
	}
	return Out;
}

void URanNetBridgeSubsystem::ClearCachedHoldItem(bool bBroadcast)
{
	bHasHoldItem = false;
	HoldMainID = -1;
	HoldSubID = -1;
	HoldTurnNum = 0;
	CachedHoldItem = FRanInvenItemInfo();
	CachedHoldItem.PosX = -1;
	CachedHoldItem.PosY = -1;
	CachedHoldItem.MainID = -1;
	CachedHoldItem.SubID = -1;
	CachedHoldItem.TurnNum = 0;
	if (bBroadcast)
	{
		OnHoldItemChanged.Broadcast(false, -1, -1);
		OnHoldItemUpdated.Broadcast(false, CachedHoldItem);
	}
}

void URanNetBridgeSubsystem::UpdateCachedHoldItem(const FRanInvenItemInfo& NewHoldItem, bool bBroadcast)
{
	if (!NewHoldItem.IsValid())
	{
		ClearCachedHoldItem(bBroadcast);
		return;
	}
	bHasHoldItem = true;
	HoldMainID = NewHoldItem.MainID;
	HoldSubID = NewHoldItem.SubID;
	HoldTurnNum = NewHoldItem.TurnNum;
	CachedHoldItem = NewHoldItem;
	if (bBroadcast)
	{
		OnHoldItemChanged.Broadcast(true, HoldMainID, HoldSubID);
		OnHoldItemUpdated.Broadcast(true, CachedHoldItem);
	}
}

bool URanNetBridgeSubsystem::IsDisguiseItem(int32 MainID, int32 SubID) const
{
	if (MainID < 0 || SubID < 0) return false;
	if (const FRanItemStatMeta* Meta = ItemStatsMap.Find(MakeNativeKey(MainID, SubID)))
	{
		return Meta->IsCostume();
	}
	return false;
}

bool URanNetBridgeSubsystem::IsStorageChannelUnlocked(int32 Channel) const
{
	if (Channel < 0 || Channel >= 5) return false;
	return bStorageChannelUnlocked[Channel];
}

bool URanNetBridgeSubsystem::GetItemAtGridCell(const TArray<FRanInvenItemInfo>& Items, int32 CellX, int32 CellY, FRanInvenItemInfo& OutItem) const
{
	if (CellX < 0 || CellY < 0) return false;
	for (const FRanInvenItemInfo& Item : Items)
	{
		if (!Item.IsValid() || Item.PosX < 0 || Item.PosY < 0) continue;
		const FIntPoint Footprint = GetItemGridFootprint(Item.MainID, Item.SubID);
		const int32 W = FMath::Max(1, Footprint.X);
		const int32 H = FMath::Max(1, Footprint.Y);
		if (CellX >= Item.PosX && CellX < Item.PosX + W &&
			CellY >= Item.PosY && CellY < Item.PosY + H)
		{
			OutItem = Item;
			return true;
		}
	}
	return false;
}

bool URanNetBridgeSubsystem::GetEquippedPutOnItem(int32 SlotIndex, FRanPutOnItemInfo& OutItem) const
{
	if (EquippedPutOnItems.IsValidIndex(SlotIndex))
	{
		OutItem = EquippedPutOnItems[SlotIndex];
		return OutItem.IsValid();
	}
	return false;
}

bool URanNetBridgeSubsystem::SendSellItemToNpcViaHold(int32 CrowGlobID, int32 PosX, int32 PosY)
{
	int32 NpcMain = -1;
	int32 NpcSub = -1;
	if (const FRanCrowInfo* FoundCrow = CachedCrows.Find(CrowGlobID))
	{
		NpcMain = FoundCrow->NativeMainID;
		NpcSub = FoundCrow->NativeSubID;
	}
	if (NpcMain < 0 || NpcSub < 0)
	{
		const FString Msg = TEXT("[Shop] ไม่พบข้อมูล NPC เป้าหมายในฉาก");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		OnNpcSellResult.Broadcast(false, Msg);
		return false;
	}
	return SendSellItemToNpcWithIdViaHold(NpcMain, NpcSub, CrowGlobID, PosX, PosY);
}

bool URanNetBridgeSubsystem::SendSellItemToNpcWithIdViaHold(int32 NpcMainID, int32 NpcSubID, int32 CrowGlobID, int32 PosX, int32 PosY)
{
	CheckActionBindTimeout();
	CheckHoldActionTimeout();
	if (!IsFieldConnected() || NpcMainID < 0 || NpcSubID < 0 || CrowGlobID <= 0 || PosX < 0 || PosY < 0) return false;

	if (bHasHoldItem && !IsHoldActionBusy())
	{
		UE_LOG(LogRanNetBridge, Warning,
			TEXT("[RanNetBridge] SendSellItemToNpcWithIdViaHold: stale Hold=(%d,%d) with HoldActionMode=%d ActionBindState=%d — recovering via RecoverHoldItemToInven"),
			HoldMainID, HoldSubID, static_cast<int32>(HoldActionMode), static_cast<int32>(ActionBindState));
		RecoverHoldItemToInven(-1, -1);
	}

	if (bHasHoldItem || IsHoldActionBusy())
	{
		UE_LOG(LogRanNetBridge, Warning,
			TEXT("[RanNetBridge] SendSellItemToNpcWithIdViaHold blocked: bHasHoldItem=%d Hold=(%d,%d) HoldActionMode=%d HoldPendingStep=%d ActionBindState=%d PendingSwap=%d"),
			bHasHoldItem ? 1 : 0, HoldMainID, HoldSubID, static_cast<int32>(HoldActionMode), HoldPendingStep,
			static_cast<int32>(ActionBindState), PendingSwap.bActive ? 1 : 0);
		const FString Msg = FString::Printf(
			TEXT("[Shop] ไม่สามารถขายได้ขณะนี้: bHasHoldItem=%d Hold=(%d,%d) HoldActionMode=%d BindState=%d"),
			bHasHoldItem ? 1 : 0, HoldMainID, HoldSubID, static_cast<int32>(HoldActionMode), static_cast<int32>(ActionBindState));
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		OnNpcSellResult.Broadcast(false, Msg);
		return false;
	}

	FRanInvenItemInfo InvItem;
	if (!FindCachedInventoryItemAtPos(PosX, PosY, InvItem) || InvItem.TurnNum <= 0)
	{
		const FString Msg = TEXT("[Shop] ไม่พบไอเท็มในช่องกระเป๋าที่เลือก");
		SetStatus(Msg);
		OnNpcSellResult.Broadcast(false, Msg);
		return false;
	}

	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);

	HoldActionMode = ERanHoldActionMode::NpcSell;
	HoldPendingStep = 1;
	PendingHoldOrigPosX = PosX;
	PendingHoldOrigPosY = PosY;
	PendingSellNpcMainID = NpcMainID;
	PendingSellNpcSubID = NpcSubID;
	PendingSellNpcGlobID = CrowGlobID;
	HoldArmTimeSec = FPlatformTime::Seconds();

	if (!SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_INVEN_TO_HOLD, Body, sizeof(Body)))
	{
		HoldActionMode = ERanHoldActionMode::None;
		HoldPendingStep = 0;
		PendingHoldOrigPosX = -1;
		PendingHoldOrigPosY = -1;
		return false;
	}

	SetStatus(FString::Printf(TEXT("Selling item (%u,%u) to NPC #%d (%d,%d) via SLOT_HOLD..."), X, Y, CrowGlobID, NpcMainID, NpcSubID));
	return true;
}

bool URanNetBridgeSubsystem::SendGrindItemViaHold(int32 StonePosX, int32 StonePosY, int32 TargetPosX, int32 TargetPosY)
{
	CheckActionBindTimeout();
	CheckHoldActionTimeout();
	if (!IsFieldConnected() || StonePosX < 0 || StonePosY < 0 || TargetPosX < 0 || TargetPosY < 0) return false;
	if (StonePosX == TargetPosX && StonePosY == TargetPosY) return false;

	if (bHasHoldItem || IsHoldActionBusy())
	{
		const FString Msg = TEXT("[Upgrade] ไม่สามารถตีบวกได้ขณะนี้: มีไอเท็มค้างอยู่ในมือ (SLOT_HOLD) หรือกำลังทำรายการอื่นอยู่");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}

	FRanInvenItemInfo StoneItem, TargetItem;
	if (!FindCachedInventoryItemAtPos(StonePosX, StonePosY, StoneItem) || !FindCachedInventoryItemAtPos(TargetPosX, TargetPosY, TargetItem))
	{
		const FString Msg = TEXT("[Upgrade] ไม่พบหินตีบวกหรือไอเท็มเป้าหมายในกระเป๋า");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}

	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(StonePosX);
	const uint16 Y = static_cast<uint16>(StonePosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);

	HoldActionMode = ERanHoldActionMode::InvenGrind;
	HoldPendingStep = 1;
	PendingHoldOrigPosX = StonePosX;
	PendingHoldOrigPosY = StonePosY;
	PendingGrindTargetPosX = TargetPosX;
	PendingGrindTargetPosY = TargetPosY;
	HoldArmTimeSec = FPlatformTime::Seconds();

	if (!SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_INVEN_TO_HOLD, Body, sizeof(Body)))
	{
		HoldActionMode = ERanHoldActionMode::None;
		HoldPendingStep = 0;
		PendingHoldOrigPosX = -1;
		PendingHoldOrigPosY = -1;
		PendingGrindTargetPosX = -1;
		PendingGrindTargetPosY = -1;
		return false;
	}

	SetStatus(FString::Printf(TEXT("Grinding item (%d,%d) using stone (%u,%u) via SLOT_HOLD..."), TargetPosX, TargetPosY, X, Y));
	return true;
}

bool URanNetBridgeSubsystem::SendNpcShopPurchaseMoney(int32 CrowMainID, int32 CrowSubID, int32 ItemMainID, int32 ItemSubID, int32 ShopType)
{
	if (!IsFieldConnected() || CrowMainID < 0 || CrowSubID < 0 || ItemMainID < 0 || ItemSubID < 0) return false;
	// SNETPC_REQ_NPCSHOP_PURCHASE_MONEY (18B): 8B header + 10B body (sidCrow(4), sidItem(4), wShopType(2))
	uint8 Body[10] = {};
	const uint16 CM = static_cast<uint16>(CrowMainID);
	const uint16 CS = static_cast<uint16>(CrowSubID);
	const uint16 IM = static_cast<uint16>(ItemMainID);
	const uint16 IS = static_cast<uint16>(ItemSubID);
	const uint16 ST = static_cast<uint16>(FMath::Max(0, ShopType));
	FMemory::Memcpy(Body + 0, &CM, 2);
	FMemory::Memcpy(Body + 2, &CS, 2);
	FMemory::Memcpy(Body + 4, &IM, 2);
	FMemory::Memcpy(Body + 6, &IS, 2);
	FMemory::Memcpy(Body + 8, &ST, 2);
	SetStatus(FString::Printf(TEXT("NpcShop Purchase (%u,%u) from NPC (%u,%u) Type=%u"), IM, IS, CM, CS, ST));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_NPCSHOP_PURCHASE_MONEY, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendNpcItemExchangeTrade(int32 CrowMainID, int32 CrowSubID, int32 TradeID)
{
	if (!IsFieldConnected() || CrowMainID < 0 || CrowSubID < 0 || TradeID < 0) return false;
	// SNETPC_REQ_NPC_ITEM_EXCHANGE_TRADE (14B): 8B header + 6B body (sid_NPC(4), wTradeID(2))
	uint8 Body[6] = {};
	const uint16 CM = static_cast<uint16>(CrowMainID);
	const uint16 CS = static_cast<uint16>(CrowSubID);
	const uint16 TID = static_cast<uint16>(TradeID);
	FMemory::Memcpy(Body + 0, &CM, 2);
	FMemory::Memcpy(Body + 2, &CS, 2);
	FMemory::Memcpy(Body + 4, &TID, 2);
	SetStatus(FString::Printf(TEXT("NpcItemExchange TradeID=%u at NPC (%u,%u)"), TID, CM, CS));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_NPC_ITEM_EXCHANGE_TRADE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendInvenSplit(int32 PosX, int32 PosY, int32 SplitCount)
{
	if (!IsFieldConnected() || PosX < 0 || PosY < 0 || SplitCount <= 0) return false;
	// SNETPC_REQ_INVEN_SPLIT (14B): 8B header + 6B body (wPosX(2), wPosY(2), wSplit(2))
	uint8 Body[6] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	const uint16 Cnt = static_cast<uint16>(SplitCount);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	FMemory::Memcpy(Body + 4, &Cnt, 2);
	SetStatus(FString::Printf(TEXT("Splitting Inventory (%u,%u) x%u"), X, Y, Cnt));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_INVEN_SPLIT, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendLearnSkill(int32 PosX, int32 PosY)
{
	if (!IsFieldConnected() || PosX < 0 || PosY < 0) return false;
	// SNETPC_REQ_LEARNSKILL (12B): 8B header + 4B body (wPosX(2), wPosY(2))
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	SetStatus(FString::Printf(TEXT("Learning Skillbook at Inventory (%u,%u)"), X, Y));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_LEARNSKILL, Body, sizeof(Body));
}

TArray<FRanQuestProgressInfo> URanNetBridgeSubsystem::GetActiveQuests() const
{
	TArray<FRanQuestProgressInfo> Out;
	ActiveQuests.GenerateValueArray(Out);
	Out.Sort([](const FRanQuestProgressInfo& A, const FRanQuestProgressInfo& B) { return A.QuestID < B.QuestID; });
	return Out;
}

TArray<FRanQuestProgressInfo> URanNetBridgeSubsystem::GetCompletedQuests() const
{
	TArray<FRanQuestProgressInfo> Out;
	CompletedQuests.GenerateValueArray(Out);
	Out.Sort([](const FRanQuestProgressInfo& A, const FRanQuestProgressInfo& B) { return A.QuestID < B.QuestID; });
	return Out;
}

bool URanNetBridgeSubsystem::FindActiveQuest(int32 QuestID, FRanQuestProgressInfo& OutQuest) const
{
	if (const FRanQuestProgressInfo* Found = ActiveQuests.Find(QuestID))
	{
		OutQuest = *Found;
		return true;
	}
	return false;
}

bool URanNetBridgeSubsystem::SendReqFriendList()
{
	if (!IsConnected()) return false;
	// SNETPC_REQ_FRIENDLIST (8B header -> AgentServer Socket)
	SetStatus(TEXT("Requesting Friend List from AgentServer..."));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_REQ_FRIENDLIST, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendFriendAdd(const FString& TargetCharName)
{
	const FString CleanName = TargetCharName.TrimStartAndEnd();
	if (!IsConnected() || CleanName.IsEmpty()) return false;
	// #pragma pack(1) SNETPC_REQ_FRIENDADD (42B total = 8B header + 34B body: char szADD_CHAR[34] -> AgentServer Socket)
	uint8 Body[34] = {};
	EncodeRanBytes(CleanName, Body, sizeof(Body));
	SetStatus(FString::Printf(TEXT("Sending Friend Add request -> '%s'"), *CleanName));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_REQ_FRIENDADD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendFriendAddAnswer(const FString& RequesterName, bool bAccept)
{
	const FString CleanName = RequesterName.TrimStartAndEnd();
	if (!IsConnected() || CleanName.IsEmpty()) return false;
	// #pragma pack(1) SNETPC_REQ_FRIENDADD_ANS (43B total = 8B header + 35B body: uint8 bOK[1] + char szREQ_CHAR[34] -> AgentServer Socket)
	uint8 Body[35] = {};
	Body[0] = bAccept ? 1 : 0;
	EncodeRanBytes(CleanName, Body + 1, 34);
	SetStatus(FString::Printf(TEXT("Answering Friend Add from '%s' -> %s"), *CleanName, bAccept ? TEXT("ACCEPT") : TEXT("DECLINE")));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_REQ_FRIENDADD_ANS, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendFriendDel(const FString& CharName)
{
	const FString CleanName = CharName.TrimStartAndEnd();
	if (!IsConnected() || CleanName.IsEmpty()) return false;
	// #pragma pack(1) SNETPC_REQ_FRIENDDEL (42B total = 8B header + 34B body: char szDEL_CHAR[34] -> AgentServer Socket)
	uint8 Body[34] = {};
	EncodeRanBytes(CleanName, Body, sizeof(Body));
	UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] SendFriendDel -> '%s'"), *CleanName);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_REQ_FRIENDDEL, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendFriendBlock(const FString& CharName, bool bBlock)
{
	const FString CleanName = CharName.TrimStartAndEnd();
	if (!IsConnected() || CleanName.IsEmpty()) return false;
	// #pragma pack(1) SNETPC_REQ_FRIENDBLOCK (43B total = 8B header + 35B body: uint8 bBLOCK[1] + char szCHAR[34] -> AgentServer Socket)
	uint8 Body[35] = {};
	Body[0] = bBlock ? 1 : 0;
	EncodeRanBytes(CleanName, Body + 1, 34);
	UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] SendFriendBlock -> '%s' bBlock=%d"), *CleanName, bBlock ? 1 : 0);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_REQ_FRIENDBLOCK, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendInspectCharacter(uint32 TargetGaeaID)
{
	if (!IsConnected() || TargetGaeaID == 0xFFFFFFFFu) return false;
	// #pragma pack(1) SNETPC_REQ_CHARINFO_GAEA (12B total = 8B header + 4B body: uint32 dwGaeaID -> AgentServer Socket)
	uint8 Body[4] = {};
	FMemory::Memcpy(Body, &TargetGaeaID, 4);
	SetStatus(FString::Printf(TEXT("Requesting Character Info Inspect -> GaeaID=%u"), TargetGaeaID));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_REQ_CHARINFO_GAEA, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendGetChargedItemFromDB()
{
	const FString UseUID = !LocalUserID.IsEmpty() ? LocalUserID : PendingUserId;
	return SendGetChargedItemFromDBWithInfo(LocalCharID, UseUID);
}

bool URanNetBridgeSubsystem::SendGetChargedItemFromDBWithInfo(int32 CharID, const FString& UserID)
{
	if (!IsFieldConnected() || UserID.IsEmpty()) return false;
	// SNET_GET_CHARGEDITEM_FROMDB (33B): 8B header + 25B body (dwCharID(4), szUID[21])
	ChargedItems.Reset();
	NextChargedRowID = 1;
	uint8 Body[25] = {};
	const uint32 CID = static_cast<uint32>(FMath::Max(0, CharID));
	FMemory::Memcpy(Body + 0, &CID, 4);
	FTCHARToUTF8 Utf8(*UserID);
	const int32 Len = FMath::Min(Utf8.Length(), 20);
	if (Len > 0) FMemory::Memcpy(Body + 4, Utf8.Get(), Len);
	SetStatus(FString::Printf(TEXT("Requesting Item Bank (Charged Items) for CharID=%u UID=%s"), CID, *UserID));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_GET_CHARGEDITEM_FROMDB, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendChargedItemGet(int32 DwID, const FString& PurKey)
{
	if (!IsFieldConnected() || PurKey.IsEmpty()) return false;
	// SNET_CHARGED_ITEM_GET (43B): 8B header + 35B body (DWORD dwID(4), char szPurKey[31])
	uint8 Body[35] = {};
	const uint32 ID = static_cast<uint32>(DwID);
	FMemory::Memcpy(Body + 0, &ID, 4);
	FTCHARToUTF8 Utf8(*PurKey);
	const int32 Len = FMath::Min(Utf8.Length(), 30);
	if (Len > 0) FMemory::Memcpy(Body + 4, Utf8.Get(), Len);
	SetStatus(FString::Printf(TEXT("Claiming Charged Item dwID=%u PurKey=%s"), ID, *PurKey));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CHARGED_ITEM_GET, Body, sizeof(Body));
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

bool URanNetBridgeSubsystem::SendBusRequest(int32 NpcGlobID, int32 StationID)
{
	if (!IsFieldConnected() || NpcGlobID <= 0 || StationID < 0) return false;

	int32 TicketX = -1, TicketY = -1;
	for (const auto& Pair : CachedInventory)
	{
		const FRanInvenItemInfo& Item = Pair.Value;
		if (Item.TurnNum <= 0 || Item.MainID < 0 || Item.SubID < 0) continue;
		const uint32 Key = MakeNativeKey(Item.MainID, Item.SubID);
		int32 ItemType = -1;
		if (const FRanItemStatMeta* Stat = ItemStatsMap.Find(Key))
		{
			ItemType = Stat->ItemType;
		}
		else if (const FRanIconAtlasRef* Ref = ItemIconMap.Find(Key))
		{
			ItemType = Ref->ItemType;
		}
		if (ItemType == 8) // ITEM_TICKET (Bus Ticket)
		{
			TicketX = Item.PosX;
			TicketY = Item.PosY;
			break;
		}
	}

	if (TicketX < 0 || TicketY < 0)
	{
		const FString Msg = TEXT("[Bus] ไม่พบตั๋วรถบัส (Bus Ticket, ItemType=8) ในกระเป๋า");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		OnBusFeedback.Broadcast(2); // EMBUS_TAKE_TICKET
		return false;
	}

	// #pragma pack(1) SNETPC_REQ_BUS (20B total = 8B header + 12B body):
	// [0..1]=wPosX, [2..3]=wPosY, [4..7]=dwNPC_ID, [8..11]=dwSTATION_ID
	uint8 Body[12] = {};
	const uint16 WX = static_cast<uint16>(TicketX);
	const uint16 WY = static_cast<uint16>(TicketY);
	const uint32 NpcIdU = static_cast<uint32>(NpcGlobID);
	const uint32 StationU = static_cast<uint32>(StationID);
	FMemory::Memcpy(Body + 0, &WX, 2);
	FMemory::Memcpy(Body + 2, &WY, 2);
	FMemory::Memcpy(Body + 4, &NpcIdU, 4);
	FMemory::Memcpy(Body + 8, &StationU, 4);

	SetStatus(FString::Printf(TEXT("Requesting Bus Station=%u via NPC #%u using Ticket(%u,%u)"), StationU, NpcIdU, WX, WY));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_BUS, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTaxiRequest(int32 PosX, int32 PosY, int32 SelectMapIdx, int32 SelectStopIdx, FVector RanPos)
{
	if (!IsConnected() || SelectMapIdx < 0 || SelectStopIdx < 0) return false;

	int32 CardX = PosX;
	int32 CardY = PosY;
	if (CardX < 0 || CardY < 0)
	{
		for (const auto& Pair : CachedInventory)
		{
			const FRanInvenItemInfo& Item = Pair.Value;
			if (Item.TurnNum <= 0 || Item.MainID < 0 || Item.SubID < 0) continue;
			const uint32 Key = MakeNativeKey(Item.MainID, Item.SubID);
			int32 ItemType = -1;
			if (const FRanItemStatMeta* Stat = ItemStatsMap.Find(Key))
			{
				ItemType = Stat->ItemType;
			}
			else if (const FRanIconAtlasRef* Ref = ItemIconMap.Find(Key))
			{
				ItemType = Ref->ItemType;
			}
			if (ItemType == 54) // ITEM_TAXI_CARD
			{
				CardX = Item.PosX;
				CardY = Item.PosY;
				break;
			}
		}
	}

	if (CardX < 0 || CardY < 0)
	{
		const FString Msg = TEXT("[Taxi] ไม่พบการ์ดแท็กซี่ (Taxi Card, ItemType=54) ในกระเป๋า");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		OnTaxiFeedback.Broadcast(2); // EMTAXI_TAKE_TICKET
		return false;
	}

	FRanSNetPcReqTaxi Pkt = {};
	Pkt.dwSize = sizeof(FRanSNetPcReqTaxi);
	Pkt.nType = static_cast<uint32>(RAN_MSG_GCTRL_REQ_TAXI);
	Pkt.wPosX = static_cast<uint16>(CardX);
	Pkt.wPosY = static_cast<uint16>(CardY);
	Pkt.dwSelectMap = static_cast<uint32>(SelectMapIdx);
	Pkt.dwSelectStop = static_cast<uint32>(SelectStopIdx);
	Pkt.dwGaeaID = LocalGaeaID;
	Pkt.vPos[0] = static_cast<float>(RanPos.X);
	Pkt.vPos[1] = static_cast<float>(RanPos.Y);
	Pkt.vPos[2] = static_cast<float>(RanPos.Z);

	const uint8* BodyPtr = reinterpret_cast<const uint8*>(&Pkt) + 8;
	constexpr int32 BodySize = sizeof(FRanSNetPcReqTaxi) - 8;
	static_assert(BodySize == 28, "SNETPC_REQ_TAXI body must be 28 bytes");

	SetStatus(FString::Printf(TEXT("Requesting Taxi Map=%u Stop=%u using Card(%u,%u) GaeaID=%u"),
		Pkt.dwSelectMap, Pkt.dwSelectStop, Pkt.wPosX, Pkt.wPosY, Pkt.dwGaeaID));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_REQ_TAXI, BodyPtr, BodySize);
}

FString URanNetBridgeSubsystem::GetTaxiFeedbackMessage(int32 FeedbackCode)
{
	switch (FeedbackCode)
	{
	case 0: return TEXT("ไม่สามารถเรียกแท็กซี่ได้ (เกิดข้อผิดพลาดทั่วไป)");
	case 1: return TEXT("เรียกแท็กซี่สำเร็จ กำลังวาร์ปไปยังจุดหมาย...");
	case 2: return TEXT("ไม่พบการ์ดแท็กซี่ (Taxi Card) ในกระเป๋า");
	case 3: return TEXT("เงิน Gold ไม่เพียงพอสำหรับค่าโดยสารแท็กซี่");
	case 4: return TEXT("ไม่ตรงตามเงื่อนไขการเข้าแผนที่ปลายทาง");
	case 5: return TEXT("ไม่พบแผนที่ปลายทางในระบบแท็กซี่");
	case 6: return TEXT("ไม่พบสถานีปลายทางในระบบแท็กซี่");
	case 7: return TEXT("ไม่พบตำแหน่ง NPC แท็กซี่ที่แผนที่ปลายทาง");
	default: return FString::Printf(TEXT("Taxi Feedback Code=%d"), FeedbackCode);
	}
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

bool URanNetBridgeSubsystem::SendInvenToHold(int32 PosX, int32 PosY)
{
	CheckActionBindTimeout();
	CheckHoldActionTimeout();
	if (!IsFieldConnected() || HasHoldItem() || IsHoldActionBusy() || PosX < 0 || PosY < 0)
	{
		return false;
	}
	// #pragma pack(1) SNETPC_REQ_INVEN_TO_HOLD body (4B): WORD wPosX, WORD wPosY -> FieldSocket (3304)
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_INVEN_TO_HOLD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendInvenExHold(int32 PosX, int32 PosY)
{
	if (!IsFieldConnected() || PosX < 0 || PosY < 0) return false;
	// #pragma pack(1) SNETPC_REQ_INVEN_EX_HOLD body (4B): WORD wPosX, WORD wPosY
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_INVEN_EX_HOLD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendSlotToHold(int32 SlotIdx)
{
	return SendUnequipSlot(SlotIdx);
}

bool URanNetBridgeSubsystem::SendSlotExHold(int32 SlotIdx)
{
	if (!IsFieldConnected() || SlotIdx < 0 || SlotIdx >= 20) return false;
	// #pragma pack(1) SNETPC_REQ_SLOT_EX_HOLD body (4B): EMSLOT emSlot (int32)
	uint8 Body[4] = {};
	FMemory::Memcpy(Body, &SlotIdx, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_SLOT_EX_HOLD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendHoldToSlot(int32 SlotIdx)
{
	if (!IsFieldConnected() || SlotIdx < 0 || SlotIdx >= 20) return false;
	// #pragma pack(1) SNETPC_REQ_HOLD_TO_SLOT body (4B): EMSLOT emSlot (int32)
	uint8 Body[4] = {};
	FMemory::Memcpy(Body, &SlotIdx, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_HOLD_TO_SLOT, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendHoldToField(const FVector& RanPos)
{
	if (!IsFieldConnected()) return false;
	// #pragma pack(1) SNETPC_REQ_HOLD_TO_FIELD body (16B): D3DXVECTOR3 vPos (12B), BOOL bVietnamItem (4B)
	uint8 Body[16] = {};
	const float X = static_cast<float>(RanPos.X);
	const float Y = static_cast<float>(RanPos.Y);
	const float Z = static_cast<float>(RanPos.Z);
	const int32 VietnamItem = 0;
	FMemory::Memcpy(Body + 0, &X, 4);
	FMemory::Memcpy(Body + 4, &Y, 4);
	FMemory::Memcpy(Body + 8, &Z, 4);
	FMemory::Memcpy(Body + 12, &VietnamItem, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_HOLD_TO_FIELD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendSlotChange()
{
	if (!IsFieldConnected()) return false;
	// #pragma pack(1) SNETPC_REQ_SLOT_CHANGE (8B header-only -> FieldSocket, opcode 3318)
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_SLOT_CHANGE, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendBoxOpen(int32 PosX, int32 PosY, int32 Level)
{
	if (!IsFieldConnected() || PosX < 0 || PosY < 0) return false;
	// #pragma pack(1) SNET_INVEN_BOXOPEN body (6B): WORD wPosX, WORD wPosY, WORD wLevel
	uint8 Body[6] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	const uint16 Lv = static_cast<uint16>(FMath::Max(0, Level));
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	FMemory::Memcpy(Body + 4, &Lv, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_INVEN_BOXOPEN, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendRandomBoxOpen(int32 PosX, int32 PosY, int32 Level)
{
	if (!IsFieldConnected() || PosX < 0 || PosY < 0) return false;
	// #pragma pack(1) SNET_INVEN_RANDOMBOXOPEN body (6B): WORD wPosX, WORD wPosY, WORD wLevel
	uint8 Body[6] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	const uint16 Lv = static_cast<uint16>(FMath::Max(0, Level));
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	FMemory::Memcpy(Body + 4, &Lv, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_INVEN_RANDOMBOXOPEN, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendInvenDisguise(int32 TargetPosX, int32 TargetPosY)
{
	if (!IsFieldConnected() || TargetPosX < 0 || TargetPosY < 0) return false;
	// #pragma pack(1) SNET_INVEN_DISGUISE body (4B): WORD wPosX, WORD wPosY
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(TargetPosX);
	const uint16 Y = static_cast<uint16>(TargetPosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_INVEN_DISGUISE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendInvenCleanser(int32 TargetPosX, int32 TargetPosY)
{
	if (!IsFieldConnected() || TargetPosX < 0 || TargetPosY < 0) return false;
	// #pragma pack(1) SNET_INVEN_CLEANSER body (4B): WORD wPosX, WORD wPosY
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(TargetPosX);
	const uint16 Y = static_cast<uint16>(TargetPosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_INVEN_CLEANSER, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendResetSkillStats(int32 PosX, int32 PosY)
{
	if (!IsFieldConnected() || PosX < 0 || PosY < 0) return false;
	// #pragma pack(1) SNET_INVEN_RESET_SKST body (4B): WORD wPosX, WORD wPosY
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_INVEN_RESET_SKST, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPetGiveFood(int32 PetCardPosX, int32 PetCardPosY, int32 PetType)
{
	if (!IsFieldConnected() || PetCardPosX < 0 || PetCardPosY < 0) return false;
	// #pragma pack(1) SNETPET_REQ_GIVEFOOD body (8B): WORD wPosX, WORD wPosY, PET_TYPE emPetTYPE (uint32)
	uint8 Body[8] = {};
	const uint16 X = static_cast<uint16>(PetCardPosX);
	const uint16 Y = static_cast<uint16>(PetCardPosY);
	const uint32 PT = static_cast<uint32>(PetType);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	FMemory::Memcpy(Body + 4, &PT, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_PET_REQ_GIVEFOOD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendVehicleGiveBattery(int32 VehiclePosX, int32 VehiclePosY)
{
	if (!IsFieldConnected() || VehiclePosX < 0 || VehiclePosY < 0) return false;
	// #pragma pack(1) SNET_VEHICLE_REQ_GIVE_BATTERY body (4B): WORD wPosX, WORD wPosY
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(VehiclePosX);
	const uint16 Y = static_cast<uint16>(VehiclePosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_VEHICLE_REQ_GIVE_BATTERY, Body, sizeof(Body));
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
	const bool bLeavingSelf = (MemberGaeaID < 0) || (GId == LocalGaeaID);
	FMemory::Memcpy(Body + 0, &PId, 4);
	FMemory::Memcpy(Body + 4, &GId, 4);

	SetStatus(FString::Printf(TEXT("Leaving Party #%u (GaeaID=%u)"), PId, GId));
	const bool bSent = SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_PARTY_SECEDE, Body, sizeof(Body));
	if (bSent && bLeavingSelf)
	{
		ActivePartyID = -1;
		PartyMasterID = 0;
		CachedPartyMembers.Reset();
		for (auto& Pair : RemotePlayers)
		{
			if (Pair.Value.PartyID == PartyID)
			{
				Pair.Value.PartyID = -1;
			}
		}
		OnPartyDissolved.Broadcast();
	}
	return bSent;
}

bool URanNetBridgeSubsystem::SendPartyChangeOption(int32 ItemOpt, int32 MoneyOpt, bool bPrivateParty)
{
	if (!IsConnected() || ActivePartyID < 0) return false;
	// SNET_PARTY_CHANGEOPTION body (20B; 28B total):
	// DWORD dwGaeaID@[0..3], DWORD dwPartyID@[4..7], SPARTY_OPT (12B): emGET_ITEM@[8..11], emGET_MONEY@[12..15], bool bPrivateParty@[16] + 3B pad
	uint8 Body[20] = {};
	const uint32 PID = static_cast<uint32>(ActivePartyID);
	FMemory::Memcpy(Body + 0, &LocalGaeaID, 4);
	FMemory::Memcpy(Body + 4, &PID, 4);
	FMemory::Memcpy(Body + 8, &ItemOpt, 4);
	FMemory::Memcpy(Body + 12, &MoneyOpt, 4);
	Body[16] = bPrivateParty ? 1 : 0;
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_PARTY_CHANGEOPTION, Body, sizeof(Body));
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
	if (!IsFieldConnected() || TargetGaeaID < 0) return false;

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

bool URanNetBridgeSubsystem::SendConfrontRequest(int32 TargetGaeaID)
{
	if (!IsConnected() || TargetGaeaID < 0) return false;

	// #pragma pack(1) SNETPC_REQ_CONFRONT (32B total = 8B header + 24B body):
	// [0..3]=EMCONFT_TYPE emTYPE(1=EMCONFT_ONE), [4..7]=DWORD dwID, [8..23]=SCONFT_OPTION(16B)
	uint8 Body[24] = {};
	const int32 EmType = 1;
	const uint32 TarId = static_cast<uint32>(TargetGaeaID);
	FMemory::Memcpy(Body + 0, &EmType, 4);
	FMemory::Memcpy(Body + 4, &TarId, 4);
	InitDefaultConfrontOption16(Body + 8);

	SetStatus(FString::Printf(TEXT("Sending Duel/Confront Request -> GaeaID=%u"), TarId));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CONFRONT, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendConfrontAnswer(int32 RequesterGaeaID, bool bAgree)
{
	if (!IsConnected() || RequesterGaeaID < 0) return false;

	// #pragma pack(1) SNETPC_REQ_CONFRONT_ANS (36B total = 8B header + 28B body):
	// [0..3]=emTYPE, [4..7]=dwID, [8..11]=emFB(1=AGREE/2=REFUSE), [12..27]=SCONFT_OPTION(16B verbatim)
	uint8 Body[28] = {};
	const int32 EmType = (PendingConfrontEmType > 0) ? PendingConfrontEmType : 1;
	const uint32 ReqId = static_cast<uint32>(RequesterGaeaID);
	const int32 EmFB = bAgree ? 1 : 2;
	FMemory::Memcpy(Body + 0, &EmType, 4);
	FMemory::Memcpy(Body + 4, &ReqId, 4);
	FMemory::Memcpy(Body + 8, &EmFB, 4);

	float HpRate = 0.0f;
	FMemory::Memcpy(&HpRate, PendingConfrontOption + 4, 4);
	if (HpRate < 1.0f || HpRate > 10.0f)
	{
		InitDefaultConfrontOption16(Body + 12);
	}
	else
	{
		FMemory::Memcpy(Body + 12, PendingConfrontOption, 16);
	}

	PendingConfrontRequesterGaeaID = 0;
	SetStatus(FString::Printf(TEXT("Answering Duel/Confront from GaeaID=%u -> %s"), ReqId, bAgree ? TEXT("AGREE") : TEXT("REFUSE")));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CONFRONT_ANS, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPrivateMarketTitle(const FString& Title)
{
	if (!IsFieldConnected()) return false;
	// SNETPC_PMARKET_TITLE body (101B): char szPMarketTitle[101]
	// Note: server MsgPMarketTitle calls DoMarketClose() & resets m_mapSALE; call BEFORE registering items.
	uint8 TitleBody[101] = {};
	const FString SafeTitle = Title.IsEmpty() ? TEXT("UEZEST Shop") : Title;
	EncodeRanBytes(SafeTitle, TitleBody, sizeof(TitleBody));
	SetStatus(FString::Printf(TEXT("Setting Private Market title: %s"), *SafeTitle));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_PMARKET_TITLE, TitleBody, sizeof(TitleBody));
}

bool URanNetBridgeSubsystem::SendPrivateMarketOpen(const FString& Title)
{
	if (!IsFieldConnected()) return false;

	// Locate ITEM_PRIVATEMARKET (ItemType == 21) in CachedInventory
	int32 PermitX = -1, PermitY = -1;
	for (const auto& Pair : CachedInventory)
	{
		const FRanInvenItemInfo& Item = Pair.Value;
		if (Item.TurnNum <= 0 || Item.MainID < 0 || Item.SubID < 0) continue;
		const uint32 Key = MakeNativeKey(Item.MainID, Item.SubID);
		bool bIsMarketPermit = false;
		if (const FRanIconAtlasRef* Ref = ItemIconMap.Find(Key))
		{
			bIsMarketPermit = (Ref->ItemType == 21);
		}
		if (!bIsMarketPermit)
		{
			if (const FRanItemStatMeta* Stat = ItemStatsMap.Find(Key))
			{
				bIsMarketPermit = (Stat->ItemType == 21);
			}
		}
		if (bIsMarketPermit)
		{
			PermitX = Item.PosX;
			PermitY = Item.PosY;
			break;
		}
	}

	if (PermitX < 0 || PermitY < 0)
	{
		const FString Msg = TEXT("[PMarket] ไม่พบใบเปิดร้านส่วนตัว (Private Market Card) ในกระเป๋า");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		OnPMarketFeedback.Broadcast(RAN_MSG_GCTRL_PMARKET_OPEN_FB, 4, Msg);
		return false;
	}

	// Do NOT send 3702 (PMARKET_TITLE) here: server resets m_mapSALE upon receiving 3702,
	// causing 3708 to fail with EMREQ_PMARKET_OPEN_FB_EMPTY (3). Call SendPrivateMarketTitle(Title) separately.
	uint8 OpenBody[4] = {};
	const uint16 PX = static_cast<uint16>(PermitX);
	const uint16 PY = static_cast<uint16>(PermitY);
	FMemory::Memcpy(OpenBody + 0, &PX, 2);
	FMemory::Memcpy(OpenBody + 2, &PY, 2);
	SetStatus(FString::Printf(TEXT("Opening Private Market using card at (%u,%u)"), PX, PY));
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

	const int32 ResolvedNpc = (NpcGlobID > 0) ? NpcGlobID : (bStorageCardOpen ? 0 : ResolveNearbyLockerNpcGlobID());

	// #pragma pack(1) SNETPC_REQ_GETSTORAGE body (8B): DWORD dwChannel (+0), DWORD dwNPCID (+4)
	uint8 Body[8] = {};
	const uint32 Ch = static_cast<uint32>(FMath::Max(0, Channel));
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, ResolvedNpc));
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
	if (!IsFieldConnected() || TargetGaeaID < 0) return false;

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
	if (!IsFieldConnected() || SellerGaeaID < 0) return false;
	// #pragma pack(1) SNETPC_PMARKET_ITEM_INFO body (4B): DWORD dwGaeaID
	uint8 Body[4] = {};
	const uint32 Sid = static_cast<uint32>(SellerGaeaID);
	FMemory::Memcpy(Body, &Sid, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_PMARKET_ITEM_INFO, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPrivateMarketBuy(int32 SellerGaeaID, int32 SalePosX, int32 SalePosY, int32 Num)
{
	if (!IsFieldConnected() || SellerGaeaID < 0) return false;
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

bool URanNetBridgeSubsystem::SendStorageDepositItem(int32 Channel, int32 PosX, int32 PosY, int32 NpcGlobID)
{
	CheckActionBindTimeout();
	CheckHoldActionTimeout();
	if (!IsFieldConnected() || Channel < 0 || PosX < 0 || PosY < 0) return false;

	if (bHasHoldItem || IsHoldActionBusy())
	{
		const FString Msg = TEXT("[Storage] ไม่สามารถฝากได้ขณะนี้: มีไอเท็มค้างอยู่ในมือ (SLOT_HOLD) หรือกำลังทำรายการอื่นอยู่");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}

	FRanInvenItemInfo InvItem;
	if (!FindCachedInventoryItemAtPos(PosX, PosY, InvItem) || InvItem.TurnNum <= 0)
	{
		const FString Msg = TEXT("[Storage] ไม่พบไอเท็มในช่องกระเป๋าที่เลือก");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}

	const int32 ResolvedNpc = (NpcGlobID > 0) ? NpcGlobID : (bStorageCardOpen ? 0 : ResolveNearbyLockerNpcGlobID());

	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);

	HoldActionMode = ERanHoldActionMode::StorageDeposit;
	HoldPendingStep = 1;
	PendingHoldOrigPosX = PosX;
	PendingHoldOrigPosY = PosY;
	PendingStorageChannel = Channel;
	PendingStoragePosX = -1;
	PendingStoragePosY = -1;
	PendingStorageNpcGlobID = ResolvedNpc;
	HoldArmTimeSec = FPlatformTime::Seconds();

	if (!SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_INVEN_TO_HOLD, Body, sizeof(Body)))
	{
		HoldActionMode = ERanHoldActionMode::None;
		HoldPendingStep = 0;
		PendingHoldOrigPosX = -1;
		PendingHoldOrigPosY = -1;
		return false;
	}

	SetStatus(FString::Printf(TEXT("Depositing Inven(%u,%u) -> Storage Ch=%d NPC=#%d via SLOT_HOLD..."), X, Y, Channel, ResolvedNpc));
	return true;
}

bool URanNetBridgeSubsystem::SendStorageWithdrawItem(int32 Channel, int32 PosX, int32 PosY, int32 NpcGlobID)
{
	CheckActionBindTimeout();
	CheckHoldActionTimeout();
	if (!IsFieldConnected() || Channel < 0 || PosX < 0 || PosY < 0) return false;

	if (bHasHoldItem || IsHoldActionBusy())
	{
		const FString Msg = TEXT("[Storage] ไม่สามารถถอนได้ขณะนี้: มีไอเท็มค้างอยู่ในมือ (SLOT_HOLD) หรือกำลังทำรายการอื่นอยู่");
		SetStatus(Msg);
		OnQuickbarNotice.Broadcast(Msg);
		return false;
	}

	const int32 ResolvedNpc = (NpcGlobID > 0) ? NpcGlobID : (bStorageCardOpen ? 0 : ResolveNearbyLockerNpcGlobID());

	// #pragma pack(1) SNETPC_REQ_STORAGE_TO_HOLD body (12B):
	// DWORD dwChannel@[0..3], DWORD dwNPCID@[4..7], WORD wPosX@[8..9], WORD wPosY@[10..11]
	uint8 Body[12] = {};
	const uint32 Ch = static_cast<uint32>(Channel);
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, ResolvedNpc));
	const uint16 PX = static_cast<uint16>(PosX);
	const uint16 PY = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &Ch, 4);
	FMemory::Memcpy(Body + 4, &NpcId, 4);
	FMemory::Memcpy(Body + 8, &PX, 2);
	FMemory::Memcpy(Body + 10, &PY, 2);

	HoldActionMode = ERanHoldActionMode::StorageWithdraw;
	HoldPendingStep = 1;
	PendingHoldOrigPosX = -1;
	PendingHoldOrigPosY = -1;
	PendingStorageChannel = Channel;
	PendingStoragePosX = PosX;
	PendingStoragePosY = PosY;
	PendingStorageNpcGlobID = ResolvedNpc;
	HoldArmTimeSec = FPlatformTime::Seconds();

	if (!SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_STORAGE_TO_HOLD, Body, sizeof(Body)))
	{
		HoldActionMode = ERanHoldActionMode::None;
		HoldPendingStep = 0;
		return false;
	}

	SetStatus(FString::Printf(TEXT("Withdrawing Storage Ch=%u (%u,%u) NPC=#%u via SLOT_HOLD..."), Ch, PX, PY, NpcId));
	return true;
}

bool URanNetBridgeSubsystem::SendStorageToHold(int32 Channel, int32 PosX, int32 PosY, int32 NpcGlobID)
{
	if (!IsFieldConnected() || Channel < 0 || Channel >= 5 || PosX < 0 || PosY < 0) return false;
	const int32 ResolvedNpc = (NpcGlobID > 0) ? NpcGlobID : (bStorageCardOpen ? 0 : ResolveNearbyLockerNpcGlobID());
	// #pragma pack(1) SNETPC_REQ_STORAGE_TO_HOLD body (12B):
	// DWORD dwChannel@[0..3], DWORD dwNPCID@[4..7], WORD wPosX@[8..9], WORD wPosY@[10..11]
	uint8 Body[12] = {};
	const uint32 Ch = static_cast<uint32>(Channel);
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, ResolvedNpc));
	const uint16 PX = static_cast<uint16>(PosX);
	const uint16 PY = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &Ch, 4);
	FMemory::Memcpy(Body + 4, &NpcId, 4);
	FMemory::Memcpy(Body + 8, &PX, 2);
	FMemory::Memcpy(Body + 10, &PY, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_STORAGE_TO_HOLD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendStorageExHold(int32 Channel, int32 PosX, int32 PosY, int32 NpcGlobID)
{
	if (!IsFieldConnected() || Channel < 0 || Channel >= 5 || PosX < 0 || PosY < 0) return false;
	const int32 ResolvedNpc = (NpcGlobID > 0) ? NpcGlobID : (bStorageCardOpen ? 0 : ResolveNearbyLockerNpcGlobID());
	// #pragma pack(1) SNETPC_REQ_STORAGE_EX_HOLD body (12B):
	// DWORD dwChannel@[0..3], DWORD dwNPCID@[4..7], WORD wPosX@[8..9], WORD wPosY@[10..11]
	uint8 Body[12] = {};
	const uint32 Ch = static_cast<uint32>(Channel);
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, ResolvedNpc));
	const uint16 PX = static_cast<uint16>(PosX);
	const uint16 PY = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &Ch, 4);
	FMemory::Memcpy(Body + 4, &NpcId, 4);
	FMemory::Memcpy(Body + 8, &PX, 2);
	FMemory::Memcpy(Body + 10, &PY, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_STORAGE_EX_HOLD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendHoldToStorage(int32 Channel, int32 PosX, int32 PosY, int32 NpcGlobID)
{
	if (!IsFieldConnected() || Channel < 0 || Channel >= 5 || PosX < 0 || PosY < 0) return false;
	const int32 ResolvedNpc = (NpcGlobID > 0) ? NpcGlobID : (bStorageCardOpen ? 0 : ResolveNearbyLockerNpcGlobID());
	// #pragma pack(1) SNETPC_REQ_HOLD_TO_STORAGE body (12B; opcode 3449):
	// DWORD dwChannel@[0..3], DWORD dwNPCID@[4..7], WORD wPosX@[8..9], WORD wPosY@[10..11]
	uint8 Body[12] = {};
	const uint32 Ch = static_cast<uint32>(Channel);
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, ResolvedNpc));
	const uint16 PX = static_cast<uint16>(PosX);
	const uint16 PY = static_cast<uint16>(PosY);
	FMemory::Memcpy(Body + 0, &Ch, 4);
	FMemory::Memcpy(Body + 4, &NpcId, 4);
	FMemory::Memcpy(Body + 8, &PX, 2);
	FMemory::Memcpy(Body + 10, &PY, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_HOLD_TO_STORAGE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendStorageSaveMoney(int64 GoldAmount, int32 NpcGlobID)
{
	if (!IsFieldConnected() || GoldAmount <= 0) return false;
	const int32 ResolvedNpc = (NpcGlobID > 0) ? NpcGlobID : (bStorageCardOpen ? 0 : ResolveNearbyLockerNpcGlobID());
	// #pragma pack(1) SNETPC_REQ_STORAGE_SAVE_MONEY body (12B): LONGLONG lnMoney, DWORD dwNPCID
	uint8 Body[12] = {};
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, ResolvedNpc));
	FMemory::Memcpy(Body + 0, &GoldAmount, 8);
	FMemory::Memcpy(Body + 8, &NpcId, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_STORAGE_SAVE_MONEY, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendStorageDrawMoney(int64 GoldAmount, int32 NpcGlobID)
{
	if (!IsFieldConnected() || GoldAmount <= 0) return false;
	const int32 ResolvedNpc = (NpcGlobID > 0) ? NpcGlobID : (bStorageCardOpen ? 0 : ResolveNearbyLockerNpcGlobID());
	// #pragma pack(1) SNETPC_REQ_STORAGE_DRAW_MONEY body (12B): LONGLONG lnMoney, DWORD dwNPCID
	uint8 Body[12] = {};
	const uint32 NpcId = static_cast<uint32>(FMath::Max(0, ResolvedNpc));
	FMemory::Memcpy(Body + 0, &GoldAmount, 8);
	FMemory::Memcpy(Body + 8, &NpcId, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_STORAGE_DRAW_MONEY, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendStorageOpenCard(int32 InvenPosX, int32 InvenPosY)
{
	if (!IsFieldConnected() || InvenPosX < 0 || InvenPosY < 0) return false;
	// #pragma pack(1) SNETPC_INVEN_STORAGEOPEN body (4B): WORD wPosX, WORD wPosY
	uint8 Body[4] = {};
	const uint16 X = static_cast<uint16>(InvenPosX);
	const uint16 Y = static_cast<uint16>(InvenPosY);
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_INVEN_STORAGEOPEN, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendStorageCloseCard()
{
	bStorageCardOpen = false;
	if (!IsFieldConnected()) return false;
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_INVEN_STORAGECLOSE, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendClubNotice(const FString& NoticeText)
{
	if (!IsConnected()) return false;
	// SNET_CLUB_NOTICE_REQ (427B total): 8B nmg + 419B body (char szNotice[EMCLUB_NOTICE_LEN+1 = 419])
	uint8 Body[419] = {};
	EncodeRanBytes(NoticeText, Body, sizeof(Body));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_NOTICE_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubInviteAnswer(int32 MasterGaeaID, bool bAccept)
{
	if (!IsFieldConnected() || MasterGaeaID < 0) return false;
	// #pragma pack(1) SNET_CLUB_MEMBER_REQ_ANS body (5B): DWORD dwMaster@[0..3], bool bOK@[4]
	uint8 Body[5] = {};
	const uint32 Mid = static_cast<uint32>(MasterGaeaID);
	FMemory::Memcpy(Body + 0, &Mid, 4);
	Body[4] = bAccept ? 1 : 0;
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_MEMBER_REQ_ANS, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendRequestClubMark(int32 ClubID)
{
	if (!IsConnected() || ClubID <= 0) return false;
	// #pragma pack(1) SNET_CLUB_MARK_INFO body (4B): DWORD dwClubID -> AgentServer
	uint8 Body[4] = {};
	const uint32 Cid = static_cast<uint32>(ClubID);
	FMemory::Memcpy(Body + 0, &Cid, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_MARK_INFO, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubMemberDel(int32 MemberCharID)
{
	if (!IsConnected() || MemberCharID <= 0) return false;
	// #pragma pack(1) SNET_CLUB_MEMBER_DEL body (4B): DWORD dwMember -> AgentServer Socket
	uint8 Body[4] = {};
	const uint32 Mid = static_cast<uint32>(MemberCharID);
	FMemory::Memcpy(Body + 0, &Mid, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_MEMBER_DEL, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubAuthorityReq(int32 MemberCharID)
{
	if (!IsConnected() || MemberCharID <= 0) return false;
	// #pragma pack(1) SNET_CLUB_AUTHORITY_REQ body (4B): DWORD dwMember -> AgentServer Socket
	uint8 Body[4] = {};
	const uint32 Mid = static_cast<uint32>(MemberCharID);
	FMemory::Memcpy(Body + 0, &Mid, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_AUTHORITY_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubAuthorityAnswer(bool bOK)
{
	if (!IsConnected()) return false;
	// #pragma pack(1) SNET_CLUB_AUTHORITY_REQ_ANS body (1B): bool bOK -> AgentServer Socket
	uint8 Body[1] = { bOK ? static_cast<uint8>(1) : static_cast<uint8>(0) };
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_AUTHORITY_REQ_ANS, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubMemberNick(const FString& Nick)
{
	if (!IsFieldConnected()) return false;
	// #pragma pack(1) SNET_CLUB_MEMBER_NICK body (33B): char szNick[33] -> MUST route via FieldSocket!
	uint8 Body[33] = {};
	EncodeRanBytes(Nick, Body, sizeof(Body));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_MEMBER_NICK, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubAllianceReq(int32 TargetCharID)
{
	if (!IsConnected() || TargetCharID <= 0) return false;
	// #pragma pack(1) SNET_CLUB_ALLIANCE_REQ body (4B): DWORD dwCharID -> AgentServer Socket
	uint8 Body[4] = {};
	const uint32 Tid = static_cast<uint32>(TargetCharID);
	FMemory::Memcpy(Body + 0, &Tid, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_ALLIANCE_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubAllianceAnswer(int32 ChiefCharID, bool bOK)
{
	if (!IsConnected() || ChiefCharID <= 0) return false;
	// #pragma pack(1) SNET_CLUB_ALLIANCE_REQ_ANS body (5B): DWORD dwChiefCharID, bool bOK -> AgentServer Socket
	uint8 Body[5] = {};
	const uint32 Cid = static_cast<uint32>(ChiefCharID);
	FMemory::Memcpy(Body + 0, &Cid, 4);
	Body[4] = bOK ? 1 : 0;
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_ALLIANCE_REQ_ANS, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubAllianceDel(int32 DelClubID)
{
	if (!IsConnected() || DelClubID <= 0) return false;
	// #pragma pack(1) SNET_CLUB_ALLIANCE_DEL_REQ body (4B): DWORD dwDelClubID -> AgentServer Socket
	uint8 Body[4] = {};
	const uint32 Did = static_cast<uint32>(DelClubID);
	FMemory::Memcpy(Body + 0, &Did, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_ALLIANCE_DEL_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubAllianceSec()
{
	if (!IsConnected()) return false;
	// #pragma pack(1) SNET_CLUB_ALLIANCE_SEC_REQ (8B header-only -> AgentServer Socket)
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_ALLIANCE_SEC_REQ, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendClubAllianceDis()
{
	if (!IsConnected()) return false;
	// #pragma pack(1) SNET_CLUB_ALLIANCE_DIS_REQ (8B header-only -> AgentServer Socket)
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_ALLIANCE_DIS_REQ, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendClubGetStorage()
{
	if (!IsFieldConnected()) return false;
	// GLContrlClubMsg.h: SNET_CLUB_GETSTORAGE (8B header only -> FieldSocket)
	SetStatus(TEXT("Requesting Club Storage..."));
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_GETSTORAGE, nullptr, 0);
}

bool URanNetBridgeSubsystem::SendClubStorageToHold(int32 Channel, int32 PosX, int32 PosY)
{
	if (!IsFieldConnected() || Channel < 0 || PosX < 0 || PosY < 0) return false;
#pragma pack(push, 1)
	struct FRanClubStorageSlotBody
	{
		uint32 DwChannel;
		uint16 WPosX;
		uint16 WPosY;
	};
#pragma pack(pop)
	static_assert(sizeof(FRanClubStorageSlotBody) == 8, "SNET_CLUB_STORAGE_TO_HOLD body must be 8 bytes");
	FRanClubStorageSlotBody Body = {};
	Body.DwChannel = static_cast<uint32>(Channel);
	Body.WPosX = static_cast<uint16>(PosX);
	Body.WPosY = static_cast<uint16>(PosY);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_STORAGE_TO_HOLD, reinterpret_cast<const uint8*>(&Body), sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubStorageExHold(int32 Channel, int32 PosX, int32 PosY)
{
	if (!IsFieldConnected() || Channel < 0 || PosX < 0 || PosY < 0) return false;
#pragma pack(push, 1)
	struct FRanClubStorageExHoldBody
	{
		uint32 DwChannel;
		uint16 WPosX;
		uint16 WPosY;
	};
#pragma pack(pop)
	static_assert(sizeof(FRanClubStorageExHoldBody) == 8, "SNET_CLUB_STORAGE_EX_HOLD body must be 8 bytes");
	FRanClubStorageExHoldBody Body = {};
	Body.DwChannel = static_cast<uint32>(Channel);
	Body.WPosX = static_cast<uint16>(PosX);
	Body.WPosY = static_cast<uint16>(PosY);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_STORAGE_EX_HOLD, reinterpret_cast<const uint8*>(&Body), sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubHoldToStorage(int32 Channel, int32 PosX, int32 PosY)
{
	if (!IsFieldConnected() || Channel < 0 || PosX < 0 || PosY < 0) return false;
#pragma pack(push, 1)
	struct FRanClubHoldToStorageBody
	{
		uint32 DwChannel;
		uint16 WPosX;
		uint16 WPosY;
	};
#pragma pack(pop)
	static_assert(sizeof(FRanClubHoldToStorageBody) == 8, "SNET_CLUB_HOLD_TO_STORAGE body must be 8 bytes");
	FRanClubHoldToStorageBody Body = {};
	Body.DwChannel = static_cast<uint32>(Channel);
	Body.WPosX = static_cast<uint16>(PosX);
	Body.WPosY = static_cast<uint16>(PosY);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_HOLD_TO_STORAGE, reinterpret_cast<const uint8*>(&Body), sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubStorageSplit(int32 Channel, int32 PosX, int32 PosY, int32 SplitNum)
{
	if (!IsFieldConnected() || Channel < 0 || PosX < 0 || PosY < 0 || SplitNum <= 0) return false;
#pragma pack(push, 1)
	struct FRanClubStorageSplitBody
	{
		uint32 DwChannel;
		uint16 WPosX;
		uint16 WPosY;
		uint16 WSplit;
	};
#pragma pack(pop)
	static_assert(sizeof(FRanClubStorageSplitBody) == 10, "SNET_CLUB_STORAGE_SPLIT body must be 10 bytes");
	FRanClubStorageSplitBody Body = {};
	Body.DwChannel = static_cast<uint32>(Channel);
	Body.WPosX = static_cast<uint16>(PosX);
	Body.WPosY = static_cast<uint16>(PosY);
	Body.WSplit = static_cast<uint16>(SplitNum);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_STORAGE_SPLIT, reinterpret_cast<const uint8*>(&Body), sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubStorageSaveMoney(int64 GoldAmount)
{
	if (!IsFieldConnected() || GoldAmount <= 0) return false;
#pragma pack(push, 1)
	struct FRanClubStorageMoneyBody
	{
		int64 LnMoney;
	};
#pragma pack(pop)
	static_assert(sizeof(FRanClubStorageMoneyBody) == 8, "SNET_CLUB_STORAGE_SAVE_MONEY body must be 8 bytes");
	FRanClubStorageMoneyBody Body = { GoldAmount };
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_STORAGE_SAVE_MONEY, reinterpret_cast<const uint8*>(&Body), sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubStorageDrawMoney(int64 GoldAmount)
{
	if (!IsFieldConnected() || GoldAmount <= 0) return false;
#pragma pack(push, 1)
	struct FRanClubStorageMoneyBody
	{
		int64 LnMoney;
	};
#pragma pack(pop)
	static_assert(sizeof(FRanClubStorageMoneyBody) == 8, "SNET_CLUB_STORAGE_DRAW_MONEY body must be 8 bytes");
	FRanClubStorageMoneyBody Body = { GoldAmount };
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUB_STORAGE_DRAW_MONEY, reinterpret_cast<const uint8*>(&Body), sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubSubMaster(int32 MemberCharID, int32 AuthorityFlags)
{
	if (!IsConnected() || MemberCharID <= 0) return false;
#pragma pack(push, 1)
	struct FRanClubSubMasterBody
	{
		uint32 DwCharID;
		uint32 DwFlags;
	};
#pragma pack(pop)
	static_assert(sizeof(FRanClubSubMasterBody) == 8, "SNET_CLUB_SUBMASTER body must be 8 bytes");
	FRanClubSubMasterBody Body = {};
	Body.DwCharID = static_cast<uint32>(MemberCharID);
	Body.DwFlags = static_cast<uint32>(FMath::Max(0, AuthorityFlags));
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_CLUB_SUBMASTER, reinterpret_cast<const uint8*>(&Body), sizeof(Body));
}

TArray<FRanStorageItemInfo> URanNetBridgeSubsystem::GetCachedClubStorageItems(int32 Channel) const
{
	if (Channel >= 0)
	{
		if (const TArray<FRanStorageItemInfo>* Found = CachedClubStorageByChannel.Find(Channel))
		{
			return *Found;
		}
		return TArray<FRanStorageItemInfo>();
	}
	TArray<FRanStorageItemInfo> All;
	for (const auto& Pair : CachedClubStorageByChannel)
	{
		All.Append(Pair.Value);
	}
	return All;
}

void URanNetBridgeSubsystem::UpsertCachedClubStorageItem(const FRanStorageItemInfo& Item)
{
	TArray<FRanStorageItemInfo>& List = CachedClubStorageByChannel.FindOrAdd(Item.Channel);
	for (FRanStorageItemInfo& Existing : List)
	{
		if (Existing.PosX == Item.PosX && Existing.PosY == Item.PosY)
		{
			Existing = Item;
			return;
		}
	}
	List.Add(Item);
}

void URanNetBridgeSubsystem::RemoveCachedClubStorageItem(int32 Channel, int32 PosX, int32 PosY)
{
	if (TArray<FRanStorageItemInfo>* List = CachedClubStorageByChannel.Find(Channel))
	{
		List->RemoveAll([PosX, PosY](const FRanStorageItemInfo& Entry)
		{
			return Entry.PosX == PosX && Entry.PosY == PosY;
		});
	}
}

bool URanNetBridgeSubsystem::SendTradeRemoveItem(int32 TradePosX, int32 TradePosY)
{
	if (!IsFieldConnected() || TradePosX < 0 || TradePosY < 0) return false;
	// #pragma pack(1) SNET_TRADE_ITEM_REMOVE body (4B): WORD wPosX, WORD wPosY
	uint8 Body[4] = {};
	const uint16 TX = static_cast<uint16>(TradePosX);
	const uint16 TY = static_cast<uint16>(TradePosY);
	FMemory::Memcpy(Body + 0, &TX, 2);
	FMemory::Memcpy(Body + 2, &TY, 2);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TRADE_ITEM_REMOVE, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPartyTransferLeader(int32 PartyID, int32 TargetGaeaID)
{
	if (!IsConnected() || PartyID < 0 || TargetGaeaID < 0) return false;
	// SNET_PARTY_AUTHORITY body (8B): DWORD dwPartyID, DWORD dwGaeaID -> AgentServer
	uint8 Body[8] = {};
	const uint32 PID = static_cast<uint32>(PartyID);
	const uint32 GID = static_cast<uint32>(TargetGaeaID);
	FMemory::Memcpy(Body + 0, &PID, 4);
	FMemory::Memcpy(Body + 4, &GID, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_PARTY_AUTHORITY, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPetUseCard(int32 PosX, int32 PosY, bool bCheckDelay)
{
	if (!IsFieldConnected() || PosX < 0 || PosY < 0) return false;
	// #pragma pack(1) SNETPET_REQ_USEPETCARD body (8B): WORD wPosX, WORD wPosY, BOOL bCheckDelay
	uint8 Body[8] = {};
	const uint16 X = static_cast<uint16>(PosX);
	const uint16 Y = static_cast<uint16>(PosY);
	const int32 DelayFlag = bCheckDelay ? 1 : 0;
	FMemory::Memcpy(Body + 0, &X, 2);
	FMemory::Memcpy(Body + 2, &Y, 2);
	FMemory::Memcpy(Body + 4, &DelayFlag, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_PET_REQ_USECARD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPetUnuseCard(int32 PetGUID, int32 PetID)
{
	if (!IsFieldConnected()) return false;
	const int32 UseGUID = (PetGUID >= 0) ? PetGUID : ActivePetGUID;
	const int32 UsePetID = (PetID >= 0) ? PetID : ActivePetID;
	if (UseGUID < 0) return false;

	// #pragma pack(1) SNETPET_REQ_UNUSEPETCARD body (8B): DWORD dwGUID, DWORD dwPetID
	uint8 Body[8] = {};
	const uint32 G = static_cast<uint32>(UseGUID);
	const uint32 P = static_cast<uint32>(FMath::Max(0, UsePetID));
	FMemory::Memcpy(Body + 0, &G, 4);
	FMemory::Memcpy(Body + 4, &P, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_PET_REQ_UNUSECARD, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPetGoto(FVector CurRanPos, FVector TarRanPos, int32 MoveFlag)
{
	if (!IsFieldConnected() || ActivePetGUID < 0) return false;
	// #pragma pack(1) SNETPET_REQ_GOTO body (32B): dwGUID(4), vCurPos(12), vTarPos(12), dwFlag(4)
	uint8 Body[32] = {};
	const uint32 G = static_cast<uint32>(ActivePetGUID);
	const float CX = static_cast<float>(CurRanPos.X), CY = static_cast<float>(CurRanPos.Y), CZ = static_cast<float>(CurRanPos.Z);
	const float TX = static_cast<float>(TarRanPos.X), TY = static_cast<float>(TarRanPos.Y), TZ = static_cast<float>(TarRanPos.Z);
	const uint32 Flag = static_cast<uint32>(MoveFlag);
	FMemory::Memcpy(Body + 0, &G, 4);
	FMemory::Memcpy(Body + 4, &CX, 4); FMemory::Memcpy(Body + 8, &CY, 4); FMemory::Memcpy(Body + 12, &CZ, 4);
	FMemory::Memcpy(Body + 16, &TX, 4); FMemory::Memcpy(Body + 20, &TY, 4); FMemory::Memcpy(Body + 24, &TZ, 4);
	FMemory::Memcpy(Body + 28, &Flag, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_PET_REQ_GOTO, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPetStop(FVector CurRanPos, int32 MoveFlag, bool bStopAttack)
{
	if (!IsFieldConnected() || ActivePetGUID < 0) return false;
	// #pragma pack(1) SNETPET_REQ_STOP body (21B): dwGUID(4), dwFlag(4), vPos(12), bStopAttack(1)
	uint8 Body[21] = {};
	const uint32 G = static_cast<uint32>(ActivePetGUID);
	const uint32 Flag = static_cast<uint32>(MoveFlag);
	const float X = static_cast<float>(CurRanPos.X), Y = static_cast<float>(CurRanPos.Y), Z = static_cast<float>(CurRanPos.Z);
	FMemory::Memcpy(Body + 0, &G, 4);
	FMemory::Memcpy(Body + 4, &Flag, 4);
	FMemory::Memcpy(Body + 8, &X, 4); FMemory::Memcpy(Body + 12, &Y, 4); FMemory::Memcpy(Body + 16, &Z, 4);
	Body[20] = bStopAttack ? 1 : 0;
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_PET_REQ_STOP, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPetGetRightOfItemA(bool bEnable)
{
	if (!IsFieldConnected() || ActivePetGUID < 0) return false;
	// #pragma pack(1) SNETPET_REQ_GETRIGHTOFITEM_A body (8B): dwGUID(4), emSkill(4: 0=NONE, 1=GETALL etc.)
	uint8 Body[8] = {};
	const uint32 G = static_cast<uint32>(ActivePetGUID);
	const int32 SkillVal = bEnable ? 1 : 0;
	FMemory::Memcpy(Body + 0, &G, 4);
	FMemory::Memcpy(Body + 4, &SkillVal, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_PET_GETRIGHTOFITEM_A, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendPetGetRightOfItemB(bool bEnable)
{
	if (!IsFieldConnected() || ActivePetGUID < 0) return false;
	uint8 Body[8] = {};
	const uint32 G = static_cast<uint32>(ActivePetGUID);
	const int32 SkillVal = bEnable ? 1 : 0;
	FMemory::Memcpy(Body + 0, &G, 4);
	FMemory::Memcpy(Body + 4, &SkillVal, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_PET_GETRIGHTOFITEM_B, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTyrannyLateJoin(int32 CharID, int32 Level)
{
	if (!IsConnected()) return false;
	const int32 ResolvedCharID = (CharID > 0) ? CharID : LocalCharID;
	if (ResolvedCharID <= 0) return false;

	// #pragma pack(1) SNETPC_TYRANNY_C2A_LATE_JOIN_REQ (142B total -> 134B body):
	// [0..3] DWORD dwCharID, [4..5] WORD wLevel, [6..133] char szHASH[128]
	uint8 Body[134] = {};
	const uint32 CID = static_cast<uint32>(ResolvedCharID);
	const uint16 Lv = static_cast<uint16>(FMath::Clamp(Level, 1, 999));
	FMemory::Memcpy(Body + 0, &CID, 4);
	FMemory::Memcpy(Body + 4, &Lv, 2);

	const FString HashStr = MakeTyrannyHash(ResolvedCharID);
	FTCHARToUTF8 HashUtf8(*HashStr);
	const int32 HashLen = FMath::Min(HashUtf8.Length(), 127);
	if (HashLen > 0) FMemory::Memcpy(Body + 6, HashUtf8.Get(), HashLen);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_TYRANNY_C2A_LATE_JOIN_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTyrannyRejoin()
{
	if (!IsConnected() || LocalCharID <= 0) return false;
	uint8 Body[4] = {};
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Body, &CID, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_TYRANNY_A2C_REJOIN_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTyrannyMapExit()
{
	if (!IsConnected() || LocalCharID <= 0) return false;
	uint8 Body[4] = {};
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Body, &CID, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_TYRANNY_C2A_MAPEXIT_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTyrannyRevive()
{
	if (!IsFieldConnected() || LocalCharID <= 0) return false;
	uint8 Body[4] = {};
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Body, &CID, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TYRANNY_C2F_REVIVE_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTyrannyTowerInfoReq()
{
	if (!IsConnected() || LocalCharID <= 0) return false;
	uint8 Body[4] = {};
	const uint32 CID = static_cast<uint32>(LocalCharID);
	FMemory::Memcpy(Body, &CID, 4);
	return SendGarbageWrappedPacket(Socket, GarbageIndex, RAN_MSG_GCTRL_TYRANNY_C2A_TOWER_INFO_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTyrannyRankingReq(int32 MapID)
{
	if (!IsFieldConnected()) return false;
	uint8 Body[4] = {};
	const uint32 MID = (MapID >= 0) ? static_cast<uint32>(MapID) : 0xFFFFFFFFu;
	FMemory::Memcpy(Body, &MID, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TYRANNY_C2F_RANKING_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendTyrannyClubRankingReq(int32 MapID)
{
	if (!IsFieldConnected()) return false;
	uint8 Body[4] = {};
	const uint32 MID = (MapID >= 0) ? static_cast<uint32>(MapID) : 0xFFFFFFFFu;
	FMemory::Memcpy(Body, &MID, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_TYRANNY_C2F_CLUB_RANKING_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubWarRankingReq(int32 MapID)
{
	if (!IsFieldConnected()) return false;
	uint8 Body[4] = {};
	const uint32 MID = (MapID >= 0) ? static_cast<uint32>(MapID) : 0xFFFFFFFFu;
	FMemory::Memcpy(Body, &MID, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUBWAR_C2F_RANKING_REQ, Body, sizeof(Body));
}

bool URanNetBridgeSubsystem::SendClubWarClubRankingReq(int32 MapID)
{
	if (!IsFieldConnected()) return false;
	uint8 Body[4] = {};
	const uint32 MID = (MapID >= 0) ? static_cast<uint32>(MapID) : 0xFFFFFFFFu;
	FMemory::Memcpy(Body, &MID, 4);
	return SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_CLUBWAR_C2F_CLUB_RANKING_REQ, Body, sizeof(Body));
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
	// NET_HEARTBEAT_CLIENT_ANS: NET_MSG_GENERIC (8) + szEnCrypt[13] + 3B struct padding = 24 bytes (16-byte body)
	uint8 Body[16] = {};
	if (!bToField && !EncryptKey.IsEmpty())
	{
		TeaEncryptField(reinterpret_cast<char*>(EncryptKeyHeartBytes), 13);
		EncryptKeyHeartBytes[12] = 0;
		FMemory::Memcpy(Body, EncryptKeyHeartBytes, 13);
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
	CheckHoldActionTimeout();
	TickPhaseGState(DeltaTime);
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
		FMemory::Memzero(EncryptKeyHeartBytes, sizeof(EncryptKeyHeartBytes));
		FMemory::Memcpy(EncryptKeyHeartBytes, KeyBuf, KeyLen);
		EncryptKeyHeartBytes[12] = 0;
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
		bool bPackedLobby = false;
		if (ClassVal == 0 && DLen >= 80)
		{
			bPackedLobby = true;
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

		// Extract PutOnItems[0..19] sNativeID (wMainID, wSubID) — expanded from 16 to 20 slots so SLOT_VEHICLE(13) & SLOT_WING(19) resolve in CharSelect
		Info.PutOnMainIDs.Init(-1, 20);
		Info.PutOnSubIDs.Init(-1, 20);
		const int32 PutOnStart = bPackedLobby
			? ((DLen >= 92 + 16 * 44) ? 92 : -1)
			: ((DLen >= 104 + 16 * 48) ? 104 : ((DLen >= 92 + 16 * 44) ? 92 : -1));
		const int32 ItemStride = (PutOnStart == 104) ? 48 : 44;
		if (PutOnStart > 0)
		{
			for (int32 s = 0; s < 20; ++s)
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
		const FString ParsedUserId = DecodeRanBytes(PacketData + 8, 20);
		if (!ParsedUserId.IsEmpty())
		{
			LocalUserID = ParsedUserId;
		}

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

			uint32 CharIdVal = 0, ClassVal = 0, SkillPt = 0, ContribPt = 0, ActivityPt = 0;
			int32 BrightVal = 0, LivingVal = 0;
			uint16 SchoolVal = 0, HairVal = 0, HairColorVal = 0, FaceVal = 0, LvVal = 1, StatsPt = 0, APVal = 0, DPVal = 0, PAVal = 0, SAVal = 0, MAVal = 0, PKVal = 0;
			uint16 StatsArr[6] = { 0 };
			int64 MoneyVal = 0, ExpNowVal = 0, ExpMaxVal = 0;

			FMemory::Memcpy(&CharIdVal, CD + 76, 4);
			FMemory::Memcpy(&ClassVal, CD + 120, 4);
			FMemory::Memcpy(&SchoolVal, CD + 124, 2);
			FMemory::Memcpy(&HairVal, CD + 128, 2);
			FMemory::Memcpy(&HairColorVal, CD + 130, 2);
			FMemory::Memcpy(&FaceVal, CD + 132, 2);
			FMemory::Memcpy(&BrightVal, CD + 136, 4);
			FMemory::Memcpy(&LivingVal, CD + 140, 4);
			FMemory::Memcpy(&LvVal, CD + 144, 2);
			FMemory::Memcpy(&MoneyVal, CD + 152, 8);
			FMemory::Memcpy(StatsArr, CD + 240, 12);
			FMemory::Memcpy(&StatsPt, CD + 252, 2);
			FMemory::Memcpy(&APVal, CD + 254, 2);
			FMemory::Memcpy(&DPVal, CD + 256, 2);
			FMemory::Memcpy(&PAVal, CD + 258, 2);
			FMemory::Memcpy(&SAVal, CD + 260, 2);
			FMemory::Memcpy(&MAVal, CD + 262, 2);
			FMemory::Memcpy(&ExpNowVal, CD + 264, 8);
			FMemory::Memcpy(&ExpMaxVal, CD + 272, 8);
			FMemory::Memcpy(&SkillPt, CD + 288, 4);
			if (PacketSize >= 53 + 412)
			{
				FMemory::Memcpy(&PKVal, CD + 322, 2);
				FMemory::Memcpy(&ContribPt, CD + 404, 4);
				FMemory::Memcpy(&ActivityPt, CD + 408, 4);
			}
			if (PacketSize >= 53 + 474)
			{
				uint32 MmrVal = 0;
				FMemory::Memcpy(&MmrVal, CD + 468, 4);
				Prof.MMR = static_cast<int32>(MmrVal);
				Prof.bRankName = (CD[472] != 0);
				Prof.bRankMark = (CD[473] != 0);
			}

			if (CharIdVal > 0)
			{
				LocalCharID = static_cast<int32>(CharIdVal);
			}
			Prof.CharID = LocalCharID;
			Prof.ClassFlags = static_cast<int32>(ClassVal);
			Prof.School = static_cast<int32>(SchoolVal);
			Prof.HairIdx = static_cast<int32>(HairVal);
			Prof.FaceIdx = static_cast<int32>(FaceVal);
			Prof.HairColor = static_cast<int32>(HairColorVal);
			Prof.Bright = BrightVal;
			Prof.Living = LivingVal;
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
			Prof.PA = PAVal;
			Prof.SA = SAVal;
			Prof.MA = MAVal;
			Prof.PKCount = PKVal;
			Prof.ContributionPoint = static_cast<int32>(ContribPt);
			Prof.ActivityPoint = static_cast<int32>(ActivityPt);
			Prof.ExpNow = ExpNowVal;
			Prof.ExpMax = (ExpMaxVal > 0) ? ExpMaxVal : 0;
			{
				const bool bIs2nd = (Prof.ClassFlags & 0x0030) != 0;
				const int64 TableExpMax = GetExpMaxForLevel(Prof.Level, bIs2nd);
				if (TableExpMax > 0 && (ExpMaxVal <= 0 || Prof.ExpMax <= 100 || LastSyncedExpLevel != Prof.Level))
				{
					Prof.ExpMax = TableExpMax;
				}
				LocalCharProfile = Prof;
				LastSyncedExpLevel = Prof.Level;
			}

			// Phase B M1B: parse SCHARDATA m_tPREMIUM, m_bPREMIUM, m_tSTORAGE[3], m_bSTORAGE[3], m_szNick[33]
			int64 PremiumTime = 0;
			FMemory::Memcpy(&PremiumTime, CD + 8, 8);
			const bool bPremFlag = (CD[16] != 0);
			int64 StorageTime[3] = { 0, 0, 0 };
			FMemory::Memcpy(&StorageTime[0], CD + 40, 8);
			FMemory::Memcpy(&StorageTime[1], CD + 48, 8);
			FMemory::Memcpy(&StorageTime[2], CD + 56, 8);
			const bool bStorageFlag[3] = { CD[64] != 0, CD[65] != 0, CD[66] != 0 };
			const int64 NowUnix = FDateTime::UtcNow().ToUnixTimestamp();
			const bool bPremActive = bPremFlag || (PremiumTime > NowUnix);
			bStorageChannelUnlocked[0] = true;
			bStorageChannelUnlocked[1] = bStorageFlag[0] || (StorageTime[0] > NowUnix);
			bStorageChannelUnlocked[2] = bStorageFlag[1] || (StorageTime[1] > NowUnix);
			bStorageChannelUnlocked[3] = bStorageFlag[2] || (StorageTime[2] > NowUnix);
			bStorageChannelUnlocked[4] = bPremActive;
			ClubMyNickName = DecodeRanBytes(CD + 196, 33);

			UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CHAR_PROFILE: Name='%s' Lv=%d School=%d POW=%d STR=%d SPI=%d DEX=%d STM=%d StatPt=%d SkillPt=%d Money=%lld Prem=%d StorageCh3=%d StorageCh4=%d"),
				*Prof.CharName, Prof.Level, Prof.School, Prof.Pow, Prof.Str, Prof.Spi, Prof.Dex, Prof.Sta, Prof.StatsPoint, Prof.SkillPoint, Prof.Money,
				bPremActive ? 1 : 0, bStorageChannelUnlocked[3] ? 1 : 0, bStorageChannelUnlocked[4] ? 1 : 0);
			OnCharProfileReceived.Broadcast(Prof);

			if (PacketSize >= 53 + 648)
			{
				ParseCharJoinPhaseGFields(CD, PacketSize - 53);
			}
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
				if (QuickBase + 234 <= PacketSize)
				{
					uint32 NumQProc = 0, NumQEnd = 0, NumCharge = 0;
					FMemory::Memcpy(&NumQProc, PacketData + QuickBase + 222, 4);
					FMemory::Memcpy(&NumQEnd, PacketData + QuickBase + 226, 4);
					FMemory::Memcpy(&NumCharge, PacketData + QuickBase + 230, 4);
					LastCharJoinNumQuestProc = static_cast<int32>(NumQProc);
					LastCharJoinNumQuestEnd = static_cast<int32>(NumQEnd);
					LastCharJoinNumChargeItem = static_cast<int32>(NumCharge);
				}
				bQuickbarSyncedFromServer = true;

				UE_LOG(LogRanNetBridge, Display,
					TEXT("[RanNetBridge] CHARJOIN_QUICKBAR: Size=%d QuickBase=%d ActiveSlot=%u NumInven=%u NumSkill=%u QProc=%d QEnd=%d Charge=%d BoundSkills=%d BoundActions=%d"),
					PacketSize, QuickBase, ActiveSlot, NumInven, NumSkill, LastCharJoinNumQuestProc, LastCharJoinNumQuestEnd, LastCharJoinNumChargeItem, BoundSkills, BoundActions);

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
		// #pragma pack(1) SNETLOBBY_CHARPUTON_EX (92B): [0..7]=nmg, [8..11]=int nSlot, [12..91]=SITEMCUSTOM(80B)
		int32 SlotIdx = -1;
		FMemory::Memcpy(&SlotIdx, PacketData + 8, 4);
		FRanPutOnItemInfo PutOn;
		PutOn.SlotIndex = SlotIdx;
		if (PacketSize >= 92)
		{
			DecodeSItemCustom80(PacketData + 12, PutOn);
		}
		else
		{
			uint16 MID = 0xFFFF, SID = 0xFFFF;
			FMemory::Memcpy(&MID, PacketData + 12, 2);
			FMemory::Memcpy(&SID, PacketData + 14, 2);
			if (MID != 0xFFFF && SID != 0xFFFF)
			{
				PutOn.MainID = MID;
				PutOn.SubID = SID;
			}
		}

		if (SlotIdx == 20 && PutOn.IsValid())
		{
			FRanInvenItemInfo HoldDecoded;
			HoldDecoded.PosX = 0;
			HoldDecoded.PosY = 0;
			if (PacketSize >= 92)
			{
				DecodeSItemCustom80(PacketData + 12, HoldDecoded);
			}
			else
			{
				HoldDecoded.MainID = PutOn.MainID;
				HoldDecoded.SubID = PutOn.SubID;
				HoldDecoded.TurnNum = PutOn.TurnNum;
			}
			UpdateCachedHoldItem(HoldDecoded, true);
		}
		if (SlotIdx >= 0 && SlotIdx < 20)
		{
			if (EquippedPutOnItems.IsValidIndex(SlotIdx))
			{
				EquippedPutOnItems[SlotIdx] = PutOn;
			}
			if (PutOn.IsValid())
			{
				OnPutOnItemReceived.Broadcast(SlotIdx, PutOn.MainID, PutOn.SubID);
				OnPutOnItemInfoUpdated.Broadcast(SlotIdx, PutOn);
			}
			else
			{
				OnPutOnItemReleased.Broadcast(SlotIdx);
			}
		}
		else if (SlotIdx >= 20 && SlotIdx < 24 && PutOn.IsValid())
		{
			OnPutOnItemReceived.Broadcast(SlotIdx, PutOn.MainID, PutOn.SubID);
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
		CachedLearnedSkillsMap.Reset();
		for (const FRanSkillInfo& S : Skills)
		{
			CachedLearnedSkillsMap.Add(MakeNativeKey(S.MainID, S.SubID), S);
		}
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] LOBBY_CHAR_SKILL: %d learned skill(s) received"), Skills.Num());
		if (Skills.Num() > 0)
		{
			OnSkillsReceived.Broadcast(Skills);
		}
	}
	else if (MsgType == RAN_MSG_LOBBY_CHAR_ITEM && PacketSize >= 50)
	{
		// SNETLOBBY_INVENITEM (104B): [8..9]=wPosX, [10..11]=wPosY, [12..15]=align pad, [16..95]=SITEMCUSTOM(80B)
		uint16 PosX = 0, PosY = 0;
		FMemory::Memcpy(&PosX, PacketData + 8, 2);
		FMemory::Memcpy(&PosY, PacketData + 10, 2);
		if (PosX < 64 && PosY < 64)
		{
			FRanInvenItemInfo Item;
			Item.PosX = PosX;
			Item.PosY = PosY;
			if (PacketSize >= 96)
			{
				DecodeSItemCustom80(PacketData + 16, Item);
			}
			else
			{
				uint16 MainID = 0xFFFF, SubID = 0xFFFF, TurnNum = 1;
				FMemory::Memcpy(&MainID, PacketData + 16, 2);
				FMemory::Memcpy(&SubID, PacketData + 18, 2);
				FMemory::Memcpy(&TurnNum, PacketData + 48, 2);
				Item.MainID = (MainID != 0xFFFF && SubID != 0xFFFF) ? static_cast<int32>(MainID) : -1;
				Item.SubID = (MainID != 0xFFFF && SubID != 0xFFFF) ? static_cast<int32>(SubID) : -1;
				Item.TurnNum = FMath::Max<int32>(TurnNum, 1);
			}
			if (Item.MainID >= 0 && Item.SubID >= 0)
			{
				UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] LOBBY_CHAR_ITEM: Slot(%u,%u) Item=(%d,%d) x%d Dmg+%d Def+%d"),
					PosX, PosY, Item.MainID, Item.SubID, Item.TurnNum, Item.cDAMAGE, Item.cDEFENSE);
				UpsertCachedInventoryItem(Item);
				OnInvenItemReceived.Broadcast(Item);
			}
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
				OnInvenItemRemoved.Broadcast(static_cast<int32>(PosX), static_cast<int32>(PosY));
			}
			else if (FRanInvenItemInfo* Found = CachedInventory.Find(MakeNativeKey(PosX, PosY)))
			{
				Found->TurnNum = TurnNum;
			}
			OnDrugCountUpdated.Broadcast(PosX, PosY, TurnNum);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_PUTON_DRUG_UPDATE && PacketSize >= 14)
	{
		// SNETPC_PUTON_DRUG_UPDATE (14B): [8..11]=EMSLOT emSlot, [12..13]=WORD wTurnNum
		int32 SlotIdx = -1;
		uint16 TurnNum = 0;
		FMemory::Memcpy(&SlotIdx, PacketData + 8, 4);
		FMemory::Memcpy(&TurnNum, PacketData + 12, 2);
		if (SlotIdx == 20)
		{
			if (TurnNum == 0)
			{
				ClearCachedHoldItem(true);
			}
			else
			{
				HoldTurnNum = static_cast<int32>(TurnNum);
				CachedHoldItem.TurnNum = static_cast<int32>(TurnNum);
				OnHoldItemUpdated.Broadcast(bHasHoldItem, CachedHoldItem);
			}
		}
		else if (SlotIdx >= 0 && SlotIdx < 20 && EquippedPutOnItems.IsValidIndex(SlotIdx))
		{
			EquippedPutOnItems[SlotIdx].TurnNum = static_cast<int32>(TurnNum);
			OnPutOnItemInfoUpdated.Broadcast(SlotIdx, EquippedPutOnItems[SlotIdx]);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_INVEN_INSERT && PacketSize >= 109)
	{
		// SNETPC_INVEN_INSERT (109B): [8..9]=wPosX, [10..11]=wPosY, [16..95]=SITEMCUSTOM(80B), [104..107]=BOOL bVietnamInven
		uint16 PosX = 0, PosY = 0;
		int32 bVietnamInven = 0;
		FMemory::Memcpy(&PosX, PacketData + 8, 2);
		FMemory::Memcpy(&PosY, PacketData + 10, 2);
		FMemory::Memcpy(&bVietnamInven, PacketData + 104, 4);
		if (bVietnamInven == 0 && PosX < 64 && PosY < 64)
		{
			FRanInvenItemInfo Item;
			Item.PosX = PosX;
			Item.PosY = PosY;
			DecodeSItemCustom80(PacketData + 16, Item);
			if (Item.MainID >= 0 && Item.SubID >= 0)
			{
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
		// SNETPC_INVEN_DEL_AND_INSERT (112B): [8..9]=wDelX, [10..11]=wDelY, [12..15]=BOOL bVietnamInven, [16..111]=SINVENITEM ([16..17]=InsX, [18..19]=InsY, [24..103]=SITEMCUSTOM 80B)
		uint16 DelX = 0, DelY = 0, InsX = 0, InsY = 0;
		int32 bVietnamInven = 0;
		FMemory::Memcpy(&DelX, PacketData + 8, 2);
		FMemory::Memcpy(&DelY, PacketData + 10, 2);
		FMemory::Memcpy(&bVietnamInven, PacketData + 12, 4);
		FMemory::Memcpy(&InsX, PacketData + 16, 2);
		FMemory::Memcpy(&InsY, PacketData + 18, 2);
		if (bVietnamInven == 0)
		{
			RemoveCachedInventoryItem(DelX, DelY);
			OnInvenItemRemoved.Broadcast(static_cast<int32>(DelX), static_cast<int32>(DelY));
			if (InsX < 64 && InsY < 64)
			{
				FRanInvenItemInfo Item;
				Item.PosX = InsX;
				Item.PosY = InsY;
				DecodeSItemCustom80(PacketData + 24, Item);
				if (Item.MainID >= 0 && Item.SubID >= 0)
				{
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
	}
	else if (MsgType == RAN_MSG_GCTRL_INVEN_ITEM_UPDATE && PacketSize >= 97)
	{
		// SNET_INVEN_ITEM_UPDATE (97B): [8..9]=wPosX, [10..11]=wPosY, [12..91]=SITEMCUSTOM(80B), [92..95]=BOOL bVietnamInven, [96]=bool bChangeID
		uint16 PosX = 0, PosY = 0, TurnNum = 0;
		int32 bVietnamInven = 0;
		FMemory::Memcpy(&PosX, PacketData + 8, 2);
		FMemory::Memcpy(&PosY, PacketData + 10, 2);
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
				FRanInvenItemInfo Item;
				Item.PosX = PosX;
				Item.PosY = PosY;
				DecodeSItemCustom80(PacketData + 12, Item);
				if (Item.MainID >= 0 && Item.SubID >= 0)
				{
					UpsertCachedInventoryItem(Item);
					OnInvenItemReceived.Broadcast(Item);
				}
			}
			else
			{
				DecodeSItemCustom80(PacketData + 12, *Existing);
				Existing->PosX = PosX;
				Existing->PosY = PosY;
				OnInvenItemReceived.Broadcast(*Existing);
				OnDrugCountUpdated.Broadcast(static_cast<int32>(PosX), static_cast<int32>(PosY), static_cast<int32>(Existing->TurnNum));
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
			ClearCachedHoldItem(true);
			if (ActionBindState == ERanActionBindState::AwaitingActionFBAndRelease)
			{
				bGotHoldRelease = true;
				TryCompleteActionBind();
			}
			if (HoldActionMode == ERanHoldActionMode::NpcSell && HoldPendingStep == 2)
			{
				HoldActionMode = ERanHoldActionMode::None;
				HoldPendingStep = 0;
				PendingHoldOrigPosX = -1;
				PendingHoldOrigPosY = -1;
				PendingSellNpcMainID = -1;
				PendingSellNpcSubID = -1;
				PendingSellNpcGlobID = 0;
				const FString Msg = TEXT("[Shop] ขายไอเท็มให้ NPC สำเร็จ");
				SetStatus(Msg);
				OnNpcSellResult.Broadcast(true, Msg);
			}
			else if (HoldActionMode == ERanHoldActionMode::StorageDeposit && HoldPendingStep == 2)
			{
				HoldActionMode = ERanHoldActionMode::None;
				HoldPendingStep = 0;
				PendingHoldOrigPosX = -1;
				PendingHoldOrigPosY = -1;
				PendingStorageChannel = 0;
				PendingStoragePosX = -1;
				PendingStoragePosY = -1;
				PendingStorageNpcGlobID = 0;
				const FString Msg = TEXT("[Storage] ฝากไอเท็มเข้าคลังสำเร็จ");
				SetStatus(Msg);
				OnQuickbarNotice.Broadcast(Msg);
			}
			else if (HoldActionMode == ERanHoldActionMode::StorageWithdraw && HoldPendingStep == 2)
			{
				HoldActionMode = ERanHoldActionMode::None;
				HoldPendingStep = 0;
				PendingHoldOrigPosX = -1;
				PendingHoldOrigPosY = -1;
				PendingStorageChannel = 0;
				PendingStoragePosX = -1;
				PendingStoragePosY = -1;
				PendingStorageNpcGlobID = 0;
				const FString Msg = TEXT("[Storage] ถอนไอเท็มเข้ากระเป๋าสำเร็จ");
				SetStatus(Msg);
				OnQuickbarNotice.Broadcast(Msg);
			}
		}
		else if (SlotIdx >= 0 && SlotIdx < 20)
		{
			if (EquippedPutOnItems.IsValidIndex(SlotIdx))
			{
				EquippedPutOnItems[SlotIdx].Reset();
			}
			OnPutOnItemReleased.Broadcast(SlotIdx);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_PUTON_UPDATE && PacketSize >= 96)
	{
		// SNETPC_PUTON_UPDATE (96B): [8..11]=emSlotRelease, [12..15]=emSlot, [16..95]=SITEMCUSTOM(80B)
		int32 ReleaseSlot = -1, SlotIdx = -1;
		FMemory::Memcpy(&ReleaseSlot, PacketData + 8, 4);
		FMemory::Memcpy(&SlotIdx, PacketData + 12, 4);

		FRanPutOnItemInfo PutOn;
		PutOn.SlotIndex = SlotIdx;
		DecodeSItemCustom80(PacketData + 16, PutOn);

		if (ReleaseSlot == 20 && SlotIdx != 20)
		{
			ClearCachedHoldItem(true);
		}
		else if (ReleaseSlot >= 0 && ReleaseSlot < 20 && ReleaseSlot != SlotIdx)
		{
			if (EquippedPutOnItems.IsValidIndex(ReleaseSlot))
			{
				EquippedPutOnItems[ReleaseSlot].Reset();
			}
			OnPutOnItemReleased.Broadcast(ReleaseSlot);
		}

		if (SlotIdx == 20)
		{
			FRanInvenItemInfo HoldDecoded;
			HoldDecoded.PosX = 0;
			HoldDecoded.PosY = 0;
			HoldDecoded.MainID = -1;
			HoldDecoded.SubID = -1;
			HoldDecoded.TurnNum = 0;
			DecodeSItemCustom80(PacketData + 16, HoldDecoded);
			const bool bValidHold = HoldDecoded.IsValid();
			UpdateCachedHoldItem(HoldDecoded, true);

			if (bValidHold && HoldActionMode == ERanHoldActionMode::QuickbarBind && ActionBindState == ERanActionBindState::AwaitingPutOnHold)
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
						HoldActionMode = ERanHoldActionMode::None;
						HoldPendingStep = 0;
						PendingActionBindSlot = -1;
						PendingSwap.Reset();
					}
				}
				else
				{
					ActionBindState = ERanActionBindState::Idle;
					HoldActionMode = ERanHoldActionMode::None;
					HoldPendingStep = 0;
					PendingActionBindSlot = -1;
					PendingSwap.Reset();
				}
			}
			else if (bValidHold && HoldActionMode == ERanHoldActionMode::NpcSell && HoldPendingStep == 1)
			{
				HoldPendingStep = 2;
				HoldArmTimeSec = FPlatformTime::Seconds();
				if (!SendSellToNpc(PendingSellNpcMainID, PendingSellNpcSubID, PendingSellNpcGlobID))
				{
					RecoverHoldItemToInven(PendingHoldOrigPosX, PendingHoldOrigPosY);
					HoldActionMode = ERanHoldActionMode::None;
					HoldPendingStep = 0;
					OnNpcSellResult.Broadcast(false, TEXT("[Shop] ส่งคำสั่งขายให้ NPC ไม่สำเร็จ"));
				}
			}
			else if (bValidHold && HoldActionMode == ERanHoldActionMode::InvenGrind && HoldPendingStep == 1)
			{
				HoldPendingStep = 2;
				HoldArmTimeSec = FPlatformTime::Seconds();
				if (!SendGrindingRequest(PendingGrindTargetPosX, PendingGrindTargetPosY))
				{
					RecoverHoldItemToInven(PendingHoldOrigPosX, PendingHoldOrigPosY);
					HoldActionMode = ERanHoldActionMode::None;
					HoldPendingStep = 0;
					OnGrindingResult.Broadcast(false, false, false, 0, 0);
				}
			}
			else if (bValidHold && HoldActionMode == ERanHoldActionMode::StorageDeposit && HoldPendingStep == 1)
			{
				const FIntPoint NeedSize = GetItemGridFootprint(HoldMainID, HoldSubID);
				int32 FreeStorX = 0, FreeStorY = 0;
				if (!FindFirstFreeStorageSlot(PendingStorageChannel, FreeStorX, FreeStorY, NeedSize.X, NeedSize.Y))
				{
					RecoverHoldItemToInven(PendingHoldOrigPosX, PendingHoldOrigPosY);
					HoldActionMode = ERanHoldActionMode::None;
					HoldPendingStep = 0;
					PendingHoldOrigPosX = -1;
					PendingHoldOrigPosY = -1;
					const FString Msg = TEXT("[Storage] ช่องคลังเต็ม — คืนไอเท็มกลับเข้ากระเป๋าแล้ว");
					SetStatus(Msg);
					OnQuickbarNotice.Broadcast(Msg);
				}
				else
				{
					HoldPendingStep = 2;
					HoldArmTimeSec = FPlatformTime::Seconds();

					// #pragma pack(1) SNETPC_REQ_HOLD_TO_STORAGE body (12B):
					// dwChannel@[0..3], dwNPCID@[4..7], wPosX@[8..9], wPosY@[10..11]
					uint8 Body[12] = {};
					const uint32 ChU = static_cast<uint32>(FMath::Max(0, PendingStorageChannel));
					const uint32 NpcU = static_cast<uint32>(FMath::Max(0, PendingStorageNpcGlobID));
					const uint16 SX = static_cast<uint16>(FreeStorX);
					const uint16 SY = static_cast<uint16>(FreeStorY);
					FMemory::Memcpy(Body + 0, &ChU, 4);
					FMemory::Memcpy(Body + 4, &NpcU, 4);
					FMemory::Memcpy(Body + 8, &SX, 2);
					FMemory::Memcpy(Body + 10, &SY, 2);

					if (!SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_HOLD_TO_STORAGE, Body, sizeof(Body)))
					{
						RecoverHoldItemToInven(PendingHoldOrigPosX, PendingHoldOrigPosY);
						HoldActionMode = ERanHoldActionMode::None;
						HoldPendingStep = 0;
						PendingHoldOrigPosX = -1;
						PendingHoldOrigPosY = -1;
					}
				}
			}
			else if (bValidHold && HoldActionMode == ERanHoldActionMode::StorageWithdraw && HoldPendingStep == 1)
			{
				const FIntPoint NeedSize = GetItemGridFootprint(HoldMainID, HoldSubID);
				int32 FreeInvenX = -1, FreeInvenY = -1;
				if (FindFirstFreeInventorySlot(FreeInvenX, FreeInvenY, NeedSize.X, NeedSize.Y))
				{
					HoldPendingStep = 2;
					HoldArmTimeSec = FPlatformTime::Seconds();
					if (!SendHoldToInvenInternal(FreeInvenX, FreeInvenY))
					{
						HoldActionMode = ERanHoldActionMode::None;
						HoldPendingStep = 0;
					}
				}
				else
				{
					// Inventory full: return held item back into original storage slot via 3449
					uint8 Body[12] = {};
					const uint32 ChU = static_cast<uint32>(FMath::Max(0, PendingStorageChannel));
					const uint32 NpcU = static_cast<uint32>(FMath::Max(0, PendingStorageNpcGlobID));
					const uint16 SX = static_cast<uint16>(FMath::Max(0, PendingStoragePosX));
					const uint16 SY = static_cast<uint16>(FMath::Max(0, PendingStoragePosY));
					FMemory::Memcpy(Body + 0, &ChU, 4);
					FMemory::Memcpy(Body + 4, &NpcU, 4);
					FMemory::Memcpy(Body + 8, &SX, 2);
					FMemory::Memcpy(Body + 10, &SY, 2);
					SendGarbageWrappedPacket(FieldSocket, FieldGarbageIndex, RAN_MSG_GCTRL_REQ_HOLD_TO_STORAGE, Body, sizeof(Body));

					HoldActionMode = ERanHoldActionMode::None;
					HoldPendingStep = 0;
					PendingStorageChannel = 0;
					PendingStoragePosX = -1;
					PendingStoragePosY = -1;
					PendingStorageNpcGlobID = 0;
					const FString Msg = TEXT("[Storage] กระเป๋าเต็ม — ส่งไอเท็มคืนเข้าคลังแล้ว");
					SetStatus(Msg);
					OnQuickbarNotice.Broadcast(Msg);
				}
			}
		}
		else if (SlotIdx >= 0 && SlotIdx < 20)
		{
			if (EquippedPutOnItems.IsValidIndex(SlotIdx))
			{
				EquippedPutOnItems[SlotIdx] = PutOn;
			}
			if (PutOn.IsValid())
			{
				OnPutOnItemReceived.Broadcast(SlotIdx, PutOn.MainID, PutOn.SubID);
				OnPutOnItemInfoUpdated.Broadcast(SlotIdx, PutOn);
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
		if (HoldFB != 1)
		{
			if (HoldFB == 0 && bHasHoldItem &&
				(HoldMsg == RAN_MSG_GCTRL_REQ_HOLD_TO_INVEN || HoldMsg == RAN_MSG_GCTRL_REQ_HOLD_TO_SLOT ||
				 HoldMsg == RAN_MSG_GCTRL_REQ_HOLD_TO_STORAGE || HoldMsg == RAN_MSG_GCTRL_REQ_HOLD_TO_FIELD))
			{
				UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] REQ_HOLD_FB cleared stale hold item (HoldMsg=%d HoldFB=%d)"), HoldMsg, HoldFB);
				ClearCachedHoldItem(true);
			}
			if (HoldMsg == RAN_MSG_GCTRL_REQ_INVEN_TO_HOLD)
			{
				if (ActionBindState == ERanActionBindState::AwaitingPutOnHold)
				{
					UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] REQ_HOLD_FB cancelled ActionBind: Msg=%d FB=%d"), HoldMsg, HoldFB);
					ActionBindState = ERanActionBindState::Idle;
					HoldActionMode = ERanHoldActionMode::None;
					HoldPendingStep = 0;
					PendingActionBindSlot = -1;
					bGotActionFB = false;
					bGotHoldRelease = false;
					bGotInvenReturn = false;
					PendingSwap.Reset();
					const FString Msg = TEXT("[QuickBar] ไม่สามารถหยิบไอเท็มขึ้นมือได้");
					SetStatus(Msg);
					OnQuickbarNotice.Broadcast(Msg);
				}
				else if (HoldActionMode == ERanHoldActionMode::NpcSell && HoldPendingStep == 1)
				{
					HoldActionMode = ERanHoldActionMode::None;
					HoldPendingStep = 0;
					const FString Msg = TEXT("[Shop] ไม่สามารถหยิบไอเท็มเพื่อขายได้");
					SetStatus(Msg);
					OnQuickbarNotice.Broadcast(Msg);
					OnNpcSellResult.Broadcast(false, Msg);
				}
				else if (HoldActionMode == ERanHoldActionMode::InvenGrind && HoldPendingStep == 1)
				{
					HoldActionMode = ERanHoldActionMode::None;
					HoldPendingStep = 0;
					const FString Msg = TEXT("[Upgrade] ไม่สามารถหยิบหินตีบวกขึ้นมือได้");
					SetStatus(Msg);
					OnQuickbarNotice.Broadcast(Msg);
					OnGrindingResult.Broadcast(false, false, false, 0, 0);
				}
				else if (HoldActionMode == ERanHoldActionMode::StorageDeposit && HoldPendingStep == 1)
				{
					HoldActionMode = ERanHoldActionMode::None;
					HoldPendingStep = 0;
					PendingHoldOrigPosX = -1;
					PendingHoldOrigPosY = -1;
					const FString Msg = TEXT("[Storage] ไม่สามารถหยิบไอเท็มจากกระเป๋าเพื่อฝากได้");
					SetStatus(Msg);
					OnQuickbarNotice.Broadcast(Msg);
				}
			}
			else if (HoldMsg == RAN_MSG_GCTRL_REQ_HOLD_TO_STORAGE && HoldActionMode == ERanHoldActionMode::StorageDeposit)
			{
				const int32 OrigX = PendingHoldOrigPosX;
				const int32 OrigY = PendingHoldOrigPosY;
				HoldActionMode = ERanHoldActionMode::None;
				HoldPendingStep = 0;
				PendingHoldOrigPosX = -1;
				PendingHoldOrigPosY = -1;
				if (bHasHoldItem)
				{
					RecoverHoldItemToInven(OrigX, OrigY);
				}
				const FString Msg = FString::Printf(TEXT("[Storage] ฝากไอเท็มไม่สำเร็จ (FB=%d) — คืนกลับกระเป๋าแล้ว"), HoldFB);
				SetStatus(Msg);
				OnQuickbarNotice.Broadcast(Msg);
			}
			else if (HoldMsg == RAN_MSG_GCTRL_REQ_STORAGE_TO_HOLD && HoldActionMode == ERanHoldActionMode::StorageWithdraw)
			{
				HoldActionMode = ERanHoldActionMode::None;
				HoldPendingStep = 0;
				PendingStoragePosX = -1;
				PendingStoragePosY = -1;
				const FString Msg = FString::Printf(TEXT("[Storage] ถอนไอเท็มไม่สำเร็จ (FB=%d)"), HoldFB);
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
			CachedCrows.Empty();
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
		CachedCrows.Add(Crow.GlobID, Crow);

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
		const int32 OffMMR         = bX64Default ? 1788 : (bX86Default ? 1780 : 1698);
		const int32 OffRankName    = bX64Default ? 1792 : (bX86Default ? 1784 : 1702);
		const int32 OffRankMark    = bX64Default ? 1796 : (bX86Default ? 1788 : 1706);

		uint32 ClassVal = 0, GuildVal = 0, GuildMarkVal = 0, PartyVal = 0xFFFFFFFFu, GaeaID = 0, ActStateVal = 0, AniSubVal = 0;
		uint32 MmrVal = 0, RankNameBool = 0, RankMarkBool = 0;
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
		ReadVal(OffMMR, MmrVal);
		ReadVal(OffRankName, RankNameBool);
		ReadVal(OffRankMark, RankMarkBool);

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
		Info.MMR = static_cast<int32>(MmrVal);
		Info.bRankName = (RankNameBool != 0);
		Info.bRankMark = (RankMarkBool != 0);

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
		if (LocalCharProfile.ExpMax <= 0 || LastSyncedExpLevel != LocalCharProfile.Level)
		{
			const bool bIs2nd = (LocalCharProfile.ClassFlags & 0x0030) != 0;
			const int64 TableExpMax = GetExpMaxForLevel(LocalCharProfile.Level, bIs2nd);
			if (TableExpMax > 0)
			{
				const bool bChanged = (LocalCharProfile.ExpMax != TableExpMax);
				LocalCharProfile.ExpMax = TableExpMax;
				LastSyncedExpLevel = LocalCharProfile.Level;
				if (bChanged)
				{
					OnCharProfileReceived.Broadcast(LocalCharProfile);
				}
			}
		}
		CachedVitals = Vitals;
		bHasCachedVitals = true;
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
		if (TargetGaeaID == LocalGaeaID)
		{
			bUseArmSub = bArmSub;
			OnArmSubChanged.Broadcast(bUseArmSub);
		}
		OnRemotePlayerPutOnChanged.Broadcast(static_cast<int32>(TargetGaeaID), bArmSub);
	}
	else if (MsgType == RAN_MSG_GCTRL_ACTIVE_VEHICLE_FB && PacketSize >= 14)
	{
		// #pragma pack(1) SNETPC_ACTIVE_VEHICLE_FB: [8..11]=emFB, [12]=bActive, [13]=bLeaveFieldServer
		int32 Fb = 0;
		FMemory::Memcpy(&Fb, PacketData + 8, 4);
		const bool bActive = (PacketData[12] != 0);
		if (Fb == 1)
		{
			bLocalVehicleActive = bActive;
		}
		OnLocalVehicleChanged.Broadcast(bLocalVehicleActive, LocalVehicleType, Fb);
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
	else if (MsgType == RAN_MSG_GCTRL_GET_VEHICLE_FB && PacketSize >= 28)
	{
		// #pragma pack(1) SNETPC_GET_VEHICLE_FB:
		// [8..11]=emTYPE, [12..15]=dwGUID, [16..19]=dwOwner, [20..23]=sVehicleID, ... [PacketSize-4..PacketSize-1]=emFB
		int32 VehType = -1, Fb = 1;
		uint32 GUID = 0;
		uint16 VM = 0xFFFF, VS = 0xFFFF;
		FMemory::Memcpy(&VehType, PacketData + 8, 4);
		FMemory::Memcpy(&GUID, PacketData + 12, 4);
		FMemory::Memcpy(&VM, PacketData + 20, 2);
		FMemory::Memcpy(&VS, PacketData + 22, 2);
		FMemory::Memcpy(&Fb, PacketData + PacketSize - 4, 4);
		if (Fb == 0)
		{
			LocalVehicleType = VehType;
			LocalVehicleGUID = static_cast<int32>(GUID);
			LocalVehicleMainID = (VM != 0xFFFF) ? static_cast<int32>(VM) : -1;
			LocalVehicleSubID = (VS != 0xFFFF) ? static_cast<int32>(VS) : -1;
		}
		OnLocalVehicleChanged.Broadcast(bLocalVehicleActive, LocalVehicleType, Fb);
	}
	else if (MsgType == RAN_MSG_GCTRL_GET_VEHICLE_BRD && PacketSize >= 24)
	{
		// #pragma pack(1) SNETPC_GET_VEHICLE_BRD: [8..11]=dwGaeaID, [12..15]=dwGUID, [16..19]=emTYPE, [20..23]=sVehicleID
		uint32 TargetGaeaID = 0;
		int32 VehType = -1;
		FMemory::Memcpy(&TargetGaeaID, PacketData + 8, 4);
		FMemory::Memcpy(&VehType, PacketData + 16, 4);
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(TargetGaeaID)))
		{
			RP->VehicleType = VehType;
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_UPDATE_EXP && PacketSize >= 16)
	{
		int64 NowExp = 0;
		FMemory::Memcpy(&NowExp, PacketData + 8, 8);
		LocalCharProfile.ExpNow = NowExp;
		if (LocalCharProfile.ExpMax <= 0 || LastSyncedExpLevel != LocalCharProfile.Level)
		{
			const bool bIs2nd = (LocalCharProfile.ClassFlags & 0x0030) != 0;
			const int64 TableExpMax = GetExpMaxForLevel(LocalCharProfile.Level, bIs2nd);
			if (TableExpMax > 0)
			{
				const bool bChanged = (LocalCharProfile.ExpMax != TableExpMax);
				LocalCharProfile.ExpMax = TableExpMax;
				LastSyncedExpLevel = LocalCharProfile.Level;
				if (bChanged)
				{
					OnCharProfileReceived.Broadcast(LocalCharProfile);
				}
			}
		}
		OnExpUpdated.Broadcast(NowExp);
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_LEVELUP_FB && PacketSize >= 17)
	{
		// #pragma pack(1) SNETPC_REQ_LEVELUP_FB: [8..9]=wLevel, [10..11]=wStatsPoint, [12..15]=dwSkillPoint, [16]=bInitNowLevel
		uint16 NewLevel = 1, NewStatsPt = 0;
		uint32 NewSkillPt = 0;
		FMemory::Memcpy(&NewLevel, PacketData + 8, 2);
		FMemory::Memcpy(&NewStatsPt, PacketData + 10, 2);
		FMemory::Memcpy(&NewSkillPt, PacketData + 12, 4);
		const bool bInitNowLevel = (PacketData[16] != 0);

		LocalCharProfile.Level = FMath::Max<int32>(1, static_cast<int32>(NewLevel));
		LocalCharProfile.StatsPoint = static_cast<int32>(NewStatsPt);
		LocalCharProfile.SkillPoint = static_cast<int32>(NewSkillPt);
		if (bInitNowLevel)
		{
			LocalCharProfile.ExpNow = 0;
		}
		const bool bIs2nd = (LocalCharProfile.ClassFlags & 0x0030) != 0;
		const int64 TableExpMax = GetExpMaxForLevel(LocalCharProfile.Level, bIs2nd);
		if (TableExpMax > 0)
		{
			LocalCharProfile.ExpMax = TableExpMax;
		}
		LastSyncedExpLevel = LocalCharProfile.Level;
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] REQ_LEVELUP_FB: Lv=%d ExpMax=%lld StatPt=%d SkillPt=%d"),
			LocalCharProfile.Level, LocalCharProfile.ExpMax, LocalCharProfile.StatsPoint, LocalCharProfile.SkillPoint);
		OnCharProfileReceived.Broadcast(LocalCharProfile);
		OnExpUpdated.Broadcast(LocalCharProfile.ExpNow);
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
			else if (CrowType == 1 || CrowType == 2)
			{
				CachedCrows.Remove(static_cast<int32>(EntityID));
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
		// SNETPC_REQ_SKILLUP_FB (36B):
		// [8..31]=SCHARSKILL(24B: [8..9]=MainID, [10..11]=SubID, [12..15]=ItemID, [16..17]=wLevel, [24..31]=tBORNTIME), [32..35]=emCHECK
		uint16 SkillMain = 0, SkillSub = 0, NewLv = 0;
		int32 CheckCode = 0;
		FMemory::Memcpy(&SkillMain, PacketData + 8, 2);
		FMemory::Memcpy(&SkillSub, PacketData + 10, 2);
		if (PacketSize >= 36)
		{
			FMemory::Memcpy(&NewLv, PacketData + 16, 2);
			FMemory::Memcpy(&CheckCode, PacketData + 32, 4);
		}
		else
		{
			FMemory::Memcpy(&NewLv, PacketData + 12, 2);
			const int32 CheckOffset = (PacketSize >= 20) ? 16 : 14;
			FMemory::Memcpy(&CheckCode, PacketData + CheckOffset, 4);
		}
		if (CheckCode == 0)
		{
			FRanSkillInfo S;
			S.MainID = SkillMain;
			S.SubID = SkillSub;
			S.Level = NewLv;
			CachedLearnedSkillsMap.Add(MakeNativeKey(SkillMain, SkillSub), S);
		}
		SetStatus(FString::Printf(TEXT("SKILLUP_FB: (%u,%u) Lv.%u Check=%d"), SkillMain, SkillSub, NewLv, CheckCode));
		OnSkillUpFeedback.Broadcast(SkillMain, SkillSub, NewLv, CheckCode);
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_LEARNSKILL_FB && PacketSize >= 28)
	{
		// SNETPC_REQ_LEARNSKILL_FB (28B): [8..11]=skill_id, [12..19]=tBORNTIME, [20..23]=item_id, [24..27]=emCHECK
		uint16 SkillM = 0, SkillS = 0, ItemM = 0, ItemS = 0;
		int32 CheckCode = 0;
		FMemory::Memcpy(&SkillM, PacketData + 8, 2);
		FMemory::Memcpy(&SkillS, PacketData + 10, 2);
		FMemory::Memcpy(&ItemM, PacketData + 20, 2);
		FMemory::Memcpy(&ItemS, PacketData + 22, 2);
		FMemory::Memcpy(&CheckCode, PacketData + 24, 4);
		if (CheckCode == 0)
		{
			FRanSkillInfo S;
			S.MainID = SkillM;
			S.SubID = SkillS;
			S.Level = 0;
			CachedLearnedSkillsMap.Add(MakeNativeKey(SkillM, SkillS), S);
		}
		SetStatus(FString::Printf(TEXT("LEARNSKILL_FB: Skill(%u,%u) Item(%u,%u) Check=%d"), SkillM, SkillS, ItemM, ItemS, CheckCode));
		OnLearnSkillFeedback.Broadcast(SkillM, SkillS, ItemM, ItemS, CheckCode);
	}
	else if (MsgType == RAN_MSG_GCTRL_INVEN_GRINDING_FB && PacketSize >= 18)
	{
		// SNET_INVEN_GRINDING_FB (18B): [8]=bRESET, [9]=bTERMINATE, [10..13]=emANTIDISAPPEAR, [14..17]=emGrindFB
		const bool bReset = (PacketData[8] != 0);
		const bool bTerminate = (PacketData[9] != 0);
		int32 AntiDisappear = 0, GrindFB = 0;
		FMemory::Memcpy(&AntiDisappear, PacketData + 10, 4);
		FMemory::Memcpy(&GrindFB, PacketData + 14, 4);
		const bool bSucceeded = (GrindFB == 1);

		SetStatus(FString::Printf(TEXT("GRINDING_FB: Success=%d Reset=%d Terminate=%d Anti=%d"),
			bSucceeded ? 1 : 0, bReset ? 1 : 0, bTerminate ? 1 : 0, AntiDisappear));

		if (HoldActionMode == ERanHoldActionMode::InvenGrind)
		{
			const int32 OrigX = PendingHoldOrigPosX;
			const int32 OrigY = PendingHoldOrigPosY;
			HoldActionMode = ERanHoldActionMode::None;
			HoldPendingStep = 0;
			PendingHoldOrigPosX = -1;
			PendingHoldOrigPosY = -1;
			PendingGrindTargetPosX = -1;
			PendingGrindTargetPosY = -1;
			if (bHasHoldItem)
			{
				RecoverHoldItemToInven(OrigX, OrigY);
			}
		}
		OnGrindingResult.Broadcast(bSucceeded, bReset, bTerminate, AntiDisappear, GrindFB);
	}
	else if (MsgType == RAN_MSG_GCTRL_NPCSHOP_PURCHASE_MONEY_FB && PacketSize >= 12)
	{
		int32 FbCode = 0;
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		const bool bOk = (FbCode == 0);
		const FString Msg = bOk ? TEXT("[NpcShop] ซื้อไอเท็มสำเร็จ") : FString::Printf(TEXT("[NpcShop] ซื้อไม่สำเร็จ (Code=%d)"), FbCode);
		SetStatus(Msg);
		OnNpcShopPurchaseResult.Broadcast(bOk, FbCode, Msg);
	}
	else if (MsgType == RAN_MSG_GCTRL_NPC_ITEM_EXCHANGE_TRADE_FB && PacketSize >= 12)
	{
		int32 FbCode = 0;
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		const bool bOk = (FbCode == 0);
		const FString Msg = bOk ? TEXT("[Exchange] แลกเปลี่ยนไอเท็มสำเร็จ") : FString::Printf(TEXT("[Exchange] แลกเปลี่ยนไม่สำเร็จ (Code=%d)"), FbCode);
		SetStatus(Msg);
		OnNpcExchangeResult.Broadcast(bOk, FbCode, Msg);
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_BUS_FB && PacketSize >= 12)
	{
		int32 FbCode = 0;
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		SetStatus(FString::Printf(TEXT("REQ_BUS_FB: Code=%d"), FbCode));
		OnBusFeedback.Broadcast(FbCode);
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_TAXI_FB && PacketSize >= 12)
	{
		// SNETPC_REQ_TAXI_FB: [8..11]=EMTAXI_TAKE emFB (0..7) — received from AgentServer (bFromField==false) or FieldServer (bFromField==true)
		int32 FbCode = 0;
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		const FString FbMsg = GetTaxiFeedbackMessage(FbCode);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] REQ_TAXI_FB (%s): Code=%d (%s)"),
			bFromField ? TEXT("Field") : TEXT("Agent"), FbCode, *FbMsg);
		SetStatus(FString::Printf(TEXT("REQ_TAXI_FB: %s (Code=%d)"), *FbMsg, FbCode));
		OnTaxiFeedback.Broadcast(FbCode);
	}
	else if ((MsgType == RAN_MSG_LOBBY_QUEST_PROG || MsgType == RAN_MSG_LOBBY_QUEST_END
		|| MsgType == RAN_MSG_GCTRL_QUEST_PROG_STREAM || MsgType == RAN_MSG_GCTRL_QUEST_END_STREAM) && PacketSize >= 12)
	{
		uint32 StreamLen = 0;
		FMemory::Memcpy(&StreamLen, PacketData + 8, 4);
		const int32 Avail = FMath::Min<int32>(static_cast<int32>(StreamLen), PacketSize - 12);
		FRanQuestProgressInfo Info;
		if (Avail > 0 && DecodeQuestProgStreamBytes(PacketData + 12, Avail, Info))
		{
			const bool bEnd = (MsgType == RAN_MSG_LOBBY_QUEST_END || MsgType == RAN_MSG_GCTRL_QUEST_END_STREAM);
			Info.bIsEndedList = bEnd;
			if (bEnd)
			{
				Info.bComplete = true;
				ActiveQuests.Remove(Info.QuestID);
				CompletedQuests.Add(Info.QuestID, Info);
			}
			else
			{
				ActiveQuests.Add(Info.QuestID, Info);
			}
			UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] QUEST_STREAM (%d): QID=%d Step=%d Complete=%d"),
				MsgType, Info.QuestID, Info.CurrentStep, Info.bComplete ? 1 : 0);
			OnQuestProgressUpdated.Broadcast(Info);
			OnQuestListUpdated.Broadcast();
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_QUEST_PROG_STEP_STREAM && PacketSize >= 24)
	{
		uint32 QID = 0, QStep = 0, Flag = 0, StreamLen = 0;
		FMemory::Memcpy(&QID, PacketData + 8, 4);
		FMemory::Memcpy(&QStep, PacketData + 12, 4);
		FMemory::Memcpy(&Flag, PacketData + 16, 4);
		FMemory::Memcpy(&StreamLen, PacketData + 20, 4);
		FRanQuestProgressInfo& Info = ActiveQuests.FindOrAdd(static_cast<int32>(QID));
		Info.QuestID = static_cast<int32>(QID);
		Info.CurrentStep = static_cast<int32>(QStep);
		Info.Flags = static_cast<int32>(Flag);
		const int32 Avail = FMath::Min<int32>(static_cast<int32>(StreamLen), PacketSize - 24);
		int32 Off = 0;
		if (Avail > 0)
		{
			DecodeQuestStepStreamBytes(PacketData + 24, Avail, Off, Info);
		}
		OnQuestProgressUpdated.Broadcast(Info);
	}
	else if (MsgType == RAN_MSG_GCTRL_QUEST_PROG_NPCTALK_FB && PacketSize >= 16)
	{
		uint32 QID = 0, QStep = 0;
		FMemory::Memcpy(&QID, PacketData + 8, 4);
		FMemory::Memcpy(&QStep, PacketData + 12, 4);
		if (FRanQuestProgressInfo* Info = ActiveQuests.Find(static_cast<int32>(QID)))
		{
			Info->CurrentStep = static_cast<int32>(QStep);
			Info->bTalk = true;
			OnQuestProgressUpdated.Broadcast(*Info);
		}
	}
	else if ((MsgType == RAN_MSG_GCTRL_QUEST_PROG_MOBKILL || MsgType == RAN_MSG_GCTRL_QUEST_PARTY_PROG_MOBKILL) && PacketSize >= 17)
	{
		uint32 QID = 0, QStep = 0, MobKill = 0;
		FMemory::Memcpy(&QID, PacketData + 8, 4);
		FMemory::Memcpy(&QStep, PacketData + 12, 4);
		const bool bAll = (PacketData[16] != 0);
		if (MsgType == RAN_MSG_GCTRL_QUEST_PROG_MOBKILL && PacketSize >= 21)
		{
			FMemory::Memcpy(&MobKill, PacketData + 17, 4);
		}
		if (FRanQuestProgressInfo* Info = ActiveQuests.Find(static_cast<int32>(QID)))
		{
			Info->CurrentStep = static_cast<int32>(QStep);
			Info->bMobKillAll = bAll;
			if (MsgType == RAN_MSG_GCTRL_QUEST_PROG_MOBKILL)
			{
				Info->NumMobKill = static_cast<int32>(MobKill);
			}
			OnQuestProgressUpdated.Broadcast(*Info);
		}
	}
	else if ((MsgType == RAN_MSG_GCTRL_QUEST_PROG_QITEM || MsgType == RAN_MSG_GCTRL_QUEST_PARTY_PROG_QITEM) && PacketSize >= 17)
	{
		uint32 QID = 0, QStep = 0;
		FMemory::Memcpy(&QID, PacketData + 8, 4);
		FMemory::Memcpy(&QStep, PacketData + 12, 4);
		const bool bQItem = (PacketData[16] != 0);
		if (FRanQuestProgressInfo* Info = ActiveQuests.Find(static_cast<int32>(QID)))
		{
			Info->CurrentStep = static_cast<int32>(QStep);
			Info->bQItem = bQItem;
			OnQuestProgressUpdated.Broadcast(*Info);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_QUEST_PROG_REACHZONE && PacketSize >= 17)
	{
		uint32 QID = 0, QStep = 0;
		FMemory::Memcpy(&QID, PacketData + 8, 4);
		FMemory::Memcpy(&QStep, PacketData + 12, 4);
		const bool bReach = (PacketData[16] != 0);
		if (FRanQuestProgressInfo* Info = ActiveQuests.Find(static_cast<int32>(QID)))
		{
			Info->CurrentStep = static_cast<int32>(QStep);
			Info->bReachZone = bReach;
			OnQuestProgressUpdated.Broadcast(*Info);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_QUEST_PROG_DEL && PacketSize >= 12)
	{
		uint32 QID = 0;
		FMemory::Memcpy(&QID, PacketData + 8, 4);
		ActiveQuests.Remove(static_cast<int32>(QID));
		OnQuestListUpdated.Broadcast();
	}
	else if (MsgType == RAN_MSG_GCTRL_QUEST_END_DEL && PacketSize >= 12)
	{
		uint32 QID = 0;
		FMemory::Memcpy(&QID, PacketData + 8, 4);
		CompletedQuests.Remove(static_cast<int32>(QID));
		OnQuestListUpdated.Broadcast();
	}
	else if (MsgType == RAN_MSG_GCTRL_REQ_QUEST_START_FB && PacketSize >= 12)
	{
		int32 FbCode = 0;
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		SetStatus(FString::Printf(TEXT("QUEST_START_FB: Code=%d"), FbCode));
		OnQuestActionFeedback.Broadcast(MsgType, -1, FbCode);
	}
	else if (MsgType == RAN_MSG_GCTRL_QUEST_COMPLETE_FB && PacketSize >= 16)
	{
		uint32 QID = 0;
		int32 FbCode = 0;
		FMemory::Memcpy(&QID, PacketData + 8, 4);
		FMemory::Memcpy(&FbCode, PacketData + 12, 4);
		SetStatus(FString::Printf(TEXT("QUEST_COMPLETE_FB: QID=%u Code=%d"), QID, FbCode));
		OnQuestCompleteFeedback.Broadcast(static_cast<int32>(QID), FbCode);
		OnQuestActionFeedback.Broadcast(MsgType, static_cast<int32>(QID), FbCode);
	}
	else if (MsgType == RAN_MSG_FRIENDINFO && PacketSize >= 72)
	{
		// SNETPC_REQ_FRIENDINFO (72B): [8..11]=nCharID, [12..15]=nCharFlag, [16..49]=szCharName[34], [50..63]=szPhoneNumber[14], [64]=bONLINE, [65..67]=pad, [68..71]=nCHANNEL
		FRanFriendInfo F;
		FMemory::Memcpy(&F.CharID, PacketData + 8, 4);
		FMemory::Memcpy(&F.CharFlag, PacketData + 12, 4);
		F.CharName = DecodeRanBytes(PacketData + 16, 33);
		F.PhoneNumber = DecodeRanBytes(PacketData + 50, 13);
		F.bOnline = (PacketData[64] != 0);
		FMemory::Memcpy(&F.Channel, PacketData + 68, 4);

		bool bUpdated = false;
		for (FRanFriendInfo& Existing : FriendList)
		{
			if ((!F.CharName.IsEmpty() && Existing.CharName == F.CharName) || (F.CharID > 0 && Existing.CharID == F.CharID))
			{
				Existing = F;
				bUpdated = true;
				break;
			}
		}
		if (!bUpdated && !F.CharName.IsEmpty())
		{
			FriendList.Add(F);
		}
		OnFriendListUpdated.Broadcast(FriendList);
	}
	else if (MsgType == RAN_MSG_FRIENDSTATE && PacketSize >= 51)
	{
		// SNETPC_REQ_FRIENDSTATE (51B): [8..41]=szCHAR[34], [42..45]=nChaFlag, [46]=bONLINE, [47..50]=nCHANNEL
		const FString CharName = DecodeRanBytes(PacketData + 8, 33);
		int32 ChaFlag = 0, Channel = 0;
		FMemory::Memcpy(&ChaFlag, PacketData + 42, 4);
		const bool bOnline = (PacketData[46] != 0);
		FMemory::Memcpy(&Channel, PacketData + 47, 4);

		bool bFound = false;
		for (FRanFriendInfo& Existing : FriendList)
		{
			if (Existing.CharName == CharName)
			{
				Existing.CharFlag = ChaFlag;
				Existing.bOnline = bOnline;
				Existing.Channel = Channel;
				bFound = true;
				break;
			}
		}
		if (!bFound && !CharName.IsEmpty())
		{
			FRanFriendInfo F;
			F.CharName = CharName;
			F.CharFlag = ChaFlag;
			F.bOnline = bOnline;
			F.Channel = Channel;
			FriendList.Add(F);
		}
		OnFriendListUpdated.Broadcast(FriendList);
	}
	else if (MsgType == RAN_MSG_REQ_FRIENDADD_LURE && PacketSize >= 42)
	{
		// #pragma pack(1) SNETPC_REQ_FRIENDADD_LURE (42B): [8..41]=szREQ_CHAR[34]
		const FString RequesterName = DecodeRanBytes(PacketData + 8, 33);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] FRIENDADD_LURE from '%s'"), *RequesterName);
		SetStatus(FString::Printf(TEXT("คำขอเป็นเพื่อนจาก '%s'"), *RequesterName));
		OnFriendAddLure.Broadcast(RequesterName);
	}
	else if (MsgType == RAN_MSG_REQ_FRIENDADD_FB && PacketSize >= 46)
	{
		// #pragma pack(1) SNETPC_REQ_FRIENDADD_FB (46B): [8..11]=EMFRIENDADD emFB, [12..45]=szADD_CHAR[34]
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		const FString TargetName = DecodeRanBytes(PacketData + 12, 33);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] FRIENDADD_FB: emFB=%d Target='%s'"), EmFB, *TargetName);
		if (EmFB == 1) // EMFRIENDADD_OK
		{
			SendReqFriendList();
		}
		OnFriendAddResult.Broadcast(EmFB, TargetName);
	}
	else if (MsgType == RAN_MSG_GCTRL_GET_CHARGEDITEM_FROMDB_FB && PacketSize >= 47)
	{
		// SNET_GET_CHARGEDITEM_FROMDB_FB (47B): [8..11]=emFB (0=END, 1=OK), [12..42]=szPurKey[31], [43..46]=nidITEM
		int32 FbCode = 0;
		uint16 MainID = 0xFFFF, SubID = 0xFFFF;
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		FMemory::Memcpy(&MainID, PacketData + 43, 2);
		FMemory::Memcpy(&SubID, PacketData + 45, 2);
		if (FbCode == 1 && MainID != 0xFFFF && SubID != 0xFFFF)
		{
			FRanChargedItemInfo CItem;
			CItem.DwID = NextChargedRowID++;
			CItem.PurKey = DecodeRanBytes(PacketData + 12, 30);
			CItem.MainID = static_cast<int32>(MainID);
			CItem.SubID = static_cast<int32>(SubID);
			ChargedItems.Add(CItem);
		}
		else if (FbCode == 0)
		{
			OnChargedItemListUpdated.Broadcast(ChargedItems);
		}
	}
	else if (MsgType == RAN_MSG_LOBBY_CHARGE_ITEM && PacketSize >= 43)
	{
		// SNETLOBBY_CHARGE_ITEM (43B): [8..38]=szPurKey[31], [39..42]=nidITEM
		uint16 MainID = 0xFFFF, SubID = 0xFFFF;
		FMemory::Memcpy(&MainID, PacketData + 39, 2);
		FMemory::Memcpy(&SubID, PacketData + 41, 2);
		if (MainID != 0xFFFF && SubID != 0xFFFF)
		{
			FRanChargedItemInfo CItem;
			CItem.DwID = NextChargedRowID++;
			CItem.PurKey = DecodeRanBytes(PacketData + 8, 30);
			CItem.MainID = static_cast<int32>(MainID);
			CItem.SubID = static_cast<int32>(SubID);
			ChargedItems.Add(CItem);
			OnChargedItemListUpdated.Broadcast(ChargedItems);
		}
	}
	else if (MsgType == RAN_MSG_GCTRL_CHARGED_ITEM_GET_FB && PacketSize >= 16)
	{
		// SNET_CHARGED_ITEM_GET_FB (16B): [8..11]=emFB, [12..15]=nidITEM
		int32 FbCode = 0;
		uint16 MainID = 0xFFFF, SubID = 0xFFFF;
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		FMemory::Memcpy(&MainID, PacketData + 12, 2);
		FMemory::Memcpy(&SubID, PacketData + 14, 2);
		OnChargedItemGetFeedback.Broadcast(FbCode, static_cast<int32>(MainID), static_cast<int32>(SubID));
	}
	else if (MsgType == RAN_MSG_GCTRL_CHARGED_ITEM_DEL && PacketSize >= 12)
	{
		// SNET_CHARGED_ITEM_DEL (12B): [8..11]=DWORD dwID
		uint32 DelID = 0;
		FMemory::Memcpy(&DelID, PacketData + 8, 4);
		const int32 Removed = ChargedItems.RemoveAll([DelID](const FRanChargedItemInfo& Item)
		{
			return static_cast<uint32>(Item.DwID) == DelID;
		});
		if (Removed > 0)
		{
			OnChargedItemListUpdated.Broadcast(ChargedItems);
		}
	}
	else
	{
	if (MsgType == RAN_MSG_GCTRL_PARTY_LURE_TAR && PacketSize >= 28)
	{
		// SNET_PARTY_LURE_TAR: [8..11]=dwPartyID, [12..15]=dwMasterID, [16..27]=SPARTY_OPT(12), [28..]=szCharName
		uint32 PartyId = 0, MasterId = 0;
		FMemory::Memcpy(&PartyId, PacketData + 8, 4);
		FMemory::Memcpy(&MasterId, PacketData + 12, 4);
		const FString Inviter = DecodeRanBytes(PacketData + 28, FMath::Min(33, PacketSize - 28));
		SetStatus(FString::Printf(TEXT("PARTY_INVITE from '%s' (Party #%u)"), *Inviter, PartyId));
		OnPartyInviteReceived.Broadcast(static_cast<int32>(PartyId), static_cast<int32>(MasterId), Inviter);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PARTY_LURE_FB && PacketSize >= 53)
	{
		// SNET_PARTY_LURE_FB: [8..11]=dwGaeaID, [12..15]=dwCharID, [16..48]=szCharName[33], [49..52] or [52..55]=emAnswer
		const FString TargetName = DecodeRanBytes(PacketData + 16, 33);
		int32 AnswerCode = 0;
		const int32 AnsOffset = (PacketSize >= 56) ? 52 : 49;
		FMemory::Memcpy(&AnswerCode, PacketData + AnsOffset, 4);
		SetStatus(FString::Printf(TEXT("PARTY_FB: %s -> Code=%d"), *TargetName, AnswerCode));
		OnPartyFeedback.Broadcast(AnswerCode, TargetName);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PARTY_FNEW && PacketSize >= 32)
	{
		// SNET_PARTY_FNEW: [8..11]=dwPartyID, [12..15]=dwMaster, [16..27]=SPARTY_OPT(12), [28..31]=dwPartyNum, [32..]=GLPARTY_FNET[dwPartyNum] (52B stride)
		uint32 PartyId = 0, MasterId = 0, PartyNum = 0;
		int32 GetItemRule = 0, GetMoneyRule = 0;
		FMemory::Memcpy(&PartyId, PacketData + 8, 4);
		FMemory::Memcpy(&MasterId, PacketData + 12, 4);
		FMemory::Memcpy(&GetItemRule, PacketData + 16, 4);
		FMemory::Memcpy(&GetMoneyRule, PacketData + 20, 4);
		const bool bPrivate = (PacketData[24] != 0);
		FMemory::Memcpy(&PartyNum, PacketData + 28, 4);

		ActivePartyID = static_cast<int32>(PartyId);
		PartyMasterID = static_cast<int32>(MasterId);
		CachedPartyMembers.Reset();

		constexpr int32 Stride = 52;
		const int32 MaxCount = FMath::Min<int32>(static_cast<int32>(PartyNum), (PacketSize - 32) / Stride);
		for (int32 i = 0; i < MaxCount; ++i)
		{
			const uint8* Entry = PacketData + 32 + i * Stride;
			FRanPartyMemberInfo M;
			uint32 GId = 0;
			int32 Cls = 0;
			uint16 Sch = 0, MapM = 0, MapS = 0;
			FMemory::Memcpy(&GId, Entry + 0, 4);
			FMemory::Memcpy(&Cls, Entry + 40, 4);
			FMemory::Memcpy(&Sch, Entry + 44, 2);
			FMemory::Memcpy(&MapM, Entry + 48, 2);
			FMemory::Memcpy(&MapS, Entry + 50, 2);
			M.GaeaID = static_cast<int32>(GId);
			M.MemberName = DecodeRanBytes(Entry + 4, 33);
			M.ClassFlags = Cls;
			M.School = static_cast<int32>(Sch);
			M.bConfront = (Entry[46] != 0);
			M.MapMainID = static_cast<int32>(MapM);
			M.MapSubID = static_cast<int32>(MapS);
			CachedPartyMembers.Add(M);
			if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(M.GaeaID))
			{
				RP->PartyID = ActivePartyID;
			}
			OnPartyMemberUpdated.Broadcast(M);
		}
		OnPartyOptionsUpdated.Broadcast(ActivePartyID, GetItemRule, GetMoneyRule, bPrivate);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PARTY_ADD && PacketSize >= 64)
	{
		// SNET_PARTY_ADD: [8..11]=dwPartyID, [12..63]=GLPARTY_FNET (52B)
		uint32 PartyId = 0;
		FMemory::Memcpy(&PartyId, PacketData + 8, 4);
		ActivePartyID = static_cast<int32>(PartyId);
		const uint8* Entry = PacketData + 12;
		FRanPartyMemberInfo M;
		uint32 GId = 0;
		int32 Cls = 0;
		uint16 Sch = 0, MapM = 0, MapS = 0;
		FMemory::Memcpy(&GId, Entry + 0, 4);
		FMemory::Memcpy(&Cls, Entry + 40, 4);
		FMemory::Memcpy(&Sch, Entry + 44, 2);
		FMemory::Memcpy(&MapM, Entry + 48, 2);
		FMemory::Memcpy(&MapS, Entry + 50, 2);
		M.GaeaID = static_cast<int32>(GId);
		M.MemberName = DecodeRanBytes(Entry + 4, 33);
		M.ClassFlags = Cls;
		M.School = static_cast<int32>(Sch);
		M.bConfront = (Entry[46] != 0);
		M.MapMainID = static_cast<int32>(MapM);
		M.MapSubID = static_cast<int32>(MapS);

		bool bUpdated = false;
		for (FRanPartyMemberInfo& Existing : CachedPartyMembers)
		{
			if (Existing.GaeaID == M.GaeaID)
			{
				Existing = M;
				bUpdated = true;
				break;
			}
		}
		if (!bUpdated) CachedPartyMembers.Add(M);
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(M.GaeaID))
		{
			RP->PartyID = ActivePartyID;
		}
		OnPartyMemberUpdated.Broadcast(M);
		return;
	}
	if ((MsgType == RAN_MSG_GCTRL_PARTY_MBR_DETAIL || MsgType == RAN_MSG_GCTRL_PARTY_MBR_POS || MsgType == RAN_MSG_GCTRL_PARTY_MBR_POINT) && PacketSize >= 12)
	{
		uint32 GId = 0;
		FMemory::Memcpy(&GId, PacketData + 8, 4);
		const int32 MemberGaeaID = static_cast<int32>(GId);
		FRanPartyMemberInfo M;
		M.GaeaID = MemberGaeaID;
		for (const FRanPartyMemberInfo& Existing : CachedPartyMembers)
		{
			if (Existing.GaeaID == MemberGaeaID)
			{
				M = Existing;
				break;
			}
		}

		const bool bHasPos = (MsgType == RAN_MSG_GCTRL_PARTY_MBR_DETAIL || MsgType == RAN_MSG_GCTRL_PARTY_MBR_POS);
		if (bHasPos && PacketSize >= 24)
		{
			float PX = 0.f, PY = 0.f, PZ = 0.f;
			FMemory::Memcpy(&PX, PacketData + 12, 4);
			FMemory::Memcpy(&PY, PacketData + 16, 4);
			FMemory::Memcpy(&PZ, PacketData + 20, 4);
			M.RanPos = FVector(PX, PY, PZ);
		}

		const int32 HpOff = bHasPos ? 24 : 12;
		if (PacketSize >= HpOff + 8)
		{
			uint16 HN = 100, HM = 100, MN = 100, MM = 100;
			FMemory::Memcpy(&HN, PacketData + HpOff + 0, 2);
			FMemory::Memcpy(&HM, PacketData + HpOff + 2, 2);
			FMemory::Memcpy(&MN, PacketData + HpOff + 4, 2);
			FMemory::Memcpy(&MM, PacketData + HpOff + 6, 2);
			M.HP = HN; M.MaxHP = FMath::Max<int32>(1, HM);
			M.MP = MN; M.MaxMP = FMath::Max<int32>(1, MM);
			if (bHasPos && PacketSize >= HpOff + 10)
			{
				uint16 Lv = 1;
				FMemory::Memcpy(&Lv, PacketData + HpOff + 8, 2);
				M.Level = FMath::Max<int32>(1, Lv);
			}

			bool bFound = false;
			for (FRanPartyMemberInfo& Existing : CachedPartyMembers)
			{
				if (Existing.GaeaID == MemberGaeaID)
				{
					Existing = M;
					bFound = true;
					break;
				}
			}
			if (!bFound) CachedPartyMembers.Add(M);
			OnPartyMemberUpdated.Broadcast(M);
		}
		else
		{
			UE_LOG(LogRanNetBridge, Verbose, TEXT("[RanNetBridge] Party member packet too short: Msg=%d Size=%d Gaea=%u HpOff=%d"),
				MsgType, PacketSize, GId, HpOff);
		}
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PARTY_MBR_MOVEMAP && PacketSize >= 20)
	{
		// SNET_PARTY_MBR_MOVEMAP: [8..11]=dwPartyID, [12..15]=dwGaeaID, [16..19]=sMapID
		uint32 GId = 0;
		uint16 MapM = 0, MapS = 0;
		FMemory::Memcpy(&GId, PacketData + 12, 4);
		FMemory::Memcpy(&MapM, PacketData + 16, 2);
		FMemory::Memcpy(&MapS, PacketData + 18, 2);
		for (FRanPartyMemberInfo& Existing : CachedPartyMembers)
		{
			if (Existing.GaeaID == static_cast<int32>(GId))
			{
				Existing.MapMainID = static_cast<int32>(MapM);
				Existing.MapSubID = static_cast<int32>(MapS);
				OnPartyMemberUpdated.Broadcast(Existing);
				break;
			}
		}
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PARTY_DEL && PacketSize >= 16)
	{
		uint32 DelId = 0;
		FMemory::Memcpy(&DelId, PacketData + 12, 4);
		const int32 MemberId = static_cast<int32>(DelId);
		CachedPartyMembers.RemoveAll([MemberId](const FRanPartyMemberInfo& Entry) { return Entry.GaeaID == MemberId; });
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(MemberId))
		{
			RP->PartyID = -1;
		}
		if (MemberId == LocalGaeaID)
		{
			ActivePartyID = -1;
			PartyMasterID = 0;
			CachedPartyMembers.Reset();
		}
		OnPartyMemberRemoved.Broadcast(MemberId);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PARTY_DISSOLVE)
	{
		ActivePartyID = -1;
		PartyMasterID = 0;
		CachedPartyMembers.Reset();
		OnPartyDissolved.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PARTY_MASTER_RENEW && PacketSize >= 72)
	{
		// SNET_PARTY_MASTER_RENEW: [8..11]=dwPartyID, [12..15]=dwNewMaster, [16..19]=dwDelMaster, [20..71]=GLPARTY_FNET
		uint32 PartyId = 0, NewMaster = 0, DelMaster = 0;
		FMemory::Memcpy(&PartyId, PacketData + 8, 4);
		FMemory::Memcpy(&NewMaster, PacketData + 12, 4);
		FMemory::Memcpy(&DelMaster, PacketData + 16, 4);
		ActivePartyID = static_cast<int32>(PartyId);
		PartyMasterID = static_cast<int32>(NewMaster);
		CachedPartyMembers.RemoveAll([DelMaster](const FRanPartyMemberInfo& Entry) { return Entry.GaeaID == static_cast<int32>(DelMaster); });
		OnPartyMemberRemoved.Broadcast(static_cast<int32>(DelMaster));
		OnPartyMasterChanged.Broadcast(ActivePartyID, PartyMasterID);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PARTY_AUTHORITY && PacketSize >= 16)
	{
		uint32 PartyId = 0, NewMaster = 0;
		FMemory::Memcpy(&PartyId, PacketData + 8, 4);
		FMemory::Memcpy(&NewMaster, PacketData + 12, 4);
		ActivePartyID = static_cast<int32>(PartyId);
		PartyMasterID = static_cast<int32>(NewMaster);
		OnPartyMasterChanged.Broadcast(ActivePartyID, PartyMasterID);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PARTY_OPTIONTOPARTY && PacketSize >= 24)
	{
		uint32 PartyId = 0;
		int32 GetItemRule = 0, GetMoneyRule = 0;
		FMemory::Memcpy(&PartyId, PacketData + 8, 4);
		FMemory::Memcpy(&GetItemRule, PacketData + 12, 4);
		FMemory::Memcpy(&GetMoneyRule, PacketData + 16, 4);
		const bool bPrivate = (PacketData[20] != 0);
		OnPartyOptionsUpdated.Broadcast(static_cast<int32>(PartyId), GetItemRule, GetMoneyRule, bPrivate);
		return;
	}
	if (MsgType == RAN_MSG_CHAT_PRIVATE_FAIL)
	{
		SetStatus(TEXT("Whisper failed: player offline or not found."));
		OnChatReceived.Broadcast(64, TEXT("System"), TEXT("ส่งกระซิบไม่สำเร็จ: ไม่พบผู้เล่นหรือผู้เล่นออฟไลน์"));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_REQ_GETSTORAGE_FB && PacketSize >= 24)
	{
		// #pragma pack(1) SNETPC_REQ_GETSTORAGE_FB: [8..15]=int64 lnMoney, [16..19]=DWORD dwChannel, [20..23]=DWORD dwNumStorageItem
		int64 StorageGold = 0;
		uint32 Ch = 0, NumItems = 0;
		FMemory::Memcpy(&StorageGold, PacketData + 8, 8);
		FMemory::Memcpy(&Ch, PacketData + 16, 4);
		FMemory::Memcpy(&NumItems, PacketData + 20, 4);
		CachedStorageMoney = StorageGold;
		CachedStorageByChannel.FindOrAdd(static_cast<int32>(Ch)).Reset();
		OnStorageMoneyUpdated.Broadcast(StorageGold);
		OnStorageListUpdated.Broadcast(static_cast<int32>(Ch), GetCachedStorageItems(static_cast<int32>(Ch)));
		return;
	}
	if ((MsgType == RAN_MSG_GCTRL_REQ_GETSTORAGE_ITEM || MsgType == RAN_MSG_GCTRL_STORAGE_INSERT) && PacketSize >= 108)
	{
		// #pragma pack(1) SNETPC_REQ_GETSTORAGE_ITEM / SNETPC_STORAGE_INSERT (108B):
		// [8..11]=dwChannel, [12..107]=SINVENITEM(96B): wPosX@[12..13], wPosY@[14..15], SITEMCUSTOM(80B)@[20..99]
		FRanStorageItemInfo SItem;
		uint32 Ch = 0;
		uint16 PX = 0, PY = 0;
		FMemory::Memcpy(&Ch, PacketData + 8, 4);
		FMemory::Memcpy(&PX, PacketData + 12, 2);
		FMemory::Memcpy(&PY, PacketData + 14, 2);
		SItem.Channel = static_cast<int32>(Ch);
		SItem.PosX = static_cast<int32>(PX);
		SItem.PosY = static_cast<int32>(PY);
		DecodeSItemCustom80(PacketData + 20, SItem);
		if (SItem.MainID >= 0 && SItem.SubID >= 0)
		{
			UpsertCachedStorageItem(SItem);
			OnStorageItemReceived.Broadcast(SItem);
			OnStorageListUpdated.Broadcast(SItem.Channel, GetCachedStorageItems(SItem.Channel));
		}
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_STORAGE_DELETE && PacketSize >= 16)
	{
		// #pragma pack(1) SNETPC_STORAGE_DELETE (16B): [8..11]=dwChannel, [12..13]=wPosX, [14..15]=wPosY
		uint32 Ch = 0;
		uint16 PX = 0, PY = 0;
		FMemory::Memcpy(&Ch, PacketData + 8, 4);
		FMemory::Memcpy(&PX, PacketData + 12, 2);
		FMemory::Memcpy(&PY, PacketData + 14, 2);
		RemoveCachedStorageItem(static_cast<int32>(Ch), static_cast<int32>(PX), static_cast<int32>(PY));
		OnStorageItemRemoved.Broadcast(static_cast<int32>(Ch), static_cast<int32>(PX), static_cast<int32>(PY));
		OnStorageListUpdated.Broadcast(static_cast<int32>(Ch), GetCachedStorageItems(static_cast<int32>(Ch)));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_STORAGE_DEL_INSERT && PacketSize >= 112)
	{
		// #pragma pack(1) SNETPC_STORAGE_DEL_AND_INSERT (116B):
		// [8..11]=dwChannel, [12..13]=wDelX, [14..15]=wDelY, [16..111]=SINVENITEM(96B): InsX@[16..17], InsY@[18..19], SITEMCUSTOM@[24..103]
		uint32 Ch = 0;
		uint16 DelX = 0, DelY = 0, InsX = 0, InsY = 0;
		FMemory::Memcpy(&Ch, PacketData + 8, 4);
		FMemory::Memcpy(&DelX, PacketData + 12, 2);
		FMemory::Memcpy(&DelY, PacketData + 14, 2);
		FMemory::Memcpy(&InsX, PacketData + 16, 2);
		FMemory::Memcpy(&InsY, PacketData + 18, 2);

		RemoveCachedStorageItem(static_cast<int32>(Ch), static_cast<int32>(DelX), static_cast<int32>(DelY));
		OnStorageItemRemoved.Broadcast(static_cast<int32>(Ch), static_cast<int32>(DelX), static_cast<int32>(DelY));

		FRanStorageItemInfo SItem;
		SItem.Channel = static_cast<int32>(Ch);
		SItem.PosX = static_cast<int32>(InsX);
		SItem.PosY = static_cast<int32>(InsY);
		DecodeSItemCustom80(PacketData + 24, SItem);
		if (SItem.MainID >= 0 && SItem.SubID >= 0)
		{
			UpsertCachedStorageItem(SItem);
			OnStorageItemReceived.Broadcast(SItem);
		}
		OnStorageListUpdated.Broadcast(static_cast<int32>(Ch), GetCachedStorageItems(static_cast<int32>(Ch)));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_STORAGE_DRUG_UPDATE && PacketSize >= 18)
	{
		// #pragma pack(1) SNETPC_STORAGE_DRUG_UPDATE (18B): [8..11]=dwChannel, [12..13]=wPosX, [14..15]=wPosY, [16..17]=wTurnNum
		uint32 Ch = 0;
		uint16 PX = 0, PY = 0, Turn = 1;
		FMemory::Memcpy(&Ch, PacketData + 8, 4);
		FMemory::Memcpy(&PX, PacketData + 12, 2);
		FMemory::Memcpy(&PY, PacketData + 14, 2);
		FMemory::Memcpy(&Turn, PacketData + 16, 2);

		int32 UpdatedCh = static_cast<int32>(Ch);
		bool bUpdated = false;
		if (TArray<FRanStorageItemInfo>* List = CachedStorageByChannel.Find(UpdatedCh))
		{
			for (FRanStorageItemInfo& Entry : *List)
			{
				if (Entry.PosX == PX && Entry.PosY == PY)
				{
					Entry.TurnNum = static_cast<int32>(Turn);
					bUpdated = true;
					OnStorageItemReceived.Broadcast(Entry);
					break;
				}
			}
		}
		if (!bUpdated && Ch == 0)
		{
			// Server DoDrugStorageItem fallback scan if dwChannel was left 0
			for (auto& Pair : CachedStorageByChannel)
			{
				for (FRanStorageItemInfo& Entry : Pair.Value)
				{
					if (Entry.PosX == PX && Entry.PosY == PY)
					{
						Entry.TurnNum = static_cast<int32>(Turn);
						UpdatedCh = Pair.Key;
						bUpdated = true;
						OnStorageItemReceived.Broadcast(Entry);
						break;
					}
				}
				if (bUpdated) break;
			}
		}
		if (bUpdated)
		{
			OnStorageListUpdated.Broadcast(UpdatedCh, GetCachedStorageItems(UpdatedCh));
		}
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_STORAGE_ITEM_UPDATE && PacketSize >= 96)
	{
		// #pragma pack(1) SNETPC_STORAGE_ITEM_UPDATE (96B): [8..11]=dwChannel, [12..13]=wPosX, [14..15]=wPosY, [16..95]=SITEMCUSTOM(80B)
		FRanStorageItemInfo SItem;
		uint32 Ch = 0;
		uint16 PX = 0, PY = 0;
		FMemory::Memcpy(&Ch, PacketData + 8, 4);
		FMemory::Memcpy(&PX, PacketData + 12, 2);
		FMemory::Memcpy(&PY, PacketData + 14, 2);
		SItem.Channel = static_cast<int32>(Ch);
		SItem.PosX = static_cast<int32>(PX);
		SItem.PosY = static_cast<int32>(PY);
		DecodeSItemCustom80(PacketData + 16, SItem);
		UpsertCachedStorageItem(SItem);
		OnStorageItemReceived.Broadcast(SItem);
		OnStorageListUpdated.Broadcast(SItem.Channel, GetCachedStorageItems(SItem.Channel));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_INVEN_STORAGEOPEN_FB && PacketSize >= 16)
	{
		// #pragma pack(1) SNETPC_INVEN_STORAGEOPEN_FB (16B): [8..11]=emFB, [12..13]=wPosX, [14..15]=wPosY
		int32 Fb = 0;
		uint16 PX = 0, PY = 0;
		FMemory::Memcpy(&Fb, PacketData + 8, 4);
		FMemory::Memcpy(&PX, PacketData + 12, 2);
		FMemory::Memcpy(&PY, PacketData + 14, 2);
		bStorageCardOpen = (Fb == 1);
		OnStorageOpenFeedback.Broadcast(Fb, static_cast<int32>(PX), static_cast<int32>(PY));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_STORAGE_UPDATE_MONEY && PacketSize >= 16)
	{
		int64 StorageGold = 0;
		FMemory::Memcpy(&StorageGold, PacketData + 8, 8);
		CachedStorageMoney = StorageGold;
		OnStorageMoneyUpdated.Broadcast(StorageGold);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PMARKET_TITLE_FB && PacketSize >= 9)
	{
		const FString Title = DecodeRanBytes(PacketData + 8, FMath::Min(101, PacketSize - 8));
		OnPMarketFeedback.Broadcast(MsgType, 1, Title);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PMARKET_REGITEM_FB && PacketSize >= 32)
	{
		// SNETPC_PMARKET_REGITEM_FB: [8..11]=emFB, [12..13]=wPosX, [14..15]=wPosY, [16..23]=llMoney, [24..27]=dwNum, [28..29]=SaleX, [30..31]=SaleY
		int32 Fb = 0;
		uint16 SaleX = 0, SaleY = 0;
		FMemory::Memcpy(&Fb, PacketData + 8, 4);
		FMemory::Memcpy(&SaleX, PacketData + 28, 2);
		FMemory::Memcpy(&SaleY, PacketData + 30, 2);
		OnPMarketFeedback.Broadcast(MsgType, Fb, FString::Printf(TEXT("%u,%u"), SaleX, SaleY));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PMARKET_DISITEM_FB && PacketSize >= 12)
	{
		uint16 SaleX = 0, SaleY = 0;
		FMemory::Memcpy(&SaleX, PacketData + 8, 2);
		FMemory::Memcpy(&SaleY, PacketData + 10, 2);
		OnPMarketFeedback.Broadcast(MsgType, 1, FString::Printf(TEXT("%u,%u"), SaleX, SaleY));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PMARKET_OPEN_FB && PacketSize >= 12)
	{
		int32 Fb = 0;
		FMemory::Memcpy(&Fb, PacketData + 8, 4);
		OnPMarketFeedback.Broadcast(MsgType, Fb, (Fb == 1) ? TEXT("OK") : TEXT("FAIL"));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PMARKET_OPEN_BRD && PacketSize >= 16)
	{
		uint32 SellerId = 0;
		FMemory::Memcpy(&SellerId, PacketData + 8, 4);
		const FString Title = DecodeRanBytes(PacketData + 12, FMath::Min(101, PacketSize - 12));
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(SellerId)))
		{
			RP->bPrivateMarketOpen = true;
			RP->MarketTitle = Title;
		}
		OnPMarketStateChanged.Broadcast(static_cast<int32>(SellerId), true, Title);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PMARKET_CLOSE_BRD && PacketSize >= 12)
	{
		uint32 SellerId = 0;
		FMemory::Memcpy(&SellerId, PacketData + 8, 4);
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(SellerId)))
		{
			RP->bPrivateMarketOpen = false;
			RP->MarketTitle.Reset();
		}
		OnPMarketStateChanged.Broadcast(static_cast<int32>(SellerId), false, TEXT(""));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PMARKET_BUY_FB && PacketSize >= 24)
	{
		// SNETPC_PMARKET_BUY_FB: [8..11]=emFB, [12..15]=dwGaeaID, [16..17]=SaleX, [18..19]=SaleY, [20..23]=dwNum, [24..56]=szName
		int32 Fb = 0;
		FMemory::Memcpy(&Fb, PacketData + 8, 4);
		const FString BuyerName = (PacketSize > 24) ? DecodeRanBytes(PacketData + 24, FMath::Min(33, PacketSize - 24)) : TEXT("");
		OnPMarketFeedback.Broadcast(MsgType, Fb, BuyerName);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PMARKET_ITEM_INFO_BRD && PacketSize >= 113)
	{
		// #pragma pack(1) SNETPC_PMARKET_ITEM_INFO_BRD (113B):
		// [8..11]=dwGaeaID, [12..13]=SaleX, [14..15]=SaleY, [16..17]=InvenX, [18..19]=InvenY,
		// [20..99]=SITEMCUSTOM(80B), [100..107]=llPRICE, [108..111]=dwNUMBER, [112]=bSOLD
		FRanPMarketItemInfo MItem;
		uint32 SellerId = 0, Num = 1;
		uint16 SX = 0, SY = 0, IX = 0, IY = 0;
		int64 Price = 0;
		FMemory::Memcpy(&SellerId, PacketData + 8, 4);
		FMemory::Memcpy(&SX, PacketData + 12, 2);
		FMemory::Memcpy(&SY, PacketData + 14, 2);
		FMemory::Memcpy(&IX, PacketData + 16, 2);
		FMemory::Memcpy(&IY, PacketData + 18, 2);
		DecodeSItemCustom80(PacketData + 20, MItem);
		FMemory::Memcpy(&Price, PacketData + 100, 8);
		FMemory::Memcpy(&Num, PacketData + 108, 4);
		MItem.SellerGaeaID = static_cast<int32>(SellerId);
		MItem.SaleX = static_cast<int32>(SX);
		MItem.SaleY = static_cast<int32>(SY);
		MItem.InvenPosX = static_cast<int32>(IX);
		MItem.InvenPosY = static_cast<int32>(IY);
		MItem.Price = FMath::Max<int64>(0, Price);
		MItem.TurnNum = FMath::Max<int32>(1, static_cast<int32>(Num));
		MItem.bSold = (PacketData[112] != 0);
		OnPMarketItemReceived.Broadcast(MItem);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PMARKET_ITEM_UPDATE_BRD && PacketSize >= 21)
	{
		// #pragma pack(1) SNETPC_PMARKET_ITEM_UPDATE_BRD (21B):
		// [8..11]=dwGaeaID, [12..13]=SaleX, [14..15]=SaleY, [16..19]=dwNUMBER, [20]=bSOLD
		uint32 SellerId = 0, RemainNum = 0;
		uint16 SX = 0, SY = 0;
		FMemory::Memcpy(&SellerId, PacketData + 8, 4);
		FMemory::Memcpy(&SX, PacketData + 12, 2);
		FMemory::Memcpy(&SY, PacketData + 14, 2);
		FMemory::Memcpy(&RemainNum, PacketData + 16, 4);
		const bool bSold = (PacketData[20] != 0);
		OnPMarketItemUpdated.Broadcast(static_cast<int32>(SellerId), static_cast<int32>(SX), static_cast<int32>(SY), static_cast<int32>(RemainNum), bSold);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TRADE_FB && PacketSize >= 16)
	{
		// #pragma pack(1) SNET_TRADE_FB: [8..11]=dwTargetID, [12..15]=emAns
		uint32 TarId = 0;
		int32 Ans = 0;
		FMemory::Memcpy(&TarId, PacketData + 8, 4);
		FMemory::Memcpy(&Ans, PacketData + 12, 4);
		OnTradeAnswerFeedback.Broadcast(static_cast<int32>(TarId), Ans);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TRADE_TAR && PacketSize >= 12)
	{
		// #pragma pack(1) SNET_TRADE_TAR: [8..11]=DWORD dwMasterID
		uint32 MasterId = 0;
		FMemory::Memcpy(&MasterId, PacketData + 8, 4);
		SetStatus(FString::Printf(TEXT("TRADE_TAR from GaeaID=%u"), MasterId));
		OnTradeInviteReceived.Broadcast(static_cast<int32>(MasterId));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TRADE_MONEY_TAR && PacketSize >= 20)
	{
		// #pragma pack(1) SNET_TRADE_MONEY_TAR (20B): [8..11]=dwGaeaID, [12..19]=int64 lnMoney
		uint32 GaeaId = 0;
		int64 PartnerGold = 0;
		FMemory::Memcpy(&GaeaId, PacketData + 8, 4);
		FMemory::Memcpy(&PartnerGold, PacketData + 12, 8);
		OnTradeStateUpdated.Broadcast(1, PartnerGold, static_cast<int32>(GaeaId), 0); // 1=PartnerMoney
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TRADE_LOCK_TAR && PacketSize >= 16)
	{
		// #pragma pack(1) SNET_TRADE_LOCK_TAR (16B): [8..11]=dwGaeaID, [12..15]=emFB
		uint32 GaeaId = 0;
		int32 Fb = 0;
		FMemory::Memcpy(&GaeaId, PacketData + 8, 4);
		FMemory::Memcpy(&Fb, PacketData + 12, 4);
		OnTradeStateUpdated.Broadcast(2, (Fb == 0) ? 1 : 0, static_cast<int32>(GaeaId), Fb); // 2=PartnerLock
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TRADE_AGREE_TAR && PacketSize >= 16)
	{
		// #pragma pack(1) SNET_TRADE_AGREE_TAR (16B): [8..11]=dwGaeaID, [12..15]=emFB
		uint32 GaeaId = 0;
		int32 Fb = 0;
		FMemory::Memcpy(&GaeaId, PacketData + 8, 4);
		FMemory::Memcpy(&Fb, PacketData + 12, 4);
		OnTradeStateUpdated.Broadcast(3, (Fb == 0) ? 1 : 0, static_cast<int32>(GaeaId), Fb); // 3=PartnerAgree
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TRADE_COMPLETE_TAR)
	{
		OnTradeStateUpdated.Broadcast(4, 1, 0, 0); // 4=Complete
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TRADE_CANCEL_TAR)
	{
		OnTradeStateUpdated.Broadcast(5, 0, 0, 0); // 5=Cancelled
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TRADE_ITEM_REGIST_TAR && PacketSize >= 108)
	{
		// #pragma pack(1) SNET_TRADE_ITEM_REGIST_TAR (108B):
		// [8..11]=dwGaeaID, [12..107]=SINVENITEM(96B): wPosX@[12..13], wPosY@[14..15], SITEMCUSTOM(80B)@[20..99]
		uint32 GaeaId = 0;
		uint16 TX = 0, TY = 0;
		FMemory::Memcpy(&GaeaId, PacketData + 8, 4);
		FMemory::Memcpy(&TX, PacketData + 12, 2);
		FMemory::Memcpy(&TY, PacketData + 14, 2);
		FRanInvenItemInfo TempItem;
		TempItem.PosX = static_cast<int32>(TX);
		TempItem.PosY = static_cast<int32>(TY);
		DecodeSItemCustom80(PacketData + 20, TempItem);
		const bool bIsMine = (GaeaId == LocalGaeaID);
		LastTradeRegistItem = TempItem;
		bLastTradeRegistMine = bIsMine;
		OnTradeItemRegist.Broadcast(static_cast<int32>(GaeaId), bIsMine, TempItem);
		const int64 PackedMeta = (static_cast<int64>(GaeaId) << 32) | (static_cast<int64>(TX) << 16) | static_cast<int64>(TY);
		OnTradeStateUpdated.Broadcast(6, PackedMeta, TempItem.MainID, TempItem.SubID); // 6=PartnerItem
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TRADE_ITEM_REMOVE_TAR && PacketSize >= 16)
	{
		// #pragma pack(1) SNET_TRADE_ITEM_REMOVE_TAR (16B): [8..11]=dwGaeaID, [12..13]=wPosX, [14..15]=wPosY
		uint32 GaeaId = 0;
		uint16 TX = 0, TY = 0;
		FMemory::Memcpy(&GaeaId, PacketData + 8, 4);
		FMemory::Memcpy(&TX, PacketData + 12, 2);
		FMemory::Memcpy(&TY, PacketData + 14, 2);
		OnTradeItemRemoved.Broadcast(static_cast<int32>(GaeaId), static_cast<int32>(TX), static_cast<int32>(TY));
		return;
	}
	if ((MsgType == RAN_MSG_GCTRL_CLUB_NEW_FB || MsgType == RAN_MSG_GCTRL_CLUB_DISSOLUTION_FB || MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_SECEDE_FB) && PacketSize >= 12)
	{
		int32 FbCode = 0;
		FMemory::Memcpy(&FbCode, PacketData + 8, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_FB Msg=%d Code=%d"), MsgType, FbCode);
		SetStatus(FbCode == 1 ? TEXT("[Club] ดำเนินการคลับสำเร็จ") : TEXT("[Club] ไม่สามารถดำเนินการคลับได้"));
		OnClubFeedback.Broadcast(MsgType, FbCode);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_REQ_ASK && PacketSize >= 78)
	{
		// SNET_CLUB_MEMBER_REQ_ASK: [8..11]=dwMaster, [12..44]=szClubName[33], [45..77]=szMasterName[33]
		uint32 MasterId = 0;
		FMemory::Memcpy(&MasterId, PacketData + 8, 4);
		const FString ClubName = DecodeRanBytes(PacketData + 12, 33);
		const FString MasterName = DecodeRanBytes(PacketData + 45, 33);
		OnClubInviteReceived.Broadcast(static_cast<int32>(MasterId), ClubName, MasterName);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_REQ_FB && PacketSize >= 45)
	{
		// SNET_CLUB_MEMBER_REQ_FB: [8..40]=szReqName[33], [41..44]=emFB
		const FString ReqName = DecodeRanBytes(PacketData + 8, 33);
		int32 FbCode = 0;
		FMemory::Memcpy(&FbCode, PacketData + 41, 4);
		SetStatus(FString::Printf(TEXT("CLUB_MEMBER_REQ_FB: %s -> %d"), *ReqName, FbCode));
		OnClubFeedback.Broadcast(MsgType, FbCode);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_DEL_2CLT)
	{
		ActiveClubInfo = FRanClubInfo();
		CachedClubMembers.Reset();
		OnClubInfoReceived.Broadcast(ActiveClubInfo);
		OnClubMembersUpdated.Broadcast(CachedClubMembers);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_INFO_2CLT && PacketSize >= 127)
	{
		// #pragma pack(1) SNET_CLUB_INFO_2CLT:
		// [8..11]=dwClubID, [12..44]=szClubName, [45..77]=szNickName, [78..81]=dwMasterID,
		// [82..114]=szMasterName, [115..118]=dwCDCertifior, [119..122]=dwRank, [123..126]=dwMarkVER,
		// [127..142]=tOrganize/tDissolution, [143..643]=szNotice[501]
		uint32 CId = 0, MId = 0, CDCert = 0, RankVal = 0, MarkV = 0;
		FMemory::Memcpy(&CId, PacketData + 8, 4);
		FMemory::Memcpy(&MId, PacketData + 78, 4);
		FMemory::Memcpy(&CDCert, PacketData + 115, 4);
		FMemory::Memcpy(&RankVal, PacketData + 119, 4);
		FMemory::Memcpy(&MarkV, PacketData + 123, 4);
		ActiveClubInfo.ClubID = static_cast<int32>(CId);
		ActiveClubInfo.ClubName = DecodeRanBytes(PacketData + 12, 33);
		ActiveClubInfo.NickName = DecodeRanBytes(PacketData + 45, 33);
		ClubMyNickName = ActiveClubInfo.NickName;
		ActiveClubInfo.MasterID = static_cast<int32>(MId);
		ActiveClubInfo.MasterName = DecodeRanBytes(PacketData + 82, 33);
		ActiveClubInfo.CDCert = static_cast<int32>(CDCert);
		ActiveClubInfo.Rank = static_cast<int32>(RankVal);
		ActiveClubInfo.MarkVer = static_cast<int32>(MarkV);
		if (PacketSize > 143)
		{
			ActiveClubInfo.Notice = DecodeRanBytes(PacketData + 143, FMath::Min(501, PacketSize - 143));
		}
		OnClubInfoReceived.Broadcast(ActiveClubInfo);
		return;
	}
	if (MsgType == RAN_MSG_LOBBY_CLUB_INFO && PacketSize >= 90)
	{
		// #pragma pack(1) SNETLOBBY_CLUB_INFO:
		// [8..11]=dwClubID, [12..44]=szClubName, [45..48]=dwRank, [49..52]=dwMarkVER,
		// [53..56]=dwMasterID, [57..89]=szMasterName, [90..93]=dwCDCertifior, [126..626]=szNotice[501]
		uint32 CId = 0, RankVal = 0, MarkV = 0, MId = 0;
		FMemory::Memcpy(&CId, PacketData + 8, 4);
		FMemory::Memcpy(&RankVal, PacketData + 45, 4);
		FMemory::Memcpy(&MarkV, PacketData + 49, 4);
		FMemory::Memcpy(&MId, PacketData + 53, 4);
		ActiveClubInfo.ClubID = static_cast<int32>(CId);
		ActiveClubInfo.ClubName = DecodeRanBytes(PacketData + 12, 33);
		ActiveClubInfo.Rank = static_cast<int32>(RankVal);
		ActiveClubInfo.MarkVer = static_cast<int32>(MarkV);
		ActiveClubInfo.MasterID = static_cast<int32>(MId);
		ActiveClubInfo.MasterName = DecodeRanBytes(PacketData + 57, 33);
		if (PacketSize >= 94)
		{
			uint32 CDCert = 0;
			FMemory::Memcpy(&CDCert, PacketData + 90, 4);
			ActiveClubInfo.CDCert = static_cast<int32>(CDCert);
		}
		if (PacketSize > 126)
		{
			ActiveClubInfo.Notice = DecodeRanBytes(PacketData + 126, FMath::Min(501, PacketSize - 126));
		}
		OnClubInfoReceived.Broadcast(ActiveClubInfo);
		return;
	}
	if ((MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_2CLT || MsgType == RAN_MSG_LOBBY_CLUB_MEMBER) && PacketSize >= 12)
	{
		// #pragma pack(1) SNET_CLUB_MEMBER_2CLT / SNETLOBBY_CLUB_MEMBER:
		// [8..11]=dwMemberNum, [12..]=SCLUBMEMBER (41B stride: dwID@+0, dwFlag@+4, szMember[33]@+8)
		uint32 MemberNum = 0;
		FMemory::Memcpy(&MemberNum, PacketData + 8, 4);
		constexpr int32 Stride = 41;
		const int32 MaxCount = FMath::Min<int32>(static_cast<int32>(MemberNum), (PacketSize - 12) / Stride);
		CachedClubMembers.Reset();
		ActiveClubInfo.MemberNames.Reset();
		for (int32 i = 0; i < MaxCount; ++i)
		{
			const uint8* Entry = PacketData + 12 + i * Stride;
			FRanClubMemberInfo M;
			uint32 CID = 0, Flags = 0;
			FMemory::Memcpy(&CID, Entry + 0, 4);
			FMemory::Memcpy(&Flags, Entry + 4, 4);
			M.CharID = static_cast<int32>(CID);
			M.Flags = static_cast<int32>(Flags);
			M.MemberName = DecodeRanBytes(Entry + 8, 33);
			CachedClubMembers.Add(M);
			ActiveClubInfo.MemberNames.Add(M.MemberName);
		}
		OnClubMembersUpdated.Broadcast(CachedClubMembers);
		OnClubInfoReceived.Broadcast(ActiveClubInfo);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_INFO_BRD && PacketSize >= 21)
	{
		// #pragma pack(1) SNET_CLUB_INFO_BRD: [8..11]=dwGaeaID, [12..15]=dwClubID, [16..19]=dwMarkVer, [20..52]=szNickName
		uint32 GId = 0, CId = 0, MarkV = 0;
		FMemory::Memcpy(&GId, PacketData + 8, 4);
		FMemory::Memcpy(&CId, PacketData + 12, 4);
		FMemory::Memcpy(&MarkV, PacketData + 16, 4);
		const FString Nick = DecodeRanBytes(PacketData + 20, FMath::Min(33, PacketSize - 20));
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(GId)))
		{
			RP->ClubID = static_cast<int32>(CId);
			RP->ClubMarkVer = static_cast<int32>(MarkV);
			RP->ClubName = Nick;
		}
		OnRemoteClubUpdated.Broadcast(static_cast<int32>(GId), static_cast<int32>(CId), static_cast<int32>(MarkV), Nick);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_INFO_MARK_BRD && PacketSize >= 16)
	{
		uint32 GId = 0, MarkV = 0;
		FMemory::Memcpy(&GId, PacketData + 8, 4);
		FMemory::Memcpy(&MarkV, PacketData + 12, 4);
		int32 ClubIDVal = 0;
		FString Nick;
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(GId)))
		{
			RP->ClubMarkVer = static_cast<int32>(MarkV);
			ClubIDVal = RP->ClubID;
			Nick = RP->ClubName;
		}
		OnRemoteClubUpdated.Broadcast(static_cast<int32>(GId), ClubIDVal, static_cast<int32>(MarkV), Nick);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_MARK_INFO_FB && PacketSize >= 20)
	{
		// #pragma pack(1) SNET_CLUB_MARK_INFO_FB (724B): [8..11]=emFB (1=EMCLUB_MARK_INFO_FB_OK), [12..15]=dwClubID, [16..19]=dwMarkVER, [20..723]=aryMark (704B BGRA)
		int32 Fb = 0;
		uint32 CId = 0, MarkV = 0;
		FMemory::Memcpy(&Fb, PacketData + 8, 4);
		FMemory::Memcpy(&CId, PacketData + 12, 4);
		FMemory::Memcpy(&MarkV, PacketData + 16, 4);
		if (Fb == 1 && PacketSize >= 724)
		{
			TArray<uint8> Pixels;
			Pixels.Append(PacketData + 20, 704);
			OnClubMarkReceived.Broadcast(static_cast<int32>(CId), static_cast<int32>(MarkV), Pixels);
		}
		else
		{
			UE_LOG(LogRanNetBridge, Warning, TEXT("[RanNetBridge] CLUB_MARK_INFO_FB failed or truncated: ClubID=%u FB=%d Size=%d"), CId, Fb, PacketSize);
		}
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_NOTICE_FB && PacketSize >= 12)
	{
		// SNET_CLUB_NOTICE_FB: [8..11]=emFB (1=EMCLUB_NOTICE_FB_OK), [12..430]=szNotice[419]
		int32 Fb = 0;
		FMemory::Memcpy(&Fb, PacketData + 8, 4);
		const FString Notice = (PacketSize > 12) ? DecodeRanBytes(PacketData + 12, FMath::Min(419, PacketSize - 12)) : TEXT("");
		if (Fb == 1)
		{
			ActiveClubInfo.Notice = Notice;
		}
		OnClubNoticeUpdated.Broadcast(Fb, Notice);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_NOTICE_CLT && PacketSize >= 9)
	{
		const FString Notice = DecodeRanBytes(PacketData + 8, FMath::Min(419, PacketSize - 8));
		ActiveClubInfo.Notice = Notice;
		OnClubNoticeUpdated.Broadcast(1, Notice);
		OnClubInfoReceived.Broadcast(ActiveClubInfo);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_STORAGE_RESET)
	{
		// #pragma pack(1) SNET_CLUB_STORAGE_RESET (8B)
		bClubStorageValid = false;
		CachedClubStorageMoney = 0;
		CachedClubStorageByChannel.Reset();
		OnClubStorageReset.Broadcast();
		OnClubStorageMoneyUpdated.Broadcast(0);
		OnClubStorageListUpdated.Broadcast(0, TArray<FRanStorageItemInfo>());
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_GETSTORAGE_FB && PacketSize >= 24)
	{
		// Compatible layout with SNETPC_REQ_GETSTORAGE_FB if returned: [8..15]=int64 lnMoney, [16..19]=dwChannel
		int64 GoldVal = 0;
		uint32 Ch = 0;
		FMemory::Memcpy(&GoldVal, PacketData + 8, 8);
		FMemory::Memcpy(&Ch, PacketData + 16, 4);
		bClubStorageValid = true;
		CachedClubStorageMoney = GoldVal;
		CachedClubStorageByChannel.FindOrAdd(static_cast<int32>(Ch)).Reset();
		OnClubStorageMoneyUpdated.Broadcast(GoldVal);
		OnClubStorageListUpdated.Broadcast(static_cast<int32>(Ch), GetCachedClubStorageItems(static_cast<int32>(Ch)));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_STORAGE_UPDATE_MONEY && PacketSize >= 16)
	{
		// #pragma pack(1) SNET_CLUB_STORAGE_UPDATE_MONEY (16B): [8..15]=LONGLONG lnMoney
		int64 ClubGold = 0;
		FMemory::Memcpy(&ClubGold, PacketData + 8, 8);
		bClubStorageValid = true;
		CachedClubStorageMoney = ClubGold;
		OnClubStorageMoneyUpdated.Broadcast(ClubGold);
		return;
	}
	if ((MsgType == RAN_MSG_GCTRL_CLUB_GETSTORAGE_ITEM || MsgType == RAN_MSG_GCTRL_CLUB_STORAGE_INSERT) && PacketSize >= 108)
	{
		// #pragma pack(1) SNET_CLUB_GETSTORAGE_ITEM / SNET_CLUB_STORAGE_INSERT (108B):
		// [8..11]=dwChannel, [12..107]=SINVENITEM(96B): wPosX@[12..13], wPosY@[14..15], SITEMCUSTOM(80B)@[20..99]
		FRanStorageItemInfo SItem;
		uint32 Ch = 0;
		uint16 PX = 0, PY = 0;
		FMemory::Memcpy(&Ch, PacketData + 8, 4);
		FMemory::Memcpy(&PX, PacketData + 12, 2);
		FMemory::Memcpy(&PY, PacketData + 14, 2);
		SItem.Channel = static_cast<int32>(Ch);
		SItem.PosX = static_cast<int32>(PX);
		SItem.PosY = static_cast<int32>(PY);
		DecodeSItemCustom80(PacketData + 20, SItem);
		bClubStorageValid = true;
		if (SItem.MainID >= 0 && SItem.SubID >= 0)
		{
			UpsertCachedClubStorageItem(SItem);
			OnClubStorageItemReceived.Broadcast(SItem);
			OnClubStorageListUpdated.Broadcast(SItem.Channel, GetCachedClubStorageItems(SItem.Channel));
		}
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_STORAGE_DELETE && PacketSize >= 16)
	{
		// #pragma pack(1) SNET_CLUB_STORAGE_DELETE (16B): [8..11]=dwChannel, [12..13]=wPosX, [14..15]=wPosY
		uint32 Ch = 0;
		uint16 PX = 0, PY = 0;
		FMemory::Memcpy(&Ch, PacketData + 8, 4);
		FMemory::Memcpy(&PX, PacketData + 12, 2);
		FMemory::Memcpy(&PY, PacketData + 14, 2);
		RemoveCachedClubStorageItem(static_cast<int32>(Ch), static_cast<int32>(PX), static_cast<int32>(PY));
		OnClubStorageItemRemoved.Broadcast(static_cast<int32>(Ch), static_cast<int32>(PX), static_cast<int32>(PY));
		OnClubStorageListUpdated.Broadcast(static_cast<int32>(Ch), GetCachedClubStorageItems(static_cast<int32>(Ch)));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_STORAGE_DEL_INS && PacketSize >= 112)
	{
		// #pragma pack(1) SNET_CLUB_STORAGE_DEL_AND_INS (116B):
		// [8..11]=dwChannel, [12..13]=wDelX, [14..15]=wDelY, [16..111]=SINVENITEM(96B): InsX@[16..17], InsY@[18..19], SITEMCUSTOM@[24..103]
		uint32 Ch = 0;
		uint16 DelX = 0, DelY = 0, InsX = 0, InsY = 0;
		FMemory::Memcpy(&Ch, PacketData + 8, 4);
		FMemory::Memcpy(&DelX, PacketData + 12, 2);
		FMemory::Memcpy(&DelY, PacketData + 14, 2);
		FMemory::Memcpy(&InsX, PacketData + 16, 2);
		FMemory::Memcpy(&InsY, PacketData + 18, 2);

		RemoveCachedClubStorageItem(static_cast<int32>(Ch), static_cast<int32>(DelX), static_cast<int32>(DelY));
		OnClubStorageItemRemoved.Broadcast(static_cast<int32>(Ch), static_cast<int32>(DelX), static_cast<int32>(DelY));

		FRanStorageItemInfo SItem;
		SItem.Channel = static_cast<int32>(Ch);
		SItem.PosX = static_cast<int32>(InsX);
		SItem.PosY = static_cast<int32>(InsY);
		DecodeSItemCustom80(PacketData + 24, SItem);
		if (SItem.MainID >= 0 && SItem.SubID >= 0)
		{
			UpsertCachedClubStorageItem(SItem);
			OnClubStorageItemReceived.Broadcast(SItem);
		}
		OnClubStorageListUpdated.Broadcast(static_cast<int32>(Ch), GetCachedClubStorageItems(static_cast<int32>(Ch)));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_STORAGE_UPDATE_ITEM && PacketSize >= 18)
	{
		// #pragma pack(1) SNET_CLUB_STORAGE_UPDATE_ITEM (18B): [8..11]=dwChannel, [12..13]=wPosX, [14..15]=wPosY, [16..17]=wTurnNum
		uint32 Ch = 0;
		uint16 PX = 0, PY = 0, Turn = 1;
		FMemory::Memcpy(&Ch, PacketData + 8, 4);
		FMemory::Memcpy(&PX, PacketData + 12, 2);
		FMemory::Memcpy(&PY, PacketData + 14, 2);
		FMemory::Memcpy(&Turn, PacketData + 16, 2);
		const int32 ChInt = static_cast<int32>(Ch);
		if (TArray<FRanStorageItemInfo>* List = CachedClubStorageByChannel.Find(ChInt))
		{
			for (FRanStorageItemInfo& Entry : *List)
			{
				if (Entry.PosX == PX && Entry.PosY == PY)
				{
					Entry.TurnNum = static_cast<int32>(Turn);
					OnClubStorageItemReceived.Broadcast(Entry);
					OnClubStorageListUpdated.Broadcast(ChInt, GetCachedClubStorageItems(ChInt));
					break;
				}
			}
		}
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_SUBMASTER_FB && PacketSize >= 20)
	{
		// #pragma pack(1) SNET_CLUB_SUBMASTER_FB (20B): [8..11]=emFB, [12..15]=dwCharID, [16..19]=dwFlags
		int32 EmFB = 0;
		uint32 CharID = 0, Flags = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		FMemory::Memcpy(&CharID, PacketData + 12, 4);
		FMemory::Memcpy(&Flags, PacketData + 16, 4);
		if (CharID > 0 && (EmFB == 1 || EmFB == 3)) // EMCLUBSUBMASTER_FB_OK(1) | EMCLUBSUBMASTER_FB_RESET(3)
		{
			for (FRanClubMemberInfo& M : CachedClubMembers)
			{
				if (static_cast<uint32>(M.CharID) == CharID)
				{
					M.Flags = static_cast<int32>(Flags);
					OnClubMembersUpdated.Broadcast(CachedClubMembers);
					break;
				}
			}
		}
		OnClubSubMasterFeedback.Broadcast(EmFB, static_cast<int32>(CharID), static_cast<int32>(Flags));
		OnClubFeedback.Broadcast(MsgType, EmFB);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_SUBMASTER_BRD && PacketSize >= 20)
	{
		// #pragma pack(1) SNET_CLUB_SUBMASTER_BRD (20B): [8..11]=dwCharID, [12..15]=dwFlags, [16..19]=dwCDCertifior
		uint32 CharID = 0, Flags = 0, CDCert = 0;
		FMemory::Memcpy(&CharID, PacketData + 8, 4);
		FMemory::Memcpy(&Flags, PacketData + 12, 4);
		FMemory::Memcpy(&CDCert, PacketData + 16, 4);
		for (FRanClubMemberInfo& M : CachedClubMembers)
		{
			if (static_cast<uint32>(M.CharID) == CharID)
			{
				M.Flags = static_cast<int32>(Flags);
				break;
			}
		}
		ActiveClubInfo.CDCert = static_cast<int32>(CDCert);
		OnClubMembersUpdated.Broadcast(CachedClubMembers);
		OnClubInfoReceived.Broadcast(ActiveClubInfo);
		OnClubSubMasterUpdated.Broadcast(static_cast<int32>(CharID), static_cast<int32>(Flags), static_cast<int32>(CDCert));
		return;
	}
	if (MsgType == RAN_MSG_PET_REQ_USECARD_FB && PacketSize >= 40)
	{
		// #pragma pack(1) SNETPET_REQ_USEPETCARD_FB:
		// [8..20]=m_szName[13], [21..24]=m_emTYPE, [25..28]=m_dwGUID, [29..32]=m_sPetID, ... [PacketSize-8]=emFB, [PacketSize-4]=m_dwPetID
		int32 PetType = -1, Fb = 1;
		uint32 GUID = 0, PetID = 0;
		uint16 PM = 0xFFFF, PS = 0xFFFF;
		FMemory::Memcpy(&PetType, PacketData + 21, 4);
		FMemory::Memcpy(&GUID, PacketData + 25, 4);
		FMemory::Memcpy(&PM, PacketData + 29, 2);
		FMemory::Memcpy(&PS, PacketData + 31, 2);
		FMemory::Memcpy(&Fb, PacketData + PacketSize - 8, 4);
		FMemory::Memcpy(&PetID, PacketData + PacketSize - 4, 4);
		if (Fb == 0)
		{
			bPetActive = true;
			ActivePetGUID = static_cast<int32>(GUID);
			ActivePetID = static_cast<int32>(PetID);
			ActivePetType = PetType;
			ActivePetMainID = (PM != 0xFFFF) ? static_cast<int32>(PM) : -1;
			ActivePetSubID = (PS != 0xFFFF) ? static_cast<int32>(PS) : -1;
		}
		OnPetStateChanged.Broadcast(bPetActive, ActivePetGUID, ActivePetID, ActivePetType, Fb);
		return;
	}
	if (MsgType == RAN_MSG_PET_REQ_UNUSECARD_FB && PacketSize >= 12)
	{
		uint32 GUID = 0;
		FMemory::Memcpy(&GUID, PacketData + 8, 4);
		if (static_cast<int32>(GUID) == ActivePetGUID || ActivePetGUID >= 0)
		{
			bPetActive = false;
			ActivePetGUID = -1;
			ActivePetID = -1;
			ActivePetType = -1;
		}
		OnPetStateChanged.Broadcast(false, static_cast<int32>(GUID), -1, -1, 0);
		return;
	}
	if (MsgType == RAN_MSG_PET_DROPPET && PacketSize >= 52)
	{
		// Unpacked SNETPET_DROP_PET (320B total, SDROPPET 312B at [8]):
		// m_szName[13]@[8..20], m_emTYPE@[24..27], m_dwGUID@[28..31], m_sPetID@[32..35],
		// m_dwOwner@[48..51], m_dwPetID@[316..319]
		int32 PetType = -1;
		uint32 GUID = 0, Owner = 0, PetID = 0;
		uint16 PM = 0xFFFF, PS = 0xFFFF;
		FMemory::Memcpy(&PetType, PacketData + 24, 4);
		FMemory::Memcpy(&GUID, PacketData + 28, 4);
		FMemory::Memcpy(&PM, PacketData + 32, 2);
		FMemory::Memcpy(&PS, PacketData + 34, 2);
		FMemory::Memcpy(&Owner, PacketData + 48, 4);
		if (PacketSize >= 320)
		{
			FMemory::Memcpy(&PetID, PacketData + 316, 4);
		}
		if (static_cast<int32>(Owner) == LocalGaeaID)
		{
			bPetActive = true;
			ActivePetGUID = static_cast<int32>(GUID);
			ActivePetType = PetType;
			if (PM != 0xFFFF && PS != 0xFFFF)
			{
				ActivePetMainID = static_cast<int32>(PM);
				ActivePetSubID = static_cast<int32>(PS);
			}
			if (PacketSize >= 320 && PetID != 0)
			{
				ActivePetID = static_cast<int32>(PetID);
			}
			OnPetStateChanged.Broadcast(true, ActivePetGUID, ActivePetID, ActivePetType, 0);
		}
		return;
	}
	if ((MsgType == RAN_MSG_PET_GETRIGHTOFITEM_A_FB || MsgType == RAN_MSG_PET_GETRIGHTOFITEM_B_FB) && PacketSize >= 16)
	{
		// [8..9]=wSum, [10..]=STARGETID[30] (20B each) or tail emFB@[PacketSize-4]
		const bool bIsSkillB = (MsgType == RAN_MSG_PET_GETRIGHTOFITEM_B_FB);
		int32 Fb = 0;
		FMemory::Memcpy(&Fb, PacketData + PacketSize - 4, 4);
		uint16 Sum = 0;
		FMemory::Memcpy(&Sum, PacketData + 8, 2);
		const int32 MaxCount = FMath::Min<int32>(static_cast<int32>(Sum), (PacketSize - 14) / 20);
		for (int32 i = 0; i < MaxCount; ++i)
		{
			const uint8* TargetEntry = PacketData + 10 + i * 20;
			int32 CrowType = 0;
			uint32 TargetGlobID = 0;
			FMemory::Memcpy(&CrowType, TargetEntry + 0, 4);
			FMemory::Memcpy(&TargetGlobID, TargetEntry + 4, 4);
			if (TargetGlobID != 0xFFFFFFFFu)
			{
				SendPickupField(CrowType, static_cast<int32>(TargetGlobID), true);
			}
		}
		OnPetRightOfItem.Broadcast(Fb, bIsSkillB);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_BATTLEINFO_PC && PacketSize >= 201)
	{
		// #pragma pack(1) SNET_TYRANNY_A2C_BATTLEINFO_PC (226B):
		// [8..187]=TYRANNY_SCHED_NEXT(180B), [188..191]=emState, [192..195]=fRemain, [200]=bRegistered
		int32 StateVal = 0;
		float Remain = 0.f;
		FMemory::Memcpy(&StateVal, PacketData + 188, 4);
		FMemory::Memcpy(&Remain, PacketData + 192, 4);
		TyrannyState.State = StateVal;
		TyrannyState.RemainTimeSec = Remain;
		TyrannyState.bRegistered = (PacketData[200] != 0);
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_STATE_REGISTER && PacketSize >= 12)
	{
		float Remain = 0.f;
		FMemory::Memcpy(&Remain, PacketData + 8, 4);
		TyrannyState.State = 1;
		TyrannyState.RemainTimeSec = Remain;
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_STATE_BATTLE && PacketSize >= 12)
	{
		float Remain = 0.f;
		FMemory::Memcpy(&Remain, PacketData + 8, 4);
		TyrannyState.State = 2;
		TyrannyState.RemainTimeSec = Remain;
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_STATE_REWARD && PacketSize >= 14)
	{
		float Remain = 0.f;
		uint16 Winner = 3;
		FMemory::Memcpy(&Remain, PacketData + 8, 4);
		FMemory::Memcpy(&Winner, PacketData + 12, 2);
		TyrannyState.State = 3;
		TyrannyState.RemainTimeSec = Remain;
		TyrannyState.SchoolWinner = static_cast<int32>(Winner);
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_STATE_ENDED)
	{
		TyrannyState.State = 0;
		TyrannyState.RemainTimeSec = 0.0f;
		TyrannyState.bRegistered = false;
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_TOBATTLE_TIME && PacketSize >= 10)
	{
		uint16 Secs = 0;
		FMemory::Memcpy(&Secs, PacketData + 8, 2);
		TyrannyState.RemainTimeSec = static_cast<float>(Secs);
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_A2FC_NEXTSCHED && PacketSize >= 192)
	{
		// #pragma pack(1) SNET_TYRANNY_A2FC_NEXTSCHED (192B): [8..187]=TYRANNY_SCHED_NEXT(180B), [188..191]=fRemainTimeToNextBattle
		float NextRemain = 0.f;
		FMemory::Memcpy(&NextRemain, PacketData + 188, 4);
		TyrannyState.NextStartRemainTimeSec = NextRemain;
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_F2C_TOWER_CAPTURE && PacketSize >= 18)
	{
		// #pragma pack(1) SNETPC_TYRANNY_F2C_TOWER_CAPTURE (55B):
		// [8..9]=wTowerSchool, [10..11]=wTowerIndex, [12..13]=wTowerScore, [14..17]=dwClubID
		uint16 Sch = 3, Idx = 0;
		uint32 CID = 0;
		FMemory::Memcpy(&Sch, PacketData + 8, 2);
		FMemory::Memcpy(&Idx, PacketData + 10, 2);
		FMemory::Memcpy(&CID, PacketData + 14, 4);
		if (TyrannyTowerSchools.IsValidIndex(Idx)) TyrannyTowerSchools[Idx] = static_cast<int32>(Sch);
		if (TyrannyTowerClubs.IsValidIndex(Idx)) TyrannyTowerClubs[Idx] = static_cast<int32>(CID);
		OnTyrannyTowerUpdated.Broadcast(static_cast<int32>(Idx), static_cast<int32>(Sch), static_cast<int32>(CID));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_F2C_GUILD_TOWER_CAPTURE && PacketSize >= 20)
	{
		// #pragma pack(1) SNETPC_TYRANNY_F2C_GUILD_TOWER_CAPTURE (20B):
		// [8..11]=m_dwGuiID, [12..15]=m_dwMarkVer, [16..19]=m_nIndex
		uint32 CID = 0;
		int32 Idx = -1;
		FMemory::Memcpy(&CID, PacketData + 8, 4);
		FMemory::Memcpy(&Idx, PacketData + 16, 4);
		if (TyrannyTowerClubs.IsValidIndex(Idx))
		{
			TyrannyTowerClubs[Idx] = static_cast<int32>(CID);
			const int32 Sch = TyrannyTowerSchools.IsValidIndex(Idx) ? TyrannyTowerSchools[Idx] : 3;
			OnTyrannyTowerUpdated.Broadcast(Idx, Sch, static_cast<int32>(CID));
		}
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_F2C_TOWER_WINNER && PacketSize >= 10)
	{
		uint16 Winner = 3;
		FMemory::Memcpy(&Winner, PacketData + 8, 2);
		TyrannyState.SchoolWinner = static_cast<int32>(Winner);
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_REGISTER_FB && PacketSize >= 12)
	{
		int32 Fb = 0;
		FMemory::Memcpy(&Fb, PacketData + 8, 4);
		TyrannyState.LastRegisterFeedback = Fb;
		// TYRANNY_REGISTER_FB: 8=QUEUED, 9=REGISTERED (6=ALREADY_REG, 7=ALREADY_QUEUE);
		// 0=FAILED, 1=NOTPOSSIBLE, 3=INVALID_CHARID, 10=CANCEL_REG (and 2,4,5,12,13,14) -> false
		if (Fb == 8 || Fb == 9)
		{
			TyrannyState.bRegistered = true;
		}
		else if (Fb == 0 || Fb == 1 || Fb == 2 || Fb == 3 || Fb == 4 || Fb == 5 ||
			Fb == 10 || Fb == 12 || Fb == 13 || Fb == 14)
		{
			TyrannyState.bRegistered = false;
		}
		OnTyrannyRegisterFeedback.Broadcast(MsgType, Fb);
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if ((MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_REJOIN_FB || MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_LATE_JOIN_FB) && PacketSize >= 12)
	{
		int32 Fb = 0;
		FMemory::Memcpy(&Fb, PacketData + 8, 4);
		OnTyrannyRegisterFeedback.Broadcast(MsgType, Fb);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_TOWER_INFO && PacketSize >= 28)
	{
		// #pragma pack(1) SNETPC_TYRANNY_A2C_TOWER_OWNER_INFO:
		// [8..13]=wTowerSchool[3], [14..15]=wLastWinner, [16..27]=dwGuiID[3]
		uint16 Winner = 3;
		FMemory::Memcpy(&Winner, PacketData + 14, 2);
		TyrannyState.SchoolWinner = static_cast<int32>(Winner);
		TyrannyTowerSchools.SetNum(3);
		TyrannyTowerClubs.SetNum(3);
		for (int32 i = 0; i < 3; ++i)
		{
			uint16 Sch = 3;
			uint32 CID = 0;
			FMemory::Memcpy(&Sch, PacketData + 8 + i * 2, 2);
			FMemory::Memcpy(&CID, PacketData + 16 + i * 4, 4);
			TyrannyTowerSchools[i] = static_cast<int32>(Sch);
			TyrannyTowerClubs[i] = static_cast<int32>(CID);
			OnTyrannyTowerUpdated.Broadcast(i, TyrannyTowerSchools[i], TyrannyTowerClubs[i]);
		}
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if ((MsgType == RAN_MSG_GCTRL_TYRANNY_F2C_RANKING_UPDATE || MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_RANKINFO_PC) && PacketSize >= 10)
	{
		// TYRANNY_PLAYER_DATA (76B stride) starting at [10]
		constexpr int32 Stride = 76;
		uint16 HeaderVal = 0;
		FMemory::Memcpy(&HeaderVal, PacketData + 8, 2);
		if (MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_RANKINFO_PC)
		{
			TyrannyState.SchoolWinner = static_cast<int32>(HeaderVal);
		}
		const int32 MaxAvail = (PacketSize - 10) / Stride;
		const int32 Count = (MsgType == RAN_MSG_GCTRL_TYRANNY_F2C_RANKING_UPDATE)
			? FMath::Min<int32>(static_cast<int32>(HeaderVal), MaxAvail)
			: FMath::Min<int32>(10, MaxAvail);
		TyrannyPlayerRankings.Reset();
		for (int32 i = 0; i < Count; ++i)
		{
			const uint8* E = PacketData + 10 + i * Stride;
			uint32 CharID = 0, Dmg = 0, Heal = 0, TotalPt = 0;
			uint16 Sch = 0, Cls = 0, RankAll = 0, Kill = 0, Death = 0, Resu = 0, RewPt = 0;
			FMemory::Memcpy(&CharID, E + 0, 4);
			if (CharID == 0xFFFFFFFFu) continue;
			FMemory::Memcpy(&Sch, E + 38, 2);
			FMemory::Memcpy(&Cls, E + 40, 2);
			FMemory::Memcpy(&RankAll, E + 42, 2);
			FMemory::Memcpy(&Kill, E + 46, 2);
			FMemory::Memcpy(&Death, E + 48, 2);
			FMemory::Memcpy(&Dmg, E + 52, 4);
			FMemory::Memcpy(&Heal, E + 56, 4);
			FMemory::Memcpy(&Resu, E + 60, 2);
			FMemory::Memcpy(&TotalPt, E + 64, 4);
			FMemory::Memcpy(&RewPt, E + 68, 2);

			FRanTyrannyPlayerRankEntry R;
			R.CharID = static_cast<int32>(CharID);
			R.CharName = DecodeRanBytes(E + 4, 33);
			R.School = static_cast<int32>(Sch);
			R.ClassFlags = static_cast<int32>(Cls);
			R.Rank = static_cast<int32>(RankAll);
			R.ScoreKill = static_cast<int32>(Kill);
			R.ScoreDeath = static_cast<int32>(Death);
			R.ScoreDamage = static_cast<int32>(Dmg);
			R.ScoreHeal = static_cast<int32>(Heal);
			R.ScoreResu = static_cast<int32>(Resu);
			R.TotalPoint = static_cast<int32>(TotalPt);
			R.RewardPoint = static_cast<int32>(RewPt);
			TyrannyPlayerRankings.Add(R);
		}
		OnTyrannyRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_MYRANK_UPDATE && PacketSize >= 52)
	{
		// SNET_TYRANNY_MYRANK_UPDATE (52B): [8..51]=STYRANNY_RANK_EX (44B)
		const uint8* E = PacketData + 8;
		uint32 CharID = 0;
		uint16 CharRank = 0, Kill = 0, Death = 0, Resu = 0, Sch = 0;
		FMemory::Memcpy(&CharID, E + 0, 4);
		FMemory::Memcpy(&CharRank, E + 4, 2);
		FMemory::Memcpy(&Kill, E + 8, 2);
		FMemory::Memcpy(&Death, E + 10, 2);
		FMemory::Memcpy(&Resu, E + 12, 2);
		FMemory::Memcpy(&Sch, E + 40, 2);

		FRanTyrannyPlayerRankEntry R;
		R.CharID = static_cast<int32>(CharID);
		R.Rank = static_cast<int32>(CharRank);
		R.ClassFlags = static_cast<int32>(E[6]);
		R.ScoreKill = static_cast<int32>(Kill);
		R.ScoreDeath = static_cast<int32>(Death);
		R.ScoreResu = static_cast<int32>(Resu);
		R.CharName = DecodeRanBytes(E + 18, 21);
		R.School = static_cast<int32>(Sch);

		bool bUpdated = false;
		for (FRanTyrannyPlayerRankEntry& Existing : TyrannyPlayerRankings)
		{
			if (Existing.CharID == R.CharID)
			{
				Existing = R;
				bUpdated = true;
				break;
			}
		}
		if (!bUpdated) TyrannyPlayerRankings.Add(R);
		OnTyrannyRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_RANKING_UPDATE && PacketSize >= 10)
	{
		// STYRANNY_RANK (44B stride) starting at [10]
		constexpr int32 Stride = 44;
		uint16 RankNum = 0;
		FMemory::Memcpy(&RankNum, PacketData + 8, 2);
		const int32 Count = FMath::Min<int32>(static_cast<int32>(RankNum), (PacketSize - 10) / Stride);
		TyrannyPlayerRankings.Reset();
		for (int32 i = 0; i < Count; ++i)
		{
			const uint8* E = PacketData + 10 + i * Stride;
			uint32 CharID = 0;
			uint16 CharRank = 0, Kill = 0, Death = 0, Resu = 0, Sch = 0;
			FMemory::Memcpy(&CharID, E + 4, 4);
			FMemory::Memcpy(&CharRank, E + 8, 2);
			FMemory::Memcpy(&Kill, E + 32, 2);
			FMemory::Memcpy(&Death, E + 34, 2);
			FMemory::Memcpy(&Resu, E + 36, 2);
			FMemory::Memcpy(&Sch, E + 42, 2);

			FRanTyrannyPlayerRankEntry R;
			R.Rank = static_cast<int32>(CharRank);
			R.CharID = static_cast<int32>(CharID);
			R.ClassFlags = static_cast<int32>(E[10]);
			R.CharName = DecodeRanBytes(E + 11, 21);
			R.ScoreKill = static_cast<int32>(Kill);
			R.ScoreDeath = static_cast<int32>(Death);
			R.ScoreResu = static_cast<int32>(Resu);
			R.School = static_cast<int32>(Sch);
			TyrannyPlayerRankings.Add(R);
		}
		OnTyrannyRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_CLUB_MYRANK_UPDATE && PacketSize >= 36)
	{
		// SNET_TYRANNY_CLUB_MYRANK_UPDATE (36B): [8..35]=STYRANNY_CLUB_RANK_EX (28B)
		const uint8* E = PacketData + 8;
		uint32 ClubID = 0;
		uint16 ClubRank = 0, Kill = 0, Death = 0, Resu = 0;
		FMemory::Memcpy(&ClubID, E + 0, 4);
		FMemory::Memcpy(&ClubRank, E + 4, 2);
		FMemory::Memcpy(&Kill, E + 6, 2);
		FMemory::Memcpy(&Death, E + 8, 2);
		FMemory::Memcpy(&Resu, E + 10, 2);
		FRanWarClubRankEntry C;
		C.ClubID = static_cast<int32>(ClubID);
		C.Rank = static_cast<int32>(ClubRank);
		C.Kills = static_cast<int32>(Kill);
		C.Deaths = static_cast<int32>(Death);
		C.Points = static_cast<int32>(Resu);
		C.ClubName = DecodeRanBytes(E + 16, 11);
		bool bUpdated = false;
		for (FRanWarClubRankEntry& Existing : TyrannyClubRankings)
		{
			if (Existing.ClubID == C.ClubID)
			{
				Existing = C;
				bUpdated = true;
				break;
			}
		}
		if (!bUpdated) TyrannyClubRankings.Add(C);
		OnTyrannyRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_CLUB_RANKING_UPDATE && PacketSize >= 10)
	{
		// STYRANNY_CLUB_RANK (32B stride) starting at [10]
		constexpr int32 Stride = 32;
		uint16 RankNum = 0;
		FMemory::Memcpy(&RankNum, PacketData + 8, 2);
		const int32 Count = FMath::Min<int32>(static_cast<int32>(RankNum), (PacketSize - 10) / Stride);
		TyrannyClubRankings.Reset();
		for (int32 i = 0; i < Count; ++i)
		{
			const uint8* E = PacketData + 10 + i * Stride;
			uint32 ClubID = 0;
			uint16 ClubRank = 0, Kill = 0, Death = 0, Resu = 0;
			FMemory::Memcpy(&ClubID, E + 4, 4);
			FMemory::Memcpy(&ClubRank, E + 8, 2);
			FMemory::Memcpy(&Kill, E + 22, 2);
			FMemory::Memcpy(&Death, E + 24, 2);
			FMemory::Memcpy(&Resu, E + 26, 2);

			FRanWarClubRankEntry C;
			C.Rank = static_cast<int32>(ClubRank);
			C.ClubID = static_cast<int32>(ClubID);
			C.ClubName = DecodeRanBytes(E + 10, 11);
			C.Kills = static_cast<int32>(Kill);
			C.Deaths = static_cast<int32>(Death);
			C.Points = static_cast<int32>(Resu);
			TyrannyClubRankings.Add(C);
		}
		OnTyrannyRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_F2C_RANKING_END || MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_QUEUE_MOVED ||
		MsgType == RAN_MSG_GCTRL_TYRANNY_A2C_QUEUE_UPDATE)
	{
		OnTyrannyStateChanged.Broadcast(TyrannyState);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_TYRANNY_RANK_POINT_UPDATE || MsgType == RAN_MSG_GCTRL_TYRANNY_MYRANK_RESU_UPDATE ||
		MsgType == RAN_MSG_GCTRL_TYRANNY_RANKING_RESU_UPDATE || MsgType == RAN_MSG_GCTRL_TYRANNY_CLUB_RANK_POINT_UPDATE)
	{
		OnTyrannyRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUBWAR_CLUB_MYRANK_UPDATE && PacketSize >= 36)
	{
		// SNET_CLUBWAR_CLUB_MYRANK_UPDATE (36B): [8..35]=SCLUBWAR_CLUB_RANK_EX (28B)
		const uint8* E = PacketData + 8;
		uint32 ClubID = 0;
		uint16 ClubRank = 0, Kill = 0, Death = 0, Resu = 0;
		FMemory::Memcpy(&ClubID, E + 0, 4);
		FMemory::Memcpy(&ClubRank, E + 4, 2);
		FMemory::Memcpy(&Kill, E + 6, 2);
		FMemory::Memcpy(&Death, E + 8, 2);
		FMemory::Memcpy(&Resu, E + 10, 2);
		FRanWarClubRankEntry C;
		C.ClubID = static_cast<int32>(ClubID);
		C.Rank = static_cast<int32>(ClubRank);
		C.Kills = static_cast<int32>(Kill);
		C.Deaths = static_cast<int32>(Death);
		C.Points = static_cast<int32>(Resu);
		C.ClubName = DecodeRanBytes(E + 16, 11);
		bool bUpdated = false;
		for (FRanWarClubRankEntry& Existing : ClubWarClubRankings)
		{
			if (Existing.ClubID == C.ClubID)
			{
				Existing = C;
				bUpdated = true;
				break;
			}
		}
		if (!bUpdated) ClubWarClubRankings.Add(C);
		OnClubWarRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUBWAR_CLUB_RANKING_UPDATE && PacketSize >= 10)
	{
		// SCLUBWAR_CLUB_RANK (32B stride) starting at [10]
		constexpr int32 Stride = 32;
		uint16 RankNum = 0;
		FMemory::Memcpy(&RankNum, PacketData + 8, 2);
		const int32 Count = FMath::Min<int32>(static_cast<int32>(RankNum), (PacketSize - 10) / Stride);
		ClubWarClubRankings.Reset();
		for (int32 i = 0; i < Count; ++i)
		{
			const uint8* E = PacketData + 10 + i * Stride;
			uint32 ClubID = 0;
			uint16 ClubRank = 0, Kill = 0, Death = 0, Resu = 0;
			FMemory::Memcpy(&ClubID, E + 4, 4);
			FMemory::Memcpy(&ClubRank, E + 8, 2);
			FMemory::Memcpy(&Kill, E + 22, 2);
			FMemory::Memcpy(&Death, E + 24, 2);
			FMemory::Memcpy(&Resu, E + 26, 2);

			FRanWarClubRankEntry C;
			C.Rank = static_cast<int32>(ClubRank);
			C.ClubID = static_cast<int32>(ClubID);
			C.ClubName = DecodeRanBytes(E + 10, 11);
			C.Kills = static_cast<int32>(Kill);
			C.Deaths = static_cast<int32>(Death);
			C.Points = static_cast<int32>(Resu);
			ClubWarClubRankings.Add(C);
		}
		OnClubWarRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUBWAR_MYRANK_UPDATE && PacketSize >= 52)
	{
		// SNET_CLUBWAR_MYRANK_UPDATE (52B): [8..51]=SCLUBWAR_RANK_EX (44B)
		const uint8* E = PacketData + 8;
		uint32 CharID = 0;
		uint16 CharRank = 0, Kill = 0, Death = 0, Resu = 0, Sch = 0;
		FMemory::Memcpy(&CharID, E + 0, 4);
		FMemory::Memcpy(&CharRank, E + 4, 2);
		FMemory::Memcpy(&Kill, E + 8, 2);
		FMemory::Memcpy(&Death, E + 10, 2);
		FMemory::Memcpy(&Resu, E + 12, 2);
		FMemory::Memcpy(&Sch, E + 40, 2);

		FRanWarPlayerRankEntry P;
		P.CharID = static_cast<int32>(CharID);
		P.Rank = static_cast<int32>(CharRank);
		P.ClassFlags = static_cast<int32>(E[6]);
		P.Kills = static_cast<int32>(Kill);
		P.Deaths = static_cast<int32>(Death);
		P.Points = static_cast<int32>(Resu);
		P.CharName = DecodeRanBytes(E + 18, 21);
		P.School = static_cast<int32>(Sch);

		bool bUpdated = false;
		for (FRanWarPlayerRankEntry& Existing : ClubWarPlayerRankings)
		{
			if (Existing.CharID == P.CharID)
			{
				Existing = P;
				bUpdated = true;
				break;
			}
		}
		if (!bUpdated) ClubWarPlayerRankings.Add(P);
		OnClubWarRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUBWAR_RANKING_UPDATE && PacketSize >= 10)
	{
		// SCLUBWAR_RANK (44B stride) starting at [10]
		constexpr int32 Stride = 44;
		uint16 RankNum = 0;
		FMemory::Memcpy(&RankNum, PacketData + 8, 2);
		const int32 Count = FMath::Min<int32>(static_cast<int32>(RankNum), (PacketSize - 10) / Stride);
		ClubWarPlayerRankings.Reset();
		for (int32 i = 0; i < Count; ++i)
		{
			const uint8* E = PacketData + 10 + i * Stride;
			uint32 CharID = 0;
			uint16 CharRank = 0, Kill = 0, Death = 0, Resu = 0, Sch = 0;
			FMemory::Memcpy(&CharID, E + 4, 4);
			FMemory::Memcpy(&CharRank, E + 8, 2);
			FMemory::Memcpy(&Kill, E + 32, 2);
			FMemory::Memcpy(&Death, E + 34, 2);
			FMemory::Memcpy(&Resu, E + 36, 2);
			FMemory::Memcpy(&Sch, E + 42, 2);

			FRanWarPlayerRankEntry P;
			P.Rank = static_cast<int32>(CharRank);
			P.CharID = static_cast<int32>(CharID);
			P.ClassFlags = static_cast<int32>(E[10]);
			P.CharName = DecodeRanBytes(E + 11, 21);
			P.Kills = static_cast<int32>(Kill);
			P.Deaths = static_cast<int32>(Death);
			P.Points = static_cast<int32>(Resu);
			P.School = static_cast<int32>(Sch);
			ClubWarPlayerRankings.Add(P);
		}
		OnClubWarRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUBWAR_MYRANK_RESU_UPDATE || MsgType == RAN_MSG_GCTRL_CLUBWAR_RANKING_RESU_UPDATE ||
		MsgType == RAN_MSG_GCTRL_CLUBWAR_CLUB_RANK_POINT_UPDATE || MsgType == RAN_MSG_GCTRL_CLUBWAR_RANK_POINT_UPDATE)
	{
		OnClubWarRankingUpdated.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CONFRONT_TAR && PacketSize >= 32)
	{
		// #pragma pack(1) SNETPC_REQ_CONFRONT_TAR (32B): [8..11]=emTYPE, [12..15]=dwID, [16..31]=SCONFT_OPTION(16B)
		int32 EmType = 1;
		uint32 ReqID = 0;
		FMemory::Memcpy(&EmType, PacketData + 8, 4);
		FMemory::Memcpy(&ReqID, PacketData + 12, 4);
		PendingConfrontEmType = EmType;
		PendingConfrontRequesterGaeaID = static_cast<int32>(ReqID);
		FMemory::Memcpy(PendingConfrontOption, PacketData + 16, 16);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CONFRONT_TAR: emTYPE=%d RequesterGaeaID=%u"), EmType, ReqID);
		SetStatus(FString::Printf(TEXT("Duel Invite from GaeaID=%u"), ReqID));
		OnConfrontInviteReceived.Broadcast(PendingConfrontEmType, PendingConfrontRequesterGaeaID);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CONFRONT_FB && PacketSize >= 20)
	{
		// #pragma pack(1) SNETPC_REQ_CONFRONT_FB (24B): [8..11]=emTYPE, [12..15]=dwID, [16..19]=emFB, [20..23]=fTIME
		int32 EmType = 1, EmFB = 0;
		uint32 TarID = 0;
		float FTime = 0.0f;
		FMemory::Memcpy(&EmType, PacketData + 8, 4);
		FMemory::Memcpy(&TarID, PacketData + 12, 4);
		FMemory::Memcpy(&EmFB, PacketData + 16, 4);
		if (PacketSize >= 24)
		{
			FMemory::Memcpy(&FTime, PacketData + 20, 4);
		}
		ConfrontState = 0;
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CONFRONT_FB: emTYPE=%d dwID=%u emFB=%d fTIME=%.1f"), EmType, TarID, EmFB, FTime);
		OnConfrontStateChanged.Broadcast(0, EmFB);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CONFRONT_START2_CLT && PacketSize >= 16)
	{
		// #pragma pack(1) SNETPC_CONFRONT_START2_CLT (44B): [8..11]=emTYPE, [12..15]=dwTARID, [16..27]=vPos, [28..43]=sOption
		uint32 TarID = 0;
		FMemory::Memcpy(&TarID, PacketData + 12, 4);
		ConfrontState = 1;
		ConfrontPartnerGaeaID = static_cast<int32>(TarID);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CONFRONT_START2_CLT: PartnerGaeaID=%u"), TarID);
		OnConfrontStateChanged.Broadcast(1, ConfrontPartnerGaeaID);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CONFRONT_FIGHT2_CLT && PacketSize >= 8)
	{
		// #pragma pack(1) SNETPC_CONFRONT_FIGHT2_CLT (8B)
		ConfrontState = 2;
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CONFRONT_FIGHT2_CLT: FightActive PartnerGaeaID=%d"), ConfrontPartnerGaeaID);
		OnConfrontStateChanged.Broadcast(2, ConfrontPartnerGaeaID);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CONFRONT_END2_CLT && PacketSize >= 12)
	{
		// #pragma pack(1) SNETPC_CONFRONT_END2_CLT (12B): [8..11]=EMCONFRONT_END emEND
		int32 EmEnd = 0;
		FMemory::Memcpy(&EmEnd, PacketData + 8, 4);
		ConfrontState = 3;
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CONFRONT_END2_CLT: emEND=%d PartnerGaeaID=%d"), EmEnd, ConfrontPartnerGaeaID);
		OnConfrontStateChanged.Broadcast(3, EmEnd);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_REQ_CHARINFO_FB && PacketSize >= 12)
	{
		// #pragma pack(1) SNETPC_REQ_CHARINFO_FB (1804B):
		// [0..7]=NET_MSG_GENERIC, [8..11]=EMREQ_CHARINFO_FB emFB (0=FAIL, 1=INVALID_TARGET, 2=TIMEDELAY, 3=WEARINFO),
		// [12..1803]=default MSVC-aligned SINFO_CHAR (1792B, SLOT_NSIZE_S_2 = 20)
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);

		FRanInspectCharInfo Info;
		if (EmFB == 3 && PacketSize >= 1804)
		{
			const uint8* Base = PacketData + 12;
			uint32 CharID = 0, GaeaID = 0, ClassFlags = 0;
			uint16 School = 0, Hair = 0, HairColor = 0, Face = 0, Level = 1, Reborn = 0;
			uint16 DmgLow = 0, DmgHigh = 0, HP = 0, MP = 0, SP = 0;
			uint16 Stats[6] = {};
			uint16 PA = 0, SA = 0, MA = 0;
			int16 Resist[5] = {};
			int32 Def = 0, Hit = 0, Avoid = 0;
			float ScaleRange = 1.0f;

			FMemory::Memcpy(&CharID, Base + 0, 4);
			FMemory::Memcpy(&GaeaID, Base + 4, 4);
			Info.CharName = DecodeRanBytes(Base + 8, 33);
			FMemory::Memcpy(&ClassFlags, Base + 44, 4);
			FMemory::Memcpy(&School, Base + 48, 2);
			FMemory::Memcpy(&Hair, Base + 50, 2);
			FMemory::Memcpy(&HairColor, Base + 52, 2);
			FMemory::Memcpy(&Face, Base + 54, 2);
			FMemory::Memcpy(&Level, Base + 56, 2);
			FMemory::Memcpy(&Reborn, Base + 58, 2);
			Info.ClubName = DecodeRanBytes(Base + 60, 33);
			FMemory::Memcpy(&DmgLow, Base + 96, 2);
			FMemory::Memcpy(&DmgHigh, Base + 98, 2);
			FMemory::Memcpy(&HP, Base + 100, 2);
			FMemory::Memcpy(&MP, Base + 102, 2);
			FMemory::Memcpy(&SP, Base + 104, 2);

			Info.PutOnItems.SetNum(20);
			for (int32 s = 0; s < 20; ++s)
			{
				Info.PutOnItems[s].SlotIndex = s;
				Info.PutOnItems[s].Reset();
				DecodeSItemCustom80(Base + 112 + s * 80, Info.PutOnItems[s]);
			}

			FMemory::Memcpy(Stats, Base + 1712, 12);
			FMemory::Memcpy(&PA, Base + 1724, 2);
			FMemory::Memcpy(&SA, Base + 1726, 2);
			FMemory::Memcpy(&MA, Base + 1728, 2);
			FMemory::Memcpy(Resist, Base + 1730, 10);
			FMemory::Memcpy(&Def, Base + 1740, 4);
			FMemory::Memcpy(&Hit, Base + 1744, 4);
			FMemory::Memcpy(&Avoid, Base + 1748, 4);
			Info.bUseArmSub = (Base[1752] != 0);
			Info.bPrivate = (Base[1753] != 0);
			Info.Badge = DecodeRanBytes(Base + 1754, 33);
			FMemory::Memcpy(&ScaleRange, Base + 1788, 4);

			Info.CharID = static_cast<int32>(CharID);
			Info.GaeaID = static_cast<int32>(GaeaID);
			Info.ClassFlags = static_cast<int32>(ClassFlags);
			Info.School = static_cast<int32>(School);
			Info.HairIdx = static_cast<int32>(Hair);
			Info.HairColor = static_cast<int32>(HairColor);
			Info.FaceIdx = static_cast<int32>(Face);
			Info.Level = FMath::Max<int32>(1, static_cast<int32>(Level));
			Info.Reborn = static_cast<int32>(Reborn);
			Info.DamageLow = static_cast<int32>(DmgLow);
			Info.DamageHigh = static_cast<int32>(DmgHigh);
			Info.HP = static_cast<int32>(HP);
			Info.MP = static_cast<int32>(MP);
			Info.SP = static_cast<int32>(SP);
			Info.Pow = static_cast<int32>(Stats[0]);
			Info.Str = static_cast<int32>(Stats[1]);
			Info.Spi = static_cast<int32>(Stats[2]);
			Info.Dex = static_cast<int32>(Stats[3]);
			Info.IntStat = static_cast<int32>(Stats[4]);
			Info.Sta = static_cast<int32>(Stats[5]);
			Info.PA = static_cast<int32>(PA);
			Info.SA = static_cast<int32>(SA);
			Info.MA = static_cast<int32>(MA);
			Info.ResistFire = static_cast<int32>(Resist[0]);
			Info.ResistIce = static_cast<int32>(Resist[1]);
			Info.ResistElec = static_cast<int32>(Resist[2]);
			Info.ResistPoison = static_cast<int32>(Resist[3]);
			Info.ResistSpirit = static_cast<int32>(Resist[4]);
			Info.Def = Def;
			Info.Hit = Hit;
			Info.Avoid = Avoid;
			Info.ScaleRange = (ScaleRange >= 0.5f && ScaleRange <= 1.8f) ? ScaleRange : 1.0f;

			UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] REQ_CHARINFO_FB: WEARINFO Name='%s' Lv=%d GaeaID=%d Private=%d"),
				*Info.CharName, Info.Level, Info.GaeaID, Info.bPrivate ? 1 : 0);
		}
		else if (EmFB == 2)
		{
			UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] REQ_CHARINFO_FB: TIMEDELAY (5s cooldown)"));
			SetStatus(TEXT("กรุณารอสักครู่ก่อนตรวจสอบอุปกรณ์ผู้เล่นอีกครั้ง (5 วินาที)"));
		}
		else
		{
			UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] REQ_CHARINFO_FB: emFB=%d Size=%d"), EmFB, PacketSize);
		}

		OnInspectCharInfoReceived.Broadcast(EmFB, Info);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_PUTON_CHANGE && PacketSize >= 16)
	{
		// #pragma pack(1) SNETPC_PUTON_CHANGE (16B): [8..11]=BOOL bUseArmSub, [12..15]=float fCONFT_HP_RATE
		int32 UseArmSub = 0;
		FMemory::Memcpy(&UseArmSub, PacketData + 8, 4);
		bUseArmSub = (UseArmSub != 0);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] PUTON_CHANGE -> bUseArmSub=%d"), bUseArmSub ? 1 : 0);
		OnArmSubChanged.Broadcast(bUseArmSub);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_INVEN_BOXOPEN_FB && PacketSize >= 12)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] INVEN_BOXOPEN_FB: emFB=%d"), EmFB);
		OnBoxOpenResult.Broadcast(false, EmFB, -1);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_INVEN_RANDOMBOXOPEN_FB && PacketSize >= 14)
	{
		int32 EmFB = 0;
		uint16 Selected = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		FMemory::Memcpy(&Selected, PacketData + 12, 2);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] INVEN_RANDOMBOXOPEN_FB: emFB=%d Selected=%u"), EmFB, Selected);
		OnPhaseGRandomBoxOpened(EmFB, static_cast<int32>(Selected));
		OnBoxOpenResult.Broadcast(true, EmFB, static_cast<int32>(Selected));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_INVEN_DISGUISE_FB && PacketSize >= 12)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] INVEN_DISGUISE_FB: emFB=%d"), EmFB);
		OnDisguiseResult.Broadcast(false, EmFB);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_INVEN_CLEANSER_FB && PacketSize >= 12)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] INVEN_CLEANSER_FB: emFB=%d"), EmFB);
		OnDisguiseResult.Broadcast(true, EmFB);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_INVEN_RESET_SKST_FB && PacketSize >= 16)
	{
		uint16 ItemNum = 0, StatsPt = 0;
		int32 EmFB = 0;
		FMemory::Memcpy(&ItemNum, PacketData + 8, 2);
		FMemory::Memcpy(&StatsPt, PacketData + 10, 2);
		FMemory::Memcpy(&EmFB, PacketData + 12, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] INVEN_RESET_SKST_FB: emFB=%d ItemNum=%u StatsPt=%u"), EmFB, ItemNum, StatsPt);
		OnResetSkillStatsResult.Broadcast(EmFB, static_cast<int32>(ItemNum), static_cast<int32>(StatsPt));
		return;
	}
	if (MsgType == RAN_MSG_PET_REQ_GIVEFOOD_FB && PacketSize >= 24)
	{
		uint32 PetID = 0;
		int32 NewFull = 0, EmFB = 0;
		FMemory::Memcpy(&PetID, PacketData + 8, 4);
		FMemory::Memcpy(&NewFull, PacketData + 16, 4);
		FMemory::Memcpy(&EmFB, PacketData + 20, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] PET_REQ_GIVEFOOD_FB: emFB=%d PetID=%u NewFull=%d"), EmFB, PetID, NewFull);
		OnPetGiveFoodResult.Broadcast(EmFB, static_cast<int32>(PetID), NewFull);
		return;
	}
	if (MsgType == RAN_MSG_VEHICLE_REQ_GIVE_BATTERY_FB && PacketSize >= 28)
	{
		uint32 VehicleID = 0;
		int32 NewFull = 0, EmFB = 0;
		FMemory::Memcpy(&VehicleID, PacketData + 8, 4);
		FMemory::Memcpy(&NewFull, PacketData + 20, 4);
		FMemory::Memcpy(&EmFB, PacketData + 24, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] VEHICLE_REQ_GIVE_BATTERY_FB: emFB=%d VehicleID=%u NewFull=%d"), EmFB, VehicleID, NewFull);
		OnVehicleGiveBatteryResult.Broadcast(EmFB, static_cast<int32>(VehicleID), NewFull);
		return;
	}
	if (MsgType == RAN_MSG_REQ_FRIENDDEL_FB && PacketSize >= 46)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		const FString TargetName = DecodeRanBytes(PacketData + 12, 34);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] FRIENDDEL_FB: emFB=%d Target='%s'"), EmFB, *TargetName);
		if (EmFB == 1)
		{
			FriendList.RemoveAll([&TargetName](const FRanFriendInfo& F) { return F.CharName == TargetName; });
			OnFriendListUpdated.Broadcast(FriendList);
			SendReqFriendList();
		}
		OnSocialFeedback.Broadcast(TEXT("FriendDel"), EmFB, TargetName);
		return;
	}
	if (MsgType == RAN_MSG_REQ_FRIENDBLOCK_FB && PacketSize >= 46)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		const FString TargetName = DecodeRanBytes(PacketData + 12, 34);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] FRIENDBLOCK_FB: emFB=%d Target='%s'"), EmFB, *TargetName);
		if (EmFB == 1 || EmFB == 2)
		{
			SendReqFriendList();
		}
		OnSocialFeedback.Broadcast(TEXT("FriendBlock"), EmFB, TargetName);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_DEL_2CLT && PacketSize >= 16)
	{
		uint32 ClubId = 0, MemberCharId = 0;
		FMemory::Memcpy(&ClubId, PacketData + 8, 4);
		FMemory::Memcpy(&MemberCharId, PacketData + 12, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_MEMBER_DEL_2CLT: ClubID=%u MemberCharID=%u"), ClubId, MemberCharId);
		if (static_cast<int32>(MemberCharId) == LocalCharID)
		{
			ActiveClubInfo = FRanClubInfo();
			CachedClubMembers.Reset();
			CachedClubAlliances.Reset();
			ClubMyNickName.Empty();
			OnClubAlliancesUpdated.Broadcast(CachedClubAlliances);
			OnClubInfoReceived.Broadcast(ActiveClubInfo);
		}
		else
		{
			CachedClubMembers.RemoveAll([MemberCharId](const FRanClubMemberInfo& M)
			{
				return static_cast<uint32>(M.CharID) == MemberCharId;
			});
			ActiveClubInfo.MemberNames.Reset();
			for (const FRanClubMemberInfo& M : CachedClubMembers)
			{
				ActiveClubInfo.MemberNames.Add(M.MemberName);
			}
		}
		OnClubMembersUpdated.Broadcast(CachedClubMembers);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_DEL_FB && PacketSize >= 12)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_MEMBER_DEL_FB: emFB=%d"), EmFB);
		OnSocialFeedback.Broadcast(TEXT("ClubMemberDel"), EmFB, TEXT(""));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_AUTHORITY_REQ_ASK)
	{
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_AUTHORITY_REQ_ASK received"));
		OnClubAuthorityAsk.Broadcast();
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_AUTHORITY_REQ_FB && PacketSize >= 24)
	{
		int32 EmFB = 0;
		uint32 NewMasterId = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		FMemory::Memcpy(&NewMasterId, PacketData + 12, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_AUTHORITY_REQ_FB: emFB=%d CharID=%u"), EmFB, NewMasterId);
		if (EmFB == 1)
		{
			ActiveClubInfo.MasterID = static_cast<int32>(NewMasterId);
			for (const FRanClubMemberInfo& M : CachedClubMembers)
			{
				if (static_cast<uint32>(M.CharID) == NewMasterId)
				{
					ActiveClubInfo.MasterName = M.MemberName;
					break;
				}
			}
			OnClubInfoReceived.Broadcast(ActiveClubInfo);
		}
		OnClubAuthorityChanged.Broadcast(EmFB, static_cast<int32>(NewMasterId));
		OnSocialFeedback.Broadcast(TEXT("ClubAuthority"), EmFB, ActiveClubInfo.MasterName);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_AUTHORITY_CLT && PacketSize >= 12)
	{
		uint32 NewMasterId = 0;
		FMemory::Memcpy(&NewMasterId, PacketData + 8, 4);
		ActiveClubInfo.MasterID = static_cast<int32>(NewMasterId);
		for (const FRanClubMemberInfo& M : CachedClubMembers)
		{
			if (static_cast<uint32>(M.CharID) == NewMasterId)
			{
				ActiveClubInfo.MasterName = M.MemberName;
				break;
			}
		}
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_AUTHORITY_CLT: NewMasterCharID=%u Name='%s'"), NewMasterId, *ActiveClubInfo.MasterName);
		OnClubInfoReceived.Broadcast(ActiveClubInfo);
		OnClubAuthorityChanged.Broadcast(1, static_cast<int32>(NewMasterId));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_NICK_FB && PacketSize >= 12)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		const FString NewNick = (PacketSize > 12) ? DecodeRanBytes(PacketData + 12, FMath::Min(33, PacketSize - 12)) : TEXT("");
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_MEMBER_NICK_FB: emFB=%d Nick='%s'"), EmFB, *NewNick);
		if (EmFB == 1)
		{
			ClubMyNickName = NewNick;
			ActiveClubInfo.NickName = NewNick;
			OnClubInfoReceived.Broadcast(ActiveClubInfo);
		}
		OnClubMemberNickUpdated.Broadcast(EmFB, NewNick);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_INFO_NICK_BRD && PacketSize >= 13)
	{
		uint32 GId = 0;
		FMemory::Memcpy(&GId, PacketData + 8, 4);
		const FString Nick = DecodeRanBytes(PacketData + 12, FMath::Min(33, PacketSize - 12));
		int32 ClubIDVal = 0, MarkV = 0;
		if (FRanRemotePlayerInfo* RP = RemotePlayers.Find(static_cast<int32>(GId)))
		{
			RP->ClubName = Nick;
			ClubIDVal = RP->ClubID;
			MarkV = RP->ClubMarkVer;
		}
		if (GId == LocalGaeaID)
		{
			ClubMyNickName = Nick;
			ActiveClubInfo.NickName = Nick;
			OnClubInfoReceived.Broadcast(ActiveClubInfo);
			OnClubMemberNickUpdated.Broadcast(1, Nick);
		}
		OnRemoteClubUpdated.Broadcast(static_cast<int32>(GId), ClubIDVal, MarkV, Nick);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_STATE && PacketSize >= 12)
	{
		// #pragma pack(1) SNET_CLUB_MEMBER_STATE: [8..11]=dwNumber, [12..]=SMEMSTATE[dwNumber] (13B stride: dwCHARID(4), bONLINE(1), nCHANNEL(4), nidMAP(4))
		uint32 Num = 0;
		FMemory::Memcpy(&Num, PacketData + 8, 4);
		constexpr int32 Stride = 13;
		const int32 MaxCount = FMath::Min<int32>(static_cast<int32>(Num), (PacketSize - 12) / Stride);
		bool bAnyUpdated = false;
		for (int32 i = 0; i < MaxCount; ++i)
		{
			const uint8* Entry = PacketData + 12 + i * Stride;
			uint32 CID = 0;
			int32 Channel = 0;
			uint16 MapM = 0xFFFF, MapS = 0xFFFF;
			FMemory::Memcpy(&CID, Entry + 0, 4);
			const bool bOnline = (Entry[4] != 0);
			FMemory::Memcpy(&Channel, Entry + 5, 4);
			FMemory::Memcpy(&MapM, Entry + 9, 2);
			FMemory::Memcpy(&MapS, Entry + 11, 2);
			for (FRanClubMemberInfo& M : CachedClubMembers)
			{
				if (static_cast<uint32>(M.CharID) == CID)
				{
					M.bOnline = bOnline;
					M.Channel = Channel;
					M.MapMain = (MapM != 0xFFFF) ? static_cast<int32>(MapM) : -1;
					M.MapSub = (MapS != 0xFFFF) ? static_cast<int32>(MapS) : -1;
					bAnyUpdated = true;
					break;
				}
			}
		}
		if (bAnyUpdated)
		{
			OnClubMembersUpdated.Broadcast(CachedClubMembers);
		}
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_MEMBER_POS && PacketSize >= 12)
	{
		uint32 Num = 0;
		FMemory::Memcpy(&Num, PacketData + 8, 4);
		UE_LOG(LogRanNetBridge, Verbose, TEXT("[RanNetBridge] CLUB_MEMBER_POS: Count=%u"), Num);
		return;
	}
	if (MsgType == RAN_MSG_LOBBY_CLUB_ALLIANCE && PacketSize >= 12)
	{
		// #pragma pack(1) SNETLOBY_CLUB_ANCE_2CLT: [8..11]=dwAllianceNum, [12..]=GLALLIANCE[dwAllianceNum] (37B stride: dwID(4) + szName[33](33))
		uint32 AllianceNum = 0;
		FMemory::Memcpy(&AllianceNum, PacketData + 8, 4);
		constexpr int32 Stride = 37;
		const int32 MaxCount = FMath::Min<int32>(static_cast<int32>(AllianceNum), (PacketSize - 12) / Stride);
		CachedClubAlliances.Reset();
		for (int32 i = 0; i < MaxCount; ++i)
		{
			const uint8* Entry = PacketData + 12 + i * Stride;
			FRanClubAllianceEntry A;
			uint32 CID = 0;
			FMemory::Memcpy(&CID, Entry + 0, 4);
			A.ClubID = static_cast<int32>(CID);
			A.ClubName = DecodeRanBytes(Entry + 4, 33);
			CachedClubAlliances.Add(A);
		}
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] LOBBY_CLUB_ALLIANCE: Count=%d"), CachedClubAlliances.Num());
		OnClubAlliancesUpdated.Broadcast(CachedClubAlliances);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_ALLIANCE_REQ_ASK && PacketSize >= 45)
	{
		uint32 ChiefCharId = 0;
		FMemory::Memcpy(&ChiefCharId, PacketData + 8, 4);
		const FString ChiefName = DecodeRanBytes(PacketData + 12, 33);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_ALLIANCE_REQ_ASK: ChiefCharID=%u Name='%s'"), ChiefCharId, *ChiefName);
		OnClubAllianceAsk.Broadcast(static_cast<int32>(ChiefCharId), ChiefName);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_ALLIANCE_REQ_FB && PacketSize >= 12)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_ALLIANCE_REQ_FB: emFB=%d"), EmFB);
		OnSocialFeedback.Broadcast(TEXT("ClubAllianceReq"), EmFB, TEXT(""));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_ALLIANCE_ADD_CLT && PacketSize >= 82)
	{
		uint32 ChiefClubId = 0, IndianClubId = 0;
		FMemory::Memcpy(&ChiefClubId, PacketData + 8, 4);
		FMemory::Memcpy(&IndianClubId, PacketData + 12, 4);
		const FString ChiefClub = DecodeRanBytes(PacketData + 16, 33);
		const FString IndianClub = DecodeRanBytes(PacketData + 49, 33);
		auto UpsertAlliance = [this](int32 CID, const FString& Name)
		{
			if (CID <= 0) return;
			for (FRanClubAllianceEntry& E : CachedClubAlliances)
			{
				if (E.ClubID == CID)
				{
					E.ClubName = Name;
					return;
				}
			}
			FRanClubAllianceEntry NewE;
			NewE.ClubID = CID;
			NewE.ClubName = Name;
			CachedClubAlliances.Add(NewE);
		};
		UpsertAlliance(static_cast<int32>(ChiefClubId), ChiefClub);
		UpsertAlliance(static_cast<int32>(IndianClubId), IndianClub);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_ALLIANCE_ADD_CLT: Chief=%u('%s') Indian=%u('%s')"), ChiefClubId, *ChiefClub, IndianClubId, *IndianClub);
		OnClubAlliancesUpdated.Broadcast(CachedClubAlliances);
		OnSocialFeedback.Broadcast(TEXT("ClubAllianceAdd"), 1, IndianClub);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_ALLIANCE_DEL_FB && PacketSize >= 12)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_ALLIANCE_DEL_FB: emFB=%d"), EmFB);
		OnSocialFeedback.Broadcast(TEXT("ClubAllianceDel"), EmFB, TEXT(""));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_ALLIANCE_SEC_FB && PacketSize >= 12)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_ALLIANCE_SEC_FB: emFB=%d"), EmFB);
		if (EmFB == 1)
		{
			CachedClubAlliances.Reset();
			OnClubAlliancesUpdated.Broadcast(CachedClubAlliances);
		}
		OnSocialFeedback.Broadcast(TEXT("ClubAllianceSec"), EmFB, TEXT(""));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_ALLIANCE_DEL_CLT && PacketSize >= 45)
	{
		uint32 DelClubId = 0;
		FMemory::Memcpy(&DelClubId, PacketData + 8, 4);
		const FString DelClub = DecodeRanBytes(PacketData + 12, 33);
		CachedClubAlliances.RemoveAll([DelClubId](const FRanClubAllianceEntry& E)
		{
			return static_cast<uint32>(E.ClubID) == DelClubId;
		});
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_ALLIANCE_DEL_CLT: DelClubID=%u('%s')"), DelClubId, *DelClub);
		OnClubAlliancesUpdated.Broadcast(CachedClubAlliances);
		OnSocialFeedback.Broadcast(TEXT("ClubAllianceDel"), 1, DelClub);
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_ALLIANCE_DIS_FB && PacketSize >= 12)
	{
		int32 EmFB = 0;
		FMemory::Memcpy(&EmFB, PacketData + 8, 4);
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_ALLIANCE_DIS_FB: emFB=%d"), EmFB);
		if (EmFB == 1)
		{
			CachedClubAlliances.Reset();
			OnClubAlliancesUpdated.Broadcast(CachedClubAlliances);
		}
		OnSocialFeedback.Broadcast(TEXT("ClubAllianceDis"), EmFB, TEXT(""));
		return;
	}
	if (MsgType == RAN_MSG_GCTRL_CLUB_ALLIANCE_DIS_CLT && PacketSize >= 9)
	{
		const FString ChiefClub = DecodeRanBytes(PacketData + 8, FMath::Min(33, PacketSize - 8));
		CachedClubAlliances.Reset();
		UE_LOG(LogRanNetBridge, Display, TEXT("[RanNetBridge] CLUB_ALLIANCE_DIS_CLT: ChiefClub='%s'"), *ChiefClub);
		OnClubAlliancesUpdated.Broadcast(CachedClubAlliances);
		OnSocialFeedback.Broadcast(TEXT("ClubAllianceDis"), 1, ChiefClub);
		return;
	}
	if (HandlePhaseGPacket(MsgType, PacketData, PacketSize, bFromField))
	{
		return;
	}
		UE_LOG(LogRanNetBridge, Verbose, TEXT("[RanNetBridge] (%s) Recv MsgType=%d Size=%d"),
			bFromField ? TEXT("Field") : TEXT("Main"), MsgType, PacketSize);
	}
}
