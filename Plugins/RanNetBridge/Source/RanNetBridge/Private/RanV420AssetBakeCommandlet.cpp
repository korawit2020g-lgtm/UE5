#include "RanV420AssetBakeCommandlet.h"

#if WITH_EDITOR
#include "AssetImportTask.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxSkeletalMeshImportData.h"
#include "Factories/FbxStaticMeshImportData.h"
#include "Factories/TextureFactory.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "ImageUtils.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAbs.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionClamp.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCosine.h"
#include "Materials/MaterialExpressionDepthFade.h"
#include "Materials/MaterialExpressionDeriveNormalZ.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMax.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNoise.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionPanner.h"
#include "Materials/MaterialExpressionParticleColor.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionSmoothStep.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVolumetricAdvancedMaterialOutput.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NiagaraCommon.h"
#include "NiagaraEditorModule.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraEmitter.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraParameterStore.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraRibbonRendererProperties.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "ReferenceSkeleton.h"
#include "Sound/SoundWave.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "UObject/SavePackage.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogRanV420Bake, Log, All);

URanV420AssetBakeCommandlet::URanV420AssetBakeCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
	HelpDescription = TEXT("UEZEST v4.2.0 offline asset baker for Auto-PBR, Sky/Clouds, Water, Foliage, Decals & Niagara.");
}

#if WITH_EDITOR
namespace RanV420BakeImpl
{
	struct FPbrManifestEntry
	{
		FString Group; // "world" or "hero"
		FString Stem;
		FString Category;
		FString UeAsset;
		int32 MaxSize = 2048;
		bool bTileable = false;
	};

	static bool SaveAssetPackage(UObject* Asset, bool bDryRun)
	{
		if (!Asset) return false;
		if (bDryRun) return true;
		UPackage* Pkg = Asset->GetOutermost();
		if (!Pkg) return false;
		Pkg->FullyLoad();
		Asset->MarkPackageDirty();
		const FString PkgName = Pkg->GetName();
		const FString FileName = FPackageName::LongPackageNameToFilename(PkgName, FPackageName::GetAssetPackageExtension());
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(FileName), true);
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Pkg, Asset, *FileName, SaveArgs);
		if (!bSaved)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("Failed to save package %s (%s)"), *PkgName, *FileName);
		}
		return bSaved;
	}

	static bool ConnectExprChecked(UMaterialExpression* FromExpr, const TCHAR* FromPin, UMaterialExpression* ToExpr, const TCHAR* ToPin)
	{
		const bool bOk = UMaterialEditingLibrary::ConnectMaterialExpressions(FromExpr, FromPin, ToExpr, ToPin);
		if (!bOk)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("ConnectMaterialExpressions FAILED: %s(%s) -> %s(%s)"),
				FromExpr ? *FromExpr->GetName() : TEXT("null"), FromPin,
				ToExpr ? *ToExpr->GetName() : TEXT("null"), ToPin);
		}
		return bOk;
	}

	static bool ConnectPropChecked(UMaterialExpression* FromExpr, const TCHAR* FromPin, EMaterialProperty Prop)
	{
		const bool bOk = UMaterialEditingLibrary::ConnectMaterialProperty(FromExpr, FromPin, Prop);
		if (!bOk)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("ConnectMaterialProperty FAILED: %s(%s) -> Prop(%d)"),
				FromExpr ? *FromExpr->GetName() : TEXT("null"), FromPin, static_cast<int32>(Prop));
		}
		return bOk;
	}

	template <typename TAsset>
	static TAsset* CreateOrLoadPackageAsset(const FString& PackagePath, const FString& AssetName, bool& bOutCreated)
	{
		bOutCreated = false;
		const FString ObjectPath = PackagePath + TEXT(".") + AssetName;
		if (TAsset* Existing = LoadObject<TAsset>(nullptr, *ObjectPath))
		{
			return Existing;
		}
		UPackage* Pkg = CreatePackage(*PackagePath);
		if (!Pkg) return nullptr;
		Pkg->FullyLoad();
		TAsset* Created = NewObject<TAsset>(Pkg, *AssetName, RF_Public | RF_Standalone);
		if (Created)
		{
			FAssetRegistryModule::AssetCreated(Created);
			bOutCreated = true;
		}
		return Created;
	}

	static UTexture2D* CreateOrUpdateTexture2D(
		const FString& PackagePath,
		const FString& AssetName,
		int32 Width,
		int32 Height,
		const TArray<FColor>& Pixels,
		bool bSRGB,
		TextureCompressionSettings Compression,
		TextureAddress Address,
		bool bDryRun)
	{
		if (Pixels.Num() != Width * Height) return nullptr;
		bool bCreated = false;
		UTexture2D* Tex = CreateOrLoadPackageAsset<UTexture2D>(PackagePath, AssetName, bCreated);
		if (!Tex) return nullptr;
		if (bDryRun) return Tex;

		Tex->Modify();
		Tex->Source.Init(Width, Height, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Pixels.GetData()));
		Tex->SRGB = bSRGB;
		Tex->CompressionSettings = Compression;
		Tex->MipGenSettings = TMGS_SimpleAverage;
		Tex->AddressX = Address;
		Tex->AddressY = Address;
		Tex->Filter = TF_Trilinear;
		Tex->PostEditChange();
		Tex->UpdateResource();
		SaveAssetPackage(Tex, bDryRun);
		return Tex;
	}

	static float Hash2D(int32 X, int32 Y, int32 Seed)
	{
		uint32 H = static_cast<uint32>(X) * 374761393u + static_cast<uint32>(Y) * 668265263u + static_cast<uint32>(Seed) * 1442695041u;
		H = (H ^ (H >> 13)) * 1274126177u;
		H ^= (H >> 16);
		return static_cast<float>(H & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
	}

	static float TileableNoise(float U, float V, int32 Period, int32 Seed)
	{
		const float X = U * Period;
		const float Y = V * Period;
		const int32 X0 = FMath::FloorToInt(X);
		const int32 Y0 = FMath::FloorToInt(Y);
		const float FX = X - X0;
		const float FY = Y - Y0;
		const float SX = FX * FX * (3.0f - 2.0f * FX);
		const float SY = FY * FY * (3.0f - 2.0f * FY);

		const int32 IX0 = ((X0 % Period) + Period) % Period;
		const int32 IY0 = ((Y0 % Period) + Period) % Period;
		const int32 IX1 = (IX0 + 1) % Period;
		const int32 IY1 = (IY0 + 1) % Period;

		const float N00 = Hash2D(IX0, IY0, Seed);
		const float N10 = Hash2D(IX1, IY0, Seed);
		const float N01 = Hash2D(IX0, IY1, Seed);
		const float N11 = Hash2D(IX1, IY1, Seed);

		return FMath::Lerp(FMath::Lerp(N00, N10, SX), FMath::Lerp(N01, N11, SX), SY);
	}

	static float TileableFBM(float U, float V, int32 BasePeriod, int32 Octaves, int32 Seed)
	{
		float Sum = 0.0f;
		float Amp = 0.5f;
		float Norm = 0.0f;
		int32 Period = BasePeriod;
		for (int32 i = 0; i < Octaves; ++i)
		{
			Sum += Amp * TileableNoise(U, V, Period, Seed + i * 31);
			Norm += Amp;
			Amp *= 0.5f;
			Period *= 2;
		}
		return (Norm > 0.0f) ? (Sum / Norm) : 0.0f;
	}

	static void GenerateNormalMapFromHeight(int32 W, int32 H, TFunctionRef<float(float, float)> HeightFn, float Strength, TArray<FColor>& OutPixels)
	{
		OutPixels.SetNumUninitialized(W * H);
		const float Du = 1.0f / W;
		const float Dv = 1.0f / H;
		for (int32 y = 0; y < H; ++y)
		{
			const float V = static_cast<float>(y) / H;
			for (int32 x = 0; x < W; ++x)
			{
				const float U = static_cast<float>(x) / W;
				const float HL = HeightFn(U - Du, V);
				const float HR = HeightFn(U + Du, V);
				const float HD = HeightFn(U, V - Dv);
				const float HU = HeightFn(U, V + Dv);
				const float DX = (HL - HR) * Strength;
				const float DY = (HD - HU) * Strength;
				const FVector3f N = FVector3f(DX, DY, 1.0f).GetSafeNormal();
				const uint8 R = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.X * 0.5f + 0.5f) * 255.0f), 0, 255));
				const uint8 G = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.Y * 0.5f + 0.5f) * 255.0f), 0, 255));
				const uint8 B = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((N.Z * 0.5f + 0.5f) * 255.0f), 0, 255));
				OutPixels[y * W + x] = FColor(R, G, B, 255);
			}
		}
	}

	static bool LoadPbrManifest(TArray<FPbrManifestEntry>& OutEntries)
	{
		OutEntries.Reset();
		const FString ManifestPath = FPaths::ProjectDir() / TEXT("Tools/pbr_target_manifest.json");
		FString JsonStr;
		if (!FFileHelper::LoadFileToString(JsonStr, *ManifestPath))
		{
			UE_LOG(LogRanV420Bake, Warning, TEXT("Missing manifest: %s"), *ManifestPath);
			return false;
		}

		TSharedPtr<FJsonObject> RootObj;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
		if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("Failed to parse JSON manifest: %s"), *ManifestPath);
			return false;
		}

		TMap<FString, bool> CategoryTileable;
		if (const TSharedPtr<FJsonObject>* PresetsObj = nullptr; RootObj->TryGetObjectField(TEXT("presets"), PresetsObj) && PresetsObj)
		{
			for (const auto& Pair : (*PresetsObj)->Values)
			{
				if (const TSharedPtr<FJsonObject>* PObj = nullptr; Pair.Value->TryGetObject(PObj) && PObj)
				{
					bool bTile = false;
					(*PObj)->TryGetBoolField(TEXT("tileable"), bTile);
					CategoryTileable.Add(FString(Pair.Key), bTile);
				}
			}
		}

		const TSharedPtr<FJsonObject>* TargetsObj = nullptr;
		if (!RootObj->TryGetObjectField(TEXT("targets"), TargetsObj) || !TargetsObj)
		{
			return false;
		}

		for (const TCHAR* GroupName : { TEXT("world"), TEXT("hero") })
		{
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (!(*TargetsObj)->TryGetArrayField(GroupName, Arr) || !Arr) continue;
			for (const TSharedPtr<FJsonValue>& Val : *Arr)
			{
				const TSharedPtr<FJsonObject>* ItemObj = nullptr;
				if (!Val->TryGetObject(ItemObj) || !ItemObj) continue;

				FPbrManifestEntry E;
				E.Group = GroupName;
				(*ItemObj)->TryGetStringField(TEXT("stem"), E.Stem);
				(*ItemObj)->TryGetStringField(TEXT("category"), E.Category);
				(*ItemObj)->TryGetStringField(TEXT("ue_asset"), E.UeAsset);
				(*ItemObj)->TryGetNumberField(TEXT("max_size"), E.MaxSize);
				E.bTileable = CategoryTileable.FindRef(E.Category);
				if (!E.Stem.IsEmpty() && !E.Category.IsEmpty())
				{
					OutEntries.Add(MoveTemp(E));
				}
			}
		}
		return OutEntries.Num() > 0;
	}

	static UTexture2D* ImportPngTexture2D(
		const FString& FilePath,
		const FString& DestPkgPath,
		const FString& AssetName,
		bool bSRGB,
		TextureCompressionSettings Compression,
		TextureAddress Address,
		bool bDryRun)
	{
		if (!FPaths::FileExists(FilePath))
		{
			return nullptr;
		}
		if (bDryRun)
		{
			return LoadObject<UTexture2D>(nullptr, *(DestPkgPath + TEXT(".") + AssetName));
		}

		TArray<uint8> RawBytes;
		if (!FFileHelper::LoadFileToArray(RawBytes, *FilePath) || RawBytes.Num() == 0)
		{
			return nullptr;
		}

		UPackage* TexPkg = CreatePackage(*DestPkgPath);
		if (!TexPkg) return nullptr;
		TexPkg->FullyLoad();

		UTextureFactory::SuppressImportOverwriteDialog(true);
		UTextureFactory* TexFactory = NewObject<UTextureFactory>();
		TexFactory->AddToRoot();
		const uint8* Ptr = RawBytes.GetData();
		const uint8* EndPtr = Ptr + RawBytes.Num();
		UTexture2D* Tex = Cast<UTexture2D>(TexFactory->FactoryCreateBinary(
			UTexture2D::StaticClass(),
			TexPkg,
			*AssetName,
			RF_Public | RF_Standalone,
			nullptr,
			TEXT("png"),
			Ptr,
			EndPtr,
			GWarn));
		TexFactory->RemoveFromRoot();

		if (Tex)
		{
			Tex->Modify();
			Tex->SRGB = bSRGB;
			Tex->CompressionSettings = Compression;
			Tex->AddressX = Address;
			Tex->AddressY = Address;
			Tex->MipGenSettings = TMGS_SimpleAverage;
			Tex->Filter = TF_Trilinear;
			Tex->PostEditChange();
			Tex->UpdateResource();
			FAssetRegistryModule::AssetCreated(Tex);
			SaveAssetPackage(Tex, false);
		}
		return Tex;
	}

	// =========================================================================
	// Step 1: ExportPbrSources -> Saved/AutoPbrInput/<category>/<stem>.png
	// =========================================================================
	static int32 RunExportPbrSources(bool bDryRun)
	{
		TArray<FPbrManifestEntry> Entries;
		if (!LoadPbrManifest(Entries))
		{
			return 0;
		}

		const FString InputRoot = FPaths::ProjectSavedDir() / TEXT("AutoPbrInput");
		int32 ExportedCount = 0;

		for (const FPbrManifestEntry& E : Entries)
		{
			if (E.UeAsset.IsEmpty()) continue;

			const FString AssetLeaf = FPackageName::GetShortName(E.UeAsset);
			const FString ObjPath = E.UeAsset.Contains(TEXT(".")) ? E.UeAsset : (E.UeAsset + TEXT(".") + AssetLeaf);
			UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *ObjPath);
			if (!Tex)
			{
				if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *ObjPath))
				{
					UTexture* FoundTex = nullptr;
					if (Mat->GetTextureParameterValue(FMaterialParameterInfo(TEXT("BaseColorTex")), FoundTex))
					{
						Tex = Cast<UTexture2D>(FoundTex);
					}
					if (!Tex)
					{
						TArray<UTexture*> UsedTextures;
						Mat->GetUsedTextures(UsedTextures, EMaterialQualityLevel::High, true, ERHIFeatureLevel::SM6, true);
						for (UTexture* UT : UsedTextures)
						{
							if (UTexture2D* T2 = Cast<UTexture2D>(UT))
							{
								Tex = T2;
								break;
							}
						}
					}
				}
			}

			if (!Tex)
			{
				UE_LOG(LogRanV420Bake, Warning, TEXT("[ExportPbrSources] Could not load %s for stem=%s"), *ObjPath, *E.Stem);
				continue;
			}

			const int32 W = Tex->Source.GetSizeX();
			const int32 H = Tex->Source.GetSizeY();
			const ETextureSourceFormat Fmt = Tex->Source.GetFormat();
			if (W <= 0 || H <= 0)
			{
				UE_LOG(LogRanV420Bake, Warning, TEXT("[ExportPbrSources] Empty source texture %s"), *ObjPath);
				continue;
			}

			const FString OutPath = InputRoot / E.Category / (E.Stem + TEXT(".png"));
			if (bDryRun)
			{
				++ExportedCount;
				continue;
			}

			TArray64<uint8> MipData;
			if (!Tex->Source.GetMipData(MipData, 0))
			{
				UE_LOG(LogRanV420Bake, Warning, TEXT("[ExportPbrSources] GetMipData failed for %s"), *ObjPath);
				continue;
			}

			const int64 PixelCount = static_cast<int64>(W) * static_cast<int64>(H);
			TArray<FColor> Colors;
			Colors.SetNumUninitialized(static_cast<int32>(PixelCount));

			if (Fmt == TSF_BGRA8 && MipData.Num() >= PixelCount * 4)
			{
				FMemory::Memcpy(Colors.GetData(), MipData.GetData(), PixelCount * 4);
			}
			else if (Fmt == TSF_BGRE8 && MipData.Num() >= PixelCount * 4)
			{
				const uint8* Src = MipData.GetData();
				for (int64 i = 0; i < PixelCount; ++i)
				{
					Colors[i] = FColor(Src[i * 4 + 2], Src[i * 4 + 1], Src[i * 4 + 0], 255);
				}
			}
			else if (Fmt == TSF_G8 && MipData.Num() >= PixelCount)
			{
				const uint8* Src = MipData.GetData();
				for (int64 i = 0; i < PixelCount; ++i)
				{
					const uint8 V = Src[i];
					Colors[i] = FColor(V, V, V, 255);
				}
			}
			else if (Fmt == TSF_RGBA16 && MipData.Num() >= PixelCount * 8)
			{
				const uint16* Src = reinterpret_cast<const uint16*>(MipData.GetData());
				for (int64 i = 0; i < PixelCount; ++i)
				{
					Colors[i] = FColor(
						static_cast<uint8>(Src[i * 4 + 0] >> 8),
						static_cast<uint8>(Src[i * 4 + 1] >> 8),
						static_cast<uint8>(Src[i * 4 + 2] >> 8),
						static_cast<uint8>(Src[i * 4 + 3] >> 8));
				}
			}
			else
			{
				UE_LOG(LogRanV420Bake, Warning, TEXT("[ExportPbrSources] Unsupported source format %d for %s"), static_cast<int32>(Fmt), *ObjPath);
				continue;
			}

			TArray64<uint8> PngBytes;
			FImageUtils::PNGCompressImageArray(W, H, MakeArrayView(Colors.GetData(), Colors.Num()), PngBytes);
			if (PngBytes.Num() > 0)
			{
				IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutPath), true);
				if (FFileHelper::SaveArrayToFile(PngBytes, *OutPath))
				{
					++ExportedCount;
				}
			}
		}

		UE_LOG(LogRanV420Bake, Display, TEXT("[ExportPbrSources] Exported %d/%d manifest source textures to %s"),
			ExportedCount, Entries.Num(), *InputRoot);
		return ExportedCount;
	}

	// =========================================================================
	// Step 2: ImportPbrMaps -> /Game/RanEffects/PBR/Upscaled/ + bind world MI_*
	// =========================================================================
	static int32 RunImportPbrMaps(bool bDryRun)
	{
		TArray<FPbrManifestEntry> Entries;
		if (!LoadPbrManifest(Entries))
		{
			return 0;
		}

		const FString OutputRoot = FPaths::ProjectSavedDir() / TEXT("AutoPbrOutput");
		if (!FPaths::DirectoryExists(OutputRoot))
		{
			UE_LOG(LogRanV420Bake, Warning, TEXT("[ImportPbrMaps] Directory not found: %s (run Blender auto_pbr_upscale.py first)"), *OutputRoot);
			return 0;
		}

		struct FImportedTriplet
		{
			FPbrManifestEntry Entry;
			UTexture2D* BC = nullptr;
			UTexture2D* N = nullptr;
			UTexture2D* ORM = nullptr;
		};
		TMap<FString, FImportedTriplet> WorldStemMap;
		TMap<FString, FImportedTriplet> WorldPkgMap;
		int32 ImportedMaps = 0;

		for (const FPbrManifestEntry& E : Entries)
		{
			const FString CatDir = OutputRoot / E.Category;
			const FString FileBC = CatDir / (E.Stem + TEXT("_BC.png"));
			const FString FileN = CatDir / (E.Stem + TEXT("_N.png"));
			const FString FileORM = CatDir / (E.Stem + TEXT("_ORM.png"));

			if (!FPaths::FileExists(FileBC) && !FPaths::FileExists(FileN) && !FPaths::FileExists(FileORM))
			{
				continue;
			}

			const FString PkgBase = FString::Printf(TEXT("/Game/RanEffects/PBR/Upscaled/%s"), *E.Category);
			const TextureAddress Addr = E.bTileable ? TA_Wrap : TA_Clamp;

			FImportedTriplet Triplet;
			Triplet.Entry = E;
			if (FPaths::FileExists(FileBC))
			{
				Triplet.BC = ImportPngTexture2D(FileBC, PkgBase / (E.Stem + TEXT("_BC")), E.Stem + TEXT("_BC"), true, TC_Default, Addr, bDryRun);
				if (Triplet.BC) ++ImportedMaps;
			}
			if (FPaths::FileExists(FileN))
			{
				Triplet.N = ImportPngTexture2D(FileN, PkgBase / (E.Stem + TEXT("_N")), E.Stem + TEXT("_N"), false, TC_Normalmap, Addr, bDryRun);
				if (Triplet.N) ++ImportedMaps;
			}
			if (FPaths::FileExists(FileORM))
			{
				Triplet.ORM = ImportPngTexture2D(FileORM, PkgBase / (E.Stem + TEXT("_ORM")), E.Stem + TEXT("_ORM"), false, TC_Masks, Addr, bDryRun);
				if (Triplet.ORM) ++ImportedMaps;
			}

			if (E.Group == TEXT("world") && (Triplet.N || Triplet.ORM || Triplet.BC))
			{
				WorldStemMap.Add(E.Stem.ToLower(), Triplet);
				if (!E.UeAsset.IsEmpty())
				{
					FString CleanPkg = E.UeAsset;
					int32 DotIdx = INDEX_NONE;
					if (CleanPkg.FindChar(TEXT('.'), DotIdx))
					{
						CleanPkg.LeftInline(DotIdx);
					}
					WorldPkgMap.Add(CleanPkg.ToLower(), Triplet);
				}
			}
		}

		// Automatically bind onto matching MI_* instances under /Game/Maps/ (M_RAN_Opaque / M_RAN_Masked)
		int32 BoundInstances = 0;
		if (WorldStemMap.Num() > 0)
		{
			IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
			TArray<FAssetData> MapAssets;
			AR.GetAssetsByPath(TEXT("/Game/Maps"), MapAssets, true);

			for (const FAssetData& AD : MapAssets)
			{
				if (AD.AssetClassPath.GetAssetName() != TEXT("MaterialInstanceConstant")) continue;
				UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(AD.GetAsset());
				if (!MI || !MI->Parent) continue;
				const FString ParentName = MI->Parent->GetName();
				if (!ParentName.Contains(TEXT("M_RAN_Opaque"), ESearchCase::IgnoreCase)
					&& !ParentName.Contains(TEXT("M_RAN_Masked"), ESearchCase::IgnoreCase))
				{
					continue;
				}

				UTexture* BaseTex = nullptr;
				MI->GetTextureParameterValue(FMaterialParameterInfo(TEXT("BaseColorTex")), BaseTex);
				if (!BaseTex) continue;

				const FString TexPkgLower = BaseTex->GetOutermost()->GetName().ToLower();
				FString TexNameLower = BaseTex->GetName().ToLower();
				if (TexNameLower.EndsWith(TEXT("_bc")))
				{
					TexNameLower.LeftChopInline(3);
				}

				const FImportedTriplet* Match = WorldPkgMap.Find(TexPkgLower);
				if (!Match)
				{
					Match = WorldStemMap.Find(TexNameLower);
				}
				if (!Match) continue;

				if (!bDryRun)
				{
					MI->Modify();
					if (Match->BC)
					{
						MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColorTex")), Match->BC);
					}
					if (Match->N)
					{
						MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("NormalTex")), Match->N);
					}
					if (Match->ORM)
					{
						MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MaskTex")), Match->ORM);
					}
					MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseDetailOverride")), 1.0f);
					MI->PostEditChange();
					SaveAssetPackage(MI, false);
				}
				++BoundInstances;
			}
		}

		UE_LOG(LogRanV420Bake, Display, TEXT("[ImportPbrMaps] Imported %d texture maps and bound Auto-PBR onto %d /Game/Maps/ MI_* instances."),
			ImportedMaps, BoundInstances);
		return ImportedMaps;
	}

	// =========================================================================
	// Shared MPC_RanVisuals Extension (preserving all 5 v4.1.0 params + 5 new M1 params)
	// =========================================================================
	static UMaterialParameterCollection* EnsureRanVisualsMPCV420(bool bDryRun)
	{
		bool bCreated = false;
		UMaterialParameterCollection* MPC = CreateOrLoadPackageAsset<UMaterialParameterCollection>(
			TEXT("/Game/RanEffects/MPC_RanVisuals"), TEXT("MPC_RanVisuals"), bCreated);
		if (!MPC) return nullptr;

		auto EnsureScalar = [&](FName Name, float DefaultVal)
		{
			for (FCollectionScalarParameter& P : MPC->ScalarParameters)
			{
				if (P.ParameterName == Name)
				{
					P.DefaultValue = DefaultVal;
					return;
				}
			}
			FCollectionScalarParameter NewP;
			NewP.ParameterName = Name;
			NewP.DefaultValue = DefaultVal;
			MPC->ScalarParameters.Add(NewP);
		};

		if (!bDryRun)
		{
			MPC->Modify();
			// Preserve v4.1.0 params
			EnsureScalar(TEXT("WetRoadEnabled"), 1.0f);
			EnsureScalar(TEXT("NormalDetailStrength"), 1.0f);
			EnsureScalar(TEXT("GrassWindStrength"), 1.0f);
			EnsureScalar(TEXT("MagicCircleGlowIntensity"), 8.0f);
			EnsureScalar(TEXT("QualityTier"), 2.0f);

			// Add v4.2.0 M1 params
			EnsureScalar(TEXT("LightingMood"), 0.0f);
			EnsureScalar(TEXT("WeatherRainIntensity"), 0.0f);
			EnsureScalar(TEXT("NightEmissiveIntensity"), 0.0f);
			EnsureScalar(TEXT("MacroVariationStrength"), 1.0f);
			EnsureScalar(TEXT("CharRimLightStrength"), 0.75f);

			FPlatformMisc::CreateGuid(MPC->StateId);
			MPC->PostEditChange();
			SaveAssetPackage(MPC, false);
		}
		return MPC;
	}

	static UMaterialExpressionCollectionParameter* CreateMPCNode(UMaterial* Mat, UMaterialParameterCollection* MPC, FName ParamName, int32 X, int32 Y)
	{
		UMaterialExpressionCollectionParameter* Node = Cast<UMaterialExpressionCollectionParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionCollectionParameter::StaticClass(), X, Y));
		Node->Collection = MPC;
		Node->ParameterName = ParamName;
		for (const FCollectionScalarParameter& P : MPC->ScalarParameters)
		{
			if (P.ParameterName == ParamName)
			{
				Node->ParameterId = P.Id;
				break;
			}
		}
		return Node;
	}

	// =========================================================================
	// M1-1: Procedural PBR, Detail, Macro & Water Textures
	// =========================================================================
	struct FM1SharedTextures
	{
		UTexture2D* AsphaltN = nullptr;
		UTexture2D* StoneN = nullptr;
		UTexture2D* PuddleMask = nullptr;
		UTexture2D* MicroDetailN = nullptr;
		UTexture2D* MacroNoise = nullptr;
		UTexture2D* FlatNormalDefault = nullptr;
		UTexture2D* NeutralOrmDefault = nullptr;
		UTexture2D* WaterN = nullptr;
		UTexture2D* WaterFoam = nullptr;
		UTexture2D* WaterCaustics = nullptr;
	};

	static FM1SharedTextures BakeM1SharedTextures(bool bDryRun)
	{
		FM1SharedTextures T;
		T.AsphaltN = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/PBR/T_RanAsphalt_N.T_RanAsphalt_N"));
		T.StoneN = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/PBR/T_RanStone_N.T_RanStone_N"));
		T.PuddleMask = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/PBR/T_RanPuddleMask.T_RanPuddleMask"));

		constexpr int32 Sz = 512;
		// 1. T_RanMicroDetail_N (fine stone/asphalt grain normal for WorldPosition.XY / 180)
		TArray<FColor> MicroPixels;
		GenerateNormalMapFromHeight(Sz, Sz, [](float U, float V)
		{
			return 0.55f * TileableFBM(U, V, 12, 4, 1409) + 0.45f * TileableNoise(U, V, 96, 2203);
		}, 2.4f, MicroPixels);
		T.MicroDetailN = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/PBR/T_RanMicroDetail_N"), TEXT("T_RanMicroDetail_N"),
			Sz, Sz, MicroPixels, false, TC_Normalmap, TA_Wrap, bDryRun);

		// 2. T_RanMacroNoise (low-frequency weathering variation centered around 0.5)
		TArray<FColor> MacroPixels;
		MacroPixels.SetNumUninitialized(Sz * Sz);
		for (int32 y = 0; y < Sz; ++y)
		{
			const float V = static_cast<float>(y) / Sz;
			for (int32 x = 0; x < Sz; ++x)
			{
				const float U = static_cast<float>(x) / Sz;
				const float N = TileableFBM(U, V, 3, 4, 3313);
				const uint8 Val = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(N * 255.0f), 0, 255));
				MacroPixels[y * Sz + x] = FColor(Val, Val, Val, 255);
			}
		}
		T.MacroNoise = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/PBR/T_RanMacroNoise"), TEXT("T_RanMacroNoise"),
			Sz, Sz, MacroPixels, false, TC_Default, TA_Wrap, bDryRun);

		// 3. T_RanFlatNormal_Default (64x64 flat DX normal (128,128,255))
		TArray<FColor> FlatPixels;
		FlatPixels.Init(FColor(128, 128, 255, 255), 64 * 64);
		T.FlatNormalDefault = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/PBR/T_RanFlatNormal_Default"), TEXT("T_RanFlatNormal_Default"),
			64, 64, FlatPixels, false, TC_Normalmap, TA_Wrap, bDryRun);

		// 4. T_RanNeutralORM_Default (64x64 AO=255, Rough=192 (~0.75), Metallic=0)
		TArray<FColor> NeutralOrmPixels;
		NeutralOrmPixels.Init(FColor(255, 192, 0, 255), 64 * 64);
		T.NeutralOrmDefault = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/PBR/T_RanNeutralORM_Default"), TEXT("T_RanNeutralORM_Default"),
			64, 64, NeutralOrmPixels, false, TC_Masks, TA_Wrap, bDryRun);

		// 5. T_RanWater_N (tileable flowing wave ripples)
		TArray<FColor> WaterNPixels;
		GenerateNormalMapFromHeight(Sz, Sz, [](float U, float V)
		{
			const float W1 = FMath::Sin(U * 2.0f * PI * 3.0f + V * 2.0f * PI * 2.0f) * 0.25f;
			const float W2 = FMath::Cos(U * 2.0f * PI * 5.0f - V * 2.0f * PI * 4.0f) * 0.20f;
			return W1 + W2 + 0.55f * TileableFBM(U, V, 8, 4, 4177);
		}, 2.6f, WaterNPixels);
		T.WaterN = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/PBR/T_RanWater_N"), TEXT("T_RanWater_N"),
			Sz, Sz, WaterNPixels, false, TC_Normalmap, TA_Wrap, bDryRun);

		// 6. T_RanWater_Foam (lacy cellular shoreline foam mask)
		TArray<FColor> FoamPixels;
		FoamPixels.SetNumUninitialized(Sz * Sz);
		for (int32 y = 0; y < Sz; ++y)
		{
			const float V = static_cast<float>(y) / Sz;
			for (int32 x = 0; x < Sz; ++x)
			{
				const float U = static_cast<float>(x) / Sz;
				const float F1 = TileableFBM(U, V, 10, 4, 5501);
				const float F2 = TileableNoise(U, V, 32, 6101);
				const float Foam = FMath::SmoothStep(0.36f, 0.72f, F1 * 0.65f + F2 * 0.35f);
				const uint8 Val = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Foam * 255.0f), 0, 255));
				FoamPixels[y * Sz + x] = FColor(Val, Val, Val, 255);
			}
		}
		T.WaterFoam = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/PBR/T_RanWater_Foam"), TEXT("T_RanWater_Foam"),
			Sz, Sz, FoamPixels, false, TC_Default, TA_Wrap, bDryRun);

		// 7. T_RanWater_Caustics (bright tileable underwater caustic web)
		TArray<FColor> CausticsPixels;
		CausticsPixels.SetNumUninitialized(Sz * Sz);
		for (int32 y = 0; y < Sz; ++y)
		{
			const float V = static_cast<float>(y) / Sz;
			for (int32 x = 0; x < Sz; ++x)
			{
				const float U = static_cast<float>(x) / Sz;
				const float A = TileableFBM(U, V, 6, 3, 7001);
				const float B = TileableFBM(U + 0.17f, V - 0.23f, 6, 3, 7309);
				const float Ridge = 1.0f - FMath::Clamp(FMath::Abs(A - B) * 6.5f, 0.0f, 1.0f);
				const float Caustic = FMath::Pow(Ridge, 3.0f);
				const uint8 Val = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Caustic * 255.0f), 0, 255));
				CausticsPixels[y * Sz + x] = FColor(Val, Val, Val, 255);
			}
		}
		T.WaterCaustics = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/PBR/T_RanWater_Caustics"), TEXT("T_RanWater_Caustics"),
			Sz, Sz, CausticsPixels, false, TC_Default, TA_Wrap, bDryRun);

		return T;
	}

	// =========================================================================
	// M1-2: M_RanVolumetricCloud (MD_Volume, BLEND_Additive, bUsedWithVolumetricCloud)
	// =========================================================================
	static void BakeM1VolumetricCloudMaterial(UMaterialParameterCollection* MPC, bool bDryRun)
	{
		bool bCreated = false;
		UMaterial* CloudMat = CreateOrLoadPackageAsset<UMaterial>(
			TEXT("/Game/RanEffects/M_RanVolumetricCloud"), TEXT("M_RanVolumetricCloud"), bCreated);
		if (!CloudMat || bDryRun) return;

		CloudMat->Modify();
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(CloudMat);
		CloudMat->MaterialDomain = MD_Volume;
		CloudMat->BlendMode = BLEND_Additive;
		CloudMat->bUsedWithVolumetricCloud = true;

		// Panning world position for drifting volumetric clouds
		auto* WPos = UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionWorldPosition::StaticClass(), -1100, 0);
		auto* TimeN = UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionTime::StaticClass(), -1100, 180);
		auto* WindVec = Cast<UMaterialExpressionConstant3Vector>(
			UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionConstant3Vector::StaticClass(), -1100, 260));
		WindVec->Constant = FLinearColor(650.0f, 280.0f, 0.0f);
		auto* Drift = UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionMultiply::StaticClass(), -900, 200);
		ConnectExprChecked(TimeN, TEXT(""), Drift, TEXT("A"));
		ConnectExprChecked(WindVec, TEXT(""), Drift, TEXT("B"));

		auto* CloudPos = UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionAdd::StaticClass(), -740, 40);
		ConnectExprChecked(WPos, TEXT(""), CloudPos, TEXT("A"));
		ConnectExprChecked(Drift, TEXT(""), CloudPos, TEXT("B"));

		auto* ScaleDiv = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionConstant::StaticClass(), -740, 180));
		ScaleDiv->R = 140000.0f;
		auto* SamplePos = UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionDivide::StaticClass(), -580, 60);
		ConnectExprChecked(CloudPos, TEXT(""), SamplePos, TEXT("A"));
		ConnectExprChecked(ScaleDiv, TEXT(""), SamplePos, TEXT("B"));

		auto* NoiseNode = Cast<UMaterialExpressionNoise>(
			UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionNoise::StaticClass(), -400, 60));
		NoiseNode->Scale = 1.0f;
		NoiseNode->Quality = 2;
		NoiseNode->NoiseFunction = NOISEFUNCTION_GradientTex3D;
		NoiseNode->bTurbulence = false;
		NoiseNode->Levels = 3;
		NoiseNode->OutputMin = 0.0f;
		NoiseNode->OutputMax = 1.0f;
		NoiseNode->Position.Connect(0, SamplePos);

		auto* CoverageParam = Cast<UMaterialExpressionScalarParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionScalarParameter::StaticClass(), -400, 280));
		CoverageParam->ParameterName = TEXT("CloudCoverage");
		CoverageParam->DefaultValue = 0.52f;

		auto* CovSub = UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionSubtract::StaticClass(), -220, 120);
		ConnectExprChecked(NoiseNode, TEXT(""), CovSub, TEXT("A"));
		ConnectExprChecked(CoverageParam, TEXT(""), CovSub, TEXT("B"));

		auto* DensityStep = Cast<UMaterialExpressionSmoothStep>(
			UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionSmoothStep::StaticClass(), -80, 120));
		DensityStep->ConstMin = 0.0f;
		DensityStep->ConstMax = 0.36f;
		ConnectExprChecked(CovSub, TEXT(""), DensityStep, TEXT("Value"));

		auto* DensityParam = Cast<UMaterialExpressionScalarParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionScalarParameter::StaticClass(), -80, 280));
		DensityParam->ParameterName = TEXT("CloudDensity");
		DensityParam->DefaultValue = 0.018f;

		auto* ExtinctionOut = UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionMultiply::StaticClass(), 140, 180);
		ConnectExprChecked(DensityStep, TEXT(""), ExtinctionOut, TEXT("A"));
		ConnectExprChecked(DensityParam, TEXT(""), ExtinctionOut, TEXT("B"));

		auto* AlbedoParam = Cast<UMaterialExpressionVectorParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionVectorParameter::StaticClass(), 40, -120));
		AlbedoParam->ParameterName = TEXT("CloudAlbedo");
		AlbedoParam->DefaultValue = FLinearColor(0.94f, 0.96f, 1.00f, 1.0f);

		auto* EmissiveParam = Cast<UMaterialExpressionVectorParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionVectorParameter::StaticClass(), 40, 20));
		EmissiveParam->ParameterName = TEXT("CloudEmissive");
		EmissiveParam->DefaultValue = FLinearColor(0.015f, 0.018f, 0.025f, 1.0f);

		auto* VolAdv = Cast<UMaterialExpressionVolumetricAdvancedMaterialOutput>(
			UMaterialEditingLibrary::CreateMaterialExpression(CloudMat, UMaterialExpressionVolumetricAdvancedMaterialOutput::StaticClass(), 160, 340));
		VolAdv->ConstPhaseG = 0.38f;
		VolAdv->MultiScatteringApproximationOctaveCount = 1;
		VolAdv->bGrayScaleMaterial = true;

		ConnectPropChecked(AlbedoParam, TEXT("RGB"), EMaterialProperty::MP_BaseColor);
		ConnectPropChecked(EmissiveParam, TEXT("RGB"), EMaterialProperty::MP_EmissiveColor);
		ConnectPropChecked(ExtinctionOut, TEXT(""), EMaterialProperty::MP_SubsurfaceColor);

		TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(CloudMat);
		for (const FString& Err : Errors)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("[M1] Material compile error on M_RanVolumetricCloud: %s"), *Err);
		}
		SaveAssetPackage(CloudMat, false);
		UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Authored /Game/RanEffects/M_RanVolumetricCloud."));
	}

	static void BakeM1StudioBackdropMaterial(bool bDryRun)
	{
		bool bCreated = false;
		UMaterial* StudioMat = CreateOrLoadPackageAsset<UMaterial>(
			TEXT("/Game/RanEffects/M_RanStudioBackdrop"), TEXT("M_RanStudioBackdrop"), bCreated);
		if (!StudioMat || bDryRun) return;

		StudioMat->Modify();
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(StudioMat);
		StudioMat->MaterialDomain = MD_Surface;
		StudioMat->BlendMode = BLEND_Opaque;
		StudioMat->TwoSided = true;

		auto* BaseCol = Cast<UMaterialExpressionConstant3Vector>(
			UMaterialEditingLibrary::CreateMaterialExpression(StudioMat, UMaterialExpressionConstant3Vector::StaticClass(), -220, -80));
		BaseCol->Constant = FLinearColor(0.010f, 0.014f, 0.028f);

		auto* EmisCol = Cast<UMaterialExpressionConstant3Vector>(
			UMaterialEditingLibrary::CreateMaterialExpression(StudioMat, UMaterialExpressionConstant3Vector::StaticClass(), -220, 40));
		EmisCol->Constant = FLinearColor(0.004f, 0.007f, 0.018f);

		auto* RoughConst = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(StudioMat, UMaterialExpressionConstant::StaticClass(), -220, 140));
		RoughConst->R = 0.88f;

		auto* SpecConst = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(StudioMat, UMaterialExpressionConstant::StaticClass(), -220, 220));
		SpecConst->R = 0.04f;

		ConnectPropChecked(BaseCol, TEXT(""), EMaterialProperty::MP_BaseColor);
		ConnectPropChecked(EmisCol, TEXT(""), EMaterialProperty::MP_EmissiveColor);
		ConnectPropChecked(RoughConst, TEXT(""), EMaterialProperty::MP_Roughness);
		ConnectPropChecked(SpecConst, TEXT(""), EMaterialProperty::MP_Specular);

		TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(StudioMat);
		for (const FString& Err : Errors)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("[M1] Material compile error on M_RanStudioBackdrop: %s"), *Err);
		}
		SaveAssetPackage(StudioMat, false);
		UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Authored /Game/RanEffects/M_RanStudioBackdrop."));
	}

	// =========================================================================
	// M1-3: Upgrade M_RAN_Opaque & M_RAN_Masked (Micro/Macro/-Y-safe Normal/Night Windows/Leaf Wind)
	// =========================================================================
	static void BuildWorldMaterialGraph(
		UMaterial* Mat,
		bool bIsMasked,
		UMaterialParameterCollection* MPC,
		const FM1SharedTextures& Texs)
	{
		if (!Mat) return;
		Mat->Modify();

		// Preserve existing BaseColorTex parameter node if present
		UMaterialExpressionTextureSampleParameter2D* BaseColorParam = nullptr;
		TArray<UMaterialExpression*> Existing = UMaterialEditingLibrary::GetMaterialExpressions(Mat);
		for (UMaterialExpression* Expr : Existing)
		{
			if (UMaterialExpressionTextureSampleParameter2D* TP = Cast<UMaterialExpressionTextureSampleParameter2D>(Expr))
			{
				if (TP->ParameterName == TEXT("BaseColorTex") && !BaseColorParam)
				{
					BaseColorParam = TP;
					continue;
				}
			}
			if (Expr->IsRooted()) Expr->RemoveFromRoot();
			UMaterialEditingLibrary::DeleteMaterialExpression(Mat, Expr);
		}
		if (!BaseColorParam)
		{
			BaseColorParam = Cast<UMaterialExpressionTextureSampleParameter2D>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1400, -520));
			BaseColorParam->ParameterName = TEXT("BaseColorTex");
		}

		auto MakeScalarParam = [&](const TCHAR* Name, float DefVal, int32 X, int32 Y) -> UMaterialExpressionScalarParameter*
		{
			auto* P = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), X, Y));
			P->ParameterName = FName(Name);
			P->DefaultValue = DefVal;
			return P;
		};

		// Keep all v4.1.0 scalar params + add v4.2.0 override/window/wind params
		auto* ParamWetness = MakeScalarParam(TEXT("SurfaceWetness"), 0.0f, -1600, 80);
		auto* ParamNormalStr = MakeScalarParam(TEXT("NormalStrength"), bIsMasked ? 0.35f : 0.45f, -1600, 740);
		auto* ParamBaseRough = MakeScalarParam(TEXT("BaseRoughness"), 0.78f, -1600, 320);
		auto* ParamUseStone = MakeScalarParam(TEXT("UseStoneNormal"), bIsMasked ? 1.0f : 0.0f, -1600, 520);
		auto* ParamUseDetailOverride = MakeScalarParam(TEXT("UseDetailOverride"), 0.0f, -1600, 420);
		auto* ParamIsWindowEmissive = MakeScalarParam(TEXT("IsWindowEmissive"), 0.0f, -1000, -760);

		auto* ParamNormalTex = Cast<UMaterialExpressionTextureSampleParameter2D>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1250, 880));
		ParamNormalTex->ParameterName = TEXT("NormalTex");
		ParamNormalTex->Texture = Texs.FlatNormalDefault;
		ParamNormalTex->SamplerType = SAMPLERTYPE_Normal;

		auto* ParamMaskTex = Cast<UMaterialExpressionTextureSampleParameter2D>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1250, 260));
		ParamMaskTex->ParameterName = TEXT("MaskTex");
		ParamMaskTex->Texture = Texs.NeutralOrmDefault;
		ParamMaskTex->SamplerType = SAMPLERTYPE_Masks;

		auto* MpcWet = CreateMPCNode(Mat, MPC, TEXT("WetRoadEnabled"), -1600, 160);
		auto* MpcRain = CreateMPCNode(Mat, MPC, TEXT("WeatherRainIntensity"), -1600, 240);
		auto* MpcNorm = CreateMPCNode(Mat, MPC, TEXT("NormalDetailStrength"), -1600, 840);
		auto* MpcMacro = CreateMPCNode(Mat, MPC, TEXT("MacroVariationStrength"), -1250, -340);
		auto* MpcNightEmissive = CreateMPCNode(Mat, MPC, TEXT("NightEmissiveIntensity"), -1000, -660);

		// WorldPosition.XY
		auto* WPos = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionWorldPosition::StaticClass(), -1950, -140);
		auto* WPosXY = Cast<UMaterialExpressionComponentMask>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionComponentMask::StaticClass(), -1780, -140));
		WPosXY->R = 1; WPosXY->G = 1; WPosXY->B = 0; WPosXY->A = 0;
		ConnectExprChecked(WPos, TEXT(""), WPosXY, TEXT(""));

		// Macro Variation Overlay: WorldPos.XY / 1600.0 -> T_RanMacroNoise.R -> Lerp(1.0, Lerp(0.86, 1.14, N), MacroVariationStrength)
		auto* MacroOverlayDiv = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1780, -360));
		MacroOverlayDiv->R = 1600.0f;
		auto* MacroOverlayUV = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionDivide::StaticClass(), -1600, -340);
		ConnectExprChecked(WPosXY, TEXT(""), MacroOverlayUV, TEXT("A"));
		ConnectExprChecked(MacroOverlayDiv, TEXT(""), MacroOverlayUV, TEXT("B"));
		auto* MacroNoiseSample = Cast<UMaterialExpressionTextureSample>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSample::StaticClass(), -1420, -360));
		MacroNoiseSample->Texture = Texs.MacroNoise;
		MacroNoiseSample->SamplerType = SAMPLERTYPE_LinearColor;
		ConnectExprChecked(MacroOverlayUV, TEXT(""), MacroNoiseSample, TEXT("UVs"));

		auto* MacroMinC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1420, -240));
		MacroMinC->R = 0.86f;
		auto* MacroMaxC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1420, -180));
		MacroMaxC->R = 1.14f;
		auto* MacroTintVal = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -1220, -240);
		ConnectExprChecked(MacroMinC, TEXT(""), MacroTintVal, TEXT("A"));
		ConnectExprChecked(MacroMaxC, TEXT(""), MacroTintVal, TEXT("B"));
		ConnectExprChecked(MacroNoiseSample, TEXT("R"), MacroTintVal, TEXT("Alpha"));

		auto* OneMacroC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1220, -420));
		OneMacroC->R = 1.0f;
		auto* MacroModulated = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -1020, -340);
		ConnectExprChecked(OneMacroC, TEXT(""), MacroModulated, TEXT("A"));
		ConnectExprChecked(MacroTintVal, TEXT(""), MacroModulated, TEXT("B"));
		ConnectExprChecked(MpcMacro, TEXT(""), MacroModulated, TEXT("Alpha"));

		// Puddle UVs (WorldPos.XY / 950.0 and / 260.0)
		auto* PuddleMacroDiv = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1780, -40));
		PuddleMacroDiv->R = 950.0f;
		auto* PuddleMacroUV = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionDivide::StaticClass(), -1600, -60);
		ConnectExprChecked(WPosXY, TEXT(""), PuddleMacroUV, TEXT("A"));
		ConnectExprChecked(PuddleMacroDiv, TEXT(""), PuddleMacroUV, TEXT("B"));

		auto* PuddleDetailDiv = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1780, 40));
		PuddleDetailDiv->R = 260.0f;
		auto* PuddleDetailUV = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionDivide::StaticClass(), -1600, 20);
		ConnectExprChecked(WPosXY, TEXT(""), PuddleDetailUV, TEXT("A"));
		ConnectExprChecked(PuddleDetailDiv, TEXT(""), PuddleDetailUV, TEXT("B"));

		auto* MacroSample = Cast<UMaterialExpressionTextureSample>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSample::StaticClass(), -1400, -60));
		MacroSample->Texture = Texs.PuddleMask;
		MacroSample->SamplerType = SAMPLERTYPE_LinearColor;
		ConnectExprChecked(PuddleMacroUV, TEXT(""), MacroSample, TEXT("UVs"));

		auto* DetailMaskSample = Cast<UMaterialExpressionTextureSample>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSample::StaticClass(), -1400, 120));
		DetailMaskSample->Texture = Texs.PuddleMask;
		DetailMaskSample->SamplerType = SAMPLERTYPE_LinearColor;
		ConnectExprChecked(PuddleDetailUV, TEXT(""), DetailMaskSample, TEXT("UVs"));

		// PuddleMask = SmoothStep(0.34, 0.70, Lerp(Macro.R, Detail.G, 0.28))
		auto* PuddleBlend = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -1150, 0);
		auto* BlendAlpha = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1260, 80));
		BlendAlpha->R = 0.28f;
		ConnectExprChecked(MacroSample, TEXT("R"), PuddleBlend, TEXT("A"));
		ConnectExprChecked(DetailMaskSample, TEXT("G"), PuddleBlend, TEXT("B"));
		ConnectExprChecked(BlendAlpha, TEXT(""), PuddleBlend, TEXT("Alpha"));

		auto* PuddleStep = Cast<UMaterialExpressionSmoothStep>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSmoothStep::StaticClass(), -980, 0));
		PuddleStep->ConstMin = 0.34f;
		PuddleStep->ConstMax = 0.70f;
		ConnectExprChecked(PuddleBlend, TEXT(""), PuddleStep, TEXT("Value"));

		// Rain boost: RoadMask = Saturate(SurfaceWetness * 2.0); BoostedWet = Lerp(SurfaceWetness, Saturate(SurfaceWetness + 0.55) * RoadMask, WeatherRainIntensity)
		auto* TwoC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1400, 380));
		TwoC->R = 2.0f;
		auto* RoadMaskMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -1250, 380);
		ConnectExprChecked(ParamWetness, TEXT(""), RoadMaskMul, TEXT("A"));
		ConnectExprChecked(TwoC, TEXT(""), RoadMaskMul, TEXT("B"));
		auto* RoadMask = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSaturate::StaticClass(), -1100, 380);
		ConnectExprChecked(RoadMaskMul, TEXT(""), RoadMask, TEXT(""));

		auto* RainAddC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1250, 460));
		RainAddC->R = 0.55f;
		auto* WetPlus = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -1100, 460);
		ConnectExprChecked(ParamWetness, TEXT(""), WetPlus, TEXT("A"));
		ConnectExprChecked(RainAddC, TEXT(""), WetPlus, TEXT("B"));
		auto* WetSat = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSaturate::StaticClass(), -960, 460);
		ConnectExprChecked(WetPlus, TEXT(""), WetSat, TEXT(""));
		auto* RainTargetWet = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -820, 420);
		ConnectExprChecked(WetSat, TEXT(""), RainTargetWet, TEXT("A"));
		ConnectExprChecked(RoadMask, TEXT(""), RainTargetWet, TEXT("B"));

		auto* BoostedWet = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -680, 140);
		ConnectExprChecked(ParamWetness, TEXT(""), BoostedWet, TEXT("A"));
		ConnectExprChecked(RainTargetWet, TEXT(""), BoostedWet, TEXT("B"));
		ConnectExprChecked(MpcRain, TEXT(""), BoostedWet, TEXT("Alpha"));

		auto* EffWetMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -540, 140);
		ConnectExprChecked(BoostedWet, TEXT(""), EffWetMul, TEXT("A"));
		ConnectExprChecked(MpcWet, TEXT(""), EffWetMul, TEXT("B"));
		auto* EffWet = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSaturate::StaticClass(), -400, 140);
		ConnectExprChecked(EffWetMul, TEXT(""), EffWet, TEXT(""));

		auto* WetAmount = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -260, 40);
		ConnectExprChecked(PuddleStep, TEXT(""), WetAmount, TEXT("A"));
		ConnectExprChecked(EffWet, TEXT(""), WetAmount, TEXT("B"));

		// BaseColor = BaseColorTex * MacroModulated * Lerp(1.0, 0.72, WetAmount) * Lerp(1.0, MaskTex.R(AO), UseDetailOverride)
		auto* OneC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -460, -240));
		OneC->R = 1.0f;
		auto* DarkC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -460, -180));
		DarkC->R = 0.72f;
		auto* DarkenLerp = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -300, -200);
		ConnectExprChecked(OneC, TEXT(""), DarkenLerp, TEXT("A"));
		ConnectExprChecked(DarkC, TEXT(""), DarkenLerp, TEXT("B"));
		ConnectExprChecked(WetAmount, TEXT(""), DarkenLerp, TEXT("Alpha"));

		auto* AoBlend = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -460, -340);
		ConnectExprChecked(OneC, TEXT(""), AoBlend, TEXT("A"));
		ConnectExprChecked(ParamMaskTex, TEXT("R"), AoBlend, TEXT("B"));
		ConnectExprChecked(ParamUseDetailOverride, TEXT(""), AoBlend, TEXT("Alpha"));

		auto* BaseMacro = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -640, -440);
		ConnectExprChecked(BaseColorParam, TEXT("RGB"), BaseMacro, TEXT("A"));
		ConnectExprChecked(MacroModulated, TEXT(""), BaseMacro, TEXT("B"));

		auto* BaseAo = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -320, -420);
		ConnectExprChecked(BaseMacro, TEXT(""), BaseAo, TEXT("A"));
		ConnectExprChecked(AoBlend, TEXT(""), BaseAo, TEXT("B"));

		auto* BaseColorOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -140, -380);
		ConnectExprChecked(BaseAo, TEXT(""), BaseColorOut, TEXT("A"));
		ConnectExprChecked(DarkenLerp, TEXT(""), BaseColorOut, TEXT("B"));

		// Roughness = Lerp(Lerp(BaseRoughness + DetailG*0.10, MaskTex.G, UseDetailOverride), Lerp(0.42, 0.08, PuddleStep), EffWet)
		auto* NoiseScale = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -920, 260));
		NoiseScale->R = 0.10f;
		auto* NoiseMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -760, 260);
		ConnectExprChecked(DetailMaskSample, TEXT("G"), NoiseMul, TEXT("A"));
		ConnectExprChecked(NoiseScale, TEXT(""), NoiseMul, TEXT("B"));
		auto* ProcDryRough = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -600, 260);
		ConnectExprChecked(ParamBaseRough, TEXT(""), ProcDryRough, TEXT("A"));
		ConnectExprChecked(NoiseMul, TEXT(""), ProcDryRough, TEXT("B"));

		auto* DryRough = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -440, 260);
		ConnectExprChecked(ProcDryRough, TEXT(""), DryRough, TEXT("A"));
		ConnectExprChecked(ParamMaskTex, TEXT("G"), DryRough, TEXT("B"));
		ConnectExprChecked(ParamUseDetailOverride, TEXT(""), DryRough, TEXT("Alpha"));

		auto* DampRoughC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -600, 360));
		DampRoughC->R = 0.42f;
		auto* PuddleRoughC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -600, 420));
		PuddleRoughC->R = 0.08f;
		auto* WetRough = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -440, 380);
		ConnectExprChecked(DampRoughC, TEXT(""), WetRough, TEXT("A"));
		ConnectExprChecked(PuddleRoughC, TEXT(""), WetRough, TEXT("B"));
		ConnectExprChecked(PuddleStep, TEXT(""), WetRough, TEXT("Alpha"));

		auto* RoughOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -200, 280);
		ConnectExprChecked(DryRough, TEXT(""), RoughOut, TEXT("A"));
		ConnectExprChecked(WetRough, TEXT(""), RoughOut, TEXT("B"));
		ConnectExprChecked(EffWet, TEXT(""), RoughOut, TEXT("Alpha"));

		// Metallic = MaskTex.B * UseDetailOverride
		auto* MetallicOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -200, 460);
		ConnectExprChecked(ParamMaskTex, TEXT("B"), MetallicOut, TEXT("A"));
		ConnectExprChecked(ParamUseDetailOverride, TEXT(""), MetallicOut, TEXT("B"));

		// Specular = Lerp(0.32, 0.68, WetAmount)
		auto* DrySpecC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -440, 520));
		DrySpecC->R = 0.32f;
		auto* WetSpecC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -440, 580));
		WetSpecC->R = 0.68f;
		auto* SpecOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -200, 540);
		ConnectExprChecked(DrySpecC, TEXT(""), SpecOut, TEXT("A"));
		ConnectExprChecked(WetSpecC, TEXT(""), SpecOut, TEXT("B"));
		ConnectExprChecked(WetAmount, TEXT(""), SpecOut, TEXT("Alpha"));

		// Normal:
		// 1) Base detail normal = Lerp(Lerp(AsphaltN, StoneN, UseStoneNormal), NormalTex, UseDetailOverride)
		auto* NormUV = Cast<UMaterialExpressionTextureCoordinate>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, 600));
		NormUV->UTiling = 4.0f;
		NormUV->VTiling = 4.0f;

		auto* AsphaltSample = Cast<UMaterialExpressionTextureSample>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSample::StaticClass(), -1220, 560));
		AsphaltSample->Texture = Texs.AsphaltN;
		AsphaltSample->SamplerType = SAMPLERTYPE_Normal;
		ConnectExprChecked(NormUV, TEXT(""), AsphaltSample, TEXT("UVs"));

		auto* StoneSample = Cast<UMaterialExpressionTextureSample>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSample::StaticClass(), -1220, 720));
		StoneSample->Texture = Texs.StoneN;
		StoneSample->SamplerType = SAMPLERTYPE_Normal;
		ConnectExprChecked(NormUV, TEXT(""), StoneSample, TEXT("UVs"));

		auto* ProcSelectedN = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -1000, 620);
		ConnectExprChecked(AsphaltSample, TEXT("RGB"), ProcSelectedN, TEXT("A"));
		ConnectExprChecked(StoneSample, TEXT("RGB"), ProcSelectedN, TEXT("B"));
		ConnectExprChecked(ParamUseStone, TEXT(""), ProcSelectedN, TEXT("Alpha"));

		auto* BaseSurfaceN = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -820, 680);
		ConnectExprChecked(ProcSelectedN, TEXT(""), BaseSurfaceN, TEXT("A"));
		ConnectExprChecked(ParamNormalTex, TEXT("RGB"), BaseSurfaceN, TEXT("B"));
		ConnectExprChecked(ParamUseDetailOverride, TEXT(""), BaseSurfaceN, TEXT("Alpha"));

		// 2) World-Aligned Micro-Detail Normal (WorldPosition.XY / 180.0), transformed World -> Tangent so -Y actors never invert!
		auto* MicroDiv = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1500, 1020));
		MicroDiv->R = 180.0f;
		auto* MicroUV = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionDivide::StaticClass(), -1340, 1000);
		ConnectExprChecked(WPosXY, TEXT(""), MicroUV, TEXT("A"));
		ConnectExprChecked(MicroDiv, TEXT(""), MicroUV, TEXT("B"));

		auto* MicroSample = Cast<UMaterialExpressionTextureSample>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSample::StaticClass(), -1160, 1000));
		MicroSample->Texture = Texs.MicroDetailN;
		MicroSample->SamplerType = SAMPLERTYPE_Normal;
		ConnectExprChecked(MicroUV, TEXT(""), MicroSample, TEXT("UVs"));

		// Mask (nx, ny) and append 0.0 for Z before World->Tangent so nz ~= 1.0 never tilts vertical wall normals.
		auto* MicroSampleXY = Cast<UMaterialExpressionComponentMask>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionComponentMask::StaticClass(), -1060, 1000));
		MicroSampleXY->R = 1; MicroSampleXY->G = 1; MicroSampleXY->B = 0; MicroSampleXY->A = 0;
		ConnectExprChecked(MicroSample, TEXT(""), MicroSampleXY, TEXT(""));

		auto* MicroZeroZ = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1060, 1100));
		MicroZeroZ->R = 0.0f;

		auto* MicroWorldVec = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAppendVector::StaticClass(), -980, 1020);
		ConnectExprChecked(MicroSampleXY, TEXT(""), MicroWorldVec, TEXT("A"));
		ConnectExprChecked(MicroZeroZ, TEXT(""), MicroWorldVec, TEXT("B"));

		auto* MicroWorldToTan = Cast<UMaterialExpressionTransform>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTransform::StaticClass(), -880, 1000));
		MicroWorldToTan->TransformSourceType = TRANSFORMSOURCE_World;
		MicroWorldToTan->TransformType = TRANSFORM_Tangent;
		MicroWorldToTan->Input.Connect(0, MicroWorldVec);

		auto* MicroXY = Cast<UMaterialExpressionComponentMask>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionComponentMask::StaticClass(), -760, 1000));
		MicroXY->R = 1; MicroXY->G = 1; MicroXY->B = 0; MicroXY->A = 0;
		ConnectExprChecked(MicroWorldToTan, TEXT(""), MicroXY, TEXT(""));

		auto* MicroWeight = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -800, 1100));
		MicroWeight->R = 0.28f;
		auto* MicroScaledXY = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -660, 1020);
		ConnectExprChecked(MicroXY, TEXT(""), MicroScaledXY, TEXT("A"));
		ConnectExprChecked(MicroWeight, TEXT(""), MicroScaledXY, TEXT("B"));

		auto* BaseXY = Cast<UMaterialExpressionComponentMask>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionComponentMask::StaticClass(), -660, 680));
		BaseXY->R = 1; BaseXY->G = 1; BaseXY->B = 0; BaseXY->A = 0;
		ConnectExprChecked(BaseSurfaceN, TEXT(""), BaseXY, TEXT(""));

		auto* CombinedXY = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -500, 820);
		ConnectExprChecked(BaseXY, TEXT(""), CombinedXY, TEXT("A"));
		ConnectExprChecked(MicroScaledXY, TEXT(""), CombinedXY, TEXT("B"));

		auto* DerivedNormal = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionDeriveNormalZ::StaticClass(), -380, 820);
		ConnectExprChecked(CombinedXY, TEXT(""), DerivedNormal, TEXT("InXY"));

		auto* FlatN = Cast<UMaterialExpressionConstant3Vector>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant3Vector::StaticClass(), -500, 700));
		FlatN->Constant = FLinearColor(0.0f, 0.0f, 1.0f);

		auto* WetFlattenFactor = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -500, 620));
		WetFlattenFactor->R = 0.90f;
		auto* WetFlattenAlpha = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -360, 620);
		ConnectExprChecked(WetAmount, TEXT(""), WetFlattenAlpha, TEXT("A"));
		ConnectExprChecked(WetFlattenFactor, TEXT(""), WetFlattenAlpha, TEXT("B"));

		auto* PuddleFlattenedN = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -220, 740);
		ConnectExprChecked(DerivedNormal, TEXT(""), PuddleFlattenedN, TEXT("A"));
		ConnectExprChecked(FlatN, TEXT(""), PuddleFlattenedN, TEXT("B"));
		ConnectExprChecked(WetFlattenAlpha, TEXT(""), PuddleFlattenedN, TEXT("Alpha"));

		auto* NormStrMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -380, 940);
		ConnectExprChecked(ParamNormalStr, TEXT(""), NormStrMul, TEXT("A"));
		ConnectExprChecked(MpcNorm, TEXT(""), NormStrMul, TEXT("B"));
		auto* NormStrSat = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSaturate::StaticClass(), -240, 940);
		ConnectExprChecked(NormStrMul, TEXT(""), NormStrSat, TEXT(""));

		auto* FinalNormal = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -80, 760);
		ConnectExprChecked(FlatN, TEXT(""), FinalNormal, TEXT("A"));
		ConnectExprChecked(PuddleFlattenedN, TEXT(""), FinalNormal, TEXT("B"));
		ConnectExprChecked(NormStrSat, TEXT(""), FinalNormal, TEXT("Alpha"));

		// Night Emissive Window Masks: BaseColorTex.RGB * WarmAmber(2.2, 1.55, 0.72) * IsWindowEmissive * NightEmissiveIntensity
		auto* WinMaskMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -760, -700);
		ConnectExprChecked(ParamIsWindowEmissive, TEXT(""), WinMaskMul, TEXT("A"));
		ConnectExprChecked(MpcNightEmissive, TEXT(""), WinMaskMul, TEXT("B"));

		auto* WinWarmCol = Cast<UMaterialExpressionConstant3Vector>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant3Vector::StaticClass(), -760, -820));
		WinWarmCol->Constant = FLinearColor(3.0f, 1.95f, 0.75f);

		auto* WinColorMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -540, -780);
		ConnectExprChecked(BaseColorParam, TEXT("RGB"), WinColorMul, TEXT("A"));
		ConnectExprChecked(WinWarmCol, TEXT(""), WinColorMul, TEXT("B"));

		auto* EmissiveOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -320, -740);
		ConnectExprChecked(WinColorMul, TEXT(""), EmissiveOut, TEXT("A"));
		ConnectExprChecked(WinMaskMul, TEXT(""), EmissiveOut, TEXT("B"));

		ConnectPropChecked(BaseColorOut, TEXT(""), EMaterialProperty::MP_BaseColor);
		ConnectPropChecked(MetallicOut, TEXT(""), EMaterialProperty::MP_Metallic);
		ConnectPropChecked(RoughOut, TEXT(""), EMaterialProperty::MP_Roughness);
		ConnectPropChecked(SpecOut, TEXT(""), EMaterialProperty::MP_Specular);
		ConnectPropChecked(FinalNormal, TEXT(""), EMaterialProperty::MP_Normal);
		ConnectPropChecked(EmissiveOut, TEXT(""), EMaterialProperty::MP_EmissiveColor);

		if (bIsMasked)
		{
			ConnectPropChecked(BaseColorParam, TEXT("A"), EMaterialProperty::MP_OpacityMask);

			// Tree Leaf Wind WPO: Sin(Time*1.8 + WorldPos.X*0.02 + WorldPos.Y*0.015) * (5.5, 3.5, 1.5) * LeafWindStrength * MPC.GrassWindStrength
			auto* ParamLeafWind = MakeScalarParam(TEXT("LeafWindStrength"), 0.0f, -900, 1320);
			auto* MpcWind = CreateMPCNode(Mat, MPC, TEXT("GrassWindStrength"), -900, 1420);
			auto* TimeN = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTime::StaticClass(), -1100, 1180);
			auto* SpdC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1100, 1260));
			SpdC->R = 1.8f;
			auto* TimeMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -940, 1200);
			ConnectExprChecked(TimeN, TEXT(""), TimeMul, TEXT("A"));
			ConnectExprChecked(SpdC, TEXT(""), TimeMul, TEXT("B"));

			auto* FreqC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1100, 1360));
			FreqC->R = 0.018f;
			auto* PosPhase = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -940, 1300);
			ConnectExprChecked(WPosXY, TEXT(""), PosPhase, TEXT("A"));
			ConnectExprChecked(FreqC, TEXT(""), PosPhase, TEXT("B"));
			auto* PosPhaseX = Cast<UMaterialExpressionComponentMask>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionComponentMask::StaticClass(), -800, 1300));
			PosPhaseX->R = 1; PosPhaseX->G = 0; PosPhaseX->B = 0; PosPhaseX->A = 0;
			ConnectExprChecked(PosPhase, TEXT(""), PosPhaseX, TEXT(""));

			auto* PhaseAdd = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -680, 1220);
			ConnectExprChecked(TimeMul, TEXT(""), PhaseAdd, TEXT("A"));
			ConnectExprChecked(PosPhaseX, TEXT(""), PhaseAdd, TEXT("B"));
			auto* WindSin = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSine::StaticClass(), -540, 1220);
			ConnectExprChecked(PhaseAdd, TEXT(""), WindSin, TEXT(""));

			auto* AmpVec = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant3Vector::StaticClass(), -540, 1320));
			AmpVec->Constant = FLinearColor(5.5f, 3.5f, 1.2f);
			auto* WindScaleMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -540, 1440);
			ConnectExprChecked(ParamLeafWind, TEXT(""), WindScaleMul, TEXT("A"));
			ConnectExprChecked(MpcWind, TEXT(""), WindScaleMul, TEXT("B"));

			auto* WindVec = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -360, 1260);
			ConnectExprChecked(WindSin, TEXT(""), WindVec, TEXT("A"));
			ConnectExprChecked(AmpVec, TEXT(""), WindVec, TEXT("B"));

			auto* FinalWpo = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -200, 1340);
			ConnectExprChecked(WindVec, TEXT(""), FinalWpo, TEXT("A"));
			ConnectExprChecked(WindScaleMul, TEXT(""), FinalWpo, TEXT("B"));

			ConnectPropChecked(FinalWpo, TEXT(""), EMaterialProperty::MP_WorldPositionOffset);
		}

		Mat->bUsedWithStaticLighting = true;
		TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(Mat);
		for (const FString& Err : Errors)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("[M1] Material compile error on %s: %s"), *Mat->GetName(), *Err);
		}
		SaveAssetPackage(Mat, false);
	}

	static void BakeM1WorldMaterials(UMaterialParameterCollection* MPC, const FM1SharedTextures& Texs, bool bDryRun)
	{
		if (UMaterial* OpaqueMat = LoadObject<UMaterial>(nullptr, TEXT("/Game/Maps/RanTest/Materials/M_RAN_Opaque.M_RAN_Opaque")))
		{
			if (!bDryRun) BuildWorldMaterialGraph(OpaqueMat, false, MPC, Texs);
			UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Upgraded M_RAN_Opaque (Micro/Macro/-Y-safe Normal/Rain/Windows)."));
		}
		if (UMaterial* MaskedMat = LoadObject<UMaterial>(nullptr, TEXT("/Game/Maps/RanTest/Materials/M_RAN_Masked.M_RAN_Masked")))
		{
			if (!bDryRun) BuildWorldMaterialGraph(MaskedMat, true, MPC, Texs);
			UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Upgraded M_RAN_Masked (Micro/Macro/-Y-safe Normal/Leaf Wind/Windows)."));
		}

		// Tag Window & Tree/Leaf MI_* instances under /Game/Maps/ non-destructively
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> MapAssets;
		AR.GetAssetsByPath(TEXT("/Game/Maps"), MapAssets, true);

		int32 WindowTagged = 0;
		int32 TreeTagged = 0;
		for (const FAssetData& AD : MapAssets)
		{
			if (AD.AssetClassPath.GetAssetName() != TEXT("MaterialInstanceConstant")) continue;
			UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(AD.GetAsset());
			if (!MI || !MI->Parent) continue;
			const FString ParentName = MI->Parent->GetName();
			const bool bOpaqueParent = ParentName.Contains(TEXT("M_RAN_Opaque"), ESearchCase::IgnoreCase);
			const bool bMaskedParent = ParentName.Contains(TEXT("M_RAN_Masked"), ESearchCase::IgnoreCase);
			if (!bOpaqueParent && !bMaskedParent) continue;

			const FString LowerName = MI->GetName().ToLower();
			const bool bIsWindow = (
				LowerName.Contains(TEXT("window"))
				|| LowerName.Contains(TEXT("stwindow"))
				|| (LowerName.Contains(TEXT("_win")) && !LowerName.Contains(TEXT("wind")))
				|| LowerName.Contains(TEXT("glass"))
				|| LowerName.Contains(TEXT("mado"))
				|| LowerName.Contains(TEXT("01lights"))
				|| LowerName.Contains(TEXT("in_lights"))
				|| LowerName.Contains(TEXT("in_dun_lights"))
				|| LowerName.Contains(TEXT("school_light"))
				|| LowerName.Contains(TEXT("smparklight"))
				|| LowerName.Contains(TEXT("rodelight"))
				|| LowerName.Contains(TEXT("walllamp"))
				|| LowerName.Contains(TEXT("proplamp")))
				&& !LowerName.Contains(TEXT("frame"))
				&& !LowerName.Contains(TEXT("sill"));
			const bool bIsTreeLeaf = bMaskedParent && (
				LowerName.Contains(TEXT("tree"))
				|| LowerName.Contains(TEXT("leaf"))
				|| LowerName.Contains(TEXT("plant"))
				|| LowerName.Contains(TEXT("contree"))
				|| LowerName.Contains(TEXT("cherry"))
				|| LowerName.Contains(TEXT("bamboo"))
				|| LowerName.Contains(TEXT("bush"))
				|| LowerName.Contains(TEXT("foliage")));

			if (!bIsWindow && !bIsTreeLeaf) continue;

			if (!bDryRun)
			{
				MI->Modify();
				if (bIsWindow)
				{
					MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("IsWindowEmissive")), 1.0f);
				}
				if (bIsTreeLeaf)
				{
					MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("LeafWindStrength")), 1.0f);
				}
				MI->PostEditChange();
				SaveAssetPackage(MI, false);
			}
			if (bIsWindow) ++WindowTagged;
			if (bIsTreeLeaf) ++TreeTagged;
		}
		UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Tagged %d Window MI_* (Night Emissive) and %d Tree/Leaf MI_* (Wind WPO)."), WindowTagged, TreeTagged);

		// Also upgrade /Game/RanEffects/M_RanGlass_Lumen non-destructively so L_RanSchool01 & world building glass glow warmly at night
		if (UMaterial* GlassMat = LoadObject<UMaterial>(nullptr, TEXT("/Game/RanEffects/M_RanGlass_Lumen.M_RanGlass_Lumen")))
		{
			if (!bDryRun)
			{
				GlassMat->Modify();
				bool bAlreadyWired = false;
				UMaterialExpressionConstant3Vector* ExistingTint = nullptr;
				for (UMaterialExpression* Expr : GlassMat->GetExpressions())
				{
					if (const auto* ColParam = Cast<UMaterialExpressionCollectionParameter>(Expr))
					{
						if (ColParam->Collection == MPC && ColParam->ParameterName == TEXT("NightEmissiveIntensity"))
						{
							bAlreadyWired = true;
						}
					}
					if (auto* C3 = Cast<UMaterialExpressionConstant3Vector>(Expr))
					{
						if (C3->Desc.Contains(TEXT("RanNightWindowTint")))
						{
							ExistingTint = C3;
						}
					}
				}
				if (ExistingTint)
				{
					ExistingTint->Constant = FLinearColor(3.0f, 1.95f, 0.75f);
				}
				if (!bAlreadyWired)
				{
					auto* MpcNight = CreateMPCNode(GlassMat, MPC, TEXT("NightEmissiveIntensity"), -640, 420);
					auto* WarmCol = Cast<UMaterialExpressionConstant3Vector>(
						UMaterialEditingLibrary::CreateMaterialExpression(GlassMat, UMaterialExpressionConstant3Vector::StaticClass(), -640, 560));
					WarmCol->Constant = FLinearColor(3.0f, 1.95f, 0.75f);
					WarmCol->Desc = TEXT("RanNightWindowTint");

					auto* NightGlow = UMaterialEditingLibrary::CreateMaterialExpression(GlassMat, UMaterialExpressionMultiply::StaticClass(), -360, 460);
					ConnectExprChecked(MpcNight, TEXT(""), NightGlow, TEXT("A"));
					ConnectExprChecked(WarmCol, TEXT(""), NightGlow, TEXT("B"));

					if (UMaterialEditorOnlyData* EdData = GlassMat->GetEditorOnlyData())
					{
						if (EdData->EmissiveColor.IsConnected() && EdData->EmissiveColor.Expression)
						{
							UMaterialExpression* PrevExpr = EdData->EmissiveColor.Expression;
							const int32 PrevIdx = EdData->EmissiveColor.OutputIndex;
							auto* Combined = Cast<UMaterialExpressionAdd>(
								UMaterialEditingLibrary::CreateMaterialExpression(GlassMat, UMaterialExpressionAdd::StaticClass(), -140, 420));
							Combined->A.Connect(PrevIdx, PrevExpr);
							ConnectExprChecked(NightGlow, TEXT(""), Combined, TEXT("B"));
							ConnectPropChecked(Combined, TEXT(""), EMaterialProperty::MP_EmissiveColor);
						}
						else
						{
							ConnectPropChecked(NightGlow, TEXT(""), EMaterialProperty::MP_EmissiveColor);
						}
					}
				}
				TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(GlassMat);
				for (const FString& Err : Errors)
				{
					UE_LOG(LogRanV420Bake, Error, TEXT("[M1] Material compile error on M_RanGlass_Lumen: %s"), *Err);
				}
				SaveAssetPackage(GlassMat, false);
			}
			UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Upgraded /Game/RanEffects/M_RanGlass_Lumen with NightEmissiveIntensity warm window glow."));
		}
	}

	// =========================================================================
	// M1-4: M_RanWater_Lumen (Translucent Forward, Dual Ripples, Refraction, DepthFade Foam, Caustics)
	// =========================================================================
	static void BakeM1WaterLumen(UMaterialParameterCollection* MPC, const FM1SharedTextures& Texs, bool bDryRun)
	{
		bool bCreated = false;
		UMaterial* WaterMat = CreateOrLoadPackageAsset<UMaterial>(
			TEXT("/Game/RanEffects/M_RanWater_Lumen"), TEXT("M_RanWater_Lumen"), bCreated);
		if (!WaterMat) return;

		if (!bDryRun)
		{
			WaterMat->Modify();
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(WaterMat);
			WaterMat->MaterialDomain = MD_Surface;
			WaterMat->BlendMode = BLEND_Translucent;
			WaterMat->SetShadingModel(MSM_DefaultLit);
			WaterMat->TranslucencyLightingMode = TLM_Surface;
			WaterMat->TwoSided = true;
			WaterMat->bUsedWithStaticLighting = true;

			auto* BaseColorParam = Cast<UMaterialExpressionTextureSampleParameter2D>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1200, -400));
			BaseColorParam->ParameterName = TEXT("BaseColorTex");
			BaseColorParam->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Maps/RanWorld/SharedTextures/T_waterfloor.T_waterfloor"));

			auto* FoamWidthParam = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionScalarParameter::StaticClass(), -1000, 120));
			FoamWidthParam->ParameterName = TEXT("ShorelineFoamWidth");
			FoamWidthParam->DefaultValue = 45.0f;

			auto* WPos = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionWorldPosition::StaticClass(), -1600, 300);
			auto* WPosXY = Cast<UMaterialExpressionComponentMask>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionComponentMask::StaticClass(), -1420, 300));
			WPosXY->R = 1; WPosXY->G = 1; WPosXY->B = 0; WPosXY->A = 0;
			ConnectExprChecked(WPos, TEXT(""), WPosXY, TEXT(""));

			// Dual-layer scrolling water normal ripples
			auto* Div1 = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -1420, 420));
			Div1->R = 320.0f;
			auto* UV1 = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionDivide::StaticClass(), -1260, 380);
			ConnectExprChecked(WPosXY, TEXT(""), UV1, TEXT("A"));
			ConnectExprChecked(Div1, TEXT(""), UV1, TEXT("B"));
			auto* Pan1 = Cast<UMaterialExpressionPanner>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionPanner::StaticClass(), -1100, 380));
			Pan1->SpeedX = 0.032f; Pan1->SpeedY = 0.021f;
			ConnectExprChecked(UV1, TEXT(""), Pan1, TEXT("Coordinate"));

			auto* Div2 = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -1420, 560));
			Div2->R = 510.0f;
			auto* UV2 = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionDivide::StaticClass(), -1260, 540);
			ConnectExprChecked(WPosXY, TEXT(""), UV2, TEXT("A"));
			ConnectExprChecked(Div2, TEXT(""), UV2, TEXT("B"));
			auto* Pan2 = Cast<UMaterialExpressionPanner>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionPanner::StaticClass(), -1100, 540));
			Pan2->SpeedX = -0.024f; Pan2->SpeedY = 0.028f;
			ConnectExprChecked(UV2, TEXT(""), Pan2, TEXT("Coordinate"));

			auto* WaterN1 = Cast<UMaterialExpressionTextureSample>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionTextureSample::StaticClass(), -920, 360));
			WaterN1->Texture = Texs.WaterN; WaterN1->SamplerType = SAMPLERTYPE_Normal;
			ConnectExprChecked(Pan1, TEXT(""), WaterN1, TEXT("UVs"));

			auto* WaterN2 = Cast<UMaterialExpressionTextureSample>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionTextureSample::StaticClass(), -920, 540));
			WaterN2->Texture = Texs.WaterN; WaterN2->SamplerType = SAMPLERTYPE_Normal;
			ConnectExprChecked(Pan2, TEXT(""), WaterN2, TEXT("UVs"));

			auto* NBlend = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionLinearInterpolate::StaticClass(), -720, 440);
			auto* HalfC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -920, 700));
			HalfC->R = 0.5f;
			ConnectExprChecked(WaterN1, TEXT("RGB"), NBlend, TEXT("A"));
			ConnectExprChecked(WaterN2, TEXT("RGB"), NBlend, TEXT("B"));
			ConnectExprChecked(HalfC, TEXT(""), NBlend, TEXT("Alpha"));

			auto* WaterNormalTan = Cast<UMaterialExpressionTransform>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionTransform::StaticClass(), -520, 440));
			WaterNormalTan->TransformSourceType = TRANSFORMSOURCE_World;
			WaterNormalTan->TransformType = TRANSFORM_Tangent;
			WaterNormalTan->Input.Connect(0, NBlend);

			// DepthFade Shoreline Foam (ShorelineFoamWidth = 45.0)
			auto* ShoreDepthFade = Cast<UMaterialExpressionDepthFade>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionDepthFade::StaticClass(), -800, 100));
			ShoreDepthFade->OpacityDefault = 1.0f;
			ConnectExprChecked(FoamWidthParam, TEXT(""), ShoreDepthFade, TEXT("FadeDistance"));

			auto* ShoreMask = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionOneMinus::StaticClass(), -640, 100);
			ConnectExprChecked(ShoreDepthFade, TEXT(""), ShoreMask, TEXT(""));

			auto* FoamDiv = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -1260, -40));
			FoamDiv->R = 220.0f;
			auto* FoamUV = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionDivide::StaticClass(), -1100, -40);
			ConnectExprChecked(WPosXY, TEXT(""), FoamUV, TEXT("A"));
			ConnectExprChecked(FoamDiv, TEXT(""), FoamUV, TEXT("B"));
			auto* FoamSample = Cast<UMaterialExpressionTextureSample>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionTextureSample::StaticClass(), -920, -40));
			FoamSample->Texture = Texs.WaterFoam; FoamSample->SamplerType = SAMPLERTYPE_LinearColor;
			ConnectExprChecked(FoamUV, TEXT(""), FoamSample, TEXT("UVs"));

			auto* FoamAmount = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionMultiply::StaticClass(), -480, 40);
			ConnectExprChecked(ShoreMask, TEXT(""), FoamAmount, TEXT("A"));
			ConnectExprChecked(FoamSample, TEXT("R"), FoamAmount, TEXT("B"));

			// Underwater Caustics (WorldXY / 260 + pan, attenuated by shallow-to-mid DepthFade)
			auto* CausticDiv = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -1260, -220));
			CausticDiv->R = 260.0f;
			auto* CausticUV = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionDivide::StaticClass(), -1100, -220);
			ConnectExprChecked(WPosXY, TEXT(""), CausticUV, TEXT("A"));
			ConnectExprChecked(CausticDiv, TEXT(""), CausticUV, TEXT("B"));
			auto* CausticSample = Cast<UMaterialExpressionTextureSample>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionTextureSample::StaticClass(), -920, -220));
			CausticSample->Texture = Texs.WaterCaustics; CausticSample->SamplerType = SAMPLERTYPE_LinearColor;
			ConnectExprChecked(CausticUV, TEXT(""), CausticSample, TEXT("UVs"));

			auto* CausticCol = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant3Vector::StaticClass(), -920, -120));
			CausticCol->Constant = FLinearColor(0.28f, 0.56f, 0.72f);
			auto* CausticMul = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionMultiply::StaticClass(), -720, -200);
			ConnectExprChecked(CausticSample, TEXT("R"), CausticMul, TEXT("A"));
			ConnectExprChecked(CausticCol, TEXT(""), CausticMul, TEXT("B"));

			// BaseColor: deep teal tint * BaseColorTex + caustics, lerped to crisp white foam at shoreline
			auto* WaterTint = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant3Vector::StaticClass(), -920, -420));
			WaterTint->Constant = FLinearColor(0.38f, 0.68f, 0.84f);
			auto* TintedBase = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionMultiply::StaticClass(), -720, -380);
			ConnectExprChecked(BaseColorParam, TEXT("RGB"), TintedBase, TEXT("A"));
			ConnectExprChecked(WaterTint, TEXT(""), TintedBase, TEXT("B"));

			auto* WithCaustics = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionAdd::StaticClass(), -540, -280);
			ConnectExprChecked(TintedBase, TEXT(""), WithCaustics, TEXT("A"));
			ConnectExprChecked(CausticMul, TEXT(""), WithCaustics, TEXT("B"));

			auto* FoamWhite = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant3Vector::StaticClass(), -540, -140));
			FoamWhite->Constant = FLinearColor(0.95f, 0.98f, 1.0f);

			auto* FinalBase = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionLinearInterpolate::StaticClass(), -280, -200);
			ConnectExprChecked(WithCaustics, TEXT(""), FinalBase, TEXT("A"));
			ConnectExprChecked(FoamWhite, TEXT(""), FinalBase, TEXT("B"));
			ConnectExprChecked(FoamAmount, TEXT(""), FinalBase, TEXT("Alpha"));

			// Opacity: smooth depth fade (0.45 shallow .. 0.88 deep) + foam opacity
			auto* BodyFade = Cast<UMaterialExpressionDepthFade>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionDepthFade::StaticClass(), -640, 240));
			BodyFade->OpacityDefault = 1.0f;
			BodyFade->FadeDistanceDefault = 85.0f;
			auto* OpMinC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -640, 320));
			OpMinC->R = 0.45f;
			auto* OpMaxC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -640, 380));
			OpMaxC->R = 0.88f;
			auto* BodyOp = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionLinearInterpolate::StaticClass(), -440, 260);
			ConnectExprChecked(OpMinC, TEXT(""), BodyOp, TEXT("A"));
			ConnectExprChecked(OpMaxC, TEXT(""), BodyOp, TEXT("B"));
			ConnectExprChecked(BodyFade, TEXT(""), BodyOp, TEXT("Alpha"));

			auto* FinalOpacity = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionMax::StaticClass(), -220, 200);
			ConnectExprChecked(BodyOp, TEXT(""), FinalOpacity, TEXT("A"));
			ConnectExprChecked(FoamAmount, TEXT(""), FinalOpacity, TEXT("B"));

			// Roughness = 0.06 (smooth reflective surface), Specular = 0.85, Refraction = Lerp(1.0, 1.04, Fresnel)
			auto* RoughC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -220, 360));
			RoughC->R = 0.06f;
			auto* SpecC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -220, 420));
			SpecC->R = 0.85f;
			auto* FresnelN = Cast<UMaterialExpressionFresnel>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionFresnel::StaticClass(), -440, 620));
			FresnelN->Exponent = 3.5f;
			auto* RefMinC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -440, 720));
			RefMinC->R = 1.01f;
			auto* RefMaxC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionConstant::StaticClass(), -440, 780));
			RefMaxC->R = 1.04f;
			auto* RefOut = UMaterialEditingLibrary::CreateMaterialExpression(WaterMat, UMaterialExpressionLinearInterpolate::StaticClass(), -220, 660);
			ConnectExprChecked(RefMinC, TEXT(""), RefOut, TEXT("A"));
			ConnectExprChecked(RefMaxC, TEXT(""), RefOut, TEXT("B"));
			ConnectExprChecked(FresnelN, TEXT(""), RefOut, TEXT("Alpha"));

			ConnectPropChecked(FinalBase, TEXT(""), EMaterialProperty::MP_BaseColor);
			ConnectPropChecked(RoughC, TEXT(""), EMaterialProperty::MP_Roughness);
			ConnectPropChecked(SpecC, TEXT(""), EMaterialProperty::MP_Specular);
			ConnectPropChecked(WaterNormalTan, TEXT(""), EMaterialProperty::MP_Normal);
			ConnectPropChecked(FinalOpacity, TEXT(""), EMaterialProperty::MP_Opacity);
			ConnectPropChecked(RefOut, TEXT(""), EMaterialProperty::MP_Refraction);

			TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(WaterMat);
			for (const FString& Err : Errors)
			{
				UE_LOG(LogRanV420Bake, Error, TEXT("[M1] Material compile error on M_RanWater_Lumen: %s"), *Err);
			}
			SaveAssetPackage(WaterMat, false);
		}

		// Bind M_RanWater_Lumen onto MI_waterfloor_0, MI_RanWorld_water*, and RanMarket water MI_* slots
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> MapAssets;
		AR.GetAssetsByPath(TEXT("/Game/Maps"), MapAssets, true);

		int32 BoundWaterCount = 0;
		for (const FAssetData& AD : MapAssets)
		{
			if (AD.AssetClassPath.GetAssetName() != TEXT("MaterialInstanceConstant")) continue;
			const FString Name = AD.AssetName.ToString();
			const FString Lower = Name.ToLower();
			if (Lower.Contains(TEXT("waterproofcover"))) continue;

			const bool bIsWaterMI = Lower.Contains(TEXT("mi_waterfloor"))
				|| Lower.Contains(TEXT("mi_ranworld_water"))
				|| Lower.Contains(TEXT("waterpool"))
				|| Lower.Contains(TEXT("waterfall"))
				|| (AD.PackagePath.ToString().Contains(TEXT("RanMarket")) && Lower.Contains(TEXT("water")));
			if (!bIsWaterMI) continue;

			UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(AD.GetAsset());
			if (!MI) continue;
			if (!bDryRun)
			{
				MI->Modify();
				MI->SetParentEditorOnly(WaterMat);
				MI->PostEditChange();
				SaveAssetPackage(MI, false);
			}
			++BoundWaterCount;
		}
		UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Upgraded M_RanWater_Lumen and bound to %d water MI_* instances."), BoundWaterCount);
	}

	// =========================================================================
	// M1-5: Foliage Flower Cluster (Blender Import or Fallback) & Street Decal Materials
	// =========================================================================
	static void BakeM1FoliageAndDecals(UMaterialParameterCollection* MPC, bool bDryRun)
	{
		// 1. Check Blender exports in Saved/BlenderExports/M1/
		const FString BlenderM1Dir = FPaths::ProjectSavedDir() / TEXT("BlenderExports/M1");

		// Import Blender-exported flower PBR textures if present
		UTexture2D* BlenderFlowerBC = ImportPngTexture2D(
			BlenderM1Dir / TEXT("T_RanFlowerCluster_BC.png"),
			TEXT("/Game/RanEffects/Foliage/T_RanFlowerCluster_BC"), TEXT("T_RanFlowerCluster_BC"),
			true, TC_Default, TA_Clamp, bDryRun);
		UTexture2D* BlenderFlowerN = ImportPngTexture2D(
			BlenderM1Dir / TEXT("T_RanFlowerCluster_N.png"),
			TEXT("/Game/RanEffects/Foliage/T_RanFlowerCluster_N"), TEXT("T_RanFlowerCluster_N"),
			false, TC_Normalmap, TA_Clamp, bDryRun);
		UTexture2D* BlenderFlowerORM = ImportPngTexture2D(
			BlenderM1Dir / TEXT("T_RanFlowerCluster_ORM.png"),
			TEXT("/Game/RanEffects/Foliage/T_RanFlowerCluster_ORM"), TEXT("T_RanFlowerCluster_ORM"),
			false, TC_Masks, TA_Clamp, bDryRun);

		// Import or procedurally generate flower cluster SM_RanFlowerCluster_A
		UStaticMesh* ExistingFlowerSM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RanEffects/Foliage/SM_RanFlowerCluster_A.SM_RanFlowerCluster_A"));
		const FString FlowerFbx = BlenderM1Dir / TEXT("SM_RanFlowerCluster_A.fbx");
		const FString FlowerGlb = BlenderM1Dir / TEXT("SM_RanFlowerCluster_A.glb");
		const FString FlowerObj = BlenderM1Dir / TEXT("SM_RanFlowerCluster_A.obj");
		const FString* FoundFlowerSrc = FPaths::FileExists(FlowerFbx) ? &FlowerFbx : (FPaths::FileExists(FlowerGlb) ? &FlowerGlb : (FPaths::FileExists(FlowerObj) ? &FlowerObj : nullptr));

		if (FoundFlowerSrc && !bDryRun)
		{
			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = *FoundFlowerSrc;
			Task->DestinationPath = TEXT("/Game/RanEffects/Foliage");
			Task->DestinationName = TEXT("SM_RanFlowerCluster_A");
			Task->bReplaceExisting = true;
			Task->bAutomated = true;
			Task->bSave = true;
			IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
			AssetTools.ImportAssetTasks({ Task });
			ExistingFlowerSM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RanEffects/Foliage/SM_RanFlowerCluster_A.SM_RanFlowerCluster_A"));
			UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Imported Blender flower mesh %s -> %s"), **FoundFlowerSrc, ExistingFlowerSM ? TEXT("OK") : TEXT("FAILED"));
		}

		// Ensure fallback procedural flower texture if Blender BC wasn't found
		UTexture2D* FlowerTex = BlenderFlowerBC;
		if (!FlowerTex)
		{
			constexpr int32 FSize = 512;
			TArray<FColor> FlowerPixels;
			FlowerPixels.Init(FColor(42, 72, 26, 0), FSize * FSize);
			for (int32 y = 0; y < FSize; ++y)
			{
				const float V = static_cast<float>(y) / (FSize - 1);
				for (int32 x = 0; x < FSize; ++x)
				{
					const float U = static_cast<float>(x) / (FSize - 1);
					float Alpha = 0.0f;
					FLinearColor Col(0.18f, 0.34f, 0.10f);

					const float StemXs[3] = { 0.28f, 0.50f, 0.72f };
					const float BlossomYs[3] = { 0.28f, 0.18f, 0.32f };
					const FLinearColor PetalCols[3] = {
						FLinearColor(0.98f, 0.76f, 0.84f),
						FLinearColor(1.00f, 0.92f, 0.48f),
						FLinearColor(0.98f, 0.82f, 0.88f)
					};
					for (int32 s = 0; s < 3; ++s)
					{
						const float StemDist = FMath::Abs(U - StemXs[s]);
						if (V >= BlossomYs[s] && StemDist < 0.018f)
						{
							Alpha = FMath::Max(Alpha, 1.0f - FMath::SmoothStep(0.008f, 0.018f, StemDist));
							Col = FLinearColor(0.18f, 0.38f, 0.11f);
						}
						const float DX = U - StemXs[s];
						const float DY = V - BlossomYs[s];
						const float R = FMath::Sqrt(DX * DX + DY * DY);
						const float Ang = FMath::Atan2(DY, DX);
						const float PetalWave = 0.085f + 0.032f * FMath::Cos(Ang * 5.0f);
						if (R < PetalWave)
						{
							Alpha = 1.0f;
							Col = (R < 0.030f) ? FLinearColor(1.0f, 0.84f, 0.22f) : PetalCols[s];
						}
					}
					FColor OutC = Col.ToFColor(true);
					OutC.A = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Alpha * 255.0f), 0, 255));
					FlowerPixels[y * FSize + x] = OutC;
				}
			}
			FlowerTex = CreateOrUpdateTexture2D(
				TEXT("/Game/RanEffects/Foliage/T_RanFlower_Alpha"), TEXT("T_RanFlower_Alpha"),
				FSize, FSize, FlowerPixels, true, TC_Default, TA_Clamp, bDryRun);
		}

		// Build M_RanFlower_Wind (TwoSidedFoliage + wind sway + optional Blender Normal/ORM)
		UMaterial* FlowerMat = nullptr;
		{
			bool bCreated = false;
			FlowerMat = CreateOrLoadPackageAsset<UMaterial>(TEXT("/Game/RanEffects/Foliage/M_RanFlower_Wind"), TEXT("M_RanFlower_Wind"), bCreated);
			if (FlowerMat && !bDryRun)
			{
				FlowerMat->Modify();
				UMaterialEditingLibrary::DeleteAllMaterialExpressions(FlowerMat);
				FlowerMat->BlendMode = BLEND_Masked;
				FlowerMat->SetShadingModel(MSM_TwoSidedFoliage);
				FlowerMat->TwoSided = true;
				FlowerMat->OpacityMaskClipValue = 0.35f;
				FlowerMat->bUsedWithInstancedStaticMeshes = true;
				FlowerMat->bUsedWithStaticLighting = true;

				auto* TexSample = Cast<UMaterialExpressionTextureSampleParameter2D>(
					UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -500, -100));
				TexSample->ParameterName = TEXT("FlowerTex");
				TexSample->Texture = FlowerTex;

				auto* SubsurfMul = UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionMultiply::StaticClass(), -200, 20);
				auto* SubScale = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionConstant::StaticClass(), -360, 60));
				SubScale->R = 0.45f;
				ConnectExprChecked(TexSample, TEXT("RGB"), SubsurfMul, TEXT("A"));
				ConnectExprChecked(SubScale, TEXT(""), SubsurfMul, TEXT("B"));

				auto* MpcWind = CreateMPCNode(FlowerMat, MPC, TEXT("GrassWindStrength"), -500, 320);
				auto* TimeN = UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionTime::StaticClass(), -650, 240);
				auto* SinN = UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionSine::StaticClass(), -500, 240);
				ConnectExprChecked(TimeN, TEXT(""), SinN, TEXT(""));
				auto* AmpC = Cast<UMaterialExpressionConstant3Vector>(
					UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionConstant3Vector::StaticClass(), -500, 420));
				AmpC->Constant = FLinearColor(4.5f, 3.0f, 0.0f);
				auto* VCol = UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionVertexColor::StaticClass(), -500, 520);
				auto* M1 = UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionMultiply::StaticClass(), -340, 280);
				ConnectExprChecked(SinN, TEXT(""), M1, TEXT("A"));
				ConnectExprChecked(AmpC, TEXT(""), M1, TEXT("B"));
				auto* M2 = UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionMultiply::StaticClass(), -220, 360);
				ConnectExprChecked(M1, TEXT(""), M2, TEXT("A"));
				ConnectExprChecked(MpcWind, TEXT(""), M2, TEXT("B"));
				auto* FinalWpo = UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionMultiply::StaticClass(), -100, 420);
				ConnectExprChecked(M2, TEXT(""), FinalWpo, TEXT("A"));
				ConnectExprChecked(VCol, TEXT("R"), FinalWpo, TEXT("B"));

				ConnectPropChecked(TexSample, TEXT("RGB"), EMaterialProperty::MP_BaseColor);
				ConnectPropChecked(TexSample, TEXT("A"), EMaterialProperty::MP_OpacityMask);
				ConnectPropChecked(SubsurfMul, TEXT(""), EMaterialProperty::MP_SubsurfaceColor);
				ConnectPropChecked(FinalWpo, TEXT(""), EMaterialProperty::MP_WorldPositionOffset);

				if (BlenderFlowerORM)
				{
					auto* OrmSample = Cast<UMaterialExpressionTextureSampleParameter2D>(
						UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -500, 120));
					OrmSample->ParameterName = TEXT("FlowerORM");
					OrmSample->Texture = BlenderFlowerORM;
					OrmSample->SamplerType = SAMPLERTYPE_Masks;
					ConnectPropChecked(OrmSample, TEXT("G"), EMaterialProperty::MP_Roughness);
					ConnectPropChecked(OrmSample, TEXT("R"), EMaterialProperty::MP_AmbientOcclusion);
				}
				else
				{
					auto* RoughC = Cast<UMaterialExpressionConstant>(
						UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionConstant::StaticClass(), -200, 120));
					RoughC->R = 0.65f;
					ConnectPropChecked(RoughC, TEXT(""), EMaterialProperty::MP_Roughness);
				}

				if (BlenderFlowerN)
				{
					auto* NSample = Cast<UMaterialExpressionTextureSampleParameter2D>(
						UMaterialEditingLibrary::CreateMaterialExpression(FlowerMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -500, 220));
					NSample->ParameterName = TEXT("FlowerNormal");
					NSample->Texture = BlenderFlowerN;
					NSample->SamplerType = SAMPLERTYPE_Normal;
					ConnectPropChecked(NSample, TEXT("RGB"), EMaterialProperty::MP_Normal);
				}

				UMaterialEditingLibrary::RecompileMaterial(FlowerMat);
				SaveAssetPackage(FlowerMat, false);
			}
		}

		// Assign M_RanFlower_Wind onto imported SM_RanFlowerCluster_A so HISM uses TwoSidedFoliage + wind WPO
		if (ExistingFlowerSM && FlowerMat && !bDryRun)
		{
			ExistingFlowerSM->Modify();
			for (int32 SlotIdx = 0; SlotIdx < ExistingFlowerSM->GetStaticMaterials().Num(); ++SlotIdx)
			{
				ExistingFlowerSM->SetMaterial(SlotIdx, FlowerMat);
			}
			ExistingFlowerSM->PostEditChange();
			SaveAssetPackage(ExistingFlowerSM, false);
		}

		// If no Blender FBX/GLB was found yet, generate a clean crossed-card SM_RanFlowerCluster_A fallback
		if (!ExistingFlowerSM && !bDryRun)
		{
			bool bMeshCreated = false;
			UStaticMesh* Mesh = CreateOrLoadPackageAsset<UStaticMesh>(
				TEXT("/Game/RanEffects/Foliage/SM_RanFlowerCluster_A"), TEXT("SM_RanFlowerCluster_A"), bMeshCreated);
			if (Mesh)
			{
				Mesh->Modify();
				if (Mesh->GetNumSourceModels() == 0) Mesh->AddSourceModel();

				FMeshDescription MD;
				FStaticMeshAttributes Attrs(MD);
				Attrs.Register();
				TVertexAttributesRef<FVector3f> Positions = Attrs.GetVertexPositions();
				TVertexInstanceAttributesRef<FVector3f> Normals = Attrs.GetVertexInstanceNormals();
				TVertexInstanceAttributesRef<FVector2f> UVs = Attrs.GetVertexInstanceUVs();
				TVertexInstanceAttributesRef<FVector4f> Colors = Attrs.GetVertexInstanceColors();
				TPolygonGroupAttributesRef<FName> SlotNames = Attrs.GetPolygonGroupMaterialSlotNames();
				UVs.SetNumChannels(1);

				const FPolygonGroupID PG = MD.CreatePolygonGroup();
				SlotNames[PG] = TEXT("FlowerSlot");

				constexpr int32 NumCards = 3;
				const float HalfW = 24.0f;
				const float Height = 34.0f;
				for (int32 c = 0; c < NumCards; ++c)
				{
					const float Ang = (static_cast<float>(c) / NumCards) * PI;
					const FVector3f Dir(FMath::Cos(Ang), FMath::Sin(Ang), 0.0f);
					auto AddV = [&](const FVector3f& P) { FVertexID V = MD.CreateVertex(); Positions[V] = P; return V; };
					FVertexID V0 = AddV(-Dir * HalfW + FVector3f(0, 0, -2.0f));
					FVertexID V1 = AddV( Dir * HalfW + FVector3f(0, 0, -2.0f));
					FVertexID V2 = AddV( Dir * HalfW + FVector3f(0, 0, Height));
					FVertexID V3 = AddV(-Dir * HalfW + FVector3f(0, 0, Height));
					auto MakeVI = [&](FVertexID V, float u, float v, float tip)
					{
						FVertexInstanceID VI = MD.CreateVertexInstance(V);
						Normals[VI] = FVector3f(0, 0, 1);
						UVs.Set(VI, 0, FVector2f(u, v));
						Colors[VI] = FVector4f(tip, tip, tip, 1.0f);
						return VI;
					};
					FVertexInstanceID I0 = MakeVI(V0, 0, 1, 0), I1 = MakeVI(V1, 1, 1, 0), I2 = MakeVI(V2, 1, 0, 1), I3 = MakeVI(V3, 0, 0, 1);
					MD.CreateTriangle(PG, { I0, I1, I2 });
					MD.CreateTriangle(PG, { I0, I2, I3 });
				}

				Mesh->GetStaticMaterials().Reset();
				Mesh->GetStaticMaterials().Add(FStaticMaterial(FlowerMat, TEXT("FlowerSlot")));
				FMeshBuildSettings& BS = Mesh->GetSourceModel(0).BuildSettings;
				BS.bRecomputeNormals = false;
				BS.bRecomputeTangents = true;
				BS.bUseMikkTSpace = true;
				if (FMeshDescription* DstMD = Mesh->CreateMeshDescription(0))
				{
					*DstMD = MoveTemp(MD);
					Mesh->CommitMeshDescription(0);
				}
				Mesh->Build(false);
				SaveAssetPackage(Mesh, false);
			}
		}

		// 2. Street Decal Textures & Materials (Crack, Puddle, Leaves, Drain)
		struct FDecalSpec
		{
			const TCHAR* Name;
			const TCHAR* TexName;
			const TCHAR* BlenderStem;
			float Roughness;
			int32 Mode; // 0=Crack, 1=Puddle, 2=Leaves, 3=Drain
		};
		static const FDecalSpec DecalSpecs[4] =
		{
			{ TEXT("M_RanStreetDecal_Crack"),  TEXT("T_RanStreetDecal_Crack"),  TEXT("T_RanDecal_Cracks"),     0.88f, 0 },
			{ TEXT("M_RanStreetDecal_Puddle"), TEXT("T_RanStreetDecal_Puddle"), TEXT("T_RanDecal_Puddle"),     0.08f, 1 },
			{ TEXT("M_RanStreetDecal_Leaves"), TEXT("T_RanStreetDecal_Leaves"), TEXT("T_RanDecal_Leaves"),     0.78f, 2 },
			{ TEXT("M_RanStreetDecal_Drain"),  TEXT("T_RanStreetDecal_Drain"),  TEXT("T_RanDecal_DrainGrate"), 0.42f, 3 }
		};

		for (const FDecalSpec& DS : DecalSpecs)
		{
			const FString TexPkg = FString::Printf(TEXT("/Game/RanEffects/Decals/%s"), DS.BlenderStem);
			const FString BlenderTexPath = BlenderM1Dir / FString::Printf(TEXT("%s.png"), DS.BlenderStem);
			const FString BlenderNormPath = BlenderM1Dir / FString::Printf(TEXT("%s_N.png"), DS.BlenderStem);
			const FString BlenderOrmPath = BlenderM1Dir / FString::Printf(TEXT("%s_ORM.png"), DS.BlenderStem);

			UTexture2D* DecalTex = ImportPngTexture2D(BlenderTexPath, TexPkg, DS.BlenderStem, true, TC_Default, TA_Clamp, bDryRun);
			UTexture2D* DecalNorm = ImportPngTexture2D(BlenderNormPath, TexPkg + TEXT("_N"), FString(DS.BlenderStem) + TEXT("_N"), false, TC_Normalmap, TA_Clamp, bDryRun);
			UTexture2D* DecalOrm = ImportPngTexture2D(BlenderOrmPath, TexPkg + TEXT("_ORM"), FString(DS.BlenderStem) + TEXT("_ORM"), false, TC_Masks, TA_Clamp, bDryRun);

			if (!DecalTex)
			{
				const FString FallbackTexPkg = FString::Printf(TEXT("/Game/RanEffects/%s"), DS.TexName);
				constexpr int32 DSize = 256;
				TArray<FColor> DPixels;
				DPixels.SetNumUninitialized(DSize * DSize);
				for (int32 y = 0; y < DSize; ++y)
				{
					const float V = static_cast<float>(y) / (DSize - 1);
					const float DY = V * 2.0f - 1.0f;
					for (int32 x = 0; x < DSize; ++x)
					{
						const float U = static_cast<float>(x) / (DSize - 1);
						const float DX = U * 2.0f - 1.0f;
						const float R = FMath::Sqrt(DX * DX + DY * DY);
						const float EdgeMask = 1.0f - FMath::SmoothStep(0.68f, 0.96f, R);
						float Alpha = 0.0f;
						FLinearColor Col(0.15f, 0.15f, 0.15f);

						if (DS.Mode == 0) // Crack
						{
							const float N = TileableFBM(U, V, 6, 4, 111);
							const float Branch = 1.0f - FMath::Clamp(FMath::Abs(DX + (N - 0.5f) * 0.6f) * 14.0f, 0.0f, 1.0f);
							const float Cross = 1.0f - FMath::Clamp(FMath::Abs(DY + (N - 0.5f) * 0.5f) * 18.0f, 0.0f, 1.0f);
							Alpha = FMath::Max(Branch, Cross * 0.7f) * EdgeMask * 0.85f;
							Col = FLinearColor(0.05f, 0.05f, 0.06f);
						}
						else if (DS.Mode == 1) // Puddle
						{
							const float N = TileableFBM(U, V, 4, 4, 222);
							const float Mask = FMath::SmoothStep(0.32f, 0.65f, (1.0f - R) + (N - 0.5f) * 0.45f);
							Alpha = Mask * EdgeMask * 0.70f;
							Col = FLinearColor(0.12f, 0.16f, 0.20f);
						}
						else if (DS.Mode == 2) // Fallen Leaves
						{
							const float N = TileableNoise(U, V, 18, 333);
							Alpha = (N > 0.68f ? (N - 0.68f) * 3.1f : 0.0f) * EdgeMask;
							Col = (TileableNoise(U, V, 9, 444) > 0.5f) ? FLinearColor(0.55f, 0.34f, 0.14f) : FLinearColor(0.66f, 0.46f, 0.18f);
						}
						else // Drain Grate
						{
							const bool bBorder = (FMath::Abs(DX) < 0.72f && FMath::Abs(DY) < 0.72f) && (FMath::Abs(DX) > 0.62f || FMath::Abs(DY) > 0.62f);
							const bool bBar = (FMath::Abs(DX) < 0.62f && FMath::Abs(DY) < 0.62f) && (FMath::Fmod(U * 10.0f, 1.0f) < 0.32f);
							const bool bInnerVoid = (FMath::Abs(DX) < 0.62f && FMath::Abs(DY) < 0.62f);
							Alpha = (bBorder || bInnerVoid) ? 0.92f : 0.0f;
							Col = (bBorder || bBar) ? FLinearColor(0.18f, 0.20f, 0.22f) : FLinearColor(0.02f, 0.02f, 0.03f);
						}

						FColor OutC = Col.ToFColor(true);
						OutC.A = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Alpha * 255.0f), 0, 255));
						DPixels[y * DSize + x] = OutC;
					}
				}
				DecalTex = CreateOrUpdateTexture2D(FallbackTexPkg, DS.TexName, DSize, DSize, DPixels, true, TC_Default, TA_Clamp, bDryRun);
			}

			bool bMatCreated = false;
			const FString MatPkg = FString::Printf(TEXT("/Game/RanEffects/%s"), DS.Name);
			UMaterial* DecalMat = CreateOrLoadPackageAsset<UMaterial>(MatPkg, DS.Name, bMatCreated);
			if (DecalMat && !bDryRun)
			{
				DecalMat->Modify();
				UMaterialEditingLibrary::DeleteAllMaterialExpressions(DecalMat);
				DecalMat->MaterialDomain = MD_DeferredDecal;
				DecalMat->BlendMode = BLEND_Translucent;
				DecalMat->DecalBlendMode = DBM_Translucent;

				auto* TexSample = Cast<UMaterialExpressionTextureSampleParameter2D>(
					UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -400, 0));
				TexSample->ParameterName = TEXT("DecalTex");
				TexSample->Texture = DecalTex;

				ConnectPropChecked(TexSample, TEXT("RGB"), EMaterialProperty::MP_BaseColor);
				ConnectPropChecked(TexSample, TEXT("A"), EMaterialProperty::MP_Opacity);

				if (DecalOrm)
				{
					auto* OrmSample = Cast<UMaterialExpressionTextureSampleParameter2D>(
						UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -400, 180));
					OrmSample->ParameterName = TEXT("DecalORM");
					OrmSample->Texture = DecalOrm;
					OrmSample->SamplerType = SAMPLERTYPE_Masks;
					ConnectPropChecked(OrmSample, TEXT("G"), EMaterialProperty::MP_Roughness);
					ConnectPropChecked(OrmSample, TEXT("B"), EMaterialProperty::MP_Metallic);
				}
				else
				{
					auto* RoughC = Cast<UMaterialExpressionConstant>(
						UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionConstant::StaticClass(), -220, 180));
					RoughC->R = DS.Roughness;
					ConnectPropChecked(RoughC, TEXT(""), EMaterialProperty::MP_Roughness);
				}

				if (DecalNorm)
				{
					auto* NSample = Cast<UMaterialExpressionTextureSampleParameter2D>(
						UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -400, 320));
					NSample->ParameterName = TEXT("DecalNormal");
					NSample->Texture = DecalNorm;
					NSample->SamplerType = SAMPLERTYPE_Normal;
					ConnectPropChecked(NSample, TEXT("RGB"), EMaterialProperty::MP_Normal);
				}

				UMaterialEditingLibrary::RecompileMaterial(DecalMat);
				SaveAssetPackage(DecalMat, false);
			}
		}

		UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Baked SM_RanFlowerCluster_A + M_RanStreetDecal_{Crack,Puddle,Leaves,Drain}."));
	}

	// =========================================================================
	// M1-6: Ambient Environment Niagara Systems (NS_Ran_Rain, NS_Ran_Petals, NS_Ran_DustMotes, NS_Ran_Fireflies)
	// =========================================================================
	static UMaterial* BakeM1RainStreakMaterial(bool bDryRun)
	{
		bool bCreated = false;
		UMaterial* RainMat = CreateOrLoadPackageAsset<UMaterial>(
			TEXT("/Game/RanEffects/M_RanRainStreak"), TEXT("M_RanRainStreak"), bCreated);
		if (!RainMat || bDryRun) return RainMat;

		RainMat->Modify();
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(RainMat);
		RainMat->MaterialDomain = MD_Surface;
		RainMat->BlendMode = BLEND_Translucent;
		RainMat->SetShadingModel(MSM_Unlit);
		RainMat->TwoSided = true;

		auto* UV = Cast<UMaterialExpressionTextureCoordinate>(
			UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionTextureCoordinate::StaticClass(), -1200, 0));

		auto* MaskU = Cast<UMaterialExpressionComponentMask>(
			UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionComponentMask::StaticClass(), -1020, -80));
		MaskU->R = 1; MaskU->G = 0; MaskU->B = 0; MaskU->A = 0;
		ConnectExprChecked(UV, TEXT(""), MaskU, TEXT(""));

		auto* MaskV = Cast<UMaterialExpressionComponentMask>(
			UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionComponentMask::StaticClass(), -1020, 120));
		MaskV->R = 0; MaskV->G = 1; MaskV->B = 0; MaskV->A = 0;
		ConnectExprChecked(UV, TEXT(""), MaskV, TEXT(""));

		auto* HalfC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionConstant::StaticClass(), -1020, 20));
		HalfC->R = 0.5f;

		// Horizontal narrow core beam: Saturate(1 - Abs(U - 0.5) * 4.5)^2.0
		auto* SubU = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionSubtract::StaticClass(), -860, -80);
		ConnectExprChecked(MaskU, TEXT(""), SubU, TEXT("A"));
		ConnectExprChecked(HalfC, TEXT(""), SubU, TEXT("B"));
		auto* AbsU = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionAbs::StaticClass(), -720, -80);
		ConnectExprChecked(SubU, TEXT(""), AbsU, TEXT(""));
		auto* WidthScaleC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionConstant::StaticClass(), -720, 0));
		WidthScaleC->R = 8.0f;
		auto* ScaledU = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionMultiply::StaticClass(), -580, -80);
		ConnectExprChecked(AbsU, TEXT(""), ScaledU, TEXT("A"));
		ConnectExprChecked(WidthScaleC, TEXT(""), ScaledU, TEXT("B"));
		auto* InvU = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionOneMinus::StaticClass(), -440, -80);
		ConnectExprChecked(ScaledU, TEXT(""), InvU, TEXT(""));
		auto* SatU = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionSaturate::StaticClass(), -300, -80);
		ConnectExprChecked(InvU, TEXT(""), SatU, TEXT(""));
		auto* Pow2C = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionConstant::StaticClass(), -300, 0));
		Pow2C->R = 2.6f;
		auto* SharpU = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionPower::StaticClass(), -160, -80);
		ConnectExprChecked(SatU, TEXT(""), SharpU, TEXT("Base"));
		ConnectExprChecked(Pow2C, TEXT(""), SharpU, TEXT("Exp"));

		// Vertical taper: Saturate(1 - Abs(V - 0.5) * 2.0)
		auto* SubV = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionSubtract::StaticClass(), -860, 140);
		ConnectExprChecked(MaskV, TEXT(""), SubV, TEXT("A"));
		ConnectExprChecked(HalfC, TEXT(""), SubV, TEXT("B"));
		auto* AbsV = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionAbs::StaticClass(), -720, 140);
		ConnectExprChecked(SubV, TEXT(""), AbsV, TEXT(""));
		auto* TwoC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionConstant::StaticClass(), -720, 220));
		TwoC->R = 2.0f;
		auto* ScaledV = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionMultiply::StaticClass(), -580, 140);
		ConnectExprChecked(AbsV, TEXT(""), ScaledV, TEXT("A"));
		ConnectExprChecked(TwoC, TEXT(""), ScaledV, TEXT("B"));
		auto* InvV = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionOneMinus::StaticClass(), -440, 140);
		ConnectExprChecked(ScaledV, TEXT(""), InvV, TEXT(""));
		auto* SatV = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionSaturate::StaticClass(), -300, 140);
		ConnectExprChecked(InvV, TEXT(""), SatV, TEXT(""));

		auto* Mask = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionMultiply::StaticClass(), -20, 40);
		ConnectExprChecked(SharpU, TEXT(""), Mask, TEXT("A"));
		ConnectExprChecked(SatV, TEXT(""), Mask, TEXT("B"));

		auto* PCol = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionParticleColor::StaticClass(), -20, -180);
		auto* GainC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionConstant::StaticClass(), -20, -60));
		GainC->R = 2.4f;
		auto* BrightCol = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionMultiply::StaticClass(), 140, -140);
		ConnectExprChecked(PCol, TEXT("RGB"), BrightCol, TEXT("A"));
		ConnectExprChecked(GainC, TEXT(""), BrightCol, TEXT("B"));
		auto* EmissiveOut = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionMultiply::StaticClass(), 300, -80);
		ConnectExprChecked(BrightCol, TEXT(""), EmissiveOut, TEXT("A"));
		ConnectExprChecked(Mask, TEXT(""), EmissiveOut, TEXT("B"));

		auto* OpacityMul = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionMultiply::StaticClass(), 180, 140);
		ConnectExprChecked(PCol, TEXT("A"), OpacityMul, TEXT("A"));
		auto* OpScaleC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionConstant::StaticClass(), 40, 220));
		OpScaleC->R = 0.50f;
		ConnectExprChecked(OpScaleC, TEXT(""), OpacityMul, TEXT("B"));
		auto* OpacityOut = UMaterialEditingLibrary::CreateMaterialExpression(RainMat, UMaterialExpressionMultiply::StaticClass(), 320, 120);
		ConnectExprChecked(OpacityMul, TEXT(""), OpacityOut, TEXT("A"));
		ConnectExprChecked(Mask, TEXT(""), OpacityOut, TEXT("B"));

		ConnectPropChecked(EmissiveOut, TEXT(""), EMaterialProperty::MP_EmissiveColor);
		ConnectPropChecked(OpacityOut, TEXT(""), EMaterialProperty::MP_Opacity);

		TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(RainMat);
		for (const FString& Err : Errors)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("[M1] Material compile error on M_RanRainStreak: %s"), *Err);
		}
		SaveAssetPackage(RainMat, false);
		return RainMat;
	}

	static void BuildEnvNiagaraSystem(
		const FString& SysName,
		const FLinearColor& Color,
		float SpawnRate,
		const FVector2f& SpriteSizeMinMax,
		float LifetimeMin,
		float LifetimeMax,
		const FVector3f& GravityVal,
		const FVector3f& BoxSize,
		float CurlStrength,
		bool bVelocityAligned,
		bool bDryRun)
	{
		if (bDryRun) return;

		FModuleManager::LoadModuleChecked<FNiagaraEditorModule>(TEXT("NiagaraEditor"));
		const bool bIsRain = SysName.Equals(TEXT("NS_Ran_Rain"), ESearchCase::IgnoreCase);
		UMaterialInterface* BaseSpriteMat = bIsRain
			? Cast<UMaterialInterface>(BakeM1RainStreakMaterial(bDryRun))
			: LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanNiagara_Sprite.M_RanNiagara_Sprite"));
		UTexture2D* ShiningTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining"));

		UMaterialInterface* UseMat = BaseSpriteMat;
		if (BaseSpriteMat && !bIsRain)
		{
			bool bMiCreated = false;
			const FString MiName = FString::Printf(TEXT("MI_%s"), *SysName);
			if (UMaterialInstanceConstant* MI = CreateOrLoadPackageAsset<UMaterialInstanceConstant>(
				TEXT("/Game/RanEffects") / MiName, MiName, bMiCreated))
			{
				MI->Modify();
				MI->SetParentEditorOnly(BaseSpriteMat);
				if (ShiningTex)
				{
					MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EffectTex")), ShiningTex);
				}
				MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintColor")), Color);
				MI->PostEditChange();
				SaveAssetPackage(MI, false);
				UseMat = MI;
			}
		}

		const FString SysPkgPath = TEXT("/Game/RanEffects/Niagara") / SysName;
		UNiagaraSystem* NiagaraSys = LoadObject<UNiagaraSystem>(nullptr, *(SysPkgPath + TEXT(".") + SysName));
		if (!NiagaraSys)
		{
			UPackage* SysPkg = CreatePackage(*SysPkgPath);
			SysPkg->FullyLoad();
			UNiagaraSystemFactoryNew* Factory = NewObject<UNiagaraSystemFactoryNew>();
			UFactory* BaseFactory = Factory;
			NiagaraSys = Cast<UNiagaraSystem>(BaseFactory->FactoryCreateNew(
				UNiagaraSystem::StaticClass(), SysPkg, *SysName, RF_Public | RF_Standalone, nullptr, GWarn));
			if (NiagaraSys)
			{
				UNiagaraSystemFactoryNew::InitializeSystem(NiagaraSys, true);
				FAssetRegistryModule::AssetCreated(NiagaraSys);
			}
		}
		if (!NiagaraSys) return;

		NiagaraSys->Modify();
		NiagaraSys->SetWarmupTime(bIsRain ? 1.5f : 1.0f);

		if (NiagaraSys->GetEmitterHandles().Num() > 0)
		{
			TSet<FGuid> ExistingIds;
			for (const FNiagaraEmitterHandle& H : NiagaraSys->GetEmitterHandles()) ExistingIds.Add(H.GetId());
			NiagaraSys->RemoveEmitterHandlesById(ExistingIds);
		}

		TSet<FNiagaraVariableBase> KnownUserParams;
		auto EnsureUserParam = [&](const TCHAR* ParamName, const FNiagaraTypeDefinition& TypeDef, auto DefaultValue)
		{
			FNiagaraVariable Var(TypeDef, ParamName);
			NiagaraSys->GetExposedParameters().AddParameter(Var, true, false);
			NiagaraSys->GetExposedParameters().SetParameterValue(DefaultValue, Var, true);
			KnownUserParams.Add(FNiagaraVariableBase(TypeDef, ParamName));
		};
		EnsureUserParam(TEXT("User.SpawnRateScale"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);
		EnsureUserParam(TEXT("User.VfxScale"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);
		EnsureUserParam(TEXT("User.RainIntensity"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);

		UNiagaraEmitter* TemplateEmitter = LoadObject<UNiagaraEmitter>(
			nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain"));
		if (!TemplateEmitter)
		{
			if (UNiagaraSystem* SparksSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/RanEffects/Niagara/NS_Ran_MagicCircleSparks.NS_Ran_MagicCircleSparks")))
			{
				for (const FNiagaraEmitterHandle& BH : SparksSys->GetEmitterHandles())
				{
					if (BH.GetInstance().Emitter)
					{
						TemplateEmitter = BH.GetInstance().Emitter;
						break;
					}
				}
			}
		}
		if (!TemplateEmitter) return;

		const FGuid HandleId = FNiagaraEditorUtilities::AddEmitterToSystem(
			*NiagaraSys, *TemplateEmitter, TemplateEmitter->GetExposedVersion().VersionGuid, true);
		for (FNiagaraEmitterHandle& Handle : NiagaraSys->GetEmitterHandles())
		{
			if (Handle.GetId() != HandleId) continue;
			Handle.SetName(*SysName, *NiagaraSys);
			FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData();
			if (!EmitterData) continue;
			EmitterData->SimTarget = ENiagaraSimTarget::CPUSim;

			for (UNiagaraRendererProperties* RP : EmitterData->GetRenderers())
			{
				if (UNiagaraSpriteRendererProperties* SpriteRP = Cast<UNiagaraSpriteRendererProperties>(RP))
				{
					if (UseMat) SpriteRP->Material = UseMat;
					SpriteRP->Alignment = bVelocityAligned ? ENiagaraSpriteAlignment::VelocityAligned : ENiagaraSpriteAlignment::Unaligned;
					SpriteRP->FacingMode = bVelocityAligned ? ENiagaraSpriteFacingMode::FaceCamera : ENiagaraSpriteFacingMode::FaceCamera;
				}
			}

			// Disable ShapeLocation, add BoxLocation + CurlNoiseForce
			auto DisableMod = [&](UNiagaraScript* Script, const TCHAR* Substr)
			{
				if (!Script) return;
				UNiagaraScriptSource* Src = Cast<UNiagaraScriptSource>(Script->GetLatestSource());
				if (!Src || !Src->NodeGraph) return;
				TArray<UNiagaraNodeFunctionCall*> ModNodes;
				Src->NodeGraph->GetNodesOfClass<UNiagaraNodeFunctionCall>(ModNodes);
				for (UNiagaraNodeFunctionCall* N : ModNodes)
				{
					if (N->GetFunctionName().Contains(Substr, ESearchCase::IgnoreCase))
					{
						FNiagaraStackGraphUtilities::SetModuleIsEnabled(*N, false);
					}
				}
			};
			DisableMod(EmitterData->SpawnScriptProps.Script, TEXT("ShapeLocation"));
			if (bIsRain)
			{
				DisableMod(EmitterData->SpawnScriptProps.Script, TEXT("AddVelocityInCone"));
				DisableMod(EmitterData->SpawnScriptProps.Script, TEXT("AddVelocity"));
			}

			if (UNiagaraScript* SpawnScript = EmitterData->SpawnScriptProps.Script)
			{
				if (UNiagaraNodeOutput* SpawnOut = FNiagaraEditorUtilities::GetScriptOutputNode(*SpawnScript))
				{
					if (UNiagaraScript* BoxScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Spawn/Location/BoxLocation.BoxLocation")))
					{
						FNiagaraStackGraphUtilities::AddScriptModuleToStack(BoxScript, *SpawnOut, 1, TEXT("BoxLocation"));
					}
					if (bIsRain)
					{
						if (UNiagaraScript* VelScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Spawn/Velocity/AddVelocity.AddVelocity")))
						{
							FNiagaraStackGraphUtilities::AddScriptModuleToStack(VelScript, *SpawnOut, 2, TEXT("RainVelocity"));
						}
					}
				}
			}
			if (bIsRain)
			{
				if (UNiagaraScript* UpdateScript = EmitterData->UpdateScriptProps.Script)
				{
					if (UNiagaraNodeOutput* UpdateOut = FNiagaraEditorUtilities::GetScriptOutputNode(*UpdateScript))
					{
						if (UNiagaraScript* ScaleSpeedScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Update/Size/ScaleSpriteSizeBySpeed.ScaleSpriteSizeBySpeed")))
						{
							FNiagaraStackGraphUtilities::AddScriptModuleToStack(ScaleSpeedScript, *UpdateOut, 0, TEXT("RainStreakScale"));
						}
					}
				}
			}
			if (CurlStrength > 0.1f)
			{
				if (UNiagaraScript* UpdateScript = EmitterData->UpdateScriptProps.Script)
				{
					if (UNiagaraNodeOutput* UpdateOut = FNiagaraEditorUtilities::GetScriptOutputNode(*UpdateScript))
					{
						if (UNiagaraScript* CurlScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Update/Forces/V2/CurlNoiseForce.CurlNoiseForce")))
						{
							FNiagaraStackGraphUtilities::AddScriptModuleToStack(CurlScript, *UpdateOut, 0, TEXT("EnvCurlNoise"));
						}
					}
				}
			}

			auto FindMod = [](UNiagaraScript* Script, const TCHAR* Substr) -> UNiagaraNodeFunctionCall*
			{
				if (!Script) return nullptr;
				UNiagaraScriptSource* Src = Cast<UNiagaraScriptSource>(Script->GetLatestSource());
				if (!Src || !Src->NodeGraph) return nullptr;
				TArray<UNiagaraNodeFunctionCall*> ModNodes;
				Src->NodeGraph->GetNodesOfClass<UNiagaraNodeFunctionCall>(ModNodes);
				for (UNiagaraNodeFunctionCall* N : ModNodes)
				{
					if (N->GetFunctionName().Contains(Substr, ESearchCase::IgnoreCase)) return N;
				}
				return nullptr;
			};

			auto GetInputBySubstr = [&](UNiagaraNodeFunctionCall* Node, ENiagaraScriptUsage Usage, const TCHAR* Substr, const FNiagaraTypeDefinition& TypeDef, FNiagaraVariable& OutVar) -> bool
			{
				if (!Node) return false;
				TArray<FNiagaraVariable> Inputs;
				FCompileConstantResolver ConstResolver(
					FVersionedNiagaraEmitter(Handle.GetInstance().Emitter, EmitterData->Version.VersionGuid), Usage);
				FNiagaraStackGraphUtilities::GetStackFunctionInputs(
					*Node, Inputs, ConstResolver,
					FNiagaraStackGraphUtilities::ENiagaraGetStackFunctionInputPinsOptions::ModuleInputsOnly, true);
				for (const FNiagaraVariable& V : Inputs)
				{
					if (V.GetType() == TypeDef && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						OutVar = V;
						return true;
					}
				}
				return false;
			};

			UNiagaraScript* MulFloatScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/DynamicInputs/Multiply/Multiply_Float.Multiply_Float"));
			if (UNiagaraNodeFunctionCall* SpawnRateNode = FindMod(EmitterData->EmitterUpdateScriptProps.Script, TEXT("SpawnRate")))
			{
				FNiagaraVariable SRVar;
				if (MulFloatScript && GetInputBySubstr(SpawnRateNode, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("SpawnRate"), FNiagaraTypeDefinition::GetFloatDef(), SRVar))
				{
					FNiagaraParameterHandle AliasedH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(SRVar.GetName()), SpawnRateNode);
					UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*SpawnRateNode, AliasedH, SRVar.GetType(), FGuid(), FGuid());
					UNiagaraNodeFunctionCall* DynMulNode = nullptr;
					FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(OverridePin, MulFloatScript, DynMulNode);
					if (DynMulNode)
					{
						FNiagaraVariable AVar;
						if (GetInputBySubstr(DynMulNode, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("A"), FNiagaraTypeDefinition::GetFloatDef(), AVar))
						{
							FNiagaraParameterHandle AH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(AVar.GetName()), DynMulNode);
							UEdGraphPin& APin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*DynMulNode, AH, AVar.GetType(), FGuid(), FGuid());
							FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(APin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.SpawnRateScale")), KnownUserParams);
						}
					}
				}
			}

			NiagaraSys->RequestCompile(false);
			NiagaraSys->WaitForCompilationComplete(false, false);

			auto SetRapidFloat = [&](UNiagaraScript* Script, const TCHAR* Substr, float Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetFloatDef() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<float>(Val, V);
					}
				}
			};
			auto SetRapidVec = [&](UNiagaraScript* Script, const TCHAR* Substr, const FVector3f& Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetVec3Def() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<FVector3f>(Val, V);
					}
				}
			};
			auto SetRapidVec2 = [&](UNiagaraScript* Script, const TCHAR* Substr, const FVector2f& Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetVec2Def() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<FVector2f>(Val, V);
					}
				}
			};
			auto SetRapidColor = [&](UNiagaraScript* Script, const TCHAR* Substr, const FLinearColor& Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetColorDef() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<FLinearColor>(Val, V);
					}
				}
			};

			SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT(".SpawnRate"), SpawnRate);
			SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Multiply_Float"), SpawnRate);

			SetRapidVec(EmitterData->SpawnScriptProps.Script, TEXT("Box Size"), BoxSize);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Uniform Sprite Size Min"), SpriteSizeMinMax.X);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Uniform Sprite Size Max"), SpriteSizeMinMax.Y);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime Min"), LifetimeMin);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime Max"), LifetimeMax);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("RandomRangeFloat.Minimum"), 10.0f);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("RandomRangeFloat.Maximum"), 40.0f);
			SetRapidColor(EmitterData->SpawnScriptProps.Script, TEXT("InitializeParticle.Color"), Color);

			SetRapidVec(EmitterData->UpdateScriptProps.Script, TEXT("Gravity"), GravityVal);
			SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Drag.Drag"), bVelocityAligned ? 0.02f : 0.45f);
			if (bIsRain)
			{
				SetRapidVec(EmitterData->SpawnScriptProps.Script, TEXT("AddVelocity001.Velocity"), FVector3f(110.0f, 55.0f, -1550.0f));
				SetRapidVec2(EmitterData->UpdateScriptProps.Script, TEXT("ScaleSpriteSizeBySpeed.Min Scale Factor"), FVector2f(0.10f, 1.35f));
				SetRapidVec2(EmitterData->UpdateScriptProps.Script, TEXT("ScaleSpriteSizeBySpeed.Max Scale Factor"), FVector2f(0.14f, 2.15f));
				SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("ScaleSpriteSizeBySpeed.Velocity Threshold"), 1600.0f);
			}
			if (CurlStrength > 0.1f)
			{
				SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Noise Strength"), CurlStrength);
			}
		}

		NiagaraSys->RequestCompile(false);
		NiagaraSys->WaitForCompilationComplete(false, false);
		SaveAssetPackage(NiagaraSys, false);
		UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Baked /Game/RanEffects/Niagara/%s."), *SysName);
	}

	static void BakeM1NiagaraSystems(bool bDryRun)
	{
		// 1. NS_Ran_Rain: crisp slender diagonal/vertical streaks around player/camera (1600x1600x700 box, 520/s)
		BuildEnvNiagaraSystem(TEXT("NS_Ran_Rain"), FLinearColor(0.82f, 0.92f, 1.0f, 0.72f), 520.0f, FVector2f(16.0f, 24.0f), 0.60f, 0.90f, FVector3f(30.0f, 15.0f, -650.0f), FVector3f(1600.0f, 1600.0f, 700.0f), 0.0f, true, bDryRun);
		// 2. NS_Ran_Petals: drifting cherry blossom/leaf motes
		BuildEnvNiagaraSystem(TEXT("NS_Ran_Petals"), FLinearColor(1.0f, 0.80f, 0.88f, 0.85f), 14.0f, FVector2f(7.0f, 12.0f), 4.0f, 6.5f, FVector3f(28.0f, 16.0f, -45.0f), FVector3f(1800.0f, 1800.0f, 420.0f), 55.0f, false, bDryRun);
		// 3. NS_Ran_DustMotes: soft warm floating sunlight dust
		BuildEnvNiagaraSystem(TEXT("NS_Ran_DustMotes"), FLinearColor(1.8f, 1.6f, 1.1f, 0.45f), 16.0f, FVector2f(4.0f, 8.0f), 3.5f, 6.0f, FVector3f(0.0f, 0.0f, 8.0f), FVector3f(1400.0f, 1400.0f, 360.0f), 35.0f, false, bDryRun);
		// 4. NS_Ran_Fireflies: warm golden fireflies around night streetlamp heads
		BuildEnvNiagaraSystem(TEXT("NS_Ran_Fireflies"), FLinearColor(4.5f, 3.4f, 0.85f, 1.0f), 7.0f, FVector2f(5.0f, 9.0f), 2.2f, 4.0f, FVector3f(0.0f, 0.0f, 6.0f), FVector3f(140.0f, 140.0f, 110.0f), 65.0f, false, bDryRun);
	}

	// =========================================================================
	// M1-7: Procedural Seamless Rain Ambient WAV -> /Game/Audio/SFX/SFX_Ran_Rain_Ambient
	// =========================================================================
	static void BakeM1RainAmbientAudio(bool bDryRun)
	{
		if (bDryRun) return;

		constexpr int32 SampleRate = 22050;
		constexpr int32 NumSeconds = 4;
		constexpr int32 NumSamples = SampleRate * NumSeconds;

		TArray<int16> Pcm;
		Pcm.SetNumUninitialized(NumSamples);

		// Seamless pink-filtered rain hiss + gentle random droplet ticks
		uint32 RngState = 0x9E3779B9u;
		auto NextRand = [&RngState]() -> float
		{
			RngState = RngState * 1664525u + 1013904223u;
			return (static_cast<float>(RngState >> 8) / static_cast<float>(0x00FFFFFFu)) * 2.0f - 1.0f;
		};

		float B0 = 0.0f, B1 = 0.0f, B2 = 0.0f;
		TArray<float> FloatBuf;
		FloatBuf.SetNumUninitialized(NumSamples);
		for (int32 i = 0; i < NumSamples; ++i)
		{
			const float White = NextRand();
			B0 = 0.997f * B0 + White * 0.029f;
			B1 = 0.985f * B1 + White * 0.032f;
			B2 = 0.950f * B2 + White * 0.048f;
			float S = (B0 + B1 + B2 + White * 0.14f) * 0.24f;
			if (NextRand() > 0.996f)
			{
				S += NextRand() * 0.12f;
			}
			FloatBuf[i] = S;
		}
		// Crossfade first/last 2048 samples for zero-click seamless loop
		constexpr int32 FadeLen = 2048;
		for (int32 i = 0; i < FadeLen; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(FadeLen);
			const float Blended = FloatBuf[i] * T + FloatBuf[NumSamples - FadeLen + i] * (1.0f - T);
			FloatBuf[i] = Blended;
			FloatBuf[NumSamples - FadeLen + i] = Blended;
		}
		for (int32 i = 0; i < NumSamples; ++i)
		{
			Pcm[i] = static_cast<int16>(FMath::Clamp(FloatBuf[i] * 32767.0f, -32767.0f, 32767.0f));
		}

		const uint32 DataBytes = static_cast<uint32>(NumSamples * sizeof(int16));
		const uint32 RiffSize = 36u + DataBytes;
		TArray<uint8> Wav;
		Wav.Reserve(44 + DataBytes);
		auto AppendBytes = [&Wav](const void* Ptr, int32 Len)
		{
			const int32 Old = Wav.Num();
			Wav.AddUninitialized(Len);
			FMemory::Memcpy(Wav.GetData() + Old, Ptr, Len);
		};
		auto AppendU32 = [&AppendBytes](uint32 V) { AppendBytes(&V, 4); };
		auto AppendU16 = [&AppendBytes](uint16 V) { AppendBytes(&V, 2); };

		AppendBytes("RIFF", 4);
		AppendU32(RiffSize);
		AppendBytes("WAVE", 4);
		AppendBytes("fmt ", 4);
		AppendU32(16);
		AppendU16(1); // PCM
		AppendU16(1); // Mono
		AppendU32(SampleRate);
		AppendU32(SampleRate * sizeof(int16));
		AppendU16(sizeof(int16));
		AppendU16(16);
		AppendBytes("data", 4);
		AppendU32(DataBytes);
		AppendBytes(Pcm.GetData(), DataBytes);

		const FString TempWav = FPaths::ProjectSavedDir() / TEXT("AutoPbrInput/_temp_SFX_Ran_Rain_Ambient.wav");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(TempWav), true);
		if (FFileHelper::SaveArrayToFile(Wav, *TempWav))
		{
			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = TempWav;
			Task->DestinationPath = TEXT("/Game/Audio/SFX");
			Task->DestinationName = TEXT("SFX_Ran_Rain_Ambient");
			Task->bReplaceExisting = true;
			Task->bAutomated = true;
			Task->bSave = true;
			IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
			AssetTools.ImportAssetTasks({ Task });

			if (USoundWave* SW = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/SFX/SFX_Ran_Rain_Ambient.SFX_Ran_Rain_Ambient")))
			{
				SW->Modify();
				SW->bLooping = true;
				SW->PostEditChange();
				SaveAssetPackage(SW, false);
				UE_LOG(LogRanV420Bake, Display, TEXT("[M1] Baked /Game/Audio/SFX/SFX_Ran_Rain_Ambient (looping 4s PCM)."));
			}
			IFileManager::Get().Delete(*TempWav);
		}
	}

	// =========================================================================
	// Milestone 2 (Phase 3): Character Beauty Masters, Selective MI Re-parenting,
	// Multi-Layer Weapon Auras, NS_Ran_WeaponAuraEmbers & Blender Hero Imports
	// =========================================================================
	static UMaterial* DuplicateSkelMasterMaterial(const TCHAR* SrcObjPath, const TCHAR* DstName, bool bDryRun)
	{
		const FString DstPkgPath = FString(TEXT("/Game/RanChars/")) + DstName;
		const FString DstObjPath = DstPkgPath + TEXT(".") + DstName;
		if (UMaterial* Existing = LoadObject<UMaterial>(nullptr, *DstObjPath))
		{
			return Existing;
		}
		if (bDryRun)
		{
			return nullptr;
		}
		UMaterial* SrcMat = LoadObject<UMaterial>(nullptr, SrcObjPath);
		if (!SrcMat)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("[M2] Missing source SkeletalMesh material master %s"), SrcObjPath);
			return nullptr;
		}
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* DupMat = Cast<UMaterial>(AssetTools.DuplicateAsset(DstName, TEXT("/Game/RanChars"), SrcMat));
		if (DupMat)
		{
			FAssetRegistryModule::AssetCreated(DupMat);
		}
		return DupMat;
	}

	static void EnsureM2SharedDefaults(UTexture2D*& OutFlatNormal, UTexture2D*& OutNeutralOrm, bool bDryRun)
	{
		OutFlatNormal = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/PBR/T_RanFlatNormal_Default.T_RanFlatNormal_Default"));
		OutNeutralOrm = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/PBR/T_RanNeutralORM_Default.T_RanNeutralORM_Default"));
		if ((!OutFlatNormal || !OutNeutralOrm) && !bDryRun)
		{
			const FM1SharedTextures Texs = BakeM1SharedTextures(bDryRun);
			if (!OutFlatNormal) OutFlatNormal = Texs.FlatNormalDefault;
			if (!OutNeutralOrm) OutNeutralOrm = Texs.NeutralOrmDefault;
		}
	}

	static void BuildCharacterShaderGraph(
		UMaterial* Mat,
		int32 Mode, // 0=Face_SSS, 1=Hair_Masked, 2=Armor_PBR
		UMaterialParameterCollection* MPC,
		UTexture2D* FlatNormal,
		UTexture2D* NeutralOrm)
	{
		if (!Mat) return;
		Mat->Modify();

		// Preserve BaseColorTex if already present on the duplicated M_RanChar_Skel(_Masked)
		UMaterialExpressionTextureSampleParameter2D* BaseColorParam = nullptr;
		TArray<UMaterialExpression*> Existing = UMaterialEditingLibrary::GetMaterialExpressions(Mat);
		for (UMaterialExpression* Expr : Existing)
		{
			if (UMaterialExpressionTextureSampleParameter2D* TP = Cast<UMaterialExpressionTextureSampleParameter2D>(Expr))
			{
				if (TP->ParameterName == TEXT("BaseColorTex") && !BaseColorParam)
				{
					BaseColorParam = TP;
					continue;
				}
			}
			if (Expr->IsRooted()) Expr->RemoveFromRoot();
			UMaterialEditingLibrary::DeleteMaterialExpression(Mat, Expr);
		}
		if (!BaseColorParam)
		{
			BaseColorParam = Cast<UMaterialExpressionTextureSampleParameter2D>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1200, -400));
			BaseColorParam->ParameterName = TEXT("BaseColorTex");
		}
		BaseColorParam->MaterialExpressionEditorX = -1200;
		BaseColorParam->MaterialExpressionEditorY = -400;

		Mat->MaterialDomain = MD_Surface;
		Mat->TwoSided = true;
		Mat->bUsedWithSkeletalMesh = true;
		Mat->bUsedWithStaticLighting = true;
		if (Mode == 1)
		{
			Mat->BlendMode = BLEND_Masked;
			Mat->OpacityMaskClipValue = 0.35f;
			Mat->SetShadingModel(MSM_DefaultLit);
		}
		else if (Mode == 0)
		{
			Mat->BlendMode = BLEND_Opaque;
			Mat->SetShadingModel(MSM_Subsurface);
		}
		else
		{
			Mat->BlendMode = BLEND_Opaque;
			Mat->SetShadingModel(MSM_DefaultLit);
		}

		auto MakeScalar = [&](const TCHAR* Name, float DefVal, int32 X, int32 Y) -> UMaterialExpressionScalarParameter*
		{
			auto* P = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), X, Y));
			P->ParameterName = FName(Name);
			P->DefaultValue = DefVal;
			return P;
		};

		auto* ParamRough = MakeScalar(TEXT("CharRoughness"), (Mode == 1) ? 0.42f : 0.52f, -1200, 140);
		auto* ParamSpec = MakeScalar(TEXT("CharSpecular"), (Mode == 1) ? 0.46f : 0.32f, -1200, 240);
		auto* ParamUseNormal = MakeScalar(TEXT("UseNormalMap"), 0.0f, -1200, 560);
		auto* ParamUseOrm = MakeScalar(TEXT("UseOrmMask"), 0.0f, -1200, 40);

		auto* ParamNormalTex = Cast<UMaterialExpressionTextureSampleParameter2D>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1200, 680));
		ParamNormalTex->ParameterName = TEXT("NormalTex");
		ParamNormalTex->Texture = FlatNormal;
		ParamNormalTex->SamplerType = SAMPLERTYPE_Normal;

		auto* ParamMaskTex = Cast<UMaterialExpressionTextureSampleParameter2D>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1200, 340));
		ParamMaskTex->ParameterName = TEXT("MaskTex");
		ParamMaskTex->Texture = NeutralOrm;
		ParamMaskTex->SamplerType = SAMPLERTYPE_Masks;

		// BaseColor = BaseColorTex.RGB * Lerp(1.0, MaskTex.R(AO), UseOrmMask)
		auto* OneC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -920, -200));
		OneC->R = 1.0f;
		auto* AoLerp = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -740, -140);
		ConnectExprChecked(OneC, TEXT(""), AoLerp, TEXT("A"));
		ConnectExprChecked(ParamMaskTex, TEXT("R"), AoLerp, TEXT("B"));
		ConnectExprChecked(ParamUseOrm, TEXT(""), AoLerp, TEXT("Alpha"));

		auto* BaseColorOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -500, -320);
		ConnectExprChecked(BaseColorParam, TEXT("RGB"), BaseColorOut, TEXT("A"));
		ConnectExprChecked(AoLerp, TEXT(""), BaseColorOut, TEXT("B"));
		ConnectPropChecked(BaseColorOut, TEXT(""), EMaterialProperty::MP_BaseColor);

		// Roughness = Lerp(CharRoughness, MaskTex.G, UseOrmMask)
		auto* BaseRough = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -740, 180);
		ConnectExprChecked(ParamRough, TEXT(""), BaseRough, TEXT("A"));
		ConnectExprChecked(ParamMaskTex, TEXT("G"), BaseRough, TEXT("B"));
		ConnectExprChecked(ParamUseOrm, TEXT(""), BaseRough, TEXT("Alpha"));

		if (Mode == 0)
		{
			// Face SSS + optional Eye Catchlight low roughness (0.05)
			auto* ParamEyeRough = MakeScalar(TEXT("EyeRoughness"), 0.05f, -740, 320);
			auto* ParamEyeMask = MakeScalar(TEXT("EyeCatchlightMask"), 0.0f, -740, 400);
			auto* EyeRoughOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -480, 220);
			ConnectExprChecked(BaseRough, TEXT(""), EyeRoughOut, TEXT("A"));
			ConnectExprChecked(ParamEyeRough, TEXT(""), EyeRoughOut, TEXT("B"));
			ConnectExprChecked(ParamEyeMask, TEXT(""), EyeRoughOut, TEXT("Alpha"));
			ConnectPropChecked(EyeRoughOut, TEXT(""), EMaterialProperty::MP_Roughness);

			auto* SssTint = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant3Vector::StaticClass(), -740, -480));
			SssTint->Constant = FLinearColor(0.95f, 0.42f, 0.28f);
			auto* ParamSss = MakeScalar(TEXT("SkinSssStrength"), 0.34f, -740, -580);
			auto* SssMul1 = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -520, -480);
			ConnectExprChecked(BaseColorParam, TEXT("RGB"), SssMul1, TEXT("A"));
			ConnectExprChecked(SssTint, TEXT(""), SssMul1, TEXT("B"));
			auto* SssOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -340, -520);
			ConnectExprChecked(SssMul1, TEXT(""), SssOut, TEXT("A"));
			ConnectExprChecked(ParamSss, TEXT(""), SssOut, TEXT("B"));
			ConnectPropChecked(SssOut, TEXT(""), EMaterialProperty::MP_SubsurfaceColor);
		}
		else
		{
			ConnectPropChecked(BaseRough, TEXT(""), EMaterialProperty::MP_Roughness);
		}

		// Metallic = MaskTex.B * UseOrmMask (Armor PBR uses Metal=0.85..1.0; Skin/Hair have B=0)
		auto* MetallicOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -500, 420);
		ConnectExprChecked(ParamMaskTex, TEXT("B"), MetallicOut, TEXT("A"));
		ConnectExprChecked(ParamUseOrm, TEXT(""), MetallicOut, TEXT("B"));
		ConnectPropChecked(MetallicOut, TEXT(""), EMaterialProperty::MP_Metallic);

		ConnectPropChecked(ParamSpec, TEXT(""), EMaterialProperty::MP_Specular);

		// Normal = Lerp(FlatNormal(0,0,1), NormalTex.RGB, UseNormalMap)
		auto* FlatN = Cast<UMaterialExpressionConstant3Vector>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant3Vector::StaticClass(), -920, 560));
		FlatN->Constant = FLinearColor(0.0f, 0.0f, 1.0f);
		auto* NormalOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionLinearInterpolate::StaticClass(), -500, 620);
		ConnectExprChecked(FlatN, TEXT(""), NormalOut, TEXT("A"));
		ConnectExprChecked(ParamNormalTex, TEXT("RGB"), NormalOut, TEXT("B"));
		ConnectExprChecked(ParamUseNormal, TEXT(""), NormalOut, TEXT("Alpha"));
		ConnectPropChecked(NormalOut, TEXT(""), EMaterialProperty::MP_Normal);

		// Soft Fresnel Rim driven by MPC_RanVisuals.CharRimLightStrength
		auto* FresnelN = Cast<UMaterialExpressionFresnel>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionFresnel::StaticClass(), -740, 860));
		FresnelN->Exponent = (Mode == 1) ? 3.2f : 3.5f;
		FresnelN->BaseReflectFraction = 0.03f;

		auto* RimColor = Cast<UMaterialExpressionConstant3Vector>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant3Vector::StaticClass(), -740, 980));
		RimColor->Constant = (Mode == 1) ? FLinearColor(0.18f, 0.21f, 0.26f) : FLinearColor(0.16f, 0.19f, 0.24f);
		auto* MpcRim = CreateMPCNode(Mat, MPC, TEXT("CharRimLightStrength"), -740, 1100);

		auto* RimBase = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -500, 920);
		ConnectExprChecked(FresnelN, TEXT(""), RimBase, TEXT("A"));
		ConnectExprChecked(RimColor, TEXT(""), RimBase, TEXT("B"));
		auto* RimOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -320, 980);
		ConnectExprChecked(RimBase, TEXT(""), RimOut, TEXT("A"));
		ConnectExprChecked(MpcRim, TEXT(""), RimOut, TEXT("B"));
		ConnectPropChecked(RimOut, TEXT(""), EMaterialProperty::MP_EmissiveColor);

		if (Mode == 1)
		{
			// Hair Masked: OpacityMask + Anisotropy + subtle hair-tip wind sway WPO
			ConnectPropChecked(BaseColorParam, TEXT("A"), EMaterialProperty::MP_OpacityMask);

			auto* ParamAniso = MakeScalar(TEXT("HairAnisotropy"), 0.52f, -500, 490);
			ConnectPropChecked(ParamAniso, TEXT(""), EMaterialProperty::MP_Anisotropy);

			auto* ParamHairWind = MakeScalar(TEXT("HairWindStrength"), 0.25f, -920, 1280);
			auto* MpcWind = CreateMPCNode(Mat, MPC, TEXT("GrassWindStrength"), -920, 1380);
			auto* TimeN = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTime::StaticClass(), -1120, 1160);
			auto* SpdC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1120, 1240));
			SpdC->R = 2.2f;
			auto* TimeMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -940, 1180);
			ConnectExprChecked(TimeN, TEXT(""), TimeMul, TEXT("A"));
			ConnectExprChecked(SpdC, TEXT(""), TimeMul, TEXT("B"));

			auto* WPos = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionWorldPosition::StaticClass(), -1120, 1320);
			auto* PosFreq = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1120, 1420));
			PosFreq->R = 0.035f;
			auto* PosMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -940, 1340);
			ConnectExprChecked(WPos, TEXT(""), PosMul, TEXT("A"));
			ConnectExprChecked(PosFreq, TEXT(""), PosMul, TEXT("B"));
			auto* PosX = Cast<UMaterialExpressionComponentMask>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionComponentMask::StaticClass(), -800, 1340));
			PosX->R = 1; PosX->G = 0; PosX->B = 0; PosX->A = 0;
			ConnectExprChecked(PosMul, TEXT(""), PosX, TEXT(""));

			auto* PhaseAdd = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -660, 1220);
			ConnectExprChecked(TimeMul, TEXT(""), PhaseAdd, TEXT("A"));
			ConnectExprChecked(PosX, TEXT(""), PhaseAdd, TEXT("B"));
			auto* WindSin = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSine::StaticClass(), -520, 1220);
			ConnectExprChecked(PhaseAdd, TEXT(""), WindSin, TEXT(""));

			auto* UVNode = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureCoordinate::StaticClass(), -740, 1440);
			auto* UvV = Cast<UMaterialExpressionComponentMask>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionComponentMask::StaticClass(), -580, 1440));
			UvV->R = 0; UvV->G = 1; UvV->B = 0; UvV->A = 0;
			ConnectExprChecked(UVNode, TEXT(""), UvV, TEXT(""));
			auto* TipMask = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSaturate::StaticClass(), -440, 1440);
			ConnectExprChecked(UvV, TEXT(""), TipMask, TEXT(""));

			auto* AmpVec = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant3Vector::StaticClass(), -520, 1320));
			AmpVec->Constant = FLinearColor(0.75f, 0.50f, 0.15f);

			auto* StrMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -440, 1520);
			ConnectExprChecked(ParamHairWind, TEXT(""), StrMul, TEXT("A"));
			ConnectExprChecked(MpcWind, TEXT(""), StrMul, TEXT("B"));

			auto* TipStr = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -300, 1460);
			ConnectExprChecked(TipMask, TEXT(""), TipStr, TEXT("A"));
			ConnectExprChecked(StrMul, TEXT(""), TipStr, TEXT("B"));

			auto* WindVec = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -300, 1260);
			ConnectExprChecked(WindSin, TEXT(""), WindVec, TEXT("A"));
			ConnectExprChecked(AmpVec, TEXT(""), WindVec, TEXT("B"));

			auto* FinalWpo = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -140, 1340);
			ConnectExprChecked(WindVec, TEXT(""), FinalWpo, TEXT("A"));
			ConnectExprChecked(TipStr, TEXT(""), FinalWpo, TEXT("B"));
			ConnectPropChecked(FinalWpo, TEXT(""), EMaterialProperty::MP_WorldPositionOffset);
		}

		TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(Mat);
		for (const FString& Err : Errors)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("[M2] Material compile error on %s: %s"), *Mat->GetName(), *Err);
		}
		SaveAssetPackage(Mat, false);
	}

	static void BakeM2CharacterMastersAndReparent(UMaterialParameterCollection* MPC, bool bDryRun)
	{
		UTexture2D* FlatNormal = nullptr;
		UTexture2D* NeutralOrm = nullptr;
		EnsureM2SharedDefaults(FlatNormal, NeutralOrm, bDryRun);

		// 1. Duplicate M_RanChar_Skel / M_RanChar_Skel_Masked (NEVER NewObject<UMaterial> from scratch!)
		UMaterial* FaceSssMat = DuplicateSkelMasterMaterial(TEXT("/Game/RanChars/M_RanChar_Skel.M_RanChar_Skel"), TEXT("M_RanChar_Face_SSS"), bDryRun);
		UMaterial* HairMaskedMat = DuplicateSkelMasterMaterial(TEXT("/Game/RanChars/M_RanChar_Skel_Masked.M_RanChar_Skel_Masked"), TEXT("M_RanChar_Hair_Masked"), bDryRun);
		UMaterial* ArmorPbrMat = DuplicateSkelMasterMaterial(TEXT("/Game/RanChars/M_RanChar_Skel.M_RanChar_Skel"), TEXT("M_RanChar_Armor_PBR"), bDryRun);

		if (!bDryRun)
		{
			BuildCharacterShaderGraph(FaceSssMat, 0, MPC, FlatNormal, NeutralOrm);
			BuildCharacterShaderGraph(HairMaskedMat, 1, MPC, FlatNormal, NeutralOrm);
			BuildCharacterShaderGraph(ArmorPbrMat, 2, MPC, FlatNormal, NeutralOrm);
		}
		UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Authored SkeletalMesh masters: M_RanChar_Face_SSS=%s, M_RanChar_Hair_Masked=%s, M_RanChar_Armor_PBR=%s"),
			FaceSssMat ? TEXT("OK") : TEXT("FAIL"),
			HairMaskedMat ? TEXT("OK") : TEXT("FAIL"),
			ArmorPbrMat ? TEXT("OK") : TEXT("FAIL"));

		// 2. Build Hero Auto-PBR lookup from Tools/pbr_target_manifest.json -> /Game/RanEffects/PBR/Upscaled/<Cat>/
		struct FHeroPbrTriplet
		{
			UTexture2D* BC = nullptr;
			UTexture2D* N = nullptr;
			UTexture2D* ORM = nullptr;
		};
		TMap<FString, FHeroPbrTriplet> HeroStemMap;
		TMap<FString, FHeroPbrTriplet> HeroPkgMap;

		TArray<FPbrManifestEntry> Entries;
		if (LoadPbrManifest(Entries))
		{
			for (const FPbrManifestEntry& E : Entries)
			{
				if (E.Group != TEXT("hero")) continue;
				const FString PkgBase = FString::Printf(TEXT("/Game/RanEffects/PBR/Upscaled/%s"), *E.Category);
				FHeroPbrTriplet T;
				T.BC = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("%s/%s_BC.%s_BC"), *PkgBase, *E.Stem, *E.Stem));
				T.N = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("%s/%s_N.%s_N"), *PkgBase, *E.Stem, *E.Stem));
				T.ORM = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("%s/%s_ORM.%s_ORM"), *PkgBase, *E.Stem, *E.Stem));
				if (T.BC || T.N || T.ORM)
				{
					HeroStemMap.Add(E.Stem.ToLower(), T);
					if (!E.UeAsset.IsEmpty())
					{
						FString CleanPkg = E.UeAsset;
						int32 DotIdx = INDEX_NONE;
						if (CleanPkg.FindChar(TEXT('.'), DotIdx)) CleanPkg.LeftInline(DotIdx);
						HeroPkgMap.Add(CleanPkg.ToLower(), T);
					}
				}
			}
		}

		// 3. Re-parent ONLY player/fashion MI_*s under /Game/RanChars/{Faces,Hair,HairFemale,Armor,ArmorFemale,PlayerV2}/
		// (Strictly leave /Game/RanChars/Crows, CrowsRigged, NpcRigged untouched!)
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		const TCHAR* PlayerFolders[] = {
			TEXT("/Game/RanChars/Faces"),
			TEXT("/Game/RanChars/Hair"),
			TEXT("/Game/RanChars/HairFemale"),
			TEXT("/Game/RanChars/Armor"),
			TEXT("/Game/RanChars/ArmorFemale"),
			TEXT("/Game/RanChars/PlayerV2")
		};

		int32 ReparentedFace = 0;
		int32 ReparentedHair = 0;
		int32 ReparentedArmor = 0;
		int32 BoundHeroPbr = 0;

		for (const TCHAR* Folder : PlayerFolders)
		{
			TArray<FAssetData> Assets;
			AR.GetAssetsByPath(Folder, Assets, true);
			for (const FAssetData& AD : Assets)
			{
				if (AD.AssetClassPath.GetAssetName() != TEXT("MaterialInstanceConstant")) continue;
				UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(AD.GetAsset());
				if (!MI || !MI->Parent) continue;

				const FString ParentName = MI->Parent->GetName();
				const bool bIsSkelParent = ParentName.Equals(TEXT("M_RanChar_Skel"), ESearchCase::IgnoreCase)
					|| ParentName.Equals(TEXT("M_RanChar_Skel_Masked"), ESearchCase::IgnoreCase)
					|| ParentName.Equals(TEXT("M_RanChar_Face_SSS"), ESearchCase::IgnoreCase)
					|| ParentName.Equals(TEXT("M_RanChar_Hair_Masked"), ESearchCase::IgnoreCase)
					|| ParentName.Equals(TEXT("M_RanChar_Armor_PBR"), ESearchCase::IgnoreCase);
				if (!bIsSkelParent) continue;

				const bool bWasMasked = ParentName.Equals(TEXT("M_RanChar_Skel_Masked"), ESearchCase::IgnoreCase)
					|| ParentName.Equals(TEXT("M_RanChar_Hair_Masked"), ESearchCase::IgnoreCase);
				const FString PkgStr = AD.PackageName.ToString();
				const FString LowerName = MI->GetName().ToLower();

				UMaterial* TargetParent = ArmorPbrMat;
				if (bWasMasked)
				{
					TargetParent = HairMaskedMat;
					++ReparentedHair;
				}
				else if (PkgStr.Contains(TEXT("/Faces/"), ESearchCase::IgnoreCase) || LowerName.Contains(TEXT("face")))
				{
					TargetParent = FaceSssMat;
					++ReparentedFace;
				}
				else
				{
					TargetParent = ArmorPbrMat;
					++ReparentedArmor;
				}

				if (!TargetParent) continue;

				// Check if BaseColorTex matches a Hero Auto-PBR triplet
				UTexture* BaseTex = nullptr;
				MI->GetTextureParameterValue(FMaterialParameterInfo(TEXT("BaseColorTex")), BaseTex);
				const FHeroPbrTriplet* PbrMatch = nullptr;
				if (BaseTex)
				{
					const FString TexPkgLower = BaseTex->GetOutermost()->GetName().ToLower();
					FString TexNameLower = BaseTex->GetName().ToLower();
					if (TexNameLower.EndsWith(TEXT("_bc"))) TexNameLower.LeftChopInline(3);
					PbrMatch = HeroPkgMap.Find(TexPkgLower);
					if (!PbrMatch) PbrMatch = HeroStemMap.Find(TexNameLower);
				}

				if (!bDryRun)
				{
					MI->Modify();
					MI->SetParentEditorOnly(TargetParent);
					if (PbrMatch)
					{
						if (PbrMatch->BC) MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColorTex")), PbrMatch->BC);
						if (PbrMatch->N)
						{
							MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("NormalTex")), PbrMatch->N);
							MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseNormalMap")), 1.0f);
						}
						if (PbrMatch->ORM)
						{
							MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MaskTex")), PbrMatch->ORM);
							MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseOrmMask")), 1.0f);
						}
						++BoundHeroPbr;
					}
					MI->PostEditChange();
					SaveAssetPackage(MI, false);
				}
			}
		}

		// Also bind Auto-PBR hero weapon maps onto existing /Game/RanChars/Weapons/MI_RanWeapon_* if compatible
		{
			TArray<FAssetData> WeaponAssets;
			AR.GetAssetsByPath(TEXT("/Game/RanChars/Weapons"), WeaponAssets, false);
			for (const FAssetData& AD : WeaponAssets)
			{
				if (AD.AssetClassPath.GetAssetName() != TEXT("MaterialInstanceConstant")) continue;
				UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(AD.GetAsset());
				if (!MI) continue;
				UTexture* BaseTex = nullptr;
				MI->GetTextureParameterValue(FMaterialParameterInfo(TEXT("BaseColorTex")), BaseTex);
				if (!BaseTex) continue;
				const FString TexPkgLower = BaseTex->GetOutermost()->GetName().ToLower();
				FString TexNameLower = BaseTex->GetName().ToLower();
				if (TexNameLower.EndsWith(TEXT("_bc"))) TexNameLower.LeftChopInline(3);
				const FHeroPbrTriplet* Match = HeroPkgMap.Find(TexPkgLower);
				if (!Match) Match = HeroStemMap.Find(TexNameLower);
				if (Match && !bDryRun && ArmorPbrMat)
				{
					MI->Modify();
					MI->SetParentEditorOnly(ArmorPbrMat);
					if (Match->BC) MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColorTex")), Match->BC);
					if (Match->N)
					{
						MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("NormalTex")), Match->N);
						MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseNormalMap")), 1.0f);
					}
					if (Match->ORM)
					{
						MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MaskTex")), Match->ORM);
						MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseOrmMask")), 1.0f);
					}
					MI->PostEditChange();
					SaveAssetPackage(MI, false);
					++BoundHeroPbr;
				}
			}
		}

		UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Re-parented Player/Fashion MI_*s: Face_SSS=%d, Hair_Masked=%d, Armor_PBR=%d, HeroAutoPBRBound=%d (NPC/Crow MIs untouched)"),
			ReparentedFace, ReparentedHair, ReparentedArmor, BoundHeroPbr);
	}

	static void BakeM2WeaponAuras(bool bDryRun)
	{
		if (bDryRun) return;

		UTexture2D* RuneTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/T_RanMagicCircle_Rune.T_RanMagicCircle_Rune"));
		if (!RuneTex)
		{
			RuneTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining"));
		}

		struct FAuraDef
		{
			const TCHAR* Name;
			FLinearColor Color;
			float Intensity;
			bool bDualRuneLayer;
		};
		static const FAuraDef AuraDefs[4] = {
			{ TEXT("M_Aura_Plus7_Cyan"),     FLinearColor(0.10f, 0.85f, 1.00f), 2.2f, false },
			{ TEXT("M_Aura_Plus9_Gold"),     FLinearColor(1.00f, 0.68f, 0.10f), 1.65f, false },
			{ TEXT("M_Aura_Plus11_Crimson"), FLinearColor(0.88f, 0.14f, 0.95f), 2.5f, false },
			{ TEXT("M_Aura_Plus15_Solar"),   FLinearColor(1.00f, 0.48f, 0.06f), 3.2f, true  }
		};

		for (const FAuraDef& Def : AuraDefs)
		{
			bool bCreated = false;
			const FString PkgPath = FString(TEXT("/Game/RanEffects/")) + Def.Name;
			UMaterial* Mat = CreateOrLoadPackageAsset<UMaterial>(PkgPath, Def.Name, bCreated);
			if (!Mat) continue;

			Mat->Modify();
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
			Mat->MaterialDomain = MD_Surface;
			Mat->BlendMode = BLEND_Additive;
			Mat->SetShadingModel(MSM_Unlit);
			Mat->TwoSided = true;
			Mat->bUsedWithSkeletalMesh = true;
			Mat->bUsedWithStaticLighting = true;

			// 1. Fresnel Rim (crisp silhouette glow + subtle core energy keeps interior steel sharp)
			auto* FresnelN = Cast<UMaterialExpressionFresnel>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionFresnel::StaticClass(), -600, -180));
			FresnelN->Exponent = 1.9f;
			FresnelN->BaseReflectFraction = 0.06f;
			auto* FresnelGain = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -600, -60));
			FresnelGain->R = 0.85f;
			auto* FresnelMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -480, -140);
			ConnectExprChecked(FresnelN, TEXT(""), FresnelMul, TEXT("A"));
			ConnectExprChecked(FresnelGain, TEXT(""), FresnelMul, TEXT("B"));
			auto* CoreSheen = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -480, -240));
			CoreSheen->R = 0.12f;
			auto* FresnelContrib = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -340, -160);
			ConnectExprChecked(FresnelMul, TEXT(""), FresnelContrib, TEXT("A"));
			ConnectExprChecked(CoreSheen, TEXT(""), FresnelContrib, TEXT("B"));

			// 2. Scrolling Rune Pattern
			UMaterialExpression* RuneContribExpr = nullptr;
			if (RuneTex)
			{
				auto* UVNode = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureCoordinate::StaticClass(), -1000, 120);
				auto* TileC = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -1000, 220));
				TileC->R = 2.4f;
				auto* ScaledUV = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -840, 140);
				ConnectExprChecked(UVNode, TEXT(""), ScaledUV, TEXT("A"));
				ConnectExprChecked(TileC, TEXT(""), ScaledUV, TEXT("B"));

				auto* Panner1 = Cast<UMaterialExpressionPanner>(
					UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionPanner::StaticClass(), -680, 120));
				Panner1->SpeedX = 0.12f;
				Panner1->SpeedY = 0.34f;
				ConnectExprChecked(ScaledUV, TEXT(""), Panner1, TEXT("Coordinate"));

				auto* RuneSample1 = Cast<UMaterialExpressionTextureSampleParameter2D>(
					UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -500, 120));
				RuneSample1->ParameterName = TEXT("RuneTex");
				RuneSample1->Texture = RuneTex;
				ConnectExprChecked(Panner1, TEXT(""), RuneSample1, TEXT("UVs"));

				auto* RuneGain = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -500, 280));
				RuneGain->R = 0.72f;
				auto* RuneMul1 = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -320, 160);
				ConnectExprChecked(RuneSample1, TEXT("R"), RuneMul1, TEXT("A"));
				ConnectExprChecked(RuneGain, TEXT(""), RuneMul1, TEXT("B"));
				RuneContribExpr = RuneMul1;

				if (Def.bDualRuneLayer)
				{
					auto* Panner2 = Cast<UMaterialExpressionPanner>(
						UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionPanner::StaticClass(), -680, 340));
					Panner2->SpeedX = -0.18f;
					Panner2->SpeedY = 0.44f;
					ConnectExprChecked(ScaledUV, TEXT(""), Panner2, TEXT("Coordinate"));

					auto* RuneSample2 = Cast<UMaterialExpressionTextureSample>(
						UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSample::StaticClass(), -500, 360));
					RuneSample2->Texture = RuneTex;
					ConnectExprChecked(Panner2, TEXT(""), RuneSample2, TEXT("UVs"));

					auto* SolarGain = Cast<UMaterialExpressionConstant>(
						UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -500, 500));
					SolarGain->R = 0.48f;
					auto* RuneMul2 = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -320, 380);
					ConnectExprChecked(RuneSample2, TEXT("R"), RuneMul2, TEXT("A"));
					ConnectExprChecked(SolarGain, TEXT(""), RuneMul2, TEXT("B"));

					auto* RuneSum = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -180, 240);
					ConnectExprChecked(RuneMul1, TEXT(""), RuneSum, TEXT("A"));
					ConnectExprChecked(RuneMul2, TEXT(""), RuneSum, TEXT("B"));
					RuneContribExpr = RuneSum;
				}
			}

			UMaterialExpression* CombinedExpr = FresnelContrib;
			if (RuneContribExpr)
			{
				auto* AddMask = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -140, 20);
				ConnectExprChecked(FresnelContrib, TEXT(""), AddMask, TEXT("A"));
				ConnectExprChecked(RuneContribExpr, TEXT(""), AddMask, TEXT("B"));
				auto* SatMask = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSaturate::StaticClass(), 0, 20);
				ConnectExprChecked(AddMask, TEXT(""), SatMask, TEXT(""));
				CombinedExpr = SatMask;
			}

			// 3. Subtle energy pulse: 0.84 + 0.16 * Sin(Time * 3.0)
			auto* TimeN = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTime::StaticClass(), -500, 620);
			auto* FreqC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -500, 700));
			FreqC->R = 3.0f;
			auto* TimeMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -340, 640);
			ConnectExprChecked(TimeN, TEXT(""), TimeMul, TEXT("A"));
			ConnectExprChecked(FreqC, TEXT(""), TimeMul, TEXT("B"));
			auto* SinN = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSine::StaticClass(), -200, 640);
			ConnectExprChecked(TimeMul, TEXT(""), SinN, TEXT(""));
			auto* AmpC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -200, 720));
			AmpC->R = 0.16f;
			auto* BiasC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -60, 720));
			BiasC->R = 0.84f;
			auto* SinAmp = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -60, 640);
			ConnectExprChecked(SinN, TEXT(""), SinAmp, TEXT("A"));
			ConnectExprChecked(AmpC, TEXT(""), SinAmp, TEXT("B"));
			auto* Pulse = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), 80, 660);
			ConnectExprChecked(SinAmp, TEXT(""), Pulse, TEXT("A"));
			ConnectExprChecked(BiasC, TEXT(""), Pulse, TEXT("B"));

			auto* PulsedMask = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 160, 120);
			ConnectExprChecked(CombinedExpr, TEXT(""), PulsedMask, TEXT("A"));
			ConnectExprChecked(Pulse, TEXT(""), PulsedMask, TEXT("B"));

			auto* ColorParam = Cast<UMaterialExpressionVectorParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionVectorParameter::StaticClass(), 160, -180));
			ColorParam->ParameterName = TEXT("AuraColor");
			ColorParam->DefaultValue = Def.Color;

			auto* IntParam = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), 160, -40));
			IntParam->ParameterName = TEXT("AuraIntensity");
			IntParam->DefaultValue = Def.Intensity;

			auto* ColorScaled = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 340, -100);
			ConnectExprChecked(ColorParam, TEXT("RGB"), ColorScaled, TEXT("A"));
			ConnectExprChecked(IntParam, TEXT(""), ColorScaled, TEXT("B"));

			auto* EmissiveOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 500, 20);
			ConnectExprChecked(ColorScaled, TEXT(""), EmissiveOut, TEXT("A"));
			ConnectExprChecked(PulsedMask, TEXT(""), EmissiveOut, TEXT("B"));

			auto* BlackBase = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant3Vector::StaticClass(), 340, -240));
			BlackBase->Constant = FLinearColor::Black;

			ConnectPropChecked(BlackBase, TEXT(""), EMaterialProperty::MP_BaseColor);
			ConnectPropChecked(EmissiveOut, TEXT(""), EMaterialProperty::MP_EmissiveColor);

			TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(Mat);
			for (const FString& Err : Errors)
			{
				UE_LOG(LogRanV420Bake, Error, TEXT("[M2] Material compile error on %s: %s"), Def.Name, *Err);
			}
			SaveAssetPackage(Mat, false);
		}
		UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Upgraded M_Aura_Plus7_Cyan, M_Aura_Plus9_Gold, M_Aura_Plus11_Crimson, M_Aura_Plus15_Solar (Fresnel + Scrolling Runes)."));
	}

	static void BakeM2WeaponAuraEmbersNiagara(bool bDryRun)
	{
		if (bDryRun) return;
		FModuleManager::LoadModuleChecked<FNiagaraEditorModule>(TEXT("NiagaraEditor"));

		UMaterialInterface* BaseSpriteMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanNiagara_Sprite.M_RanNiagara_Sprite"));
		UTexture2D* ShiningTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining"));
		UMaterialInterface* UseMat = BaseSpriteMat;
		if (BaseSpriteMat)
		{
			bool bMiCreated = false;
			if (UMaterialInstanceConstant* MI = CreateOrLoadPackageAsset<UMaterialInstanceConstant>(
				TEXT("/Game/RanEffects/MI_NS_Ran_WeaponAuraEmbers"), TEXT("MI_NS_Ran_WeaponAuraEmbers"), bMiCreated))
			{
				MI->Modify();
				MI->SetParentEditorOnly(BaseSpriteMat);
				if (ShiningTex)
				{
					MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EffectTex")), ShiningTex);
				}
				MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintColor")), FLinearColor(2.2f, 2.2f, 2.2f, 1.0f));
				MI->PostEditChange();
				SaveAssetPackage(MI, false);
				UseMat = MI;
			}
		}

		const FString SysName = TEXT("NS_Ran_WeaponAuraEmbers");
		const FString SysPkgPath = TEXT("/Game/RanEffects/Niagara") / SysName;
		UNiagaraSystem* NiagaraSys = LoadObject<UNiagaraSystem>(nullptr, *(SysPkgPath + TEXT(".") + SysName));
		if (!NiagaraSys)
		{
			UPackage* SysPkg = CreatePackage(*SysPkgPath);
			SysPkg->FullyLoad();
			UNiagaraSystemFactoryNew* Factory = NewObject<UNiagaraSystemFactoryNew>();
			UFactory* BaseFactory = Factory;
			NiagaraSys = Cast<UNiagaraSystem>(BaseFactory->FactoryCreateNew(
				UNiagaraSystem::StaticClass(), SysPkg, *SysName, RF_Public | RF_Standalone, nullptr, GWarn));
			if (NiagaraSys)
			{
				UNiagaraSystemFactoryNew::InitializeSystem(NiagaraSys, true);
				FAssetRegistryModule::AssetCreated(NiagaraSys);
			}
		}
		if (!NiagaraSys) return;

		NiagaraSys->Modify();
		NiagaraSys->SetWarmupTime(0.6f);

		if (NiagaraSys->GetEmitterHandles().Num() > 0)
		{
			TSet<FGuid> ExistingIds;
			for (const FNiagaraEmitterHandle& H : NiagaraSys->GetEmitterHandles()) ExistingIds.Add(H.GetId());
			NiagaraSys->RemoveEmitterHandlesById(ExistingIds);
		}

		TSet<FNiagaraVariableBase> KnownUserParams;
		auto EnsureUserParam = [&](const TCHAR* ParamName, const FNiagaraTypeDefinition& TypeDef, auto DefaultValue)
		{
			FNiagaraVariable Var(TypeDef, ParamName);
			NiagaraSys->GetExposedParameters().AddParameter(Var, true, false);
			NiagaraSys->GetExposedParameters().SetParameterValue(DefaultValue, Var, true);
			KnownUserParams.Add(FNiagaraVariableBase(TypeDef, ParamName));
		};
		EnsureUserParam(TEXT("User.TintColor"), FNiagaraTypeDefinition::GetColorDef(), FLinearColor(1.0f, 0.72f, 0.14f, 1.0f));
		EnsureUserParam(TEXT("User.GradeScale"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);
		EnsureUserParam(TEXT("User.SpawnRateScale"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);

		UNiagaraEmitter* TemplateEmitter = LoadObject<UNiagaraEmitter>(
			nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain"));
		if (!TemplateEmitter)
		{
			TemplateEmitter = LoadObject<UNiagaraEmitter>(
				nullptr, TEXT("/Niagara/DefaultAssets/Templates/SimpleSpriteBurst.SimpleSpriteBurst"));
		}
		if (!TemplateEmitter)
		{
			if (UNiagaraSystem* SparksSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/RanEffects/Niagara/NS_Ran_MagicCircleSparks.NS_Ran_MagicCircleSparks")))
			{
				for (const FNiagaraEmitterHandle& BH : SparksSys->GetEmitterHandles())
				{
					if (BH.GetInstance().Emitter)
					{
						TemplateEmitter = BH.GetInstance().Emitter;
						break;
					}
				}
			}
		}
		if (!TemplateEmitter) return;
		UE_LOG(LogRanV420Bake, Display, TEXT("[M2] NS_Ran_WeaponAuraEmbers template=%s"), *TemplateEmitter->GetPathName());

		const FGuid HandleId = FNiagaraEditorUtilities::AddEmitterToSystem(
			*NiagaraSys, *TemplateEmitter, TemplateEmitter->GetExposedVersion().VersionGuid, true);
		for (FNiagaraEmitterHandle& Handle : NiagaraSys->GetEmitterHandles())
		{
			if (Handle.GetId() != HandleId) continue;
			Handle.SetName(TEXT("WeaponAuraEmbers"), *NiagaraSys);
			FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData();
			if (!EmitterData) continue;
			EmitterData->SimTarget = ENiagaraSimTarget::CPUSim;
			EmitterData->bLocalSpace = true;

			for (UNiagaraRendererProperties* RP : EmitterData->GetRenderers())
			{
				if (UNiagaraSpriteRendererProperties* SpriteRP = Cast<UNiagaraSpriteRendererProperties>(RP))
				{
					if (UseMat) SpriteRP->Material = UseMat;
					SpriteRP->Alignment = ENiagaraSpriteAlignment::Unaligned;
					SpriteRP->FacingMode = ENiagaraSpriteFacingMode::FaceCamera;
				}
			}

			auto DisableMod = [&](UNiagaraScript* Script, const TCHAR* Substr)
			{
				if (!Script) return;
				UNiagaraScriptSource* Src = Cast<UNiagaraScriptSource>(Script->GetLatestSource());
				if (!Src || !Src->NodeGraph) return;
				TArray<UNiagaraNodeFunctionCall*> ModNodes;
				Src->NodeGraph->GetNodesOfClass<UNiagaraNodeFunctionCall>(ModNodes);
				for (UNiagaraNodeFunctionCall* N : ModNodes)
				{
					if (N->GetFunctionName().Contains(Substr, ESearchCase::IgnoreCase))
					{
						FNiagaraStackGraphUtilities::SetModuleIsEnabled(*N, false);
					}
				}
			};
			DisableMod(EmitterData->SpawnScriptProps.Script, TEXT("ShapeLocation"));
			DisableMod(EmitterData->SpawnScriptProps.Script, TEXT("AddVelocityInCone"));
			DisableMod(EmitterData->SpawnScriptProps.Script, TEXT("AddVelocityFromPoint"));
			DisableMod(EmitterData->UpdateScriptProps.Script, TEXT("GravityForce"));
			DisableMod(EmitterData->UpdateScriptProps.Script, TEXT("ScaleSpriteSizeBySpeed"));

			if (UNiagaraScript* SpawnScript = EmitterData->SpawnScriptProps.Script)
			{
				if (UNiagaraNodeOutput* SpawnOut = FNiagaraEditorUtilities::GetScriptOutputNode(*SpawnScript))
				{
					if (UNiagaraScript* BoxScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Spawn/Location/BoxLocation.BoxLocation")))
					{
						FNiagaraStackGraphUtilities::AddScriptModuleToStack(BoxScript, *SpawnOut, 1, TEXT("BoxLocation"));
					}
				}
			}
			if (UNiagaraScript* UpdateScript = EmitterData->UpdateScriptProps.Script)
			{
				if (UNiagaraNodeOutput* UpdateOut = FNiagaraEditorUtilities::GetScriptOutputNode(*UpdateScript))
				{
					if (UNiagaraScript* CurlScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Update/Forces/V2/CurlNoiseForce.CurlNoiseForce")))
					{
						FNiagaraStackGraphUtilities::AddScriptModuleToStack(CurlScript, *UpdateOut, 0, TEXT("EmberCurl"));
					}
				}
			}

			auto FindMod = [](UNiagaraScript* Script, const TCHAR* Substr) -> UNiagaraNodeFunctionCall*
			{
				if (!Script) return nullptr;
				UNiagaraScriptSource* Src = Cast<UNiagaraScriptSource>(Script->GetLatestSource());
				if (!Src || !Src->NodeGraph) return nullptr;
				TArray<UNiagaraNodeFunctionCall*> ModNodes;
				Src->NodeGraph->GetNodesOfClass<UNiagaraNodeFunctionCall>(ModNodes);
				for (UNiagaraNodeFunctionCall* N : ModNodes)
				{
					if (N->GetFunctionName().Contains(Substr, ESearchCase::IgnoreCase)) return N;
				}
				return nullptr;
			};

			auto GetInputBySubstr = [&](UNiagaraNodeFunctionCall* Node, ENiagaraScriptUsage Usage, const TCHAR* Substr, const FNiagaraTypeDefinition& TypeDef, FNiagaraVariable& OutVar) -> bool
			{
				if (!Node) return false;
				TArray<FNiagaraVariable> Inputs;
				FCompileConstantResolver ConstResolver(
					FVersionedNiagaraEmitter(Handle.GetInstance().Emitter, EmitterData->Version.VersionGuid), Usage);
				FNiagaraStackGraphUtilities::GetStackFunctionInputs(
					*Node, Inputs, ConstResolver,
					FNiagaraStackGraphUtilities::ENiagaraGetStackFunctionInputPinsOptions::ModuleInputsOnly, true);
				for (const FNiagaraVariable& V : Inputs)
				{
					if (V.GetType() == TypeDef && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						OutVar = V;
						return true;
					}
				}
				return false;
			};

			UNiagaraScript* MulFloatScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/DynamicInputs/Multiply/Multiply_Float.Multiply_Float"));
			UNiagaraScript* MulVec2FloatScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/DynamicInputs/Multiply/Multiply_Vector2D_ByFloat.Multiply_Vector2D_ByFloat"));

			if (UNiagaraNodeFunctionCall* SpawnRateNode = FindMod(EmitterData->EmitterUpdateScriptProps.Script, TEXT("SpawnRate")))
			{
				FNiagaraVariable SRVar;
				if (MulFloatScript && GetInputBySubstr(SpawnRateNode, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("SpawnRate"), FNiagaraTypeDefinition::GetFloatDef(), SRVar))
				{
					FNiagaraParameterHandle AliasedH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(SRVar.GetName()), SpawnRateNode);
					UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*SpawnRateNode, AliasedH, SRVar.GetType(), FGuid(), FGuid());
					UNiagaraNodeFunctionCall* DynMulNode = nullptr;
					FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(OverridePin, MulFloatScript, DynMulNode);
					if (DynMulNode)
					{
						FNiagaraVariable AVar;
						if (GetInputBySubstr(DynMulNode, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("A"), FNiagaraTypeDefinition::GetFloatDef(), AVar))
						{
							FNiagaraParameterHandle AH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(AVar.GetName()), DynMulNode);
							UEdGraphPin& APin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*DynMulNode, AH, AVar.GetType(), FGuid(), FGuid());
							FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(APin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.SpawnRateScale")), KnownUserParams);
						}
					}
				}
			}

			if (UNiagaraNodeFunctionCall* InitNode = FindMod(EmitterData->SpawnScriptProps.Script, TEXT("InitializeParticle")))
			{
				FNiagaraVariable ColVar;
				if (GetInputBySubstr(InitNode, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("Color"), FNiagaraTypeDefinition::GetColorDef(), ColVar))
				{
					FNiagaraParameterHandle CH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(ColVar.GetName()), InitNode);
					UEdGraphPin& CPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*InitNode, CH, ColVar.GetType(), FGuid(), FGuid());
					FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(CPin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.TintColor")), KnownUserParams);
				}
			}

			if (UNiagaraNodeFunctionCall* ScaleSizeNode = FindMod(EmitterData->UpdateScriptProps.Script, TEXT("ScaleSpriteSize")))
			{
				FNiagaraVariable SizeVar;
				if (MulVec2FloatScript && GetInputBySubstr(ScaleSizeNode, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("Initial Sprite Size"), FNiagaraTypeDefinition::GetVec2Def(), SizeVar))
				{
					FNiagaraParameterHandle SH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(SizeVar.GetName()), ScaleSizeNode);
					UEdGraphPin& SPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*ScaleSizeNode, SH, SizeVar.GetType(), FGuid(), FGuid());
					UNiagaraNodeFunctionCall* DynMulSize = nullptr;
					FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(SPin, MulVec2FloatScript, DynMulSize);
					if (DynMulSize)
					{
						FNiagaraVariable FltVar;
						if (GetInputBySubstr(DynMulSize, ENiagaraScriptUsage::ParticleUpdateScript, TEXT(""), FNiagaraTypeDefinition::GetFloatDef(), FltVar))
						{
							FNiagaraParameterHandle FH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(FltVar.GetName()), DynMulSize);
							UEdGraphPin& FPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*DynMulSize, FH, FltVar.GetType(), FGuid(), FGuid());
							FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(FPin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.GradeScale")), KnownUserParams);
						}
					}
				}
			}

			NiagaraSys->RequestCompile(false);
			NiagaraSys->WaitForCompilationComplete(false, false);

			auto SetRapidFloat = [&](UNiagaraScript* Script, const TCHAR* Substr, float Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetFloatDef() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<float>(Val, V);
					}
				}
			};
			auto SetRapidVec = [&](UNiagaraScript* Script, const TCHAR* Substr, const FVector3f& Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetVec3Def() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<FVector3f>(Val, V);
					}
				}
			};
			auto SetRapidVec2 = [&](UNiagaraScript* Script, const TCHAR* Substr, const FVector2f& Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetVec2Def() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<FVector2f>(Val, V);
					}
				}
			};

			SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT(".SpawnRate"), 22.0f);
			SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Multiply_Float"), 22.0f);
			SetRapidVec(EmitterData->SpawnScriptProps.Script, TEXT("Box Size"), FVector3f(5.0f, 5.0f, 36.0f));
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Uniform Sprite Size Min"), 2.0f);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Uniform Sprite Size Max"), 4.2f);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime Min"), 0.35f);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime Max"), 0.65f);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("RandomRangeFloat.Minimum"), 6.0f);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("RandomRangeFloat.Maximum"), 22.0f);
			SetRapidVec(EmitterData->SpawnScriptProps.Script, TEXT("AddVelocity.Velocity"), FVector3f(0.0f, 0.0f, 28.0f));
			SetRapidVec2(EmitterData->UpdateScriptProps.Script, TEXT("Initial Sprite Size"), FVector2f(1.0f, 1.0f));
			SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Drag.Drag"), 0.65f);
			SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Noise Strength"), 22.0f);
			UE_LOG(LogRanV420Bake, Display, TEXT("[M2] NS_Ran_WeaponAuraEmbers bLocalSpace=%d"), EmitterData->bLocalSpace ? 1 : 0);
		}

		NiagaraSys->RequestCompile(false);
		NiagaraSys->WaitForCompilationComplete(false, false);
		SaveAssetPackage(NiagaraSys, false);
		UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Baked /Game/RanEffects/Niagara/NS_Ran_WeaponAuraEmbers."));
	}

	static int32 BakeM2BlenderHeroImports(bool bDryRun)
	{
		const FString BlenderM2Dir = FPaths::ProjectSavedDir() / TEXT("BlenderExports/M2");
		if (!FPaths::DirectoryExists(BlenderM2Dir))
		{
			UE_LOG(LogRanV420Bake, Display, TEXT("[M2] No %s directory yet; skipping Blender M2 mesh imports."), *BlenderM2Dir);
			return 0;
		}

		TArray<FString> MeshFiles;
		IFileManager::Get().FindFilesRecursive(MeshFiles, *BlenderM2Dir, TEXT("*.fbx"), true, false, false);
		if (MeshFiles.Num() == 0)
		{
			IFileManager::Get().FindFilesRecursive(MeshFiles, *BlenderM2Dir, TEXT("*.glb"), true, false, false);
		}
		if (MeshFiles.Num() == 0)
		{
			UE_LOG(LogRanV420Bake, Display, TEXT("[M2] No .fbx/.glb exports found in %s yet."), *BlenderM2Dir);
			return 0;
		}

		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();

		UMaterial* ArmorPbrMat = LoadObject<UMaterial>(nullptr, TEXT("/Game/RanChars/M_RanChar_Armor_PBR.M_RanChar_Armor_PBR"));

		// Dedicated StaticMesh PBR master (/Game/RanEffects/M_RanHeroProp_PBR) duplicated from M_RanChar_Armor_PBR
		// so Pedestal & Hero Weapon StaticMeshes never share a SkeletalMesh-only master.
		UMaterial* PropPbrMat = LoadObject<UMaterial>(nullptr, TEXT("/Game/RanEffects/M_RanHeroProp_PBR.M_RanHeroProp_PBR"));
		if (!PropPbrMat && !bDryRun && ArmorPbrMat)
		{
			PropPbrMat = Cast<UMaterial>(AssetTools.DuplicateAsset(TEXT("M_RanHeroProp_PBR"), TEXT("/Game/RanEffects"), ArmorPbrMat));
			if (PropPbrMat)
			{
				PropPbrMat->Modify();
				PropPbrMat->bUsedWithSkeletalMesh = false;
				PropPbrMat->bUsedWithStaticLighting = true;
				UMaterialEditingLibrary::RecompileMaterial(PropPbrMat);
				FAssetRegistryModule::AssetCreated(PropPbrMat);
				SaveAssetPackage(PropPbrMat, false);
				UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Created /Game/RanEffects/M_RanHeroProp_PBR for Hero StaticMeshes."));
			}
		}
		if (!PropPbrMat)
		{
			PropPbrMat = ArmorPbrMat;
		}

		// Collect all non-.fbm PNGs under Saved/BlenderExports/M2 once
		TArray<FString> AllPngs;
		IFileManager::Get().FindFilesRecursive(AllPngs, *BlenderM2Dir, TEXT("*.png"), true, false, false);
		TArray<FString> RootPngs;
		for (const FString& P : AllPngs)
		{
			if (!P.Contains(TEXT(".fbm"), ESearchCase::IgnoreCase))
			{
				RootPngs.Add(P);
			}
		}
		if (RootPngs.Num() == 0)
		{
			RootPngs = MoveTemp(AllPngs);
		}

		auto NormalizeMatchToken = [](const FString& Raw) -> FString
		{
			FString S = Raw.ToLower();
			if (S.StartsWith(TEXT("skm_"))) S.RightChopInline(4);
			else if (S.StartsWith(TEXT("sm_"))) S.RightChopInline(3);
			else if (S.StartsWith(TEXT("t_"))) S.RightChopInline(2);
			if (S.EndsWith(TEXT("_hero"))) S.LeftChopInline(5);
			return S;
		};

		auto ImportAndBuildPbrMI = [&](
			const TArray<FString>& StemHints,
			const FString& DestTexFolder,
			const FString& DestMiFolder,
			const FString& MiName,
			UMaterial* ParentMat) -> UMaterialInstanceConstant*
		{
			auto FindMap = [&](const TCHAR* Suffix) -> FString
			{
				for (const FString& RawHint : StemHints)
				{
					const FString NormHint = NormalizeMatchToken(RawHint);
					for (const FString& P : RootPngs)
					{
						const FString Base = FPaths::GetBaseFilename(P).ToLower();
						if (!Base.EndsWith(Suffix, ESearchCase::IgnoreCase)) continue;
						FString BaseNoSuf = Base;
						BaseNoSuf.LeftChopInline(FCString::Strlen(Suffix));
						const FString NormBase = NormalizeMatchToken(BaseNoSuf);
						if (NormBase == NormHint || BaseNoSuf == RawHint.ToLower())
						{
							return P;
						}
					}
					for (const FString& P : RootPngs)
					{
						const FString Base = FPaths::GetBaseFilename(P).ToLower();
						if (!Base.EndsWith(Suffix, ESearchCase::IgnoreCase)) continue;
						FString BaseNoSuf = Base;
						BaseNoSuf.LeftChopInline(FCString::Strlen(Suffix));
						const FString NormBase = NormalizeMatchToken(BaseNoSuf);
						if (!NormHint.IsEmpty() && NormBase.Contains(NormHint))
						{
							return P;
						}
					}
				}
				return FString();
			};

			const FString PathBC = FindMap(TEXT("_bc"));
			const FString PathN = FindMap(TEXT("_n"));
			const FString PathORM = FindMap(TEXT("_orm"));
			if (PathBC.IsEmpty() && PathN.IsEmpty() && PathORM.IsEmpty())
			{
				UE_LOG(LogRanV420Bake, Warning, TEXT("[M2] No matching _BC/_N/_ORM PNGs found for MI=%s (hints=%d)"), *MiName, StemHints.Num());
				return nullptr;
			}

			UTexture2D* TexBC = !PathBC.IsEmpty() ? ImportPngTexture2D(PathBC, DestTexFolder / FPaths::GetBaseFilename(PathBC), FPaths::GetBaseFilename(PathBC), true, TC_Default, TA_Clamp, bDryRun) : nullptr;
			UTexture2D* TexN = !PathN.IsEmpty() ? ImportPngTexture2D(PathN, DestTexFolder / FPaths::GetBaseFilename(PathN), FPaths::GetBaseFilename(PathN), false, TC_Normalmap, TA_Clamp, bDryRun) : nullptr;
			UTexture2D* TexORM = !PathORM.IsEmpty() ? ImportPngTexture2D(PathORM, DestTexFolder / FPaths::GetBaseFilename(PathORM), FPaths::GetBaseFilename(PathORM), false, TC_Masks, TA_Clamp, bDryRun) : nullptr;

			if (bDryRun || !ParentMat) return nullptr;
			bool bMiCreated = false;
			UMaterialInstanceConstant* MI = CreateOrLoadPackageAsset<UMaterialInstanceConstant>(DestMiFolder / MiName, MiName, bMiCreated);
			if (MI)
			{
				MI->Modify();
				MI->SetParentEditorOnly(ParentMat);
				if (TexBC) MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColorTex")), TexBC);
				if (TexN)
				{
					MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("NormalTex")), TexN);
					MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseNormalMap")), 1.0f);
				}
				if (TexORM)
				{
					MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MaskTex")), TexORM);
					MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseOrmMask")), 1.0f);
				}
				MI->PostEditChange();
				SaveAssetPackage(MI, false);
			}
			return MI;
		};

		auto FindExistingCrowSkeleton = [&](const FString& BossStem) -> USkeleton*
		{
			const TArray<FString> Candidates = {
				FString::Printf(TEXT("/Game/RanChars/CrowsRigged/SKM_CrowMxf_%s/SKM_CrowMxf_%s/SkeletalMeshes/SKM_CrowMxf_%s_Skeleton.SKM_CrowMxf_%s_Skeleton"), *BossStem, *BossStem, *BossStem, *BossStem),
				FString::Printf(TEXT("/Game/RanChars/CrowsRigged/SKM_Crow_%s/SKM_Crow_%s/SkeletalMeshes/SKM_Crow_%s_Skeleton.SKM_Crow_%s_Skeleton"), *BossStem, *BossStem, *BossStem, *BossStem),
				FString::Printf(TEXT("/Game/RanChars/CrowsRigged/SKM_CrowMxf_%s_Skeleton.SKM_CrowMxf_%s_Skeleton"), *BossStem, *BossStem)
			};
			for (const FString& Cand : Candidates)
			{
				if (USkeleton* Skel = LoadObject<USkeleton>(nullptr, *Cand))
				{
					return Skel;
				}
			}
			TArray<FAssetData> RigAssets;
			AR.GetAssetsByPath(TEXT("/Game/RanChars/CrowsRigged"), RigAssets, true);
			for (const FAssetData& AD : RigAssets)
			{
				if (AD.AssetClassPath.GetAssetName() == TEXT("Skeleton") && AD.AssetName.ToString().Contains(BossStem, ESearchCase::IgnoreCase))
				{
					if (USkeleton* Skel = Cast<USkeleton>(AD.GetAsset()))
					{
						return Skel;
					}
				}
			}
			return nullptr;
		};

		int32 ImportedCount = 0;
		for (const FString& File : MeshFiles)
		{
			const FString BaseName = FPaths::GetBaseFilename(File);
			const FString Lower = BaseName.ToLower();

			// Skip animation-only files and _LOD1 helper exports in primary mesh loop
			if (Lower.EndsWith(TEXT("_idle")) || Lower.EndsWith(TEXT("_walk")) || Lower.EndsWith(TEXT("_attack"))
				|| Lower.EndsWith(TEXT("_skill")) || Lower.EndsWith(TEXT("_die")) || Lower.EndsWith(TEXT("_lod1"))
				|| Lower.EndsWith(TEXT("_lod2")))
			{
				continue;
			}

			if (Lower.Contains(TEXT("pedestal")))
			{
				if (!bDryRun)
				{
					UFbxImportUI* ImportUI = NewObject<UFbxImportUI>();
					ImportUI->MeshTypeToImport = FBXIT_StaticMesh;
					ImportUI->bImportMesh = true;
					ImportUI->bImportMaterials = true;
					ImportUI->bImportTextures = false;
					ImportUI->StaticMeshImportData->bCombineMeshes = true;

					UAssetImportTask* Task = NewObject<UAssetImportTask>();
					Task->Filename = File;
					Task->DestinationPath = TEXT("/Game/RanChars/Accessories");
					Task->DestinationName = TEXT("SM_RanCharSelect_Pedestal");
					Task->bReplaceExisting = true;
					Task->bAutomated = true;
					Task->bSave = true;
					Task->Options = ImportUI;
					AssetTools.ImportAssetTasks({ Task });

					if (UStaticMesh* PedSM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RanChars/Accessories/SM_RanCharSelect_Pedestal.SM_RanCharSelect_Pedestal")))
					{
						if (UMaterialInstanceConstant* MI = ImportAndBuildPbrMI(
							{ BaseName, TEXT("RanCharSelect_Pedestal") },
							TEXT("/Game/RanChars/Accessories/Textures"),
							TEXT("/Game/RanChars/Accessories"),
							TEXT("MI_RanCharSelect_Pedestal"),
							PropPbrMat))
						{
							PedSM->Modify();
							for (int32 s = 0; s < PedSM->GetStaticMaterials().Num(); ++s)
							{
								PedSM->SetMaterial(s, MI);
							}
							PedSM->PostEditChange();
							SaveAssetPackage(PedSM, false);
						}
						++ImportedCount;
						UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Imported Pedestal -> /Game/RanChars/Accessories/SM_RanCharSelect_Pedestal"));
					}
				}
				continue;
			}

			if (Lower.StartsWith(TEXT("sm_")))
			{
				// Map SM_RanWeapon_<Archetype>_Hero -> SM_RanHeroWeapon_<Archetype>
				FString DestAssetName = BaseName;
				FString ArchetypeToken;
				if (Lower.StartsWith(TEXT("sm_ranweapon_")))
				{
					FString Rem = BaseName.Mid(13);
					if (Rem.EndsWith(TEXT("_Hero"), ESearchCase::IgnoreCase))
					{
						Rem.LeftChopInline(5);
					}
					ArchetypeToken = Rem;
					DestAssetName = FString(TEXT("SM_RanHeroWeapon_")) + Rem;
				}
				else if (Lower.StartsWith(TEXT("sm_ranheroweapon_")))
				{
					FString Rem = BaseName.Mid(17);
					if (Rem.EndsWith(TEXT("_Hero"), ESearchCase::IgnoreCase))
					{
						Rem.LeftChopInline(5);
					}
					ArchetypeToken = Rem;
					DestAssetName = FString(TEXT("SM_RanHeroWeapon_")) + Rem;
				}

				if (!bDryRun)
				{
					UFbxImportUI* ImportUI = NewObject<UFbxImportUI>();
					ImportUI->MeshTypeToImport = FBXIT_StaticMesh;
					ImportUI->bImportMesh = true;
					ImportUI->bImportMaterials = true;
					ImportUI->bImportTextures = false;
					ImportUI->StaticMeshImportData->bCombineMeshes = true;

					UAssetImportTask* Task = NewObject<UAssetImportTask>();
					Task->Filename = File;
					Task->DestinationPath = TEXT("/Game/RanChars/Weapons/Hero");
					Task->DestinationName = DestAssetName;
					Task->bReplaceExisting = true;
					Task->bAutomated = true;
					Task->bSave = true;
					Task->Options = ImportUI;
					AssetTools.ImportAssetTasks({ Task });

					const FString ObjPath = FString::Printf(TEXT("/Game/RanChars/Weapons/Hero/%s.%s"), *DestAssetName, *DestAssetName);
					if (UStaticMesh* WepSM = LoadObject<UStaticMesh>(nullptr, *ObjPath))
					{
						TArray<FString> Hints = { BaseName, DestAssetName };
						if (!ArchetypeToken.IsEmpty())
						{
							Hints.Add(FString(TEXT("T_RanWeapon_")) + ArchetypeToken + TEXT("_Hero"));
							Hints.Add(FString(TEXT("RanWeapon_")) + ArchetypeToken);
						}
						if (UMaterialInstanceConstant* MI = ImportAndBuildPbrMI(
							Hints,
							TEXT("/Game/RanChars/Weapons/Hero/Textures"),
							TEXT("/Game/RanChars/Weapons/Hero"),
							FString(TEXT("MI_")) + DestAssetName,
							PropPbrMat))
						{
							WepSM->Modify();
							for (int32 s = 0; s < WepSM->GetStaticMaterials().Num(); ++s)
							{
								WepSM->SetMaterial(s, MI);
							}
							WepSM->PostEditChange();
							SaveAssetPackage(WepSM, false);
						}
						++ImportedCount;
						UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Imported Hero Weapon -> %s (slots=%d)"), *ObjPath, WepSM->GetStaticMaterials().Num());
					}
				}
				continue;
			}

			if (Lower.StartsWith(TEXT("skm_")))
			{
				// Hero Boss SkeletalMesh -> /Game/RanChars/BossesHero/<Stem>/SKM_HeroBoss_<Stem>
				FString BossStem = Lower;
				if (BossStem.StartsWith(TEXT("skm_heroboss_"))) BossStem.RightChopInline(13);
				else if (BossStem.StartsWith(TEXT("skm_crowmxf_"))) BossStem.RightChopInline(12);
				else if (BossStem.StartsWith(TEXT("skm_crow_"))) BossStem.RightChopInline(9);
				if (BossStem.EndsWith(TEXT("_hero"))) BossStem.LeftChopInline(5);

				const FString DestAssetName = FString::Printf(TEXT("SKM_HeroBoss_%s"), *BossStem);
				const FString DestDir = FString::Printf(TEXT("/Game/RanChars/BossesHero/%s"), *BossStem);

				if (!bDryRun)
				{
					USkeleton* ExistingSkel = FindExistingCrowSkeleton(BossStem);

					UFbxImportUI* ImportUI = NewObject<UFbxImportUI>();
					ImportUI->MeshTypeToImport = FBXIT_SkeletalMesh;
					ImportUI->bImportMesh = true;
					ImportUI->bImportMaterials = true;
					ImportUI->bImportTextures = false;
					if (ExistingSkel)
					{
						ImportUI->Skeleton = ExistingSkel;
						ImportUI->bImportAnimations = false;
						UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Reusing existing USkeleton %s for %s"), *ExistingSkel->GetPathName(), *DestAssetName);
					}
					else
					{
						ImportUI->bImportAnimations = true;
					}

					UAssetImportTask* Task = NewObject<UAssetImportTask>();
					Task->Filename = File;
					Task->DestinationPath = DestDir;
					Task->DestinationName = DestAssetName;
					Task->bReplaceExisting = true;
					Task->bAutomated = true;
					Task->bSave = true;
					Task->Options = ImportUI;
					AssetTools.ImportAssetTasks({ Task });

					const FString ObjPath = FString::Printf(TEXT("%s/%s.%s"), *DestDir, *DestAssetName, *DestAssetName);
					if (USkeletalMesh* BossSM = LoadObject<USkeletalMesh>(nullptr, *ObjPath))
					{
						FString ShortBossKey = BossStem;
						ShortBossKey.ReplaceInline(TEXT("s_gum_"), TEXT("gum_"));
						ShortBossKey.ReplaceInline(TEXT("s_mob_event_"), TEXT(""));
						ShortBossKey.ReplaceInline(TEXT("s_mob_boss_"), TEXT(""));
						ShortBossKey.ReplaceInline(TEXT("mob_boss_"), TEXT(""));
						const FString BossNoUnderscore = ShortBossKey.Replace(TEXT("_"), TEXT(""));
						const FString CompactBossKey = BossNoUnderscore.Replace(TEXT("boss"), TEXT(""));

						BossSM->Modify();
						TArray<FSkeletalMaterial>& Mats = BossSM->GetMaterials();
						int32 BoundSlots = 0;
						for (int32 SlotIdx = 0; SlotIdx < Mats.Num(); ++SlotIdx)
						{
							FSkeletalMaterial& MatSlot = Mats[SlotIdx];
							FString SlotStr = MatSlot.MaterialSlotName.ToString().ToLower();
							if (MatSlot.MaterialInterface)
							{
								SlotStr += TEXT(" ") + MatSlot.MaterialInterface->GetName().ToLower();
							}

							TArray<FString> SlotHints;
							FString SlotSuffix = FString::Printf(TEXT("Slot%d"), SlotIdx);
							if (SlotStr.Contains(TEXT("hair")))
							{
								SlotSuffix = TEXT("Hair");
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s_Hair"), *BossNoUnderscore));
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s_Hair"), *CompactBossKey));
								SlotHints.Add(FString::Printf(TEXT("%s_hair"), *ShortBossKey));
								SlotHints.Add(TEXT("_hair"));
							}
							else if (SlotStr.Contains(TEXT("amor")) || SlotStr.Contains(TEXT("armor")))
							{
								SlotSuffix = TEXT("Armor");
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s_Armor"), *BossNoUnderscore));
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s_Armor"), *CompactBossKey));
								SlotHints.Add(FString::Printf(TEXT("%s_armor"), *ShortBossKey));
								SlotHints.Add(TEXT("_armor"));
							}
							else if (SlotStr.Contains(TEXT("cane")) || SlotStr.Contains(TEXT("weapon")))
							{
								SlotSuffix = TEXT("Weapon");
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s_Cane"), *BossNoUnderscore));
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s_Weapon"), *BossNoUnderscore));
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s_Cane"), *CompactBossKey));
								SlotHints.Add(TEXT("_cane"));
							}
							else
							{
								SlotSuffix = TEXT("Body");
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s_Body"), *BossNoUnderscore));
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s_Body"), *CompactBossKey));
								SlotHints.Add(FString::Printf(TEXT("%s_body"), *ShortBossKey));
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s"), *BossNoUnderscore));
								SlotHints.Add(FString::Printf(TEXT("T_Boss_%s"), *CompactBossKey));
								SlotHints.Add(BossStem);
								SlotHints.Add(ShortBossKey);
								SlotHints.Add(TEXT("_body"));
							}

							const FString MiName = FString::Printf(TEXT("MI_%s_%s"), *DestAssetName, *SlotSuffix);
							if (UMaterialInstanceConstant* MI = ImportAndBuildPbrMI(
								SlotHints,
								DestDir / TEXT("Textures"),
								DestDir,
								MiName,
								ArmorPbrMat))
							{
								MatSlot.MaterialInterface = MI;
								++BoundSlots;
							}
						}
						BossSM->PostEditChange();
						SaveAssetPackage(BossSM, false);
						++ImportedCount;
						UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Imported Hero Boss -> %s (BoundSlots=%d/%d)"), *ObjPath, BoundSlots, Mats.Num());
					}
				}
			}
		}

		UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Imported %d Blender M2 Hero mesh assets from %s."), ImportedCount, *BlenderM2Dir);
		return ImportedCount;
	}

	static void DumpBossRefSkelJson()
	{
		auto SerializeSkelMesh = [](USkeletalMesh* SM) -> TSharedPtr<FJsonObject>
		{
			if (!SM) return nullptr;
			TSharedPtr<FJsonObject> Obj = MakeShared<FJsonObject>();
			Obj->SetStringField(TEXT("asset_path"), SM->GetPathName());

			const FBoxSphereBounds B = SM->GetBounds();
			TSharedPtr<FJsonObject> BoundsObj = MakeShared<FJsonObject>();
			auto MakeVecArr = [](const FVector& V)
			{
				TArray<TSharedPtr<FJsonValue>> Arr;
				Arr.Add(MakeShared<FJsonValueNumber>(V.X));
				Arr.Add(MakeShared<FJsonValueNumber>(V.Y));
				Arr.Add(MakeShared<FJsonValueNumber>(V.Z));
				return Arr;
			};
			BoundsObj->SetArrayField(TEXT("origin"), MakeVecArr(B.Origin));
			BoundsObj->SetArrayField(TEXT("box_extent"), MakeVecArr(B.BoxExtent));
			Obj->SetObjectField(TEXT("bounds"), BoundsObj);

			const FReferenceSkeleton& RefSkel = SM->GetRefSkeleton();
			const TArray<FMeshBoneInfo>& BoneInfos = RefSkel.GetRawRefBoneInfo();
			const TArray<FTransform>& BonePoses = RefSkel.GetRawRefBonePose();

			TArray<TSharedPtr<FJsonValue>> BoneArr;
			for (int32 i = 0; i < BoneInfos.Num(); ++i)
			{
				TSharedPtr<FJsonObject> BObj = MakeShared<FJsonObject>();
				BObj->SetNumberField(TEXT("index"), i);
				BObj->SetStringField(TEXT("name"), BoneInfos[i].Name.ToString());
				BObj->SetNumberField(TEXT("parent_index"), BoneInfos[i].ParentIndex);

				const FTransform T = BonePoses.IsValidIndex(i) ? BonePoses[i] : FTransform::Identity;
				const FVector Loc = T.GetLocation();
				const FQuat Rot = T.GetRotation();
				const FVector Scale = T.GetScale3D();

				BObj->SetArrayField(TEXT("location"), MakeVecArr(Loc));
				TArray<TSharedPtr<FJsonValue>> QArr;
				QArr.Add(MakeShared<FJsonValueNumber>(Rot.X));
				QArr.Add(MakeShared<FJsonValueNumber>(Rot.Y));
				QArr.Add(MakeShared<FJsonValueNumber>(Rot.Z));
				QArr.Add(MakeShared<FJsonValueNumber>(Rot.W));
				BObj->SetArrayField(TEXT("rotation_xyzw"), QArr);
				BObj->SetArrayField(TEXT("scale"), MakeVecArr(Scale));
				BoneArr.Add(MakeShared<FJsonValueObject>(BObj));
			}
			Obj->SetArrayField(TEXT("bones"), BoneArr);
			return Obj;
		};

		TSharedPtr<FJsonObject> RootObj = MakeShared<FJsonObject>();
		if (USkeletalMesh* CrowSM = LoadObject<USkeletalMesh>(nullptr,
			TEXT("/Game/RanChars/CrowsRigged/SKM_CrowMxf_s_gum_boss01/SKM_CrowMxf_s_gum_boss01/SkeletalMeshes/SKM_CrowMxf_s_gum_boss01.SKM_CrowMxf_s_gum_boss01")))
		{
			if (TSharedPtr<FJsonObject> CrowObj = SerializeSkelMesh(CrowSM))
			{
				RootObj->SetObjectField(TEXT("crow_mxf"), CrowObj);
			}
		}
		if (USkeletalMesh* HeroSM = LoadObject<USkeletalMesh>(nullptr,
			TEXT("/Game/RanChars/BossesHero/s_gum_boss01/SKM_HeroBoss_s_gum_boss01.SKM_HeroBoss_s_gum_boss01")))
		{
			if (TSharedPtr<FJsonObject> HeroObj = SerializeSkelMesh(HeroSM))
			{
				RootObj->SetObjectField(TEXT("hero_boss"), HeroObj);
			}
		}

		const FString OutPath = FPaths::ProjectSavedDir() / TEXT("BlenderExports/M2/s_gum_boss01_refskel.json");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutPath), true);
		FString OutJson;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutJson);
		if (FJsonSerializer::Serialize(RootObj.ToSharedRef(), Writer))
		{
			FFileHelper::SaveStringToFile(OutJson, *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			UE_LOG(LogRanV420Bake, Display, TEXT("[M2] Dumped boss RefSkeleton JSON -> %s"), *OutPath);
		}
	}

	static void DumpBossGroupRefSkelsJson()
	{
		auto SerializeSkelMesh = [](USkeletalMesh* SM) -> TSharedPtr<FJsonObject>
		{
			if (!SM) return nullptr;
			TSharedPtr<FJsonObject> Obj = MakeShared<FJsonObject>();
			Obj->SetStringField(TEXT("asset_path"), SM->GetPathName());

			const FBoxSphereBounds B = SM->GetBounds();
			TSharedPtr<FJsonObject> BoundsObj = MakeShared<FJsonObject>();
			auto MakeVecArr = [](const FVector& V)
			{
				TArray<TSharedPtr<FJsonValue>> Arr;
				Arr.Add(MakeShared<FJsonValueNumber>(V.X));
				Arr.Add(MakeShared<FJsonValueNumber>(V.Y));
				Arr.Add(MakeShared<FJsonValueNumber>(V.Z));
				return Arr;
			};
			BoundsObj->SetArrayField(TEXT("origin"), MakeVecArr(B.Origin));
			BoundsObj->SetArrayField(TEXT("box_extent"), MakeVecArr(B.BoxExtent));
			Obj->SetObjectField(TEXT("bounds"), BoundsObj);

			const FReferenceSkeleton& RefSkel = SM->GetRefSkeleton();
			const TArray<FMeshBoneInfo>& BoneInfos = RefSkel.GetRawRefBoneInfo();
			const TArray<FTransform>& BonePoses = RefSkel.GetRawRefBonePose();

			TArray<TSharedPtr<FJsonValue>> BoneArr;
			for (int32 i = 0; i < BoneInfos.Num(); ++i)
			{
				TSharedPtr<FJsonObject> BObj = MakeShared<FJsonObject>();
				BObj->SetNumberField(TEXT("index"), i);
				BObj->SetStringField(TEXT("name"), BoneInfos[i].Name.ToString());
				BObj->SetNumberField(TEXT("parent_index"), BoneInfos[i].ParentIndex);

				const FTransform T = BonePoses.IsValidIndex(i) ? BonePoses[i] : FTransform::Identity;
				const FVector Loc = T.GetLocation();
				const FQuat Rot = T.GetRotation();
				const FVector Scale = T.GetScale3D();

				BObj->SetArrayField(TEXT("location"), MakeVecArr(Loc));
				TArray<TSharedPtr<FJsonValue>> QArr;
				QArr.Add(MakeShared<FJsonValueNumber>(Rot.X));
				QArr.Add(MakeShared<FJsonValueNumber>(Rot.Y));
				QArr.Add(MakeShared<FJsonValueNumber>(Rot.Z));
				QArr.Add(MakeShared<FJsonValueNumber>(Rot.W));
				BObj->SetArrayField(TEXT("rotation_xyzw"), QArr);
				BObj->SetArrayField(TEXT("scale"), MakeVecArr(Scale));
				BoneArr.Add(MakeShared<FJsonValueObject>(BObj));
			}
			Obj->SetArrayField(TEXT("bones"), BoneArr);
			return Obj;
		};

		struct FBossTarget
		{
			const TCHAR* Stem;
			const TCHAR* AssetPath;
		};
		static const FBossTarget BossTargets[3] = {
			{
				TEXT("s_mob_boss_goldloaner"),
				TEXT("/Game/RanChars/CrowsRigged/SKM_CrowMxf_s_mob_boss_goldloaner/SKM_CrowMxf_s_mob_boss_goldloaner/SkeletalMeshes/SKM_CrowMxf_s_mob_boss_goldloaner.SKM_CrowMxf_s_mob_boss_goldloaner")
			},
			{
				TEXT("s_mob_event_jokerboss"),
				TEXT("/Game/RanChars/CrowsRigged/SKM_CrowMxf_s_mob_event_jokerboss/SKM_CrowMxf_s_mob_event_jokerboss/SkeletalMeshes/SKM_CrowMxf_s_mob_event_jokerboss.SKM_CrowMxf_s_mob_event_jokerboss")
			},
			{
				TEXT("mob_boss_scarface"),
				TEXT("/Game/RanChars/CrowsRigged/SKM_Crow_mob_boss_scarface/SKM_Crow_mob_boss_scarface/SkeletalMeshes/SKM_Crow_mob_boss_scarface.SKM_Crow_mob_boss_scarface")
			}
		};

		TSharedPtr<FJsonObject> RootObj = MakeShared<FJsonObject>();
		int32 DumpedCount = 0;
		for (const FBossTarget& Target : BossTargets)
		{
			if (USkeletalMesh* CrowSM = LoadObject<USkeletalMesh>(nullptr, Target.AssetPath))
			{
				if (TSharedPtr<FJsonObject> CrowObj = SerializeSkelMesh(CrowSM))
				{
					RootObj->SetObjectField(Target.Stem, CrowObj);
					++DumpedCount;
				}
			}
			else
			{
				UE_LOG(LogRanV420Bake, Warning, TEXT("[DumpBossRefSkels] Could not load %s"), Target.AssetPath);
			}
		}

		const FString OutPath = FPaths::ProjectSavedDir() / TEXT("BlenderExports/M2/boss_group_refskels.json");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutPath), true);
		FString OutJson;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutJson);
		if (FJsonSerializer::Serialize(RootObj.ToSharedRef(), Writer))
		{
			FFileHelper::SaveStringToFile(OutJson, *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			UE_LOG(LogRanV420Bake, Display, TEXT("[DumpBossRefSkels] Dumped %d/3 boss RefSkeletons -> %s"), DumpedCount, *OutPath);
		}
	}

	// =========================================================================
	// Milestone 3 (Phase 4, Pillar 6): Combat VFX, Weapon Trails,
	// Ground Impact Decals & Uniform Skeletal Hit Flash Overlay
	// =========================================================================
	static void BakeM3HitFlashOverlayMaterial(bool bDryRun)
	{
		bool bCreated = false;
		UMaterial* Mat = CreateOrLoadPackageAsset<UMaterial>(
			TEXT("/Game/RanEffects/M_RanHitFlash_Overlay"), TEXT("M_RanHitFlash_Overlay"), bCreated);
		if (!Mat || bDryRun) return;

		Mat->Modify();
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
		Mat->MaterialDomain = MD_Surface;
		Mat->BlendMode = BLEND_Translucent;
		Mat->SetShadingModel(MSM_Unlit);
		Mat->TwoSided = true;
		Mat->bUsedWithSkeletalMesh = true;
		Mat->bUsedWithStaticLighting = true;

		auto* AlphaParam = Cast<UMaterialExpressionScalarParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -680, 140));
		AlphaParam->ParameterName = TEXT("HitFlashAlpha");
		AlphaParam->DefaultValue = 0.0f;

		auto* ColorParam = Cast<UMaterialExpressionVectorParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionVectorParameter::StaticClass(), -680, -240));
		ColorParam->ParameterName = TEXT("HitFlashColor");
		ColorParam->DefaultValue = FLinearColor(1.0f, 0.42f, 0.28f, 1.0f);

		auto* FresnelN = Cast<UMaterialExpressionFresnel>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionFresnel::StaticClass(), -680, -40));
		FresnelN->Exponent = 1.6f;
		FresnelN->BaseReflectFraction = 0.08f;

		auto* RimBoostC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -680, 60));
		RimBoostC->R = 2.8f;
		auto* RimMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -480, -20);
		ConnectExprChecked(FresnelN, TEXT(""), RimMul, TEXT("A"));
		ConnectExprChecked(RimBoostC, TEXT(""), RimMul, TEXT("B"));

		auto* CoreC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -480, -110));
		CoreC->R = 1.6f;
		auto* EmissiveGain = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -320, -60);
		ConnectExprChecked(CoreC, TEXT(""), EmissiveGain, TEXT("A"));
		ConnectExprChecked(RimMul, TEXT(""), EmissiveGain, TEXT("B"));

		auto* ColorScaled = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -160, -160);
		ConnectExprChecked(ColorParam, TEXT("RGB"), ColorScaled, TEXT("A"));
		ConnectExprChecked(EmissiveGain, TEXT(""), ColorScaled, TEXT("B"));

		auto* EmissiveOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 20, -100);
		ConnectExprChecked(ColorScaled, TEXT(""), EmissiveOut, TEXT("A"));
		ConnectExprChecked(AlphaParam, TEXT(""), EmissiveOut, TEXT("B"));

		auto* OpCoreC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -480, 220));
		OpCoreC->R = 0.32f;
		auto* OpRimScaleC = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), -480, 310));
		OpRimScaleC->R = 0.56f;
		auto* OpRim = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -320, 270);
		ConnectExprChecked(FresnelN, TEXT(""), OpRim, TEXT("A"));
		ConnectExprChecked(OpRimScaleC, TEXT(""), OpRim, TEXT("B"));
		auto* OpMask = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -160, 240);
		ConnectExprChecked(OpCoreC, TEXT(""), OpMask, TEXT("A"));
		ConnectExprChecked(OpRim, TEXT(""), OpMask, TEXT("B"));

		auto* OpMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 0, 180);
		ConnectExprChecked(OpMask, TEXT(""), OpMul, TEXT("A"));
		ConnectExprChecked(AlphaParam, TEXT(""), OpMul, TEXT("B"));
		auto* OpOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSaturate::StaticClass(), 150, 180);
		ConnectExprChecked(OpMul, TEXT(""), OpOut, TEXT(""));

		ConnectPropChecked(EmissiveOut, TEXT(""), EMaterialProperty::MP_EmissiveColor);
		ConnectPropChecked(OpOut, TEXT(""), EMaterialProperty::MP_Opacity);

		TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(Mat);
		for (const FString& Err : Errors)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("[M3] Material compile error on M_RanHitFlash_Overlay: %s"), *Err);
		}
		SaveAssetPackage(Mat, false);
		UE_LOG(LogRanV420Bake, Display, TEXT("[M3] Baked /Game/RanEffects/M_RanHitFlash_Overlay (SkeletalMesh Overlay)."));
	}

	static void BakeM3ImpactDecalMaterials(bool bDryRun)
	{
		if (bDryRun) return;

		struct FImpactDecalDef
		{
			const TCHAR* Name;
			const TCHAR* TexName;
			FLinearColor CoreColor;
			FLinearColor EdgeColor;
			int32 PatternKind; // 0=FireScorch, 1=IceFrost, 2=LightningArc, 3=PoisonPool, 4=SlashGash
		};
		static const FImpactDecalDef Decals[5] = {
			{ TEXT("M_RanImpactDecal_Fire"),      TEXT("T_RanImpactDecal_Fire"),      FLinearColor(0.95f, 0.30f, 0.04f), FLinearColor(0.06f, 0.03f, 0.02f), 0 },
			{ TEXT("M_RanImpactDecal_Ice"),       TEXT("T_RanImpactDecal_Ice"),       FLinearColor(0.55f, 0.92f, 1.00f), FLinearColor(0.16f, 0.45f, 0.72f), 1 },
			{ TEXT("M_RanImpactDecal_Lightning"), TEXT("T_RanImpactDecal_Lightning"), FLinearColor(0.62f, 0.80f, 1.00f), FLinearColor(0.05f, 0.08f, 0.16f), 2 },
			{ TEXT("M_RanImpactDecal_Poison"),    TEXT("T_RanImpactDecal_Poison"),    FLinearColor(0.26f, 0.96f, 0.34f), FLinearColor(0.06f, 0.24f, 0.08f), 3 },
			{ TEXT("M_RanImpactDecal_Slash"),     TEXT("T_RanImpactDecal_Slash"),     FLinearColor(0.96f, 0.82f, 0.32f), FLinearColor(0.08f, 0.06f, 0.05f), 4 }
		};

		constexpr int32 Sz = 256;
		for (const FImpactDecalDef& D : Decals)
		{
			TArray<FColor> Pixels;
			Pixels.SetNumUninitialized(Sz * Sz);
			for (int32 y = 0; y < Sz; ++y)
			{
				const float V = (static_cast<float>(y) + 0.5f) / Sz * 2.0f - 1.0f;
				for (int32 x = 0; x < Sz; ++x)
				{
					const float U = (static_cast<float>(x) + 0.5f) / Sz * 2.0f - 1.0f;
					const float R = FMath::Sqrt(U * U + V * V);
					const float Angle = FMath::Atan2(V, U);
					const float Noise = TileableFBM(U * 0.5f + 0.5f, V * 0.5f + 0.5f, 6, 3, 710 + D.PatternKind * 97);

					float Pattern = 0.0f;
					float CoreMask = 0.0f;
					if (D.PatternKind == 0) // Fire scorch crater + glowing radial cracks
					{
						const float RadialMask = FMath::Clamp(1.0f - R * (1.05f + 0.35f * (Noise - 0.5f)), 0.0f, 1.0f);
						const float Cracks = FMath::Pow(FMath::Abs(FMath::Sin(Angle * 7.0f + Noise * 5.0f)), 10.0f) * FMath::Clamp(1.0f - R * 1.1f, 0.0f, 1.0f);
						Pattern = FMath::Max(FMath::Pow(RadialMask, 1.4f) * 0.78f, Cracks);
						CoreMask = FMath::Clamp(FMath::Pow(FMath::Max(0.0f, 1.0f - R * 1.6f), 2.0f) * 0.65f + Cracks * 1.2f, 0.0f, 1.0f);
					}
					else if (D.PatternKind == 1) // Ice frost star + crystalline rim
					{
						const float HexSpikes = FMath::Pow(FMath::Abs(FMath::Cos(Angle * 3.0f)), 5.0f) * FMath::Clamp(1.0f - R * 0.98f, 0.0f, 1.0f);
						const float FrostRing = FMath::Clamp(1.0f - FMath::Abs(R - 0.55f) * 4.5f, 0.0f, 1.0f) * (0.5f + 0.5f * Noise);
						Pattern = FMath::Clamp(HexSpikes * 0.85f + FrostRing * 0.75f + FMath::Max(0.0f, 1.0f - R * 1.3f) * 0.45f, 0.0f, 1.0f);
						CoreMask = FMath::Clamp(HexSpikes * 0.8f + FrostRing * 0.9f, 0.0f, 1.0f);
					}
					else if (D.PatternKind == 2) // Lightning arc fractures
					{
						const float Forks = FMath::Pow(FMath::Abs(FMath::Sin(Angle * 9.0f + Noise * 7.5f)), 14.0f) * FMath::Clamp(1.0f - R * 0.95f, 0.0f, 1.0f);
						const float Scorch = FMath::Pow(FMath::Clamp(1.0f - R * 1.25f, 0.0f, 1.0f), 1.8f) * 0.65f;
						Pattern = FMath::Clamp(Scorch + Forks, 0.0f, 1.0f);
						CoreMask = FMath::Clamp(Forks * 1.25f + FMath::Max(0.0f, 1.0f - R * 2.2f) * 0.5f, 0.0f, 1.0f);
					}
					else if (D.PatternKind == 3) // Poison splat / bubbling puddle
					{
						const float Blob = FMath::Clamp(1.0f - R * (1.0f + 0.45f * FMath::Sin(Angle * 5.0f + Noise * 4.0f)), 0.0f, 1.0f);
						const float Bubbles = (Noise > 0.62f) ? (Noise - 0.62f) * 2.5f : 0.0f;
						Pattern = FMath::Clamp(FMath::Pow(Blob, 0.8f) * 0.88f, 0.0f, 1.0f);
						CoreMask = FMath::Clamp(Blob * 0.55f + Bubbles * Blob, 0.0f, 1.0f);
					}
					else // Slash blade gash across ground
					{
						const float RotU = U * 0.7071f - V * 0.7071f;
						const float RotV = U * 0.7071f + V * 0.7071f;
						const float SlashLine = FMath::Clamp(1.0f - FMath::Abs(RotV) * 8.5f, 0.0f, 1.0f) * FMath::Clamp(1.0f - FMath::Abs(RotU) * 1.05f, 0.0f, 1.0f);
						const float Halo = FMath::Pow(FMath::Clamp(1.0f - R * 1.2f, 0.0f, 1.0f), 2.2f) * 0.35f;
						Pattern = FMath::Clamp(SlashLine * 0.95f + Halo, 0.0f, 1.0f);
						CoreMask = FMath::Clamp(SlashLine * 1.1f, 0.0f, 1.0f);
					}

					const float EdgeFade = 1.0f - FMath::SmoothStep(0.62f, 0.94f, R);
					const float FinalAlpha = FMath::Clamp(Pattern * EdgeFade, 0.0f, 1.0f);
					const FLinearColor Col = FMath::Lerp(D.EdgeColor, D.CoreColor, CoreMask);
					FColor OutC = Col.ToFColor(true);
					OutC.A = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(FinalAlpha * 255.0f), 0, 255));
					Pixels[y * Sz + x] = OutC;
				}
			}

			const FString TexPkg = FString::Printf(TEXT("/Game/RanEffects/Decals/%s"), D.TexName);
			UTexture2D* DecalTex = CreateOrUpdateTexture2D(TexPkg, D.TexName, Sz, Sz, Pixels, true, TC_Default, TA_Clamp, false);

			bool bCreated = false;
			const FString MatPkg = FString::Printf(TEXT("/Game/RanEffects/Decals/%s"), D.Name);
			UMaterial* DecalMat = CreateOrLoadPackageAsset<UMaterial>(MatPkg, D.Name, bCreated);
			if (!DecalMat) continue;

			DecalMat->Modify();
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(DecalMat);
			DecalMat->MaterialDomain = MD_DeferredDecal;
			DecalMat->BlendMode = BLEND_Translucent;
			DecalMat->DecalBlendMode = DBM_Translucent;

			auto* TexSample = Cast<UMaterialExpressionTextureSampleParameter2D>(
				UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -600, -60));
			TexSample->ParameterName = TEXT("DecalTex");
			TexSample->Texture = DecalTex;

			auto* TintParam = Cast<UMaterialExpressionVectorParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionVectorParameter::StaticClass(), -600, -240));
			TintParam->ParameterName = TEXT("DecalTint");
			TintParam->DefaultValue = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

			auto* OpacityParam = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionScalarParameter::StaticClass(), -600, 160));
			OpacityParam->ParameterName = TEXT("DecalOpacity");
			OpacityParam->DefaultValue = 0.90f;

			auto* EmissiveBoostC = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionConstant::StaticClass(), -360, -140));
			EmissiveBoostC->R = 1.65f;

			auto* TintedColor = UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionMultiply::StaticClass(), -360, -240);
			ConnectExprChecked(TexSample, TEXT("RGB"), TintedColor, TEXT("A"));
			ConnectExprChecked(TintParam, TEXT("RGB"), TintedColor, TEXT("B"));

			auto* OpOut = UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionMultiply::StaticClass(), -320, 120);
			ConnectExprChecked(TexSample, TEXT("A"), OpOut, TEXT("A"));
			ConnectExprChecked(OpacityParam, TEXT(""), OpOut, TEXT("B"));

			auto* EmissiveScaled = UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionMultiply::StaticClass(), -180, -160);
			ConnectExprChecked(TintedColor, TEXT(""), EmissiveScaled, TEXT("A"));
			ConnectExprChecked(EmissiveBoostC, TEXT(""), EmissiveScaled, TEXT("B"));
			auto* EmissiveOut = UMaterialEditingLibrary::CreateMaterialExpression(DecalMat, UMaterialExpressionMultiply::StaticClass(), 0, -80);
			ConnectExprChecked(EmissiveScaled, TEXT(""), EmissiveOut, TEXT("A"));
			ConnectExprChecked(OpOut, TEXT(""), EmissiveOut, TEXT("B"));

			ConnectPropChecked(TintedColor, TEXT(""), EMaterialProperty::MP_BaseColor);
			ConnectPropChecked(EmissiveOut, TEXT(""), EMaterialProperty::MP_EmissiveColor);
			ConnectPropChecked(OpOut, TEXT(""), EMaterialProperty::MP_Opacity);

			TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(DecalMat);
			for (const FString& Err : Errors)
			{
				UE_LOG(LogRanV420Bake, Error, TEXT("[M3] Material compile error on %s: %s"), D.Name, *Err);
			}
			SaveAssetPackage(DecalMat, false);
		}
		UE_LOG(LogRanV420Bake, Display, TEXT("[M3] Baked 5 M_RanImpactDecal_{Fire,Ice,Lightning,Poison,Slash} deferred decal materials."));
	}

	static void EnsureM3NiagaraMasterMaterials(bool bDryRun)
	{
		if (bDryRun) return;
		if (UMaterial* SpriteMat = LoadObject<UMaterial>(nullptr, TEXT("/Game/RanEffects/M_RanNiagara_Sprite.M_RanNiagara_Sprite")))
		{
			if (!SpriteMat->bUsedWithNiagaraSprites)
			{
				SpriteMat->Modify();
				SpriteMat->bUsedWithNiagaraSprites = true;
				UMaterialEditingLibrary::RecompileMaterial(SpriteMat);
				SaveAssetPackage(SpriteMat, false);
			}
		}
		if (UMaterial* RibbonMat = LoadObject<UMaterial>(nullptr, TEXT("/Game/RanEffects/M_RanNiagara_Ribbon.M_RanNiagara_Ribbon")))
		{
			if (!RibbonMat->bUsedWithNiagaraRibbons)
			{
				RibbonMat->Modify();
				RibbonMat->bUsedWithNiagaraRibbons = true;
				UMaterialEditingLibrary::RecompileMaterial(RibbonMat);
				SaveAssetPackage(RibbonMat, false);
			}
		}
	}

	static void WireM3EmitterUserParams(
		UNiagaraSystem* NiagaraSys,
		FNiagaraEmitterHandle& Handle,
		FVersionedNiagaraEmitterData* EmitterData,
		const TSet<FNiagaraVariableBase>& KnownUserParams,
		bool bIsRibbon)
	{
		if (!NiagaraSys || !EmitterData) return;

		auto FindMod = [](UNiagaraScript* Script, const TCHAR* Substr) -> UNiagaraNodeFunctionCall*
		{
			if (!Script) return nullptr;
			UNiagaraScriptSource* Src = Cast<UNiagaraScriptSource>(Script->GetLatestSource());
			if (!Src || !Src->NodeGraph) return nullptr;
			TArray<UNiagaraNodeFunctionCall*> ModNodes;
			Src->NodeGraph->GetNodesOfClass<UNiagaraNodeFunctionCall>(ModNodes);
			for (UNiagaraNodeFunctionCall* N : ModNodes)
			{
				if (N->GetFunctionName().Contains(Substr, ESearchCase::IgnoreCase)) return N;
			}
			return nullptr;
		};

		auto GetInputBySubstr = [&](UNiagaraNodeFunctionCall* Node, ENiagaraScriptUsage Usage, const TCHAR* Substr, const FNiagaraTypeDefinition& TypeDef, FNiagaraVariable& OutVar) -> bool
		{
			if (!Node) return false;
			TArray<FNiagaraVariable> Inputs;
			FCompileConstantResolver ConstResolver(
				FVersionedNiagaraEmitter(Handle.GetInstance().Emitter, EmitterData->Version.VersionGuid), Usage);
			FNiagaraStackGraphUtilities::GetStackFunctionInputs(
				*Node, Inputs, ConstResolver,
				FNiagaraStackGraphUtilities::ENiagaraGetStackFunctionInputPinsOptions::ModuleInputsOnly, true);
			for (const FNiagaraVariable& V : Inputs)
			{
				if (V.GetType() == TypeDef && (Substr[0] == 0 || V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase)))
				{
					OutVar = V;
					return true;
				}
			}
			return false;
		};

		UNiagaraScript* MulFloatScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/DynamicInputs/Multiply/Multiply_Float.Multiply_Float"));
		UNiagaraScript* MulVec2FloatScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/DynamicInputs/Multiply/Multiply_Vector2D_ByFloat.Multiply_Vector2D_ByFloat"));

		// 1. Bind User.SpawnRateScale -> SpawnRate.SpawnRate
		if (UNiagaraNodeFunctionCall* SpawnRateNode = FindMod(EmitterData->EmitterUpdateScriptProps.Script, TEXT("SpawnRate")))
		{
			FNiagaraVariable SRVar;
			if (MulFloatScript && GetInputBySubstr(SpawnRateNode, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("SpawnRate"), FNiagaraTypeDefinition::GetFloatDef(), SRVar))
			{
				FNiagaraParameterHandle AliasedH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(SRVar.GetName()), SpawnRateNode);
				UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*SpawnRateNode, AliasedH, SRVar.GetType(), FGuid(), FGuid());
				UNiagaraNodeFunctionCall* DynMulNode = nullptr;
				FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(OverridePin, MulFloatScript, DynMulNode);
				if (DynMulNode)
				{
					FNiagaraVariable AVar;
					if (GetInputBySubstr(DynMulNode, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("A"), FNiagaraTypeDefinition::GetFloatDef(), AVar))
					{
						FNiagaraParameterHandle AH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(AVar.GetName()), DynMulNode);
						UEdGraphPin& APin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*DynMulNode, AH, AVar.GetType(), FGuid(), FGuid());
						FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(APin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.SpawnRateScale")), KnownUserParams);
					}
				}
			}
		}

		// 2. Bind User.TintColor -> InitializeParticle.Color
		if (UNiagaraNodeFunctionCall* InitNode = FindMod(EmitterData->SpawnScriptProps.Script, TEXT("InitializeParticle")))
		{
			FNiagaraVariable ColVar;
			if (GetInputBySubstr(InitNode, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("Color"), FNiagaraTypeDefinition::GetColorDef(), ColVar))
			{
				FNiagaraParameterHandle CH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(ColVar.GetName()), InitNode);
				UEdGraphPin& CPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*InitNode, CH, ColVar.GetType(), FGuid(), FGuid());
				FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(CPin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.TintColor")), KnownUserParams);
			}
		}

		// 3. Bind User.VfxScale -> ScaleSpriteSize (sprites) or InitializeParticle.Ribbon Width / ScaleRibbonWidth (ribbons)
		if (!bIsRibbon)
		{
			UNiagaraNodeFunctionCall* ScaleSizeNode = FindMod(EmitterData->UpdateScriptProps.Script, TEXT("ScaleSpriteSize"));
			if (!ScaleSizeNode && EmitterData->UpdateScriptProps.Script)
			{
				if (UNiagaraNodeOutput* UpdateOut = FNiagaraEditorUtilities::GetScriptOutputNode(*EmitterData->UpdateScriptProps.Script))
				{
					if (UNiagaraScript* ScaleSizeScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Update/Size/ScaleSpriteSize.ScaleSpriteSize")))
					{
						FNiagaraStackGraphUtilities::AddScriptModuleToStack(ScaleSizeScript, *UpdateOut, 0, TEXT("ScaleSpriteSize"));
						ScaleSizeNode = FindMod(EmitterData->UpdateScriptProps.Script, TEXT("ScaleSpriteSize"));
					}
				}
			}
			if (ScaleSizeNode && MulVec2FloatScript)
			{
				FNiagaraVariable SizeVar;
				if (GetInputBySubstr(ScaleSizeNode, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("Initial Sprite Size"), FNiagaraTypeDefinition::GetVec2Def(), SizeVar)
					|| GetInputBySubstr(ScaleSizeNode, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("Scale"), FNiagaraTypeDefinition::GetVec2Def(), SizeVar))
				{
					FNiagaraParameterHandle SH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(SizeVar.GetName()), ScaleSizeNode);
					UEdGraphPin& SPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*ScaleSizeNode, SH, SizeVar.GetType(), FGuid(), FGuid());
					UNiagaraNodeFunctionCall* DynMulSize = nullptr;
					FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(SPin, MulVec2FloatScript, DynMulSize);
					if (DynMulSize)
					{
						FNiagaraVariable FltVar;
						if (GetInputBySubstr(DynMulSize, ENiagaraScriptUsage::ParticleUpdateScript, TEXT(""), FNiagaraTypeDefinition::GetFloatDef(), FltVar))
						{
							FNiagaraParameterHandle FH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(FltVar.GetName()), DynMulSize);
							UEdGraphPin& FPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*DynMulSize, FH, FltVar.GetType(), FGuid(), FGuid());
							FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(FPin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.VfxScale")), KnownUserParams);
						}
					}
				}
			}
		}
		else
		{
			if (UNiagaraNodeFunctionCall* InitNode = FindMod(EmitterData->SpawnScriptProps.Script, TEXT("InitializeParticle")))
			{
				FNiagaraVariable WidthVar;
				if (MulFloatScript && GetInputBySubstr(InitNode, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("Ribbon Width"), FNiagaraTypeDefinition::GetFloatDef(), WidthVar))
				{
					FNiagaraParameterHandle WH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(WidthVar.GetName()), InitNode);
					UEdGraphPin& WPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*InitNode, WH, WidthVar.GetType(), FGuid(), FGuid());
					UNiagaraNodeFunctionCall* DynMulW = nullptr;
					FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(WPin, MulFloatScript, DynMulW);
					if (DynMulW)
					{
						FNiagaraVariable AVar;
						if (GetInputBySubstr(DynMulW, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("A"), FNiagaraTypeDefinition::GetFloatDef(), AVar))
						{
							FNiagaraParameterHandle AH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(FNiagaraParameterHandle(AVar.GetName()), DynMulW);
							UEdGraphPin& APin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*DynMulW, AH, AVar.GetType(), FGuid(), FGuid());
							FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(APin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.VfxScale")), KnownUserParams);
						}
					}
				}
			}
		}
	}

	static void BakeM3WeaponTrailNiagara(bool bDryRun)
	{
		if (bDryRun) return;
		FModuleManager::LoadModuleChecked<FNiagaraEditorModule>(TEXT("NiagaraEditor"));
		EnsureM3NiagaraMasterMaterials(false);

		UMaterialInterface* RibbonBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanNiagara_Ribbon.M_RanNiagara_Ribbon"));
		UTexture2D* SlashTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/T_Eff_Slash.T_Eff_Slash"));
		UMaterialInterface* TrailMat = RibbonBase;
		if (RibbonBase)
		{
			bool bMiCreated = false;
			if (UMaterialInstanceConstant* MI = CreateOrLoadPackageAsset<UMaterialInstanceConstant>(
				TEXT("/Game/RanEffects/MI_RanEff_WeaponTrail_Ribbon"), TEXT("MI_RanEff_WeaponTrail_Ribbon"), bMiCreated))
			{
				MI->Modify();
				MI->SetParentEditorOnly(RibbonBase);
				if (SlashTex)
				{
					MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EffectTex")), SlashTex);
				}
				MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintColor")), FLinearColor(1.45f, 1.45f, 1.45f, 1.0f));
				MI->PostEditChange();
				SaveAssetPackage(MI, false);
				TrailMat = MI;
			}
		}

		const FString SysName = TEXT("NS_Ran_WeaponTrail");
		const FString SysPkgPath = TEXT("/Game/RanEffects/Niagara") / SysName;
		UNiagaraSystem* NiagaraSys = LoadObject<UNiagaraSystem>(nullptr, *(SysPkgPath + TEXT(".") + SysName));
		if (!NiagaraSys)
		{
			UPackage* SysPkg = CreatePackage(*SysPkgPath);
			SysPkg->FullyLoad();
			UNiagaraSystemFactoryNew* Factory = NewObject<UNiagaraSystemFactoryNew>();
			UFactory* BaseFactory = Factory;
			NiagaraSys = Cast<UNiagaraSystem>(BaseFactory->FactoryCreateNew(
				UNiagaraSystem::StaticClass(), SysPkg, *SysName, RF_Public | RF_Standalone, nullptr, GWarn));
			if (NiagaraSys)
			{
				UNiagaraSystemFactoryNew::InitializeSystem(NiagaraSys, true);
				FAssetRegistryModule::AssetCreated(NiagaraSys);
			}
		}
		if (!NiagaraSys) return;

		NiagaraSys->Modify();
		NiagaraSys->SetWarmupTime(0.0f);
		if (NiagaraSys->GetEmitterHandles().Num() > 0)
		{
			TSet<FGuid> ExistingIds;
			for (const FNiagaraEmitterHandle& H : NiagaraSys->GetEmitterHandles()) ExistingIds.Add(H.GetId());
			NiagaraSys->RemoveEmitterHandlesById(ExistingIds);
		}

		TSet<FNiagaraVariableBase> KnownUserParams;
		auto EnsureUserParam = [&](const TCHAR* ParamName, const FNiagaraTypeDefinition& TypeDef, auto DefaultValue)
		{
			FNiagaraVariable Var(TypeDef, ParamName);
			NiagaraSys->GetExposedParameters().AddParameter(Var, true, false);
			NiagaraSys->GetExposedParameters().SetParameterValue(DefaultValue, Var, true);
			KnownUserParams.Add(FNiagaraVariableBase(TypeDef, ParamName));
		};
		EnsureUserParam(TEXT("User.TintColor"), FNiagaraTypeDefinition::GetColorDef(), FLinearColor(1.0f, 0.86f, 0.24f, 1.0f));
		EnsureUserParam(TEXT("User.VfxScale"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);
		EnsureUserParam(TEXT("User.SpawnRateScale"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);

		UNiagaraEmitter* RibbonTemplate = LoadObject<UNiagaraEmitter>(
			nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/LocationBasedRibbon.LocationBasedRibbon"));
		if (!RibbonTemplate)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("[M3] Missing LocationBasedRibbon template for NS_Ran_WeaponTrail"));
			return;
		}

		const FGuid HandleId = FNiagaraEditorUtilities::AddEmitterToSystem(
			*NiagaraSys, *RibbonTemplate, RibbonTemplate->GetExposedVersion().VersionGuid, true);
		for (FNiagaraEmitterHandle& Handle : NiagaraSys->GetEmitterHandles())
		{
			if (Handle.GetId() != HandleId) continue;
			Handle.SetName(TEXT("WeaponTrailRibbon"), *NiagaraSys);
			FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData();
			if (!EmitterData) continue;

			EmitterData->SimTarget = ENiagaraSimTarget::CPUSim;
			EmitterData->bLocalSpace = false; // World-space trail behind swinging weapon

			for (UNiagaraRendererProperties* RP : EmitterData->GetRenderers())
			{
				if (UNiagaraRibbonRendererProperties* RibbonRP = Cast<UNiagaraRibbonRendererProperties>(RP))
				{
					if (TrailMat) RibbonRP->Material = TrailMat;
					RibbonRP->FacingMode = ENiagaraRibbonFacingMode::Screen;
					RibbonRP->bUseMaterialBackfaceCulling = false;
					RibbonRP->TessellationMode = ENiagaraRibbonTessellationMode::Automatic;
				}
			}

			WireM3EmitterUserParams(NiagaraSys, Handle, EmitterData, KnownUserParams, true);

			NiagaraSys->RequestCompile(false);
			NiagaraSys->WaitForCompilationComplete(false, false);

			auto SetRapidFloat = [&](UNiagaraScript* Script, const TCHAR* Substr, float Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetFloatDef() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<float>(Val, V);
					}
				}
			};
			SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT(".SpawnRate"), 120.0f);
			SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Multiply_Float"), 120.0f);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime"), 0.28f);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Ribbon Width"), 22.0f);
			SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Multiply_Float"), 22.0f);
		}

		NiagaraSys->RequestCompile(false);
		NiagaraSys->WaitForCompilationComplete(false, false);
		SaveAssetPackage(NiagaraSys, false);
		UE_LOG(LogRanV420Bake, Display, TEXT("[M3] Baked /Game/RanEffects/Niagara/NS_Ran_WeaponTrail (world-space ribbon)."));
	}

	static void BakeM3UpgradeCombatNiagaraSystems(bool bDryRun)
	{
		if (bDryRun) return;
		FModuleManager::LoadModuleChecked<FNiagaraEditorModule>(TEXT("NiagaraEditor"));
		EnsureM3NiagaraMasterMaterials(false);

		UNiagaraEmitter* FountainTemplate = LoadObject<UNiagaraEmitter>(
			nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain"));
		UNiagaraEmitter* BurstTemplate = LoadObject<UNiagaraEmitter>(
			nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/OmnidirectionalBurst.OmnidirectionalBurst"));
		if (!BurstTemplate)
		{
			BurstTemplate = LoadObject<UNiagaraEmitter>(
				nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/SimpleSpriteBurst.SimpleSpriteBurst"));
		}
		UNiagaraEmitter* RibbonTemplate = LoadObject<UNiagaraEmitter>(
			nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/LocationBasedRibbon.LocationBasedRibbon"));
		if (!FountainTemplate)
		{
			UE_LOG(LogRanV420Bake, Error, TEXT("[M3] Missing Fountain Niagara template"));
			return;
		}

		UMaterialInterface* BaseSpriteMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanNiagara_Sprite.M_RanNiagara_Sprite"));
		UMaterialInterface* BaseRibbonMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanNiagara_Ribbon.M_RanNiagara_Ribbon"));

		struct FCombatVfxSpec
		{
			const TCHAR* SysName;
			const TCHAR* MatCore;
			const TCHAR* MatSub;
			const TCHAR* MatRibbon;
			const TCHAR* TexCore;
			const TCHAR* TexSub;
			FLinearColor DefaultTint;
			float CoreRate;
			float CoreSizeMin;
			float CoreSizeMax;
			float CoreLifeMin;
			float CoreLifeMax;
			float CoreSpeedMin;
			float CoreSpeedMax;
			float SubRate;
			float SubSizeMin;
			float SubSizeMax;
			float RibbonWidth;
			float VortexAmount;
			float CurlStrength;
			FVector3f Gravity;
			bool bAddRibbon;
			bool bUpwardPlume;
		};

		static const FCombatVfxSpec Specs[10] = {
			{ TEXT("NS_Ran_Fire"),      TEXT("/Game/RanEffects/MI_RanEff_Fire.MI_RanEff_Fire"),           TEXT("/Game/RanEffects/MI_RanEff_Fire_Sub.MI_RanEff_Fire_Sub"),           TEXT("/Game/RanEffects/MI_RanEff_Fire_Ribbon.MI_RanEff_Fire_Ribbon"),           TEXT("/Game/RanEffects/T_Eff_Fire.T_Eff_Fire"),           TEXT("/Game/RanEffects/T_Eff_Flare.T_Eff_Flare"),     FLinearColor(1.0f, 0.34f, 0.06f), 42.0f, 34.0f, 64.0f, 0.35f, 0.65f, 95.0f, 220.0f,  58.0f, 8.0f,  16.0f, 18.0f, 65.0f,  95.0f, FVector3f(0, 0, 140),   true,  true },
			{ TEXT("NS_Ran_Ice"),       TEXT("/Game/RanEffects/MI_RanEff_Ice.MI_RanEff_Ice"),             TEXT("/Game/RanEffects/MI_RanEff_Ice_Sub.MI_RanEff_Ice_Sub"),             TEXT("/Game/RanEffects/MI_RanEff_Ice_Ribbon.MI_RanEff_Ice_Ribbon"),             TEXT("/Game/RanEffects/T_Eff_Ice.T_Eff_Ice"),             TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining"), FLinearColor(0.32f, 0.86f, 1.0f), 36.0f, 32.0f, 58.0f, 0.45f, 0.80f, 70.0f, 165.0f,  46.0f, 7.0f,  14.0f, 16.0f, 90.0f,  55.0f, FVector3f(0, 0, -45),   true,  false },
			{ TEXT("NS_Ran_Lightning"), TEXT("/Game/RanEffects/MI_RanEff_Lightning.MI_RanEff_Lightning"), TEXT("/Game/RanEffects/MI_RanEff_Lightning_Sub.MI_RanEff_Lightning_Sub"), TEXT("/Game/RanEffects/MI_RanEff_Lightning_Ribbon.MI_RanEff_Lightning_Ribbon"), TEXT("/Game/RanEffects/T_Eff_Lightning.T_Eff_Lightning"), TEXT("/Game/RanEffects/T_Eff_Plasma.T_Eff_Plasma"),   FLinearColor(0.55f, 0.72f, 1.0f), 48.0f, 36.0f, 68.0f, 0.22f, 0.42f, 140.0f, 320.0f, 64.0f, 8.0f,  16.0f, 14.0f, 120.0f, 145.0f, FVector3f(0, 0, 20),    true,  false },
			{ TEXT("NS_Ran_Poison"),    TEXT("/Game/RanEffects/MI_RanEff_Poison.MI_RanEff_Poison"),       TEXT("/Game/RanEffects/MI_RanEff_Poison_Sub.MI_RanEff_Poison_Sub"),       TEXT("/Game/RanEffects/MI_RanEff_Poison_Ribbon.MI_RanEff_Poison_Ribbon"),       TEXT("/Game/RanEffects/T_Eff_Poison.T_Eff_Poison"),       TEXT("/Game/RanEffects/T_Eff_Circle2.T_Eff_Circle2"), FLinearColor(0.28f, 0.95f, 0.34f), 34.0f, 34.0f, 62.0f, 0.55f, 0.95f, 45.0f, 110.0f,  40.0f, 9.0f,  18.0f, 16.0f, 80.0f,  70.0f, FVector3f(0, 0, 55),    true,  true },
			{ TEXT("NS_Ran_Buff"),      TEXT("/Game/RanEffects/MI_RanEff_Buff.MI_RanEff_Buff"),           TEXT("/Game/RanEffects/MI_RanEff_Buff_Sub.MI_RanEff_Buff_Sub"),           TEXT("/Game/RanEffects/MI_RanEff_Buff_Ribbon.MI_RanEff_Buff_Ribbon"),           TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining"),     TEXT("/Game/RanEffects/T_Eff_Circle1.T_Eff_Circle1"), FLinearColor(1.0f, 0.86f, 0.32f), 32.0f, 26.0f, 48.0f, 0.65f, 1.15f, 65.0f, 140.0f,  38.0f, 6.0f,  13.0f, 14.0f, 175.0f, 45.0f, FVector3f(0, 0, 90),    true,  true },
			{ TEXT("NS_Ran_Heal"),      TEXT("/Game/RanEffects/MI_RanEff_Heal.MI_RanEff_Heal"),           TEXT("/Game/RanEffects/MI_RanEff_Heal_Sub.MI_RanEff_Heal_Sub"),           TEXT("/Game/RanEffects/MI_RanEff_Heal_Ribbon.MI_RanEff_Heal_Ribbon"),           TEXT("/Game/RanEffects/T_Eff_Heal.T_Eff_Heal"),           TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining"), FLinearColor(0.25f, 1.0f, 0.55f), 32.0f, 24.0f, 44.0f, 0.70f, 1.25f, 60.0f, 130.0f,  36.0f, 6.0f,  12.0f, 14.0f, 160.0f, 40.0f, FVector3f(0, 0, 110),   true,  true },
			{ TEXT("NS_Ran_Laser"),     TEXT("/Game/RanEffects/MI_RanEff_Laser.MI_RanEff_Laser"),         TEXT("/Game/RanEffects/MI_RanEff_Laser_Sub.MI_RanEff_Laser_Sub"),         TEXT("/Game/RanEffects/MI_RanEff_Laser_Ribbon.MI_RanEff_Laser_Ribbon"),         TEXT("/Game/RanEffects/T_Eff_Plasma.T_Eff_Plasma"),       TEXT("/Game/RanEffects/T_Eff_Flare.T_Eff_Flare"),     FLinearColor(0.10f, 0.88f, 1.0f), 52.0f, 28.0f, 52.0f, 0.25f, 0.45f, 380.0f, 620.0f, 54.0f, 7.0f,  14.0f, 20.0f, 25.0f,  55.0f, FVector3f(0, 0, 0),     true,  false },
			{ TEXT("NS_Ran_Bullet"),    TEXT("/Game/RanEffects/MI_RanEff_Bullet.MI_RanEff_Bullet"),       TEXT("/Game/RanEffects/MI_RanEff_Bullet_Sub.MI_RanEff_Bullet_Sub"),       TEXT("/Game/RanEffects/MI_RanEff_Bullet_Ribbon.MI_RanEff_Bullet_Ribbon"),       TEXT("/Game/RanEffects/T_Eff_Flare.T_Eff_Flare"),         TEXT("/Game/RanEffects/T_Eff_Nova.T_Eff_Nova"),       FLinearColor(0.45f, 0.92f, 1.0f), 46.0f, 22.0f, 42.0f, 0.24f, 0.42f, 420.0f, 680.0f, 48.0f, 6.0f,  12.0f, 14.0f, 20.0f,  45.0f, FVector3f(0, 0, 0),     true,  false },
			{ TEXT("NS_Ran_SwordWave"), TEXT("/Game/RanEffects/MI_RanEff_SwordWave.MI_RanEff_SwordWave"), TEXT("/Game/RanEffects/MI_RanEff_SwordWave_Sub.MI_RanEff_SwordWave_Sub"), TEXT("/Game/RanEffects/MI_RanEff_SwordWave_Ribbon.MI_RanEff_SwordWave_Ribbon"), TEXT("/Game/RanEffects/T_Eff_Slash.T_Eff_Slash"),         TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining"), FLinearColor(1.0f, 0.84f, 0.20f), 44.0f, 42.0f, 74.0f, 0.28f, 0.50f, 180.0f, 340.0f, 52.0f, 8.0f,  15.0f, 24.0f, 110.0f, 65.0f, FVector3f(0, 0, 25),    true,  false },
			{ TEXT("NS_Ran_HitSpark"),  TEXT("/Game/RanEffects/MI_RanEff_HitSpark.MI_RanEff_HitSpark"),   TEXT("/Game/RanEffects/MI_RanEff_HitSpark_Sub.MI_RanEff_HitSpark_Sub"),   TEXT("/Game/RanEffects/MI_RanEff_HitSpark_Ribbon.MI_RanEff_HitSpark_Ribbon"),   TEXT("/Game/RanEffects/T_Eff_Nova.T_Eff_Nova"),           TEXT("/Game/RanEffects/T_Eff_Flare.T_Eff_Flare"),     FLinearColor(1.0f, 0.76f, 0.22f), 56.0f, 30.0f, 56.0f, 0.18f, 0.36f, 210.0f, 420.0f, 72.0f, 6.0f,  13.0f, 12.0f, 35.0f,  85.0f, FVector3f(0, 0, -180),  true,  false }
		};

		int32 UpgradedCount = 0;
		for (const FCombatVfxSpec& Spec : Specs)
		{
			const FString SysPkgPath = TEXT("/Game/RanEffects/Niagara") / FString(Spec.SysName);
			UNiagaraSystem* NiagaraSys = LoadObject<UNiagaraSystem>(nullptr, *(SysPkgPath + TEXT(".") + Spec.SysName));
			if (!NiagaraSys)
			{
				UPackage* SysPkg = CreatePackage(*SysPkgPath);
				SysPkg->FullyLoad();
				UNiagaraSystemFactoryNew* Factory = NewObject<UNiagaraSystemFactoryNew>();
				UFactory* BaseFactory = Factory;
				NiagaraSys = Cast<UNiagaraSystem>(BaseFactory->FactoryCreateNew(
					UNiagaraSystem::StaticClass(), SysPkg, Spec.SysName, RF_Public | RF_Standalone, nullptr, GWarn));
				if (NiagaraSys)
				{
					UNiagaraSystemFactoryNew::InitializeSystem(NiagaraSys, true);
					FAssetRegistryModule::AssetCreated(NiagaraSys);
				}
			}
			if (!NiagaraSys) continue;

			UMaterialInterface* MatCore = LoadObject<UMaterialInterface>(nullptr, Spec.MatCore);
			if (!MatCore) MatCore = BaseSpriteMat;
			UMaterialInterface* MatSub = LoadObject<UMaterialInterface>(nullptr, Spec.MatSub);
			if (!MatSub) MatSub = MatCore;
			UMaterialInterface* MatRib = LoadObject<UMaterialInterface>(nullptr, Spec.MatRibbon);
			if (!MatRib) MatRib = BaseRibbonMat;

			// Ensure MI_* TintColor is white-ish neutral HDR multiplier so User.TintColor controls exact runtime hue!
			auto TuneMatInst = [&](UMaterialInterface* MIInterface, const TCHAR* FallbackTexPath, float HdrBoost)
			{
				if (UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(MIInterface))
				{
					MI->Modify();
					UTexture* CurTex = nullptr;
					if (!MI->GetTextureParameterValue(FMaterialParameterInfo(TEXT("EffectTex")), CurTex) || !CurTex)
					{
						if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, FallbackTexPath))
						{
							MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EffectTex")), Tex);
						}
					}
					MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintColor")), FLinearColor(HdrBoost, HdrBoost, HdrBoost, 1.0f));
					MI->PostEditChange();
					SaveAssetPackage(MI, false);
				}
			};
			TuneMatInst(MatCore, Spec.TexCore, 1.45f);
			TuneMatInst(MatSub, Spec.TexSub, 1.25f);
			TuneMatInst(MatRib, Spec.TexCore, 1.35f);

			NiagaraSys->Modify();
			NiagaraSys->SetWarmupTime(0.08f);

			if (NiagaraSys->GetEmitterHandles().Num() > 0)
			{
				TSet<FGuid> ExistingIds;
				for (const FNiagaraEmitterHandle& H : NiagaraSys->GetEmitterHandles()) ExistingIds.Add(H.GetId());
				NiagaraSys->RemoveEmitterHandlesById(ExistingIds);
			}

			TSet<FNiagaraVariableBase> KnownUserParams;
			auto EnsureUserParam = [&](const TCHAR* ParamName, const FNiagaraTypeDefinition& TypeDef, auto DefaultValue)
			{
				FNiagaraVariable Var(TypeDef, ParamName);
				NiagaraSys->GetExposedParameters().AddParameter(Var, true, false);
				NiagaraSys->GetExposedParameters().SetParameterValue(DefaultValue, Var, true);
				KnownUserParams.Add(FNiagaraVariableBase(TypeDef, ParamName));
			};
			EnsureUserParam(TEXT("User.TintColor"), FNiagaraTypeDefinition::GetColorDef(), Spec.DefaultTint);
			EnsureUserParam(TEXT("User.VfxScale"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);
			EnsureUserParam(TEXT("User.SpawnRateScale"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);

			auto SetRapidFloat = [&](UNiagaraScript* Script, const TCHAR* Substr, float Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetFloatDef() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<float>(Val, V);
					}
				}
			};
			auto SetRapidVec = [&](UNiagaraScript* Script, const TCHAR* Substr, const FVector3f& Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetVec3Def() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<FVector3f>(Val, V);
					}
				}
			};
			auto SetRapidVec2 = [&](UNiagaraScript* Script, const TCHAR* Substr, const FVector2f& Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetVec2Def() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<FVector2f>(Val, V);
					}
				}
			};
			auto SetRapidInt = [&](UNiagaraScript* Script, const TCHAR* Substr, int32 Val)
			{
				if (!Script) return;
				TArray<FNiagaraVariable> Vars;
				Script->RapidIterationParameters.GetParameters(Vars);
				for (const FNiagaraVariable& V : Vars)
				{
					if (V.GetType() == FNiagaraTypeDefinition::GetIntDef() && V.GetName().ToString().Contains(Substr, ESearchCase::IgnoreCase))
					{
						Script->RapidIterationParameters.SetParameterValue<int32>(Val, V);
					}
				}
			};

			// Layer 1: Primary Core Flash / Wave Emitter (Fountain configured as crisp short-lived burst+plume)
			{
				const FGuid CoreId = FNiagaraEditorUtilities::AddEmitterToSystem(
					*NiagaraSys, *FountainTemplate, FountainTemplate->GetExposedVersion().VersionGuid, true);
				for (FNiagaraEmitterHandle& Handle : NiagaraSys->GetEmitterHandles())
				{
					if (Handle.GetId() != CoreId) continue;
					Handle.SetName(TEXT("CoreFlash"), *NiagaraSys);
					FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData();
					if (!EmitterData) continue;
					EmitterData->SimTarget = ENiagaraSimTarget::CPUSim;
					EmitterData->bLocalSpace = false;

					for (UNiagaraRendererProperties* RP : EmitterData->GetRenderers())
					{
						if (UNiagaraSpriteRendererProperties* SpriteRP = Cast<UNiagaraSpriteRendererProperties>(RP))
						{
							if (MatCore) SpriteRP->Material = MatCore;
							SpriteRP->Alignment = ENiagaraSpriteAlignment::Unaligned;
							SpriteRP->FacingMode = ENiagaraSpriteFacingMode::FaceCamera;
						}
					}

					if (UNiagaraScript* UpdateScript = EmitterData->UpdateScriptProps.Script)
					{
						if (UNiagaraNodeOutput* UpdateOut = FNiagaraEditorUtilities::GetScriptOutputNode(*UpdateScript))
						{
							if (Spec.VortexAmount > 1.0f)
							{
								if (UNiagaraScript* VortexScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Update/Forces/VortexForce.VortexForce")))
								{
									FNiagaraStackGraphUtilities::AddScriptModuleToStack(VortexScript, *UpdateOut, 0, TEXT("CoreVortex"));
								}
							}
							if (Spec.CurlStrength > 1.0f)
							{
								if (UNiagaraScript* CurlScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Update/Forces/V2/CurlNoiseForce.CurlNoiseForce")))
								{
									FNiagaraStackGraphUtilities::AddScriptModuleToStack(CurlScript, *UpdateOut, 0, TEXT("CoreCurl"));
								}
							}
						}
					}

					WireM3EmitterUserParams(NiagaraSys, Handle, EmitterData, KnownUserParams, false);
					NiagaraSys->RequestCompile(false);
					NiagaraSys->WaitForCompilationComplete(false, false);

					SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Loop Duration"), 0.45f);
					SetRapidInt(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Loop Count"), 1);
					SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT(".SpawnRate"), Spec.CoreRate);
					SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Multiply_Float"), Spec.CoreRate);

					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Uniform Sprite Size Min"), Spec.CoreSizeMin);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Uniform Sprite Size Max"), Spec.CoreSizeMax);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime Min"), Spec.CoreLifeMin);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime Max"), Spec.CoreLifeMax);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Cone Angle"), Spec.bUpwardPlume ? 42.0f : 75.0f);
					SetRapidVec(EmitterData->SpawnScriptProps.Script, TEXT("Cone Axis"), Spec.bUpwardPlume ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0));
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("RandomRangeFloat.Minimum"), Spec.CoreSpeedMin);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("RandomRangeFloat.Maximum"), Spec.CoreSpeedMax);

					SetRapidVec2(EmitterData->UpdateScriptProps.Script, TEXT("Initial Sprite Size"), FVector2f(1.0f, 1.0f));
					SetRapidVec(EmitterData->UpdateScriptProps.Script, TEXT("Gravity"), Spec.Gravity);
					SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Drag.Drag"), 0.55f);
					SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Vortex Force Amount"), Spec.VortexAmount);
					SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Noise Strength"), Spec.CurlStrength);
				}
			}

			// Layer 2: Secondary Embers / Sparks / Radial Burst (OmnidirectionalBurst or Fountain)
			if (BurstTemplate || FountainTemplate)
			{
				UNiagaraEmitter* EmbersT = FountainTemplate;
				const FGuid SubId = FNiagaraEditorUtilities::AddEmitterToSystem(
					*NiagaraSys, *EmbersT, EmbersT->GetExposedVersion().VersionGuid, true);
				for (FNiagaraEmitterHandle& Handle : NiagaraSys->GetEmitterHandles())
				{
					if (Handle.GetId() != SubId) continue;
					Handle.SetName(TEXT("EmbersSparks"), *NiagaraSys);
					FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData();
					if (!EmitterData) continue;
					EmitterData->SimTarget = ENiagaraSimTarget::CPUSim;
					EmitterData->bLocalSpace = false;

					for (UNiagaraRendererProperties* RP : EmitterData->GetRenderers())
					{
						if (UNiagaraSpriteRendererProperties* SpriteRP = Cast<UNiagaraSpriteRendererProperties>(RP))
						{
							if (MatSub) SpriteRP->Material = MatSub;
							SpriteRP->Alignment = ENiagaraSpriteAlignment::VelocityAligned;
							SpriteRP->FacingMode = ENiagaraSpriteFacingMode::FaceCamera;
						}
					}

					if (UNiagaraScript* UpdateScript = EmitterData->UpdateScriptProps.Script)
					{
						if (UNiagaraNodeOutput* UpdateOut = FNiagaraEditorUtilities::GetScriptOutputNode(*UpdateScript))
						{
							if (UNiagaraScript* CurlScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Update/Forces/V2/CurlNoiseForce.CurlNoiseForce")))
							{
								FNiagaraStackGraphUtilities::AddScriptModuleToStack(CurlScript, *UpdateOut, 0, TEXT("SparkCurl"));
							}
						}
					}

					WireM3EmitterUserParams(NiagaraSys, Handle, EmitterData, KnownUserParams, false);
					NiagaraSys->RequestCompile(false);
					NiagaraSys->WaitForCompilationComplete(false, false);

					SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Loop Duration"), 0.45f);
					SetRapidInt(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Loop Count"), 1);
					SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT(".SpawnRate"), Spec.SubRate);
					SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Multiply_Float"), Spec.SubRate);

					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Uniform Sprite Size Min"), Spec.SubSizeMin);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Uniform Sprite Size Max"), Spec.SubSizeMax);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime Min"), 0.40f);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime Max"), 0.85f);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Cone Angle"), 145.0f);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("RandomRangeFloat.Minimum"), 160.0f);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("RandomRangeFloat.Maximum"), 360.0f);

					SetRapidVec2(EmitterData->UpdateScriptProps.Script, TEXT("Initial Sprite Size"), FVector2f(1.0f, 1.0f));
					SetRapidVec(EmitterData->UpdateScriptProps.Script, TEXT("Gravity"), Spec.Gravity * 0.65f);
					SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Drag.Drag"), 0.85f);
					SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Noise Strength"), Spec.CurlStrength * 1.4f);
				}
			}

			// Layer 3: Energy Wave / Ribbon Arc (LocationBasedRibbon)
			if (Spec.bAddRibbon && RibbonTemplate)
			{
				const FGuid RibId = FNiagaraEditorUtilities::AddEmitterToSystem(
					*NiagaraSys, *RibbonTemplate, RibbonTemplate->GetExposedVersion().VersionGuid, true);
				for (FNiagaraEmitterHandle& Handle : NiagaraSys->GetEmitterHandles())
				{
					if (Handle.GetId() != RibId) continue;
					Handle.SetName(TEXT("EnergyWaveRibbon"), *NiagaraSys);
					FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData();
					if (!EmitterData) continue;
					EmitterData->SimTarget = ENiagaraSimTarget::CPUSim;
					EmitterData->bLocalSpace = false;

					for (UNiagaraRendererProperties* RP : EmitterData->GetRenderers())
					{
						if (UNiagaraRibbonRendererProperties* RibbonRP = Cast<UNiagaraRibbonRendererProperties>(RP))
						{
							if (MatRib) RibbonRP->Material = MatRib;
							RibbonRP->FacingMode = ENiagaraRibbonFacingMode::Screen;
							RibbonRP->bUseMaterialBackfaceCulling = false;
							RibbonRP->TessellationMode = ENiagaraRibbonTessellationMode::Automatic;
						}
					}

					if (UNiagaraScript* UpdateScript = EmitterData->UpdateScriptProps.Script)
					{
						if (UNiagaraNodeOutput* UpdateOut = FNiagaraEditorUtilities::GetScriptOutputNode(*UpdateScript))
						{
							if (UNiagaraScript* VortexScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Update/Forces/VortexForce.VortexForce")))
							{
								FNiagaraStackGraphUtilities::AddScriptModuleToStack(VortexScript, *UpdateOut, 0, TEXT("WaveVortex"));
							}
							if (UNiagaraScript* CurlScript = LoadObject<UNiagaraScript>(nullptr, TEXT("/Niagara/Modules/Update/Forces/V2/CurlNoiseForce.CurlNoiseForce")))
							{
								FNiagaraStackGraphUtilities::AddScriptModuleToStack(CurlScript, *UpdateOut, 0, TEXT("WaveCurl"));
							}
						}
					}

					WireM3EmitterUserParams(NiagaraSys, Handle, EmitterData, KnownUserParams, true);
					NiagaraSys->RequestCompile(false);
					NiagaraSys->WaitForCompilationComplete(false, false);

					SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Loop Duration"), 0.42f);
					SetRapidInt(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Loop Count"), 1);
					SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT(".SpawnRate"), 56.0f);
					SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Multiply_Float"), 56.0f);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime"), 0.34f);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Ribbon Width"), Spec.RibbonWidth);
					SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Multiply_Float"), Spec.RibbonWidth);
					SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Vortex Force Amount"), FMath::Max(Spec.VortexAmount * 1.4f, 95.0f));
					SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Noise Strength"), FMath::Max(Spec.CurlStrength, 65.0f));
				}
			}

			NiagaraSys->RequestCompile(false);
			NiagaraSys->WaitForCompilationComplete(false, false);
			SaveAssetPackage(NiagaraSys, false);
			++UpgradedCount;
			UE_LOG(LogRanV420Bake, Display, TEXT("[M3] Upgraded %s (Emitters=%d, User.TintColor/User.VfxScale/User.SpawnRateScale bound)"),
				Spec.SysName, NiagaraSys->GetEmitterHandles().Num());
		}

		UE_LOG(LogRanV420Bake, Display, TEXT("[M3] Upgraded %d/10 NS_Ran_* multi-layer Combat Niagara systems."), UpgradedCount);
	}
}
#endif // WITH_EDITOR

int32 URanV420AssetBakeCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	FString Step = TEXT("M1");
	FParse::Value(*Params, TEXT("Step="), Step, false);
	const bool bDryRun = FParse::Param(*Params, TEXT("DryRun"));

	TArray<FString> RequestedSteps;
	Step.ParseIntoArray(RequestedSteps, TEXT(","), true);
	auto HasStep = [&](const TCHAR* Name) -> bool
	{
		for (const FString& S : RequestedSteps)
		{
			if (S.TrimStartAndEnd().Equals(Name, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	};

	const bool bAll = HasStep(TEXT("All"));
	const bool bExport = HasStep(TEXT("ExportPbrSources"));
	const bool bImport = bAll || HasStep(TEXT("ImportPbrMaps"));
	const bool bM1 = bAll || HasStep(TEXT("M1"));
	const bool bM2 = bAll || HasStep(TEXT("M2"));
	const bool bM3 = bAll || HasStep(TEXT("M3"));
	const bool bDumpBossRefSkel = bM2 || HasStep(TEXT("DumpBossRefSkel"));
	const bool bDumpBossRefSkels = bM3 || bAll || HasStep(TEXT("DumpBossRefSkels"));

	UE_LOG(LogRanV420Bake, Display, TEXT("=== RanV420AssetBake starting (Step=%s, DryRun=%d) ==="), *Step, bDryRun ? 1 : 0);

	if (bExport)
	{
		RanV420BakeImpl::RunExportPbrSources(bDryRun);
	}

	if (bM1)
	{
		UMaterialParameterCollection* MPC = RanV420BakeImpl::EnsureRanVisualsMPCV420(bDryRun);
		const RanV420BakeImpl::FM1SharedTextures Texs = RanV420BakeImpl::BakeM1SharedTextures(bDryRun);
		RanV420BakeImpl::BakeM1VolumetricCloudMaterial(MPC, bDryRun);
		RanV420BakeImpl::BakeM1StudioBackdropMaterial(bDryRun);
		RanV420BakeImpl::BakeM1WorldMaterials(MPC, Texs, bDryRun);
		RanV420BakeImpl::BakeM1WaterLumen(MPC, Texs, bDryRun);
		RanV420BakeImpl::BakeM1FoliageAndDecals(MPC, bDryRun);
		RanV420BakeImpl::BakeM1NiagaraSystems(bDryRun);
		RanV420BakeImpl::BakeM1RainAmbientAudio(bDryRun);
	}

	if (bM2)
	{
		UMaterialParameterCollection* MPC = RanV420BakeImpl::EnsureRanVisualsMPCV420(bDryRun);
		RanV420BakeImpl::BakeM2CharacterMastersAndReparent(MPC, bDryRun);
		RanV420BakeImpl::BakeM2WeaponAuras(bDryRun);
		RanV420BakeImpl::BakeM2WeaponAuraEmbersNiagara(bDryRun);
		RanV420BakeImpl::BakeM2BlenderHeroImports(bDryRun);
	}

	if (bM3)
	{
		RanV420BakeImpl::BakeM3HitFlashOverlayMaterial(bDryRun);
		RanV420BakeImpl::BakeM3ImpactDecalMaterials(bDryRun);
		RanV420BakeImpl::BakeM3WeaponTrailNiagara(bDryRun);
		RanV420BakeImpl::BakeM3UpgradeCombatNiagaraSystems(bDryRun);
	}

	if (bDumpBossRefSkel && !bDryRun)
	{
		RanV420BakeImpl::DumpBossRefSkelJson();
	}

	if (bDumpBossRefSkels && !bDryRun)
	{
		RanV420BakeImpl::DumpBossGroupRefSkelsJson();
	}

	if (bImport)
	{
		RanV420BakeImpl::RunImportPbrMaps(bDryRun);
	}

	UE_LOG(LogRanV420Bake, Display, TEXT("=== RanV420AssetBake completed successfully ==="));
	return 0;
#else
	return 0;
#endif
}
