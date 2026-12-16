#include "RanV410AssetBakeCommandlet.h"
#include "RanNpcAnimHelper.h"

#if WITH_EDITOR
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "Factories/TextureFactory.h"
#include "HAL/FileManager.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionClamp.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCosine.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionSmoothStep.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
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
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "Rendering/SkeletalMeshModel.h"
#include "SkeletalMeshAttributes.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "UObject/SavePackage.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogRanV410Bake, Log, All);

URanV410AssetBakeCommandlet::URanV410AssetBakeCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
	HelpDescription = TEXT("UEZEST v4.1.0 offline asset baker for R1 visual parity and R2-R4 Style #3 assets.");
}

#if WITH_EDITOR
namespace RanV410BakeImpl
{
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
			UE_LOG(LogRanV410Bake, Error, TEXT("Failed to save package %s (%s)"), *PkgName, *FileName);
		}
		return bSaved;
	}

	static bool ConnectExprChecked(UMaterialExpression* FromExpr, const TCHAR* FromPin, UMaterialExpression* ToExpr, const TCHAR* ToPin)
	{
		const bool bOk = UMaterialEditingLibrary::ConnectMaterialExpressions(FromExpr, FromPin, ToExpr, ToPin);
		if (!bOk)
		{
			UE_LOG(LogRanV410Bake, Error, TEXT("ConnectMaterialExpressions FAILED: %s(%s) -> %s(%s)"),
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
			UE_LOG(LogRanV410Bake, Error, TEXT("ConnectMaterialProperty FAILED: %s(%s) -> Prop(%d)"),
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

	// Deterministic 2D value noise & FBM for procedural PBR textures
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

	// =========================================================================
	// Spatial-Hash Normal Smoothing (shared by Map StaticMeshes & Character SkelMeshes)
	// =========================================================================
	static bool IsTerrainMaterialSlotName(const FString& SlotName)
	{
		static const TCHAR* TerrainTokens[] = {
			TEXT("gazon"), TEXT("grass"), TEXT("gress"), TEXT("dirt"), TEXT("hill"),
			TEXT("sand"), TEXT("rock"), TEXT("cliff"), TEXT("terrain"), TEXT("ground"), TEXT("moss")
		};
		for (const TCHAR* Tok : TerrainTokens)
		{
			if (SlotName.Contains(Tok, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	static bool IsSkinOrFaceSlotName(const FString& SlotName)
	{
		return SlotName.Contains(TEXT("face"), ESearchCase::IgnoreCase)
			|| SlotName.Contains(TEXT("head"), ESearchCase::IgnoreCase)
			|| SlotName.Contains(TEXT("skin"), ESearchCase::IgnoreCase);
	}

	static int32 SmoothMeshDescriptionNormals(
		FMeshDescription& MD,
		TFunctionRef<float(FPolygonGroupID)> GetCosCreaseForGroup,
		float WeldToleranceCm = 0.05f)
	{
		TVertexAttributesConstRef<FVector3f> Positions = MD.VertexAttributes().GetAttributesRef<FVector3f>(MeshAttribute::Vertex::Position);
		TVertexInstanceAttributesRef<FVector3f> Normals = MD.VertexInstanceAttributes().GetAttributesRef<FVector3f>(MeshAttribute::VertexInstance::Normal);
		if (!Positions.IsValid() || !Normals.IsValid())
		{
			return 0;
		}

		struct FInstanceTriInfo
		{
			FVertexInstanceID InstanceID;
			FVector3f Pos;
			FVector3f WeightedNormal; // Area * UnitFaceNormal
			FVector3f UnitNormal;
			float CosCrease;
		};

		TArray<FInstanceTriInfo> Entries;
		Entries.Reserve(MD.VertexInstances().Num());

		// Spatial hash cell size = 0.25 cm (safe >= WeldToleranceCm)
		const float CellSize = 0.25f;
		const float InvCell = 1.0f / CellSize;
		const float WeldTolSq = WeldToleranceCm * WeldToleranceCm;
		TMap<FIntVector, TArray<int32>> Grid;
		Grid.Reserve(MD.Vertices().Num());

		auto ToCell = [InvCell](const FVector3f& P) -> FIntVector
		{
			return FIntVector(
				FMath::FloorToInt(P.X * InvCell),
				FMath::FloorToInt(P.Y * InvCell),
				FMath::FloorToInt(P.Z * InvCell));
		};

		for (const FTriangleID TriID : MD.Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexInstanceID> TriVIs = MD.GetTriangleVertexInstances(TriID);
			if (TriVIs.Num() != 3) continue;

			const FVector3f P0 = Positions[MD.GetVertexInstanceVertex(TriVIs[0])];
			const FVector3f P1 = Positions[MD.GetVertexInstanceVertex(TriVIs[1])];
			const FVector3f P2 = Positions[MD.GetVertexInstanceVertex(TriVIs[2])];

			// Cross product magnitude is 2 * Area; sign checked against existing instance normals so winding is never flipped
			FVector3f CrossN = FVector3f::CrossProduct(P1 - P0, P2 - P0);
			const float Len = CrossN.Size();
			if (Len <= 1e-6f) continue;

			FVector3f UnitN = CrossN / Len;
			// Match existing average normal hemisphere if valid, to preserve UE winding convention
			const FVector3f ExistingAvg = (Normals[TriVIs[0]] + Normals[TriVIs[1]] + Normals[TriVIs[2]]);
			if (ExistingAvg.SizeSquared() > 1e-5f && FVector3f::DotProduct(UnitN, ExistingAvg) < 0.0f)
			{
				UnitN = -UnitN;
			}
			const float Area = 0.5f * Len;
			const FPolygonGroupID PG = MD.GetTrianglePolygonGroup(TriID);
			const float CosCrease = GetCosCreaseForGroup(PG);

			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const FVertexInstanceID VI = TriVIs[Corner];
				const FVector3f Pos = Positions[MD.GetVertexInstanceVertex(VI)];
				const int32 EntryIdx = Entries.Num();
				Entries.Add({ VI, Pos, UnitN * Area, UnitN, CosCrease });
				Grid.FindOrAdd(ToCell(Pos)).Add(EntryIdx);
			}
		}

		int32 ModifiedCount = 0;
		TArray<FVector3f> OutNormals;
		OutNormals.SetNum(Entries.Num());

		for (int32 i = 0; i < Entries.Num(); ++i)
		{
			const FInstanceTriInfo& E = Entries[i];
			const FIntVector C = ToCell(E.Pos);
			FVector3f Accum = FVector3f::ZeroVector;

			for (int32 dx = -1; dx <= 1; ++dx)
			{
				for (int32 dy = -1; dy <= 1; ++dy)
				{
					for (int32 dz = -1; dz <= 1; ++dz)
					{
						if (const TArray<int32>* Bucket = Grid.Find(FIntVector(C.X + dx, C.Y + dy, C.Z + dz)))
						{
							for (int32 j : *Bucket)
							{
								const FInstanceTriInfo& Other = Entries[j];
								if (FVector3f::DistSquared(E.Pos, Other.Pos) <= WeldTolSq)
								{
									const float Threshold = FMath::Min(E.CosCrease, Other.CosCrease);
									if (FVector3f::DotProduct(E.UnitNormal, Other.UnitNormal) >= Threshold)
									{
										Accum += Other.WeightedNormal;
									}
								}
							}
						}
					}
				}
			}

			if (Accum.SizeSquared() > 1e-8f)
			{
				OutNormals[i] = Accum.GetSafeNormal();
			}
			else
			{
				OutNormals[i] = E.UnitNormal;
			}
		}

		for (int32 i = 0; i < Entries.Num(); ++i)
		{
			const FVector3f OldN = Normals[Entries[i].InstanceID];
			if (!OldN.Equals(OutNormals[i], 1e-4f))
			{
				++ModifiedCount;
			}
			Normals[Entries[i].InstanceID] = OutNormals[i];
		}

		return ModifiedCount;
	}

	// =========================================================================
	// R1-1: Rigged NPC & Mob Animation Uprightness / Scale / Grounding Bake
	// =========================================================================
	static int32 FindFirstBoneIndex(const FReferenceSkeleton& RefSkel, std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* Name : Names)
		{
			const int32 Idx = RefSkel.FindBoneIndex(FName(Name));
			if (Idx != INDEX_NONE) return Idx;
		}
		return INDEX_NONE;
	}

	static bool IsBoneAncestorOf(const FReferenceSkeleton& RefSkel, int32 AncestorIdx, int32 ChildIdx)
	{
		if (AncestorIdx == INDEX_NONE || ChildIdx == INDEX_NONE) return false;
		int32 Cur = ChildIdx;
		while (Cur != INDEX_NONE)
		{
			if (Cur == AncestorIdx) return true;
			Cur = RefSkel.GetParentIndex(Cur);
		}
		return false;
	}

	static void EvaluateAnimFrameComponentSpace(
		const FReferenceSkeleton& RefSkel,
		const IAnimationDataModel* DataModel,
		int32 FrameIndex,
		TArray<FTransform>& OutCompSpace)
	{
		const int32 NumBones = RefSkel.GetNum();
		const TArray<FTransform>& RefPose = RefSkel.GetRefBonePose();
		OutCompSpace.SetNum(NumBones);

		const int32 NumKeys = DataModel ? FMath::Max(DataModel->GetNumberOfKeys(), 1) : 1;
		const FFrameNumber SampleFrame(FMath::Clamp(FrameIndex, 0, NumKeys - 1));

		for (int32 i = 0; i < NumBones; ++i)
		{
			FTransform Local = RefPose[i];
			const FName BoneName = RefSkel.GetBoneName(i);
			if (DataModel && DataModel->IsValidBoneTrackName(BoneName))
			{
				Local = DataModel->GetBoneTrackTransform(BoneName, SampleFrame);
			}
			const int32 ParentIdx = RefSkel.GetParentIndex(i);
			OutCompSpace[i] = (ParentIdx != INDEX_NONE) ? (Local * OutCompSpace[ParentIdx]) : Local;
		}
	}

	static int32 BakeR1RiggedAnims(bool bDryRun)
	{
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> SkelAssets;
		AR.GetAssetsByPath(TEXT("/Game/RanChars/NpcRigged"), SkelAssets, true);
		AR.GetAssetsByPath(TEXT("/Game/RanChars/CrowsRigged"), SkelAssets, true);

		int32 FixedAnims = 0;
		int32 AuditedRigs = 0;

		for (const FAssetData& AD : SkelAssets)
		{
			if (AD.AssetClassPath.GetAssetName() != TEXT("SkeletalMesh")) continue;

			USkeletalMesh* SkelMesh = Cast<USkeletalMesh>(AD.GetAsset());
			if (!SkelMesh) continue;
			if (FRanNpcAnimHelper::IsNonHumanoidCrowAsset(SkelMesh->GetName())) continue;

			++AuditedRigs;
			const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
			const int32 HeadIdx = FindFirstBoneIndex(RefSkel, { TEXT("Bip01_Head"), TEXT("Bip01_Neck"), TEXT("Bip01_Spine2"), TEXT("Head") });
			const int32 LFootIdx = FindFirstBoneIndex(RefSkel, { TEXT("Bip01_L_Foot"), TEXT("Bip01_L_Calf"), TEXT("L_Foot") });
			const int32 RFootIdx = FindFirstBoneIndex(RefSkel, { TEXT("Bip01_R_Foot"), TEXT("Bip01_R_Calf"), TEXT("R_Foot") });
			const int32 LToeIdx = FindFirstBoneIndex(RefSkel, { TEXT("Bip01_L_Toe0") });
			const int32 RToeIdx = FindFirstBoneIndex(RefSkel, { TEXT("Bip01_R_Toe0") });
			if (HeadIdx == INDEX_NONE || (LFootIdx == INDEX_NONE && RFootIdx == INDEX_NONE))
			{
				continue;
			}

			// Choose lowest common ancestor control bone (prefer Bip01, fallback Bip01_Pelvis, fallback bone 0)
			int32 CtrlBoneIdx = RefSkel.FindBoneIndex(TEXT("Bip01"));
			const int32 SampleFootIdx = (LFootIdx != INDEX_NONE) ? LFootIdx : RFootIdx;
			if (CtrlBoneIdx == INDEX_NONE || !IsBoneAncestorOf(RefSkel, CtrlBoneIdx, HeadIdx) || !IsBoneAncestorOf(RefSkel, CtrlBoneIdx, SampleFootIdx))
			{
				CtrlBoneIdx = RefSkel.FindBoneIndex(TEXT("Bip01_Pelvis"));
				if (CtrlBoneIdx == INDEX_NONE || !IsBoneAncestorOf(RefSkel, CtrlBoneIdx, HeadIdx) || !IsBoneAncestorOf(RefSkel, CtrlBoneIdx, SampleFootIdx))
				{
					CtrlBoneIdx = 0;
				}
			}
			const FName CtrlBoneName = RefSkel.GetBoneName(CtrlBoneIdx);
			const int32 CtrlParentIdx = RefSkel.GetParentIndex(CtrlBoneIdx);

			// Find ALL UAnimSequence clips in this asset's folder (Idle, Talk, Walk, Attack, Skill, Die, etc.)
			const FString FolderPath = FPackageName::GetLongPackagePath(AD.PackageName.ToString());
			TArray<FAssetData> FolderAssets;
			AR.GetAssetsByPath(*FolderPath, FolderAssets, true);

			for (const FAssetData& AnimAD : FolderAssets)
			{
				if (AnimAD.AssetClassPath.GetAssetName() != TEXT("AnimSequence")) continue;
				UAnimSequence* Seq = Cast<UAnimSequence>(AnimAD.GetAsset());
				if (!Seq) continue;

				const IAnimationDataModel* DM = Seq->GetDataModel();
				if (!DM) continue;
				const int32 NumKeys = FMath::Max(DM->GetNumberOfKeys(), 1);

				// Do not force Die clip upright if it is intentionally lying down during death,
				// UNLESS its scale is severely broken or its idle wasn't upright — check scale/ground first
				const bool bIsDieClip = Seq->GetName().EndsWith(TEXT("Die"), ESearchCase::IgnoreCase);

				TArray<FTransform> CompSpace;
				EvaluateAnimFrameComponentSpace(RefSkel, DM, 0, CompSpace);

				const FVector HeadPos = CompSpace[HeadIdx].GetLocation();
				FVector FootAvg = FVector::ZeroVector;
				int32 FootCnt = 0;
				if (LFootIdx != INDEX_NONE) { FootAvg += CompSpace[LFootIdx].GetLocation(); ++FootCnt; }
				if (RFootIdx != INDEX_NONE) { FootAvg += CompSpace[RFootIdx].GetLocation(); ++FootCnt; }
				FootAvg /= static_cast<float>(FootCnt);

				const FVector SpineVec = HeadPos - FootAvg;
				const float SpineLen = SpineVec.Size();
				if (SpineLen < 1.0f) continue;

				const FVector SpineDir = SpineVec / SpineLen;
				const bool bNeedsOrient = !bIsDieClip && (SpineDir.Z < 0.72f);
				const bool bNeedsScale = (SpineLen > 235.0f) || (SpineLen < 95.0f);

				const FQuat QCorr = bNeedsOrient ? FQuat::FindBetweenNormals(SpineDir, FVector::UpVector) : FQuat::Identity;
				const float TargetSpineLen = 166.0f; // matches ~176cm total standing height (head bone to crown ~10cm)
				const float SCorr = bNeedsScale ? (TargetSpineLen / SpineLen) : 1.0f;

				auto TransformPt = [&](const FVector& P) -> FVector
				{
					return QCorr.RotateVector(P * SCorr);
				};

				float MinSoleZ = TNumericLimits<float>::Max();
				if (LToeIdx != INDEX_NONE) MinSoleZ = FMath::Min(MinSoleZ, TransformPt(CompSpace[LToeIdx].GetLocation()).Z - 2.0f);
				if (RToeIdx != INDEX_NONE) MinSoleZ = FMath::Min(MinSoleZ, TransformPt(CompSpace[RToeIdx].GetLocation()).Z - 2.0f);
				if (LToeIdx == INDEX_NONE && LFootIdx != INDEX_NONE) MinSoleZ = FMath::Min(MinSoleZ, TransformPt(CompSpace[LFootIdx].GetLocation()).Z - 6.0f);
				if (RToeIdx == INDEX_NONE && RFootIdx != INDEX_NONE) MinSoleZ = FMath::Min(MinSoleZ, TransformPt(CompSpace[RFootIdx].GetLocation()).Z - 6.0f);

				const float ZShift = (MinSoleZ < TNumericLimits<float>::Max() * 0.5f) ? -MinSoleZ : 0.0f;
				const bool bNeedsZ = !bIsDieClip && (FMath::Abs(ZShift) > 12.0f);

				if (!bNeedsOrient && !bNeedsScale && !bNeedsZ)
				{
					continue;
				}

				const FTransform CompCorr(QCorr, FVector(0.0, 0.0, bIsDieClip ? 0.0 : ZShift), FVector(SCorr));

				TArray<FVector> PosKeys;
				TArray<FQuat> RotKeys;
				TArray<FVector> ScaleKeys;
				PosKeys.Reserve(NumKeys);
				RotKeys.Reserve(NumKeys);
				ScaleKeys.Reserve(NumKeys);

				for (int32 k = 0; k < NumKeys; ++k)
				{
					EvaluateAnimFrameComponentSpace(RefSkel, DM, k, CompSpace);
					const FTransform OldCompCtrl = CompSpace[CtrlBoneIdx];
					const FTransform OldCompParent = (CtrlParentIdx != INDEX_NONE) ? CompSpace[CtrlParentIdx] : FTransform::Identity;
					const FTransform NewCompCtrl = OldCompCtrl * CompCorr;
					const FTransform NewLocalCtrl = NewCompCtrl * OldCompParent.Inverse();
					PosKeys.Add(NewLocalCtrl.GetLocation());
					RotKeys.Add(NewLocalCtrl.GetRotation().GetNormalized());
					ScaleKeys.Add(NewLocalCtrl.GetScale3D());
				}

				if (!bDryRun)
				{
					Seq->Modify();
					IAnimationDataController& Controller = Seq->GetController();
					IAnimationDataController::FScopedBracket Bracket(
						Controller,
						FText::FromString(TEXT("RanV410 Normalize Uprightness & Scale")),
						false);
					if (!DM->IsValidBoneTrackName(CtrlBoneName))
					{
						Controller.AddBoneCurve(CtrlBoneName, false);
					}
					Controller.SetBoneTrackKeys(CtrlBoneName, PosKeys, RotKeys, ScaleKeys, false);
					Seq->PostEditChange();
					SaveAssetPackage(Seq, false);
				}

				++FixedAnims;
				UE_LOG(LogRanV410Bake, Display, TEXT("[R1-1] Normalized Anim %s (bone=%s, orient=%d, scale=%.3f, zShift=%.1f)"),
					*Seq->GetName(), *CtrlBoneName.ToString(), bNeedsOrient ? 1 : 0, SCorr, ZShift);
			}
		}

		UE_LOG(LogRanV410Bake, Display, TEXT("[R1-1] Audited %d rigged NPC/Mob meshes; normalized %d anim clips."), AuditedRigs, FixedAnims);
		return FixedAnims;
	}

	static int32 BakeR1StaticCrowMeshes(bool bDryRun)
	{
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> CrowAssets;
		AR.GetAssetsByPath(TEXT("/Game/RanChars/Crows"), CrowAssets, true);

		// Also collect unrigged NPC asset names from CrowChfMap.tsv
		TSet<FString> UnriggedNpcMeshNames;
		const FString TsvPath = FPaths::ProjectContentDir() / TEXT("RanData/CrowChfMap.tsv");
		FString TsvContent;
		if (FFileHelper::LoadFileToString(TsvContent, *TsvPath))
		{
			TArray<FString> Lines;
			TsvContent.ParseIntoArrayLines(Lines);
			for (int32 i = 1; i < Lines.Num(); ++i)
			{
				TArray<FString> Cols;
				Lines[i].ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() >= 3)
				{
					const FString ChfStem = Cols[1].TrimStartAndEnd();
					const FString AssetName = Cols[2].TrimStartAndEnd();
					const FString RigPath = (Cols.Num() >= 4) ? Cols[3].TrimStartAndEnd() : FString();
					if (RigPath.IsEmpty() && !AssetName.IsEmpty()
						&& (ChfStem.Contains(TEXT("npc"), ESearchCase::IgnoreCase) || AssetName.Contains(TEXT("npc"), ESearchCase::IgnoreCase)))
					{
						UnriggedNpcMeshNames.Add(AssetName);
					}
				}
			}
		}

		int32 FixedStatic = 0;
		for (const FAssetData& AD : CrowAssets)
		{
			if (AD.AssetClassPath.GetAssetName() != TEXT("StaticMesh")) continue;
			const FString Name = AD.AssetName.ToString();
			const bool bIsTrans = Name.Equals(TEXT("SM_Crow_trans"), ESearchCase::IgnoreCase);
			const bool bIsNpcStatic = Name.Contains(TEXT("npc"), ESearchCase::IgnoreCase) || UnriggedNpcMeshNames.Contains(Name);
			if (!bIsTrans && !bIsNpcStatic) continue;
			if (!bIsTrans && FRanNpcAnimHelper::IsNonHumanoidCrowAsset(Name)) continue;

			UStaticMesh* Mesh = Cast<UStaticMesh>(AD.GetAsset());
			if (!Mesh) continue;
			FMeshDescription* MD = Mesh->GetMeshDescription(0);
			if (!MD) continue;

			TVertexAttributesRef<FVector3f> Positions = MD->VertexAttributes().GetAttributesRef<FVector3f>(MeshAttribute::Vertex::Position);
			TVertexInstanceAttributesRef<FVector3f> Normals = MD->VertexInstanceAttributes().GetAttributesRef<FVector3f>(MeshAttribute::VertexInstance::Normal);
			if (!Positions.IsValid()) continue;

			FBox3f Box(ForceInit);
			for (const FVertexID VID : MD->Vertices().GetElementIDs())
			{
				Box += Positions[VID];
			}
			if (!Box.IsValid) continue;

			const FVector3f Size = Box.GetSize();
			FQuat4f RotFix = FQuat4f::Identity;
			float ScaleFix = 1.0f;
			bool bNeedsFix = false;

			if (bIsTrans)
			{
				const float MaxXY = FMath::Max(Size.X, Size.Y);
				if (MaxXY > 250.0f)
				{
					ScaleFix = 140.0f / MaxXY;
					bNeedsFix = true;
				}
				if (FMath::Abs(Box.Min.Z * ScaleFix) > 6.0f || Box.GetCenter().Size2D() * ScaleFix > 25.0f)
				{
					bNeedsFix = true;
				}
			}
			else
			{
				if (Size.Z < Size.X * 0.55f && Size.X >= Size.Y)
				{
					RotFix = FQuat4f(FRotator3f(90.0f, 0.0f, 0.0f));
					bNeedsFix = true;
				}
				else if (Size.Z < Size.Y * 0.55f && Size.Y > Size.X)
				{
					RotFix = FQuat4f(FRotator3f(0.0f, 0.0f, 90.0f));
					bNeedsFix = true;
				}

				FBox3f RotBox(ForceInit);
				for (const FVertexID VID : MD->Vertices().GetElementIDs())
				{
					RotBox += RotFix.RotateVector(Positions[VID]);
				}
				const float RotHeight = RotBox.GetSize().Z;
				if (RotHeight > 235.0f || (RotHeight > 1.0f && RotHeight < 95.0f))
				{
					ScaleFix = 175.0f / RotHeight;
					bNeedsFix = true;
				}
				if (FMath::Abs(RotBox.Min.Z * ScaleFix) > 8.0f)
				{
					bNeedsFix = true;
				}
			}

			if (!bNeedsFix) continue;

			FBox3f ScaledBox(ForceInit);
			for (const FVertexID VID : MD->Vertices().GetElementIDs())
			{
				ScaledBox += RotFix.RotateVector(Positions[VID]) * ScaleFix;
			}
			const FVector3f Center = ScaledBox.GetCenter();
			const FVector3f Offset(-Center.X, -Center.Y, -ScaledBox.Min.Z);

			if (!bDryRun)
			{
				Mesh->Modify();
				for (const FVertexID VID : MD->Vertices().GetElementIDs())
				{
					Positions[VID] = RotFix.RotateVector(Positions[VID]) * ScaleFix + Offset;
				}
				if (Normals.IsValid())
				{
					for (const FVertexInstanceID VI : MD->VertexInstances().GetElementIDs())
					{
						Normals[VI] = RotFix.RotateVector(Normals[VI]).GetSafeNormal();
					}
				}
				Mesh->CommitMeshDescription(0);
				Mesh->Build(false);
				SaveAssetPackage(Mesh, false);
			}
			++FixedStatic;
			UE_LOG(LogRanV410Bake, Display, TEXT("[R1-1] Fixed Static Crow %s (scale=%.3f)"), *Name, ScaleFix);
		}
		UE_LOG(LogRanV410Bake, Display, TEXT("[R1-1] Fixed %d static SM_Crow*npc* / SM_Crow_trans meshes."), FixedStatic);
		return FixedStatic;
	}

	// =========================================================================
	// R1-2: Smooth Terrain/Hills StaticMesh Normals under /Game/Maps/
	// =========================================================================
	static int32 BakeR1MapStaticMeshes(bool bDryRun)
	{
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> MapAssets;
		AR.GetAssetsByPath(TEXT("/Game/Maps"), MapAssets, true);

		const float CosTerrain = FMath::Cos(FMath::DegreesToRadians(55.0f)); // 0.5736
		const float CosArch = FMath::Cos(FMath::DegreesToRadians(38.0f));    // 0.7880

		int32 Processed = 0;
		for (const FAssetData& AD : MapAssets)
		{
			if (AD.AssetClassPath.GetAssetName() != TEXT("StaticMesh")) continue;
			UStaticMesh* Mesh = Cast<UStaticMesh>(AD.GetAsset());
			if (!Mesh) continue;

			FMeshDescription* MD = Mesh->GetMeshDescription(0);
			if (!MD) continue;

			FStaticMeshAttributes Attrs(*MD);
			TPolygonGroupAttributesConstRef<FName> SlotNames = Attrs.GetPolygonGroupMaterialSlotNames();

			TMap<FPolygonGroupID, float> GroupCreaseMap;
			for (const FPolygonGroupID PG : MD->PolygonGroups().GetElementIDs())
			{
				FString MatSlot = SlotNames.IsValid() ? SlotNames[PG].ToString() : FString();
				const int32 MatIdx = Mesh->GetMaterialIndex(SlotNames.IsValid() ? SlotNames[PG] : NAME_None);
				if (MatIdx != INDEX_NONE)
				{
					if (UMaterialInterface* Mat = Mesh->GetMaterial(MatIdx))
					{
						MatSlot += TEXT(" ") + Mat->GetName();
					}
				}
				const bool bTerrain = IsTerrainMaterialSlotName(MatSlot);
				GroupCreaseMap.Add(PG, bTerrain ? CosTerrain : CosArch);
			}

			const int32 ModifiedNormals = SmoothMeshDescriptionNormals(*MD, [&GroupCreaseMap, CosArch](FPolygonGroupID PG)
			{
				const float* Found = GroupCreaseMap.Find(PG);
				return Found ? *Found : CosArch;
			}, 0.05f);

			bool bNeedsBuildSettings = false;
			if (Mesh->GetNumSourceModels() > 0)
			{
				FMeshBuildSettings& BS = Mesh->GetSourceModel(0).BuildSettings;
				bNeedsBuildSettings = BS.bRecomputeNormals || !BS.bRecomputeTangents || !BS.bUseMikkTSpace;
			}

			if (ModifiedNormals > 0 || bNeedsBuildSettings)
			{
				if (!bDryRun)
				{
					Mesh->Modify();
					if (Mesh->GetNumSourceModels() > 0)
					{
						FMeshBuildSettings& BS = Mesh->GetSourceModel(0).BuildSettings;
						BS.bRecomputeNormals = false;
						BS.bRecomputeTangents = true;
						BS.bUseMikkTSpace = true;
					}
					FStaticMeshOperations::ComputeTriangleTangentsAndNormals(*MD, 0.0f);
					FStaticMeshOperations::ComputeMikktTangents(*MD, true);
					Mesh->CommitMeshDescription(0);
					Mesh->Build(false);
					SaveAssetPackage(Mesh, false);
				}
				++Processed;
				UE_LOG(LogRanV410Bake, Display, TEXT("[R1-2] Smoothed map mesh %s (%d vertex-instance normals updated)"), *Mesh->GetName(), ModifiedNormals);
			}
		}
		UE_LOG(LogRanV410Bake, Display, TEXT("[R1-2] Smoothed %d map StaticMeshes under /Game/Maps/."), Processed);
		return Processed;
	}

	// =========================================================================
	// R1-3: Smooth Character Faces/Hair/PlayerV2 SkeletalMeshes & Tune Skin Material
	// =========================================================================
	static int32 BakeR1CharacterSkelMeshes(bool bDryRun)
	{
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> CharAssets;
		AR.GetAssetsByPath(TEXT("/Game/RanChars/Faces"), CharAssets, true);
		AR.GetAssetsByPath(TEXT("/Game/RanChars/Hair"), CharAssets, true);
		AR.GetAssetsByPath(TEXT("/Game/RanChars/PlayerV2"), CharAssets, true);
		AR.GetAssetsByPath(TEXT("/Game/RanChars/NpcRigged"), CharAssets, true);

		int32 SmoothedSkels = 0;
		for (const FAssetData& AD : CharAssets)
		{
			if (AD.AssetClassPath.GetAssetName() != TEXT("SkeletalMesh")) continue;
			USkeletalMesh* SkelMesh = Cast<USkeletalMesh>(AD.GetAsset());
			if (!SkelMesh) continue;

			FMeshDescription* MD = SkelMesh->GetMeshDescription(0);
			if (!MD) continue;

			const FString PkgPath = AD.PackageName.ToString();
			const bool bIsFaceOrHead = PkgPath.Contains(TEXT("/Faces/"), ESearchCase::IgnoreCase)
				|| SkelMesh->GetName().Contains(TEXT("Face"), ESearchCase::IgnoreCase);
			const bool bIsNpc = PkgPath.Contains(TEXT("/NpcRigged/"), ESearchCase::IgnoreCase);

			FSkeletalMeshAttributes SkelAttrs(*MD);
			TPolygonGroupAttributesConstRef<FName> SlotNames = SkelAttrs.GetPolygonGroupMaterialSlotNames();
			const TArray<FSkeletalMaterial>& Mats = SkelMesh->GetMaterials();

			TMap<FPolygonGroupID, float> GroupCreaseMap;
			for (const FPolygonGroupID PG : MD->PolygonGroups().GetElementIDs())
			{
				FString SlotStr = SlotNames.IsValid() ? SlotNames[PG].ToString() : FString();
				for (const FSkeletalMaterial& SM : Mats)
				{
					if (SM.MaterialSlotName == (SlotNames.IsValid() ? SlotNames[PG] : NAME_None) && SM.MaterialInterface)
					{
						SlotStr += TEXT(" ") + SM.MaterialInterface->GetName();
						break;
					}
				}
				const bool bSkinSlot = bIsFaceOrHead || IsSkinOrFaceSlotName(SlotStr);
				// Face/skin gets full contour smoothing (dot >= -0.25) so low-poly jaw/nose edges smooth below 10% split normals
				GroupCreaseMap.Add(PG, bSkinSlot ? -0.25f : (bIsNpc ? 0.45f : 0.40f));
			}

			const int32 ModifiedNormals = SmoothMeshDescriptionNormals(*MD, [&GroupCreaseMap](FPolygonGroupID PG)
			{
				const float* Found = GroupCreaseMap.Find(PG);
				return Found ? *Found : 0.40f;
			}, 0.05f);

			FSkeletalMeshLODInfo* LOD0Info = SkelMesh->GetLODInfo(0);
			const bool bNeedsBuildFlags = LOD0Info && (LOD0Info->BuildSettings.bRecomputeNormals || !LOD0Info->BuildSettings.bRecomputeTangents);

			if (ModifiedNormals > 0 || bNeedsBuildFlags)
			{
				if (!bDryRun)
				{
					SkelMesh->Modify();
					if (LOD0Info)
					{
						LOD0Info->BuildSettings.bRecomputeNormals = false;
						LOD0Info->BuildSettings.bRecomputeTangents = true;
						LOD0Info->BuildSettings.bUseMikkTSpace = true;
					}
					USkeletalMesh::FCommitMeshDescriptionParams CommitParams;
					CommitParams.bMarkPackageDirty = true;
					SkelMesh->CommitMeshDescription(0, CommitParams);
					SkelMesh->Build();
					SaveAssetPackage(SkelMesh, false);
				}
				++SmoothedSkels;
			}
		}

		// Tune M_RanChar_Skel & M_RanChar_Skel_Masked: Roughness = 0.52, Specular = 0.32
		for (const TCHAR* MatPath : { TEXT("/Game/RanChars/M_RanChar_Skel.M_RanChar_Skel"), TEXT("/Game/RanChars/M_RanChar_Skel_Masked.M_RanChar_Skel_Masked") })
		{
			if (UMaterial* Mat = LoadObject<UMaterial>(nullptr, MatPath))
			{
				if (!bDryRun)
				{
					Mat->Modify();
					UMaterialExpressionScalarParameter* RoughParam = nullptr;
					UMaterialExpressionScalarParameter* SpecParam = nullptr;
					for (UMaterialExpression* Expr : UMaterialEditingLibrary::GetMaterialExpressions(Mat))
					{
						if (UMaterialExpressionScalarParameter* SP = Cast<UMaterialExpressionScalarParameter>(Expr))
						{
							if (SP->ParameterName == TEXT("CharRoughness")) RoughParam = SP;
							else if (SP->ParameterName == TEXT("CharSpecular")) SpecParam = SP;
						}
					}
					if (!RoughParam)
					{
						RoughParam = Cast<UMaterialExpressionScalarParameter>(
							UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -250, 120));
						RoughParam->ParameterName = TEXT("CharRoughness");
					}
					RoughParam->DefaultValue = 0.52f;
					ConnectPropChecked(RoughParam, TEXT(""), EMaterialProperty::MP_Roughness);

					if (!SpecParam)
					{
						SpecParam = Cast<UMaterialExpressionScalarParameter>(
							UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -250, 220));
						SpecParam->ParameterName = TEXT("CharSpecular");
					}
					SpecParam->DefaultValue = 0.32f;
					ConnectPropChecked(SpecParam, TEXT(""), EMaterialProperty::MP_Specular);

					Mat->bUsedWithSkeletalMesh = true;
					Mat->bUsedWithStaticLighting = true;
					TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(Mat);
					for (const FString& Err : Errors)
					{
						UE_LOG(LogRanV410Bake, Error, TEXT("[R1-3] Material compile error on %s: %s"), *Mat->GetName(), *Err);
					}
					SaveAssetPackage(Mat, false);
				}
				UE_LOG(LogRanV410Bake, Display, TEXT("[R1-3] Tuned %s (Roughness=0.52, Specular=0.32)"), *Mat->GetName());
			}
		}

		UE_LOG(LogRanV410Bake, Display, TEXT("[R1-3] Smoothed %d character/NPC SkeletalMeshes."), SmoothedSkels);
		return SmoothedSkels;
	}

	// =========================================================================
	// R1-4: Fix Untextured PhongSurfaceMaterial Crows/NPCs (M_sc_npc_changgo, M_sc_npc_che, etc.)
	// =========================================================================
	static int32 BakeR1FixUntexturedCrowMaterials(bool bDryRun)
	{
		UMaterial* RanCharSkelMat = LoadObject<UMaterial>(nullptr, TEXT("/Game/RanChars/M_RanChar_Skel.M_RanChar_Skel"));
		if (!RanCharSkelMat)
		{
			UE_LOG(LogRanV410Bake, Error, TEXT("[R1-4] Missing /Game/RanChars/M_RanChar_Skel.M_RanChar_Skel"));
			return 0;
		}
		if (!bDryRun && (!RanCharSkelMat->bUsedWithStaticLighting || !RanCharSkelMat->bUsedWithSkeletalMesh))
		{
			RanCharSkelMat->Modify();
			RanCharSkelMat->bUsedWithStaticLighting = true;
			RanCharSkelMat->bUsedWithSkeletalMesh = true;
			UMaterialEditingLibrary::RecompileMaterial(RanCharSkelMat);
			SaveAssetPackage(RanCharSkelMat, false);
		}

		// Collect read-only source texture candidates under D:\Juver2010\Client_Slim_20261205\textures\mob (and textures\ fallback)
		TArray<FString> MobTexFiles;
		TArray<FString> AllTexFiles;
		const FString MobTexDir = TEXT("D:/Juver2010/Client_Slim_20261205/textures/mob");
		const FString AllTexDir = TEXT("D:/Juver2010/Client_Slim_20261205/textures");
		if (FPaths::DirectoryExists(MobTexDir))
		{
			IFileManager::Get().FindFilesRecursive(MobTexFiles, *MobTexDir, TEXT("*.*"), true, false, false);
		}
		if (FPaths::DirectoryExists(AllTexDir))
		{
			IFileManager::Get().FindFilesRecursive(AllTexFiles, *AllTexDir, TEXT("*.*"), true, false, false);
		}

		auto IsSupportedTexExt = [](const FString& Path) -> bool
		{
			const FString Ext = FPaths::GetExtension(Path).ToLower();
			return Ext == TEXT("tga") || Ext == TEXT("dds") || Ext == TEXT("png") || Ext == TEXT("bmp");
		};
		auto IsAuxMapSuffix = [](const FString& BaseName) -> bool
		{
			const FString L = BaseName.ToLower();
			return L.EndsWith(TEXT("_s")) || L.EndsWith(TEXT("_n")) || L.EndsWith(TEXT("_e")) || L.EndsWith(TEXT("_m"));
		};
		auto FindSourceTextureForStem = [&](const FString& Stem) -> FString
		{
			auto SearchList = [&](const TArray<FString>& Files) -> FString
			{
				const FString StemLower = Stem.ToLower();
				const FString StemSpace = StemLower.Replace(TEXT("_"), TEXT(" "));
				// 1. Exact stem match (.tga, .dds, .png)
				for (const FString& File : Files)
				{
					if (!IsSupportedTexExt(File)) continue;
					const FString Base = FPaths::GetBaseFilename(File).ToLower();
					if (Base == StemLower || Base == StemSpace)
					{
						return File;
					}
				}
				// 2. Prefix match excluding aux maps
				for (const FString& File : Files)
				{
					if (!IsSupportedTexExt(File)) continue;
					const FString Base = FPaths::GetBaseFilename(File).ToLower();
					if (IsAuxMapSuffix(Base)) continue;
					if (Base.StartsWith(StemLower) || Base.StartsWith(StemSpace))
					{
						return File;
					}
				}
				return FString();
			};
			FString Hit = SearchList(MobTexFiles);
			if (Hit.IsEmpty())
			{
				Hit = SearchList(AllTexFiles);
			}
			return Hit;
		};

		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> CrowAssets;
		AR.GetAssetsByPath(TEXT("/Game/RanChars/Crows"), CrowAssets, true);

		// Map existing TEX_* textures in /Game/RanChars/Crows/ for fallback lookup
		TMap<FString, UTexture2D*> ExistingCrowsTextures;
		for (const FAssetData& AD : CrowAssets)
		{
			if (AD.AssetClassPath.GetAssetName() == TEXT("Texture2D"))
			{
				if (UTexture2D* Tex = Cast<UTexture2D>(AD.GetAsset()))
				{
					ExistingCrowsTextures.Add(AD.AssetName.ToString().ToLower(), Tex);
				}
			}
		}

		int32 FixedMats = 0;
		for (const FAssetData& AD : CrowAssets)
		{
			if (AD.AssetClassPath.GetAssetName() != TEXT("MaterialInstanceConstant")) continue;
			UMaterialInstanceConstant* MI = Cast<UMaterialInstanceConstant>(AD.GetAsset());
			if (!MI || !MI->Parent) continue;
			const FString ParentName = MI->Parent->GetName();
			if (!ParentName.Contains(TEXT("PhongSurfaceMaterial"), ESearchCase::IgnoreCase)) continue;
			if (MI->TextureParameterValues.Num() > 0) continue;

			FString Stem = MI->GetName();
			if (Stem.StartsWith(TEXT("M_"), ESearchCase::IgnoreCase))
			{
				Stem.RightChopInline(2);
			}

			UTexture2D* ResolvedTex = nullptr;
			const FString SrcFile = FindSourceTextureForStem(Stem);
			const FString TargetTexName = TEXT("TEX_T_") + Stem.Replace(TEXT(" "), TEXT("_"));
			const FString TargetTexPkgPath = TEXT("/Game/RanChars/Crows/") + TargetTexName;

			if (UTexture2D* ExistingExact = LoadObject<UTexture2D>(nullptr, *(TargetTexPkgPath + TEXT(".") + TargetTexName)))
			{
				ResolvedTex = ExistingExact;
			}
			else if (!SrcFile.IsEmpty() && !bDryRun)
			{
				TArray<uint8> RawBytes;
				if (FFileHelper::LoadFileToArray(RawBytes, *SrcFile) && RawBytes.Num() > 0)
				{
					UPackage* TexPkg = CreatePackage(*TargetTexPkgPath);
					TexPkg->FullyLoad();
					UTextureFactory::SuppressImportOverwriteDialog(false);
					UTextureFactory* TexFactory = NewObject<UTextureFactory>();
					TexFactory->AddToRoot();
					const uint8* Ptr = RawBytes.GetData();
					const uint8* EndPtr = Ptr + RawBytes.Num();
					const FString Ext = FPaths::GetExtension(SrcFile);
					ResolvedTex = Cast<UTexture2D>(TexFactory->FactoryCreateBinary(
						UTexture2D::StaticClass(), TexPkg, *TargetTexName,
						RF_Public | RF_Standalone, nullptr, *Ext, Ptr, EndPtr, GWarn));
					TexFactory->RemoveFromRoot();
					if (ResolvedTex)
					{
						ResolvedTex->SRGB = true;
						ResolvedTex->UpdateResource();
						FAssetRegistryModule::AssetCreated(ResolvedTex);
						SaveAssetPackage(ResolvedTex, false);
						UE_LOG(LogRanV410Bake, Display, TEXT("[R1-4] Imported read-only texture %s -> %s"), *SrcFile, *TargetTexPkgPath);
					}
					else
					{
						UE_LOG(LogRanV410Bake, Warning, TEXT("[R1-4] UTextureFactory failed to import %s"), *SrcFile);
					}
				}
			}

			// Fallback to already-imported TEX_* texture in /Game/RanChars/Crows/ matching stem
			if (!ResolvedTex)
			{
				const FString StemL = Stem.ToLower();
				for (const TPair<FString, UTexture2D*>& Pair : ExistingCrowsTextures)
				{
					if (Pair.Key.Contains(StemL))
					{
						ResolvedTex = Pair.Value;
						break;
					}
				}
			}

			if (!ResolvedTex)
			{
				UE_LOG(LogRanV410Bake, Warning, TEXT("[R1-4] No source texture found for untextured %s (stem=%s)"), *MI->GetName(), *Stem);
				continue;
			}

			if (!bDryRun)
			{
				MI->Modify();
				MI->SetParentEditorOnly(RanCharSkelMat);
				MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColorTex")), ResolvedTex);
				MI->PostEditChange();
				SaveAssetPackage(MI, false);
			}
			++FixedMats;
			UE_LOG(LogRanV410Bake, Display, TEXT("[R1-4] Fixed untextured %s -> M_RanChar_Skel + %s"), *MI->GetName(), *ResolvedTex->GetName());
		}

		UE_LOG(LogRanV410Bake, Display, TEXT("[R1-4] Fixed %d untextured PhongSurfaceMaterial Crows instances."), FixedMats);
		return FixedMats;
	}

	// =========================================================================
	// Shared MPC_RanVisuals Helper
	// =========================================================================
	static UMaterialParameterCollection* EnsureRanVisualsMPC(bool bDryRun)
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

		MPC->Modify();
		EnsureScalar(TEXT("WetRoadEnabled"), 1.0f);
		EnsureScalar(TEXT("NormalDetailStrength"), 1.0f);
		EnsureScalar(TEXT("GrassWindStrength"), 1.0f);
		EnsureScalar(TEXT("MagicCircleGlowIntensity"), 8.0f);
		EnsureScalar(TEXT("QualityTier"), 2.0f);
		FPlatformMisc::CreateGuid(MPC->StateId);
		MPC->PostEditChange();
		SaveAssetPackage(MPC, bDryRun);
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
	// R2: 3D Grass & Roadside Shrub Foliage Assets
	// =========================================================================
	static void BakeR2Foliage(UMaterialParameterCollection* MPC, bool bDryRun)
	{
		// 1. T_RanFoliage_Alpha (512x512 RGBA crisp grass blades & leaf cluster)
		constexpr int32 W = 512, H = 512;
		TArray<FColor> Pixels;
		Pixels.Init(FColor(44, 66, 28, 0), W * H);

		struct FBladeDef { float BaseX; float TipX; float TopY; float BaseHalfW; FLinearColor BaseCol; FLinearColor TipCol; };
		TArray<FBladeDef> Blades = {
			{ 0.12f, 0.05f, 0.16f, 0.036f, FLinearColor(0.14f, 0.25f, 0.07f), FLinearColor(0.36f, 0.54f, 0.15f) },
			{ 0.21f, 0.16f, 0.08f, 0.038f, FLinearColor(0.16f, 0.28f, 0.08f), FLinearColor(0.42f, 0.60f, 0.17f) },
			{ 0.30f, 0.27f, 0.04f, 0.040f, FLinearColor(0.15f, 0.27f, 0.07f), FLinearColor(0.45f, 0.62f, 0.18f) },
			{ 0.40f, 0.44f, 0.06f, 0.042f, FLinearColor(0.18f, 0.30f, 0.08f), FLinearColor(0.48f, 0.64f, 0.19f) },
			{ 0.50f, 0.48f, 0.02f, 0.044f, FLinearColor(0.16f, 0.29f, 0.08f), FLinearColor(0.44f, 0.63f, 0.18f) },
			{ 0.60f, 0.65f, 0.07f, 0.040f, FLinearColor(0.15f, 0.26f, 0.07f), FLinearColor(0.40f, 0.58f, 0.16f) },
			{ 0.70f, 0.74f, 0.10f, 0.038f, FLinearColor(0.17f, 0.29f, 0.08f), FLinearColor(0.46f, 0.61f, 0.18f) },
			{ 0.79f, 0.86f, 0.14f, 0.036f, FLinearColor(0.14f, 0.25f, 0.07f), FLinearColor(0.38f, 0.55f, 0.16f) },
			{ 0.88f, 0.95f, 0.22f, 0.034f, FLinearColor(0.13f, 0.24f, 0.06f), FLinearColor(0.35f, 0.50f, 0.14f) }
		};

		for (int32 y = 0; y < H; ++y)
		{
			const float V = static_cast<float>(y) / (H - 1); // 0 = top, 1 = root bottom
			for (int32 x = 0; x < W; ++x)
			{
				const float U = static_cast<float>(x) / (W - 1);
				float MaxAlpha = 0.0f;
				FLinearColor BestCol(0.18f, 0.30f, 0.08f, 1.0f);

				for (int32 b = 0; b < Blades.Num(); ++b)
				{
					const FBladeDef& B = Blades[b];
					if (V < B.TopY) continue;
					const float T = FMath::Clamp((1.0f - V) / FMath::Max(1.0f - B.TopY, 0.01f), 0.0f, 1.0f); // 0=root, 1=tip
					const float CenterX = FMath::Lerp(B.BaseX, B.TipX, T * T * 0.65f + T * 0.35f);
					const float HalfW = B.BaseHalfW * FMath::Pow(1.0f - T, 0.78f);
					const float Dist = FMath::Abs(U - CenterX);
					if (Dist <= HalfW + 0.008f)
					{
						const float EdgeA = FMath::Clamp((HalfW + 0.004f - Dist) / 0.008f, 0.0f, 1.0f);
						const float Vein = 0.90f + 0.16f * (1.0f - FMath::Clamp(Dist / FMath::Max(HalfW, 0.001f), 0.0f, 1.0f));
						const float Micro = 0.92f + 0.14f * TileableNoise(U, V, 24, 101 + b);
						FLinearColor C = FMath::Lerp(B.BaseCol, B.TipCol, FMath::Pow(T, 0.85f)) * Vein * Micro;
						if (EdgeA > MaxAlpha)
						{
							MaxAlpha = EdgeA;
							BestCol = C;
						}
					}
				}
				FColor OutC = BestCol.ToFColor(true);
				OutC.A = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(MaxAlpha * 255.0f), 0, 255));
				Pixels[y * W + x] = OutC;
			}
		}

		UTexture2D* FoliageTex = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/Foliage/T_RanFoliage_Alpha"),
			TEXT("T_RanFoliage_Alpha"),
			W, H, Pixels, true, TC_Default, TA_Clamp, bDryRun);

		// 2. M_RanFoliage_Wind
		bool bMatCreated = false;
		UMaterial* FoliageMat = CreateOrLoadPackageAsset<UMaterial>(
			TEXT("/Game/RanEffects/Foliage/M_RanFoliage_Wind"), TEXT("M_RanFoliage_Wind"), bMatCreated);
		if (FoliageMat && !bDryRun)
		{
			FoliageMat->Modify();
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(FoliageMat);
			FoliageMat->BlendMode = BLEND_Masked;
			FoliageMat->SetShadingModel(MSM_TwoSidedFoliage);
			FoliageMat->TwoSided = true;
			FoliageMat->OpacityMaskClipValue = 0.35f;
			FoliageMat->bUsedWithInstancedStaticMeshes = true;
			FoliageMat->bUsedWithStaticLighting = true;

			auto* TexSample = Cast<UMaterialExpressionTextureSampleParameter2D>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -650, -150));
			TexSample->ParameterName = TEXT("FoliageTex");
			TexSample->Texture = FoliageTex;

			auto* PerInst = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionPerInstanceRandom::StaticClass(), -700, 120);
			auto* ColA = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionConstant3Vector::StaticClass(), -700, 220));
			ColA->Constant = FLinearColor(0.76f, 0.88f, 0.68f);
			auto* ColB = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionConstant3Vector::StaticClass(), -700, 320));
			ColB->Constant = FLinearColor(1.06f, 1.02f, 0.80f);
			auto* TintLerp = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionLinearInterpolate::StaticClass(), -480, 180);
			ConnectExprChecked(ColA, TEXT(""), TintLerp, TEXT("A"));
			ConnectExprChecked(ColB, TEXT(""), TintLerp, TEXT("B"));
			ConnectExprChecked(PerInst, TEXT(""), TintLerp, TEXT("Alpha"));

			// Root AO via VertexColor.R
			auto* VCol = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionVertexColor::StaticClass(), -700, 440);
			auto* RootDark = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionConstant::StaticClass(), -700, 560));
			RootDark->R = 0.42f;
			auto* TipBright = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionConstant::StaticClass(), -700, 620));
			TipBright->R = 1.0f;
			auto* AoLerp = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionLinearInterpolate::StaticClass(), -480, 480);
			ConnectExprChecked(RootDark, TEXT(""), AoLerp, TEXT("A"));
			ConnectExprChecked(TipBright, TEXT(""), AoLerp, TEXT("B"));
			ConnectExprChecked(VCol, TEXT("R"), AoLerp, TEXT("Alpha"));

			auto* BaseMul1 = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionMultiply::StaticClass(), -300, -40);
			ConnectExprChecked(TexSample, TEXT("RGB"), BaseMul1, TEXT("A"));
			ConnectExprChecked(TintLerp, TEXT(""), BaseMul1, TEXT("B"));

			auto* BaseMul2 = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionMultiply::StaticClass(), -150, -40);
			ConnectExprChecked(BaseMul1, TEXT(""), BaseMul2, TEXT("A"));
			ConnectExprChecked(AoLerp, TEXT(""), BaseMul2, TEXT("B"));

			auto* SubsurfMul = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionMultiply::StaticClass(), -120, 140);
			auto* SubsurfScale = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionConstant::StaticClass(), -280, 200));
			SubsurfScale->R = 0.48f;
			ConnectExprChecked(BaseMul2, TEXT(""), SubsurfMul, TEXT("A"));
			ConnectExprChecked(SubsurfScale, TEXT(""), SubsurfMul, TEXT("B"));

			auto* RoughConst = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionConstant::StaticClass(), -120, 260));
			RoughConst->R = 0.70f;
			auto* SpecConst = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionConstant::StaticClass(), -120, 320));
			SpecConst->R = 0.24f;

			// Wind WPO: Sin(Time * 2.1 + WorldPos.X * 0.015 + WorldPos.Y * 0.012) * (7.5, 4.5, 0) * VCol.R * MPC.GrassWindStrength
			auto* TimeNode = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionTime::StaticClass(), -920, 720);
			auto* TimeSpd = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionConstant::StaticClass(), -920, 800));
			TimeSpd->R = 2.1f;
			auto* TimeMul = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionMultiply::StaticClass(), -760, 740);
			ConnectExprChecked(TimeNode, TEXT(""), TimeMul, TEXT("A"));
			ConnectExprChecked(TimeSpd, TEXT(""), TimeMul, TEXT("B"));

			auto* WorldPos = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionWorldPosition::StaticClass(), -920, 900);
			auto* PosFreq = Cast<UMaterialExpressionConstant>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionConstant::StaticClass(), -920, 1000));
			PosFreq->R = 0.014f;
			auto* PosPhase = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionMultiply::StaticClass(), -760, 920);
			ConnectExprChecked(WorldPos, TEXT(""), PosPhase, TEXT("A"));
			ConnectExprChecked(PosFreq, TEXT(""), PosPhase, TEXT("B"));
			auto* PhaseMask = Cast<UMaterialExpressionComponentMask>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionComponentMask::StaticClass(), -640, 920));
			PhaseMask->R = 1; PhaseMask->G = 0; PhaseMask->B = 0; PhaseMask->A = 0;
			ConnectExprChecked(PosPhase, TEXT(""), PhaseMask, TEXT(""));

			auto* PhaseAdd = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionAdd::StaticClass(), -520, 800);
			ConnectExprChecked(TimeMul, TEXT(""), PhaseAdd, TEXT("A"));
			ConnectExprChecked(PhaseMask, TEXT(""), PhaseAdd, TEXT("B"));

			auto* WindSin = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionSine::StaticClass(), -400, 800);
			ConnectExprChecked(PhaseAdd, TEXT(""), WindSin, TEXT(""));

			auto* WindAmp = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionConstant3Vector::StaticClass(), -400, 920));
			WindAmp->Constant = FLinearColor(7.5f, 4.5f, 0.0f);

			auto* WindMpc = CreateMPCNode(FoliageMat, MPC, TEXT("GrassWindStrength"), -400, 1060);
			auto* TipWindMask = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionMultiply::StaticClass(), -260, 1000);
			ConnectExprChecked(VCol, TEXT("R"), TipWindMask, TEXT("A"));
			ConnectExprChecked(WindMpc, TEXT(""), TipWindMask, TEXT("B"));

			auto* WindVecMul = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionMultiply::StaticClass(), -240, 840);
			ConnectExprChecked(WindSin, TEXT(""), WindVecMul, TEXT("A"));
			ConnectExprChecked(WindAmp, TEXT(""), WindVecMul, TEXT("B"));

			auto* FinalWpo = UMaterialEditingLibrary::CreateMaterialExpression(FoliageMat, UMaterialExpressionMultiply::StaticClass(), -100, 880);
			ConnectExprChecked(WindVecMul, TEXT(""), FinalWpo, TEXT("A"));
			ConnectExprChecked(TipWindMask, TEXT(""), FinalWpo, TEXT("B"));

			ConnectPropChecked(BaseMul2, TEXT(""), EMaterialProperty::MP_BaseColor);
			ConnectPropChecked(TexSample, TEXT("A"), EMaterialProperty::MP_OpacityMask);
			ConnectPropChecked(SubsurfMul, TEXT(""), EMaterialProperty::MP_SubsurfaceColor);
			ConnectPropChecked(RoughConst, TEXT(""), EMaterialProperty::MP_Roughness);
			ConnectPropChecked(SpecConst, TEXT(""), EMaterialProperty::MP_Specular);
			ConnectPropChecked(FinalWpo, TEXT(""), EMaterialProperty::MP_WorldPositionOffset);

			TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(FoliageMat);
			for (const FString& Err : Errors)
			{
				UE_LOG(LogRanV410Bake, Error, TEXT("[R2] Material compile error on M_RanFoliage_Wind: %s"), *Err);
			}
			SaveAssetPackage(FoliageMat, false);
		}

		// 3. Helper to build StaticMesh grass/shrub crossed-card cluster with root Z=-2cm and VertexColor.R 0->1
		auto BuildFoliageCardMesh = [&](const FString& PkgPath, const FString& MeshName, int32 NumCards, float HalfW, float Height, float TiltOut)
		{
			bool bMeshCreated = false;
			UStaticMesh* Mesh = CreateOrLoadPackageAsset<UStaticMesh>(PkgPath, MeshName, bMeshCreated);
			if (!Mesh || bDryRun) return;

			Mesh->Modify();
			if (Mesh->GetNumSourceModels() == 0)
			{
				Mesh->AddSourceModel();
			}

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
			SlotNames[PG] = TEXT("FoliageSlot");

			for (int32 c = 0; c < NumCards; ++c)
			{
				const float Ang = (static_cast<float>(c) / NumCards) * PI;
				const float OffsetR = (c >= 3) ? (HalfW * 0.45f) : 0.0f;
				const float OffsetAng = Ang * 2.1f;
				const FVector3f CenterOffset(FMath::Cos(OffsetAng) * OffsetR, FMath::Sin(OffsetAng) * OffsetR, 0.0f);
				const FVector3f Dir(FMath::Cos(Ang), FMath::Sin(Ang), 0.0f);
				const FVector3f Perp(-Dir.Y, Dir.X, 0.0f);
				const FVector3f CardNorm = Perp;

				const float CardScaleH = Height * (0.85f + 0.30f * FMath::Abs(FMath::Sin(c * 1.73f)));
				const FVector3f P_BL = CenterOffset - Dir * HalfW + FVector3f(0, 0, -2.0f);
				const FVector3f P_BR = CenterOffset + Dir * HalfW + FVector3f(0, 0, -2.0f);
				const FVector3f P_ML = CenterOffset - Dir * (HalfW * 0.9f) + Perp * (TiltOut * 0.35f) + FVector3f(0, 0, CardScaleH * 0.52f);
				const FVector3f P_MR = CenterOffset + Dir * (HalfW * 0.9f) + Perp * (TiltOut * 0.35f) + FVector3f(0, 0, CardScaleH * 0.52f);
				const FVector3f P_TL = CenterOffset - Dir * (HalfW * 0.72f) + Perp * TiltOut + FVector3f(0, 0, CardScaleH);
				const FVector3f P_TR = CenterOffset + Dir * (HalfW * 0.72f) + Perp * TiltOut + FVector3f(0, 0, CardScaleH);

				auto AddVert = [&](const FVector3f& P) { FVertexID V = MD.CreateVertex(); Positions[V] = P; return V; };
				FVertexID V_BL = AddVert(P_BL), V_BR = AddVert(P_BR);
				FVertexID V_ML = AddVert(P_ML), V_MR = AddVert(P_MR);
				FVertexID V_TL = AddVert(P_TL), V_TR = AddVert(P_TR);

				auto AddQuad = [&](FVertexID A, FVertexID B, FVertexID C, FVertexID D, float V0, float V1, float Tip0, float Tip1)
				{
					auto MakeVI = [&](FVertexID V, float u, float v, float tip)
					{
						FVertexInstanceID VI = MD.CreateVertexInstance(V);
						Normals[VI] = FVector3f(0, 0, 1) * 0.6f + CardNorm * 0.4f;
						Normals[VI].Normalize();
						UVs.Set(VI, 0, FVector2f(u, v));
						Colors[VI] = FVector4f(tip, tip, tip, 1.0f);
						return VI;
					};
					FVertexInstanceID IA = MakeVI(A, 0.0f, V0, Tip0);
					FVertexInstanceID IB = MakeVI(B, 1.0f, V0, Tip0);
					FVertexInstanceID IC = MakeVI(C, 1.0f, V1, Tip1);
					FVertexInstanceID ID = MakeVI(D, 0.0f, V1, Tip1);
					MD.CreateTriangle(PG, { IA, IB, IC });
					MD.CreateTriangle(PG, { IA, IC, ID });
				};

				AddQuad(V_BL, V_BR, V_MR, V_ML, 1.0f, 0.48f, 0.0f, 0.45f);
				AddQuad(V_ML, V_MR, V_TR, V_TL, 0.48f, 0.0f, 0.45f, 1.0f);
			}

			Mesh->GetStaticMaterials().Reset();
			Mesh->GetStaticMaterials().Add(FStaticMaterial(FoliageMat, TEXT("FoliageSlot")));
			FMeshBuildSettings& BS = Mesh->GetSourceModel(0).BuildSettings;
			BS.bRecomputeNormals = false;
			BS.bRecomputeTangents = true;
			BS.bUseMikkTSpace = true;

			FMeshDescription* DstMD = Mesh->CreateMeshDescription(0);
			if (DstMD)
			{
				*DstMD = MoveTemp(MD);
				Mesh->CommitMeshDescription(0);
			}
			Mesh->Build(false);
			SaveAssetPackage(Mesh, false);
		};

		// SM_RanGrassCluster_A (12 tris = 3 crossed cards, 38cm tall)
		BuildFoliageCardMesh(TEXT("/Game/RanEffects/Foliage/SM_RanGrassCluster_A"), TEXT("SM_RanGrassCluster_A"), 3, 28.0f, 38.0f, 9.0f);
		// SM_RanRoadsideShrub_A (24 tris = 6 layered cards, 56cm tall)
		BuildFoliageCardMesh(TEXT("/Game/RanEffects/Foliage/SM_RanRoadsideShrub_A"), TEXT("SM_RanRoadsideShrub_A"), 6, 42.0f, 56.0f, 16.0f);

		UE_LOG(LogRanV410Bake, Display, TEXT("[R2] Baked Foliage assets under /Game/RanEffects/Foliage/."));
	}

	// =========================================================================
	// R3: Wet Road PBR Textures, Material Graph Upgrade & MI_* Tagging
	// =========================================================================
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

	static void BakeR3WetRoadPBR(UMaterialParameterCollection* MPC, bool bDryRun)
	{
		constexpr int32 TexSize = 512;
		TArray<FColor> AsphaltN, StoneN, PuddleMask;

		// T_RanAsphalt_N: fine aggregate + subtle worn wheel-track ripples
		GenerateNormalMapFromHeight(TexSize, TexSize, [](float U, float V)
		{
			return 0.65f * TileableFBM(U, V, 16, 4, 307) + 0.35f * TileableNoise(U, V, 128, 709);
		}, 3.2f, AsphaltN);
		UTexture2D* AsphaltNTex = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/PBR/T_RanAsphalt_N"), TEXT("T_RanAsphalt_N"),
			TexSize, TexSize, AsphaltN, false, TC_Normalmap, TA_Wrap, bDryRun);

		// T_RanStone_N: subtle flagstone/masonry block bevels + micro stone grain
		GenerateNormalMapFromHeight(TexSize, TexSize, [](float U, float V)
		{
			const float GridU = FMath::Abs(FMath::Frac(U * 4.0f) - 0.5f) * 2.0f;
			const float GridV = FMath::Abs(FMath::Frac(V * 4.0f) - 0.5f) * 2.0f;
			const float Seam = FMath::SmoothStep(0.86f, 0.98f, FMath::Max(GridU, GridV));
			return TileableFBM(U, V, 12, 4, 911) * 0.65f - Seam * 0.35f;
		}, 3.6f, StoneN);
		UTexture2D* StoneNTex = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/PBR/T_RanStone_N"), TEXT("T_RanStone_N"),
			TexSize, TexSize, StoneN, false, TC_Normalmap, TA_Wrap, bDryRun);

		// T_RanPuddleMask: R = macro puddle height, G = micro roughness noise, B = damp rim gradient
		PuddleMask.SetNumUninitialized(TexSize * TexSize);
		for (int32 y = 0; y < TexSize; ++y)
		{
			const float V = static_cast<float>(y) / TexSize;
			for (int32 x = 0; x < TexSize; ++x)
			{
				const float U = static_cast<float>(x) / TexSize;
				const float Macro = TileableFBM(U, V, 3, 4, 521);
				const float Micro = TileableFBM(U, V, 16, 3, 887);
				const float Puddle = FMath::SmoothStep(0.46f, 0.64f, Macro);
				const float DampRim = FMath::SmoothStep(0.32f, 0.60f, Macro);
				PuddleMask[y * TexSize + x] = FColor(
					static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Puddle * 255.0f), 0, 255)),
					static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Micro * 255.0f), 0, 255)),
					static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(DampRim * 255.0f), 0, 255)),
					255);
			}
		}
		UTexture2D* PuddleTex = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/PBR/T_RanPuddleMask"), TEXT("T_RanPuddleMask"),
			TexSize, TexSize, PuddleMask, false, TC_Default, TA_Wrap, bDryRun);

		// Upgrade /Game/Maps/RanTest/Materials/M_RAN_Opaque (preserving existing BaseColorTex parameter!)
		if (UMaterial* OpaqueMat = LoadObject<UMaterial>(nullptr, TEXT("/Game/Maps/RanTest/Materials/M_RAN_Opaque.M_RAN_Opaque")))
		{
			if (!bDryRun)
			{
				OpaqueMat->Modify();
				UMaterialExpressionTextureSampleParameter2D* BaseColorParam = nullptr;
				TArray<UMaterialExpression*> Existing = UMaterialEditingLibrary::GetMaterialExpressions(OpaqueMat);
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
					if (Expr->IsRooted())
					{
						Expr->RemoveFromRoot();
					}
					UMaterialEditingLibrary::DeleteMaterialExpression(OpaqueMat, Expr);
				}
				if (!BaseColorParam)
				{
					BaseColorParam = Cast<UMaterialExpressionTextureSampleParameter2D>(
						UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1000, -400));
					BaseColorParam->ParameterName = TEXT("BaseColorTex");
				}

				auto MakeScalarParam = [&](const TCHAR* Name, float DefVal, int32 X, int32 Y) -> UMaterialExpressionScalarParameter*
				{
					auto* P = Cast<UMaterialExpressionScalarParameter>(
						UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionScalarParameter::StaticClass(), X, Y));
					P->ParameterName = FName(Name);
					P->DefaultValue = DefVal;
					return P;
				};

				auto* ParamWetness = MakeScalarParam(TEXT("SurfaceWetness"), 0.0f, -1200, 100);
				auto* ParamNormalStr = MakeScalarParam(TEXT("NormalStrength"), 0.45f, -1200, 620);
				auto* ParamBaseRough = MakeScalarParam(TEXT("BaseRoughness"), 0.78f, -1200, 320);
				auto* ParamUseStone = MakeScalarParam(TEXT("UseStoneNormal"), 0.0f, -1200, 500);

				auto* MpcWet = CreateMPCNode(OpaqueMat, MPC, TEXT("WetRoadEnabled"), -1200, 180);
				auto* MpcNorm = CreateMPCNode(OpaqueMat, MPC, TEXT("NormalDetailStrength"), -1200, 700);

				// WorldPosition.XY -> macro UV / 950.0 & detail UV / 260.0
				auto* WPos = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionWorldPosition::StaticClass(), -1600, -80);
				auto* WPosXY = Cast<UMaterialExpressionComponentMask>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionComponentMask::StaticClass(), -1420, -80));
				WPosXY->R = 1; WPosXY->G = 1; WPosXY->B = 0; WPosXY->A = 0;
				ConnectExprChecked(WPos, TEXT(""), WPosXY, TEXT(""));

				auto* MacroDivConst = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -1420, 20));
				MacroDivConst->R = 950.0f;
				auto* MacroUV = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionDivide::StaticClass(), -1260, -60);
				ConnectExprChecked(WPosXY, TEXT(""), MacroUV, TEXT("A"));
				ConnectExprChecked(MacroDivConst, TEXT(""), MacroUV, TEXT("B"));

				auto* DetailDivConst = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -1420, 420));
				DetailDivConst->R = 260.0f;
				auto* DetailUV = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionDivide::StaticClass(), -1260, 380);
				ConnectExprChecked(WPosXY, TEXT(""), DetailUV, TEXT("A"));
				ConnectExprChecked(DetailDivConst, TEXT(""), DetailUV, TEXT("B"));

				auto* MacroSample = Cast<UMaterialExpressionTextureSample>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionTextureSample::StaticClass(), -1040, -60));
				MacroSample->Texture = PuddleTex;
				MacroSample->SamplerType = SAMPLERTYPE_LinearColor;
				ConnectExprChecked(MacroUV, TEXT(""), MacroSample, TEXT("UVs"));

				auto* DetailMaskSample = Cast<UMaterialExpressionTextureSample>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionTextureSample::StaticClass(), -1040, 200));
				DetailMaskSample->Texture = PuddleTex;
				DetailMaskSample->SamplerType = SAMPLERTYPE_LinearColor;
				ConnectExprChecked(DetailUV, TEXT(""), DetailMaskSample, TEXT("UVs"));

				// PuddleMask = SmoothStep(0.32, 0.72, MacroSample.R * 0.72 + DetailMaskSample.G * 0.28)
				auto* PuddleBlend = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionLinearInterpolate::StaticClass(), -820, 40);
				auto* BlendAlpha = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -940, 120));
				BlendAlpha->R = 0.28f;
				ConnectExprChecked(MacroSample, TEXT("R"), PuddleBlend, TEXT("A"));
				ConnectExprChecked(DetailMaskSample, TEXT("G"), PuddleBlend, TEXT("B"));
				ConnectExprChecked(BlendAlpha, TEXT(""), PuddleBlend, TEXT("Alpha"));

				auto* PuddleStep = Cast<UMaterialExpressionSmoothStep>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionSmoothStep::StaticClass(), -660, 40));
				PuddleStep->ConstMin = 0.34f;
				PuddleStep->ConstMax = 0.70f;
				ConnectExprChecked(PuddleBlend, TEXT(""), PuddleStep, TEXT("Value"));

				// EffectiveWet = Saturate(SurfaceWetness * WetRoadEnabled)
				auto* EffWetMul = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionMultiply::StaticClass(), -860, 180);
				ConnectExprChecked(ParamWetness, TEXT(""), EffWetMul, TEXT("A"));
				ConnectExprChecked(MpcWet, TEXT(""), EffWetMul, TEXT("B"));
				auto* EffWet = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionSaturate::StaticClass(), -700, 180);
				ConnectExprChecked(EffWetMul, TEXT(""), EffWet, TEXT(""));

				// WetAmount = PuddleMask * EffectiveWet
				auto* WetAmount = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionMultiply::StaticClass(), -500, 80);
				ConnectExprChecked(PuddleStep, TEXT(""), WetAmount, TEXT("A"));
				ConnectExprChecked(EffWet, TEXT(""), WetAmount, TEXT("B"));

				// BaseColor = BaseColorTex * Lerp(1.0, 0.72, WetAmount)
				auto* OneC = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -500, -180));
				OneC->R = 1.0f;
				auto* DarkC = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -500, -120));
				DarkC->R = 0.72f;
				auto* DarkenLerp = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionLinearInterpolate::StaticClass(), -340, -140);
				ConnectExprChecked(OneC, TEXT(""), DarkenLerp, TEXT("A"));
				ConnectExprChecked(DarkC, TEXT(""), DarkenLerp, TEXT("B"));
				ConnectExprChecked(WetAmount, TEXT(""), DarkenLerp, TEXT("Alpha"));

				auto* BaseColorOut = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionMultiply::StaticClass(), -180, -320);
				ConnectExprChecked(BaseColorParam, TEXT("RGB"), BaseColorOut, TEXT("A"));
				ConnectExprChecked(DarkenLerp, TEXT(""), BaseColorOut, TEXT("B"));

				// Roughness = Lerp(BaseRoughness + DetailG*0.10, Lerp(0.42, 0.08, PuddleMask), EffectiveWet)
				auto* NoiseScale = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -820, 290));
				NoiseScale->R = 0.10f;
				auto* NoiseMul = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionMultiply::StaticClass(), -660, 290);
				ConnectExprChecked(DetailMaskSample, TEXT("G"), NoiseMul, TEXT("A"));
				ConnectExprChecked(NoiseScale, TEXT(""), NoiseMul, TEXT("B"));
				auto* DryRough = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionAdd::StaticClass(), -500, 280);
				ConnectExprChecked(ParamBaseRough, TEXT(""), DryRough, TEXT("A"));
				ConnectExprChecked(NoiseMul, TEXT(""), DryRough, TEXT("B"));

				auto* DampRoughC = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -660, 380));
				DampRoughC->R = 0.42f;
				auto* PuddleRoughC = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -660, 440));
				PuddleRoughC->R = 0.08f;
				auto* WetRough = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionLinearInterpolate::StaticClass(), -500, 390);
				ConnectExprChecked(DampRoughC, TEXT(""), WetRough, TEXT("A"));
				ConnectExprChecked(PuddleRoughC, TEXT(""), WetRough, TEXT("B"));
				ConnectExprChecked(PuddleStep, TEXT(""), WetRough, TEXT("Alpha"));

				auto* RoughOut = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionLinearInterpolate::StaticClass(), -280, 300);
				ConnectExprChecked(DryRough, TEXT(""), RoughOut, TEXT("A"));
				ConnectExprChecked(WetRough, TEXT(""), RoughOut, TEXT("B"));
				ConnectExprChecked(EffWet, TEXT(""), RoughOut, TEXT("Alpha"));

				// Specular = Lerp(0.32, 0.68, WetAmount)
				auto* DrySpecC = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -500, 500));
				DrySpecC->R = 0.32f;
				auto* WetSpecC = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -500, 560));
				WetSpecC->R = 0.68f;
				auto* SpecOut = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionLinearInterpolate::StaticClass(), -280, 500);
				ConnectExprChecked(DrySpecC, TEXT(""), SpecOut, TEXT("A"));
				ConnectExprChecked(WetSpecC, TEXT(""), SpecOut, TEXT("B"));
				ConnectExprChecked(WetAmount, TEXT(""), SpecOut, TEXT("Alpha"));

				// Normal: UV tiled 4x -> Lerp(AsphaltN, StoneN, UseStoneNormal) -> Lerp(SelectedN, (0,0,1), WetAmount*0.90) -> Lerp((0,0,1), ..., Saturate(NormalStrength * NormalDetailStrength))
				auto* NormUV = Cast<UMaterialExpressionTextureCoordinate>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionTextureCoordinate::StaticClass(), -1040, 540));
				NormUV->UTiling = 4.0f;
				NormUV->VTiling = 4.0f;

				auto* AsphaltSample = Cast<UMaterialExpressionTextureSample>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionTextureSample::StaticClass(), -860, 520));
				AsphaltSample->Texture = AsphaltNTex;
				AsphaltSample->SamplerType = SAMPLERTYPE_Normal;
				ConnectExprChecked(NormUV, TEXT(""), AsphaltSample, TEXT("UVs"));

				auto* StoneSample = Cast<UMaterialExpressionTextureSample>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionTextureSample::StaticClass(), -860, 680));
				StoneSample->Texture = StoneNTex;
				StoneSample->SamplerType = SAMPLERTYPE_Normal;
				ConnectExprChecked(NormUV, TEXT(""), StoneSample, TEXT("UVs"));

				auto* SelectedN = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionLinearInterpolate::StaticClass(), -660, 580);
				ConnectExprChecked(AsphaltSample, TEXT("RGB"), SelectedN, TEXT("A"));
				ConnectExprChecked(StoneSample, TEXT("RGB"), SelectedN, TEXT("B"));
				ConnectExprChecked(ParamUseStone, TEXT(""), SelectedN, TEXT("Alpha"));

				auto* FlatN = Cast<UMaterialExpressionConstant3Vector>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant3Vector::StaticClass(), -660, 740));
				FlatN->Constant = FLinearColor(0.0f, 0.0f, 1.0f);

				auto* WetFlattenFactor = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionConstant::StaticClass(), -660, 840));
				WetFlattenFactor->R = 0.90f;
				auto* WetFlattenAlpha = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionMultiply::StaticClass(), -500, 780);
				ConnectExprChecked(WetAmount, TEXT(""), WetFlattenAlpha, TEXT("A"));
				ConnectExprChecked(WetFlattenFactor, TEXT(""), WetFlattenAlpha, TEXT("B"));

				auto* PuddleFlattenedN = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionLinearInterpolate::StaticClass(), -360, 620);
				ConnectExprChecked(SelectedN, TEXT(""), PuddleFlattenedN, TEXT("A"));
				ConnectExprChecked(FlatN, TEXT(""), PuddleFlattenedN, TEXT("B"));
				ConnectExprChecked(WetFlattenAlpha, TEXT(""), PuddleFlattenedN, TEXT("Alpha"));

				auto* NormStrMul = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionMultiply::StaticClass(), -500, 900);
				ConnectExprChecked(ParamNormalStr, TEXT(""), NormStrMul, TEXT("A"));
				ConnectExprChecked(MpcNorm, TEXT(""), NormStrMul, TEXT("B"));
				auto* NormStrSat = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionSaturate::StaticClass(), -360, 900);
				ConnectExprChecked(NormStrMul, TEXT(""), NormStrSat, TEXT(""));

				// CRITICAL: Lerp from flat tangent (0,0,1) so NormalDetailStrength=0 gives (0,0,1), NEVER (0,0,0)!
				auto* FinalNormal = UMaterialEditingLibrary::CreateMaterialExpression(OpaqueMat, UMaterialExpressionLinearInterpolate::StaticClass(), -180, 660);
				ConnectExprChecked(FlatN, TEXT(""), FinalNormal, TEXT("A"));
				ConnectExprChecked(PuddleFlattenedN, TEXT(""), FinalNormal, TEXT("B"));
				ConnectExprChecked(NormStrSat, TEXT(""), FinalNormal, TEXT("Alpha"));

				ConnectPropChecked(BaseColorOut, TEXT(""), EMaterialProperty::MP_BaseColor);
				ConnectPropChecked(RoughOut, TEXT(""), EMaterialProperty::MP_Roughness);
				ConnectPropChecked(SpecOut, TEXT(""), EMaterialProperty::MP_Specular);
				ConnectPropChecked(FinalNormal, TEXT(""), EMaterialProperty::MP_Normal);

				OpaqueMat->bUsedWithStaticLighting = true;
				TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(OpaqueMat);
				for (const FString& Err : Errors)
				{
					UE_LOG(LogRanV410Bake, Error, TEXT("[R3] Material compile error on M_RAN_Opaque: %s"), *Err);
				}
				SaveAssetPackage(OpaqueMat, false);
			}
			UE_LOG(LogRanV410Bake, Display, TEXT("[R3] Upgraded M_RAN_Opaque with Wet Road PBR & Normal detail."));
		}

		// Upgrade M_RAN_Masked normal/roughness cleanly while keeping BaseColorTex + OpacityMask intact
		if (UMaterial* MaskedMat = LoadObject<UMaterial>(nullptr, TEXT("/Game/Maps/RanTest/Materials/M_RAN_Masked.M_RAN_Masked")))
		{
			if (!bDryRun)
			{
				MaskedMat->Modify();
				UMaterialExpressionTextureSampleParameter2D* BaseColorParam = nullptr;
				for (UMaterialExpression* Expr : UMaterialEditingLibrary::GetMaterialExpressions(MaskedMat))
				{
					if (UMaterialExpressionTextureSampleParameter2D* TP = Cast<UMaterialExpressionTextureSampleParameter2D>(Expr))
					{
						if (TP->ParameterName == TEXT("BaseColorTex") && !BaseColorParam)
						{
							BaseColorParam = TP;
							continue;
						}
					}
					if (Expr->IsRooted())
					{
						Expr->RemoveFromRoot();
					}
					UMaterialEditingLibrary::DeleteMaterialExpression(MaskedMat, Expr);
				}
				if (!BaseColorParam)
				{
					BaseColorParam = Cast<UMaterialExpressionTextureSampleParameter2D>(
						UMaterialEditingLibrary::CreateMaterialExpression(MaskedMat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -600, -200));
					BaseColorParam->ParameterName = TEXT("BaseColorTex");
				}

				auto* RoughC = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(MaskedMat, UMaterialExpressionConstant::StaticClass(), -260, 80));
				RoughC->R = 0.78f;
				auto* SpecC = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(MaskedMat, UMaterialExpressionConstant::StaticClass(), -260, 150));
				SpecC->R = 0.28f;

				auto* NormUV = Cast<UMaterialExpressionTextureCoordinate>(
					UMaterialEditingLibrary::CreateMaterialExpression(MaskedMat, UMaterialExpressionTextureCoordinate::StaticClass(), -760, 260));
				NormUV->UTiling = 3.0f; NormUV->VTiling = 3.0f;
				auto* StoneSample = Cast<UMaterialExpressionTextureSample>(
					UMaterialEditingLibrary::CreateMaterialExpression(MaskedMat, UMaterialExpressionTextureSample::StaticClass(), -580, 240));
				StoneSample->Texture = StoneNTex;
				StoneSample->SamplerType = SAMPLERTYPE_Normal;
				ConnectExprChecked(NormUV, TEXT(""), StoneSample, TEXT("UVs"));

				auto* FlatN = Cast<UMaterialExpressionConstant3Vector>(
					UMaterialEditingLibrary::CreateMaterialExpression(MaskedMat, UMaterialExpressionConstant3Vector::StaticClass(), -580, 420));
				FlatN->Constant = FLinearColor(0.0f, 0.0f, 1.0f);
				auto* MpcNorm = CreateMPCNode(MaskedMat, MPC, TEXT("NormalDetailStrength"), -760, 520);
				auto* StrC = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(MaskedMat, UMaterialExpressionConstant::StaticClass(), -760, 600));
				StrC->R = 0.35f;
				auto* StrMul = UMaterialEditingLibrary::CreateMaterialExpression(MaskedMat, UMaterialExpressionMultiply::StaticClass(), -580, 540);
				ConnectExprChecked(MpcNorm, TEXT(""), StrMul, TEXT("A"));
				ConnectExprChecked(StrC, TEXT(""), StrMul, TEXT("B"));
				auto* StrSat = UMaterialEditingLibrary::CreateMaterialExpression(MaskedMat, UMaterialExpressionSaturate::StaticClass(), -420, 540);
				ConnectExprChecked(StrMul, TEXT(""), StrSat, TEXT(""));

				auto* FinalN = UMaterialEditingLibrary::CreateMaterialExpression(MaskedMat, UMaterialExpressionLinearInterpolate::StaticClass(), -240, 320);
				ConnectExprChecked(FlatN, TEXT(""), FinalN, TEXT("A"));
				ConnectExprChecked(StoneSample, TEXT("RGB"), FinalN, TEXT("B"));
				ConnectExprChecked(StrSat, TEXT(""), FinalN, TEXT("Alpha"));

				ConnectPropChecked(BaseColorParam, TEXT("RGB"), EMaterialProperty::MP_BaseColor);
				ConnectPropChecked(BaseColorParam, TEXT("A"), EMaterialProperty::MP_OpacityMask);
				ConnectPropChecked(RoughC, TEXT(""), EMaterialProperty::MP_Roughness);
				ConnectPropChecked(SpecC, TEXT(""), EMaterialProperty::MP_Specular);
				ConnectPropChecked(FinalN, TEXT(""), EMaterialProperty::MP_Normal);

				MaskedMat->bUsedWithStaticLighting = true;
				TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(MaskedMat);
				for (const FString& Err : Errors)
				{
					UE_LOG(LogRanV410Bake, Error, TEXT("[R3] Material compile error on M_RAN_Masked: %s"), *Err);
				}
				SaveAssetPackage(MaskedMat, false);
			}
		}

		// Tag all MI_* instances under /Game/Maps/ inheriting from M_RAN_Opaque / M_RAN_Masked
		IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> MapAssets;
		AR.GetAssetsByPath(TEXT("/Game/Maps"), MapAssets, true);

		int32 TaggedCount = 0;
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

			const FString N = MI->GetName().ToLower();
			float Wetness = 0.15f;
			float NormStr = 0.65f;
			float BaseRough = 0.72f;
			float UseStone = 1.0f;

			if (N.Contains(TEXT("playground")) || N.Contains(TEXT("gazon")) || N.Contains(TEXT("grass"))
				|| N.Contains(TEXT("gress")) || N.Contains(TEXT("dirt")) || N.Contains(TEXT("sand"))
				|| N.Contains(TEXT("clay")) || N.Contains(TEXT("soil")) || N.Contains(TEXT("field"))
				|| N.Contains(TEXT("hill")) || N.Contains(TEXT("moss")))
			{
				Wetness = 0.0f; NormStr = 0.25f; BaseRough = 0.84f; UseStone = 0.0f;
			}
			else if (N.Contains(TEXT("road")) || N.Contains(TEXT("asph")))
			{
				Wetness = 0.90f; NormStr = 0.55f; BaseRough = 0.68f; UseStone = 0.0f;
			}
			else if (N.Contains(TEXT("ban")) || N.Contains(TEXT("crossban")) || N.Contains(TEXT("streetfloor"))
				|| N.Contains(TEXT("stonefloor")) || N.Contains(TEXT("concfloor")) || N.Contains(TEXT("mainfloor"))
				|| N.Contains(TEXT("stair")) || N.Contains(TEXT("stone")) || N.Contains(TEXT("pave")))
			{
				Wetness = 0.48f; NormStr = 0.65f; BaseRough = 0.72f; UseStone = 1.0f;
			}
			else if (N.Contains(TEXT("ground")))
			{
				Wetness = 0.0f; NormStr = 0.25f; BaseRough = 0.84f; UseStone = 0.0f;
			}

			if (!bDryRun)
			{
				MI->Modify();
				MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("SurfaceWetness")), Wetness);
				MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("NormalStrength")), NormStr);
				MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseRoughness")), BaseRough);
				MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseStoneNormal")), UseStone);
				MI->PostEditChange();
				SaveAssetPackage(MI, false);
			}
			++TaggedCount;
		}
		UE_LOG(LogRanV410Bake, Display, TEXT("[R3] Tagged %d MI_* MaterialInstanceConstants under /Game/Maps/."), TaggedCount);
	}

	// =========================================================================
	// R4: Magic Circle Rune Texture, Emissive/Decal Materials & 3D Sparks Niagara
	// =========================================================================
	static void BakeR4MagicCircleAndSparks(UMaterialParameterCollection* MPC, bool bDryRun)
	{
		// 1. T_RanMagicCircle_Rune (1024x1024 crisp golden-white concentric arcane rune circle)
		constexpr int32 Size = 1024;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Size * Size);

		for (int32 y = 0; y < Size; ++y)
		{
			const float DY = (static_cast<float>(y) / (Size - 1)) * 2.0f - 1.0f;
			for (int32 x = 0; x < Size; ++x)
			{
				const float DX = (static_cast<float>(x) / (Size - 1)) * 2.0f - 1.0f;
				const float R = FMath::Sqrt(DX * DX + DY * DY);
				const float Ang = FMath::Atan2(DY, DX); // [-PI, PI]

				float Val = 0.0f;
				auto AddRing = [&](float CenterR, float HalfThick, float Weight)
				{
					const float D = FMath::Abs(R - CenterR);
					if (D < HalfThick)
					{
						Val = FMath::Max(Val, Weight * (1.0f - FMath::SmoothStep(HalfThick * 0.25f, HalfThick, D)));
					}
				};

				// Concentric precision rings (bold daylight-readable strokes)
				AddRing(0.92f, 0.028f, 1.00f);
				AddRing(0.86f, 0.018f, 0.90f);
				AddRing(0.70f, 0.026f, 0.98f);
				AddRing(0.64f, 0.016f, 0.86f);
				AddRing(0.42f, 0.022f, 0.92f);
				AddRing(0.24f, 0.016f, 0.82f);

				// 16 outer rune blocks & ticks between 0.72 and 0.85
				if (R >= 0.72f && R <= 0.85f)
				{
					const float Sector = FMath::Fmod((Ang + PI) * (16.0f / (2.0f * PI)), 1.0f);
					const float RuneEdge = FMath::Min(Sector, 1.0f - Sector);
					const float RadialEdge = FMath::Min(R - 0.72f, 0.85f - R);
					const float Bar = (RuneEdge > 0.14f && RuneEdge < 0.40f && RadialEdge > 0.014f) ? 0.95f : 0.0f;
					const float Cross = (FMath::Abs(R - 0.785f) < 0.018f && Sector > 0.12f && Sector < 0.88f) ? 0.90f : 0.0f;
					Val = FMath::Max(Val, FMath::Max(Bar, Cross));
				}

				// Inscribed 6-point hexagram (two rotated equilateral triangles inside R = 0.64)
				if (R <= 0.645f && R >= 0.25f)
				{
					for (int32 Tri = 0; Tri < 2; ++Tri)
					{
						const float BaseRot = (Tri == 0) ? 0.0f : (PI / 3.0f);
						for (int32 k = 0; k < 3; ++k)
						{
							const float NAng = BaseRot + k * (2.0f * PI / 3.0f);
							const float DistToLine = FMath::Abs(DX * FMath::Cos(NAng) + DY * FMath::Sin(NAng) - 0.32f);
							if (DistToLine < 0.022f)
							{
								Val = FMath::Max(Val, 0.96f * (1.0f - FMath::SmoothStep(0.005f, 0.022f, DistToLine)));
							}
						}
					}
				}

				// 8 radial sigil spokes between 0.43 and 0.63
				if (R >= 0.43f && R <= 0.63f)
				{
					const float Spoke = FMath::Abs(FMath::Sin(Ang * 4.0f));
					if (Spoke < 0.085f)
					{
						Val = FMath::Max(Val, 0.88f * (1.0f - FMath::SmoothStep(0.025f, 0.085f, Spoke)));
					}
				}

				// Soft golden radial aura glow under ring so concentric rune lines stay bold & bloom cleanly
				const float Halo = FMath::Exp(-FMath::Square((R - 0.78f) / 0.15f)) * 0.22f
					+ FMath::Exp(-FMath::Square(R / 0.50f)) * 0.10f;
				const float EdgeFade = 1.0f - FMath::SmoothStep(0.91f, 0.99f, R);
				const float Alpha = FMath::Clamp((Val + Halo) * EdgeFade, 0.0f, 1.0f);
				const float Brightness = FMath::Clamp((Val * 1.25f + Halo * 0.50f) * EdgeFade, 0.0f, 1.0f);

				// Warm golden-white core so CircleTint multiplies cleanly for any element/class
				const FLinearColor Col(Brightness, Brightness * 0.94f, Brightness * 0.78f, Alpha);
				FColor OutC = Col.ToFColor(true);
				OutC.A = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Alpha * 255.0f), 0, 255));
				Pixels[y * Size + x] = OutC;
			}
		}

		UTexture2D* RuneTex = CreateOrUpdateTexture2D(
			TEXT("/Game/RanEffects/T_RanMagicCircle_Rune"),
			TEXT("T_RanMagicCircle_Rune"),
			Size, Size, Pixels, true, TC_Default, TA_Clamp, bDryRun);

		// Helper to build both Emissive Mesh and Deferred Decal magic circle materials
		auto BuildMagicCircleMaterial = [&](const FString& PkgPath, const FString& MatName, bool bAsDecal)
		{
			bool bCreated = false;
			UMaterial* Mat = CreateOrLoadPackageAsset<UMaterial>(PkgPath, MatName, bCreated);
			if (!Mat || bDryRun) return;

			Mat->Modify();
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
			if (bAsDecal)
			{
				Mat->MaterialDomain = MD_DeferredDecal;
				Mat->BlendMode = BLEND_Translucent;
				Mat->DecalBlendMode = DBM_Emissive;
			}
			else
			{
				Mat->MaterialDomain = MD_Surface;
				Mat->BlendMode = BLEND_Additive;
				Mat->SetShadingModel(MSM_Unlit);
				Mat->TwoSided = true;
				Mat->bUsedWithStaticLighting = true;
			}

			// Rotate UV around (0.5, 0.5) by Time * RotationSpeed
			auto* UV = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureCoordinate::StaticClass(), -1200, -100);
			auto* Half2 = Cast<UMaterialExpressionConstant3Vector>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant3Vector::StaticClass(), -1200, 20));
			Half2->Constant = FLinearColor(0.5f, 0.5f, 0.0f);
			auto* HalfMask = Cast<UMaterialExpressionComponentMask>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionComponentMask::StaticClass(), -1040, 20));
			HalfMask->R = 1; HalfMask->G = 1; HalfMask->B = 0; HalfMask->A = 0;
			ConnectExprChecked(Half2, TEXT(""), HalfMask, TEXT(""));

			auto* CenteredUV = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSubtract::StaticClass(), -900, -80);
			ConnectExprChecked(UV, TEXT(""), CenteredUV, TEXT("A"));
			ConnectExprChecked(HalfMask, TEXT(""), CenteredUV, TEXT("B"));

			auto* UVal = Cast<UMaterialExpressionComponentMask>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionComponentMask::StaticClass(), -740, -120));
			UVal->R = 1; UVal->G = 0; UVal->B = 0; UVal->A = 0;
			ConnectExprChecked(CenteredUV, TEXT(""), UVal, TEXT(""));
			auto* VVal = Cast<UMaterialExpressionComponentMask>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionComponentMask::StaticClass(), -740, -20));
			VVal->R = 0; VVal->G = 1; VVal->B = 0; VVal->A = 0;
			ConnectExprChecked(CenteredUV, TEXT(""), VVal, TEXT(""));

			auto* TimeNode = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTime::StaticClass(), -1200, 180);
			auto* RotSpeed = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -1200, 260));
			RotSpeed->ParameterName = TEXT("RotationSpeed");
			RotSpeed->DefaultValue = 0.35f;
			auto* AngMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -1040, 200);
			ConnectExprChecked(TimeNode, TEXT(""), AngMul, TEXT("A"));
			ConnectExprChecked(RotSpeed, TEXT(""), AngMul, TEXT("B"));

			auto* CosN = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionCosine::StaticClass(), -880, 140);
			ConnectExprChecked(AngMul, TEXT(""), CosN, TEXT(""));
			auto* SinN = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSine::StaticClass(), -880, 240);
			ConnectExprChecked(AngMul, TEXT(""), SinN, TEXT(""));

			auto* UCos = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -600, -140);
			ConnectExprChecked(UVal, TEXT(""), UCos, TEXT("A"));
			ConnectExprChecked(CosN, TEXT(""), UCos, TEXT("B"));
			auto* VSin = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -600, -60);
			ConnectExprChecked(VVal, TEXT(""), VSin, TEXT("A"));
			ConnectExprChecked(SinN, TEXT(""), VSin, TEXT("B"));
			auto* RotU = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionSubtract::StaticClass(), -460, -100);
			ConnectExprChecked(UCos, TEXT(""), RotU, TEXT("A"));
			ConnectExprChecked(VSin, TEXT(""), RotU, TEXT("B"));

			auto* USin = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -600, 40);
			ConnectExprChecked(UVal, TEXT(""), USin, TEXT("A"));
			ConnectExprChecked(SinN, TEXT(""), USin, TEXT("B"));
			auto* VCos = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), -600, 120);
			ConnectExprChecked(VVal, TEXT(""), VCos, TEXT("A"));
			ConnectExprChecked(CosN, TEXT(""), VCos, TEXT("B"));
			auto* RotV = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -460, 80);
			ConnectExprChecked(USin, TEXT(""), RotV, TEXT("A"));
			ConnectExprChecked(VCos, TEXT(""), RotV, TEXT("B"));

			auto* AppendUV = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAppendVector::StaticClass(), -320, 0);
			ConnectExprChecked(RotU, TEXT(""), AppendUV, TEXT("A"));
			ConnectExprChecked(RotV, TEXT(""), AppendUV, TEXT("B"));
			auto* FinalUV = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionAdd::StaticClass(), -200, 20);
			ConnectExprChecked(AppendUV, TEXT(""), FinalUV, TEXT("A"));
			ConnectExprChecked(HalfMask, TEXT(""), FinalUV, TEXT("B"));

			auto* RuneSample = Cast<UMaterialExpressionTextureSampleParameter2D>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -60, 0));
			RuneSample->ParameterName = TEXT("RuneTex");
			RuneSample->Texture = RuneTex;
			ConnectExprChecked(FinalUV, TEXT(""), RuneSample, TEXT("UVs"));

			auto* TintParam = Cast<UMaterialExpressionVectorParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionVectorParameter::StaticClass(), -60, 220));
			TintParam->ParameterName = TEXT("CircleTint");
			TintParam->DefaultValue = FLinearColor(1.0f, 0.72f, 0.16f, 1.0f);

			auto* GlowParam = Cast<UMaterialExpressionScalarParameter>(
				UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionScalarParameter::StaticClass(), -60, 380));
			GlowParam->ParameterName = TEXT("GlowIntensity");
			GlowParam->DefaultValue = 1.0f;

			auto* MpcGlow = CreateMPCNode(Mat, MPC, TEXT("MagicCircleGlowIntensity"), -60, 480);
			auto* GlowMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 120, 420);
			ConnectExprChecked(GlowParam, TEXT(""), GlowMul, TEXT("A"));
			ConnectExprChecked(MpcGlow, TEXT(""), GlowMul, TEXT("B"));

			auto* ColorMul = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 160, 80);
			ConnectExprChecked(RuneSample, TEXT("RGB"), ColorMul, TEXT("A"));
			ConnectExprChecked(TintParam, TEXT("RGB"), ColorMul, TEXT("B"));

			auto* EmissiveOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 320, 140);
			ConnectExprChecked(ColorMul, TEXT(""), EmissiveOut, TEXT("A"));
			ConnectExprChecked(GlowMul, TEXT(""), EmissiveOut, TEXT("B"));

			if (bAsDecal)
			{
				auto* OpacityOut = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 160, 260);
				ConnectExprChecked(RuneSample, TEXT("A"), OpacityOut, TEXT("A"));
				ConnectExprChecked(TintParam, TEXT("A"), OpacityOut, TEXT("B"));
				ConnectPropChecked(EmissiveOut, TEXT(""), EMaterialProperty::MP_EmissiveColor);
				ConnectPropChecked(OpacityOut, TEXT(""), EMaterialProperty::MP_Opacity);
			}
			else
			{
				// Additive unlit mesh: drive MP_EmissiveColor with EmissiveOut * Constant(2.0f) * TintParam.A
				// (RuneSample.RGB already fades cleanly to (0,0,0) outside runes, avoiding RuneSample.A zero-out)
				auto* DaylightGain = Cast<UMaterialExpressionConstant>(
					UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionConstant::StaticClass(), 320, 280));
				DaylightGain->R = 2.0f;
				auto* BoostedEmissive = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 440, 140);
				ConnectExprChecked(EmissiveOut, TEXT(""), BoostedEmissive, TEXT("A"));
				ConnectExprChecked(DaylightGain, TEXT(""), BoostedEmissive, TEXT("B"));

				auto* AlphaScaledEmissive = UMaterialEditingLibrary::CreateMaterialExpression(Mat, UMaterialExpressionMultiply::StaticClass(), 580, 200);
				ConnectExprChecked(BoostedEmissive, TEXT(""), AlphaScaledEmissive, TEXT("A"));
				ConnectExprChecked(TintParam, TEXT("A"), AlphaScaledEmissive, TEXT("B"));
				ConnectPropChecked(AlphaScaledEmissive, TEXT(""), EMaterialProperty::MP_EmissiveColor);
			}

			TArray<FString> Errors = UMaterialEditingLibrary::RecompileMaterial(Mat);
			for (const FString& Err : Errors)
			{
				UE_LOG(LogRanV410Bake, Error, TEXT("[R4] Material compile error on %s: %s"), *MatName, *Err);
			}
			SaveAssetPackage(Mat, false);
		};

		BuildMagicCircleMaterial(TEXT("/Game/RanEffects/M_RanMagicCircle_Emissive"), TEXT("M_RanMagicCircle_Emissive"), false);
		BuildMagicCircleMaterial(TEXT("/Game/RanEffects/M_RanMagicCircle_Decal"), TEXT("M_RanMagicCircle_Decal"), true);

		// 3. Create MI_RanMagicCircle_Sparks (parent M_RanNiagara_Sprite with T_Eff_Shining & HDR Tint)
		UMaterialInterface* SparkMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RanEffects/M_RanNiagara_Sprite.M_RanNiagara_Sprite"));
		if (!bDryRun)
		{
			if (UMaterial* SpriteBaseMat = Cast<UMaterial>(SparkMat))
			{
				if (!SpriteBaseMat->bUsedWithNiagaraSprites)
				{
					SpriteBaseMat->Modify();
					SpriteBaseMat->bUsedWithNiagaraSprites = true;
					UMaterialEditingLibrary::RecompileMaterial(SpriteBaseMat);
					SaveAssetPackage(SpriteBaseMat, false);
				}
			}
		}
		if (!bDryRun && SparkMat)
		{
			bool bMiCreated = false;
			if (UMaterialInstanceConstant* SparkMI = CreateOrLoadPackageAsset<UMaterialInstanceConstant>(
				TEXT("/Game/RanEffects/MI_RanMagicCircle_Sparks"), TEXT("MI_RanMagicCircle_Sparks"), bMiCreated))
			{
				SparkMI->Modify();
				SparkMI->SetParentEditorOnly(SparkMat);
				if (UTexture2D* ShiningTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/RanEffects/T_Eff_Shining.T_Eff_Shining")))
				{
					SparkMI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EffectTex")), ShiningTex);
				}
				SparkMI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintColor")), FLinearColor(6.0f, 4.6f, 1.4f, 1.0f));
				SparkMI->PostEditChange();
				SaveAssetPackage(SparkMI, false);
				SparkMat = SparkMI;
			}
		}

		// 4. Create /Game/RanEffects/Niagara/NS_Ran_MagicCircleSparks
		if (!bDryRun)
		{
			FModuleManager::LoadModuleChecked<FNiagaraEditorModule>(TEXT("NiagaraEditor"));
			const FString SysPkgPath = TEXT("/Game/RanEffects/Niagara/NS_Ran_MagicCircleSparks");
			const FString SysName = TEXT("NS_Ran_MagicCircleSparks");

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

			if (NiagaraSys)
			{
				NiagaraSys->Modify();
				NiagaraSys->SetWarmupTime(1.5f);

				// Clear existing handles so bake is 100% idempotent
				if (NiagaraSys->GetEmitterHandles().Num() > 0)
				{
					TSet<FGuid> ExistingHandleIds;
					for (const FNiagaraEmitterHandle& H : NiagaraSys->GetEmitterHandles())
					{
						ExistingHandleIds.Add(H.GetId());
					}
					NiagaraSys->RemoveEmitterHandlesById(ExistingHandleIds);
				}

				// Expose User Parameters directly on ExposedParameters store: User.TintColor, User.VfxScale, User.SpawnRateScale
				TSet<FNiagaraVariableBase> KnownUserParams;
				auto EnsureUserParam = [&](const TCHAR* ParamName, const FNiagaraTypeDefinition& TypeDef, auto DefaultValue)
				{
					FNiagaraVariable Var(TypeDef, ParamName);
					NiagaraSys->GetExposedParameters().AddParameter(Var, true, false);
					NiagaraSys->GetExposedParameters().SetParameterValue(DefaultValue, Var, true);
					KnownUserParams.Add(FNiagaraVariableBase(TypeDef, ParamName));
				};
				EnsureUserParam(TEXT("User.TintColor"), FNiagaraTypeDefinition::GetColorDef(), FLinearColor(1.0f, 0.80f, 0.24f, 1.0f));
				EnsureUserParam(TEXT("User.VfxScale"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);
				EnsureUserParam(TEXT("User.SpawnRateScale"), FNiagaraTypeDefinition::GetFloatDef(), 1.0f);

				UNiagaraEmitter* TemplateEmitter = LoadObject<UNiagaraEmitter>(
					nullptr, TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain"));
				if (!TemplateEmitter)
				{
					// Fallback: clone Fountain emitter from existing NS_Ran_Buff
					if (UNiagaraSystem* BuffSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/RanEffects/Niagara/NS_Ran_Buff.NS_Ran_Buff")))
					{
						for (const FNiagaraEmitterHandle& BH : BuffSys->GetEmitterHandles())
						{
							if (BH.GetInstance().Emitter)
							{
								TemplateEmitter = BH.GetInstance().Emitter;
								if (BH.GetName().ToString().Contains(TEXT("Fountain"), ESearchCase::IgnoreCase))
								{
									break;
								}
							}
						}
					}
				}

				if (TemplateEmitter)
				{
					const FGuid HandleId = FNiagaraEditorUtilities::AddEmitterToSystem(
						*NiagaraSys, *TemplateEmitter, TemplateEmitter->GetExposedVersion().VersionGuid, true);
					for (FNiagaraEmitterHandle& Handle : NiagaraSys->GetEmitterHandles())
					{
						if (Handle.GetId() != HandleId) continue;
						Handle.SetName(TEXT("MagicCircleSparks"), *NiagaraSys);
						FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData();
						if (!EmitterData) continue;

						EmitterData->SimTarget = ENiagaraSimTarget::CPUSim;

						// Assign bright HDR emissive sprite material
						for (UNiagaraRendererProperties* RP : EmitterData->GetRenderers())
						{
							if (UNiagaraSpriteRendererProperties* SpriteRP = Cast<UNiagaraSpriteRendererProperties>(RP))
							{
								if (SparkMat)
								{
									SpriteRP->Material = SparkMat;
								}
								SpriteRP->Alignment = ENiagaraSpriteAlignment::VelocityAligned;
								SpriteRP->FacingMode = ENiagaraSpriteFacingMode::FaceCamera;
							}
						}

						// Disable GravityForce (Update) and ShapeLocation (Spawn) so particles rise from a flat horizontal ring
						auto DisableModulesBySubstr = [&](UNiagaraScript* Script, const TCHAR* Substr)
						{
							if (!Script) return;
							UNiagaraScriptSource* Src = Cast<UNiagaraScriptSource>(Script->GetLatestSource());
							if (!Src || !Src->NodeGraph) return;

							TArray<UNiagaraNodeFunctionCall*> ModNodes;
							Src->NodeGraph->GetNodesOfClass<UNiagaraNodeFunctionCall>(ModNodes);
							for (UNiagaraNodeFunctionCall* Node : ModNodes)
							{
								if (Node->GetFunctionName().Contains(Substr, ESearchCase::IgnoreCase))
								{
									FNiagaraStackGraphUtilities::SetModuleIsEnabled(*Node, false);
								}
							}
						};

						DisableModulesBySubstr(EmitterData->UpdateScriptProps.Script, TEXT("GravityForce"));
						DisableModulesBySubstr(EmitterData->SpawnScriptProps.Script, TEXT("ShapeLocation"));

						// Add TorusLocation to ParticleSpawnScript (ring R=100cm around character feet)
						if (UNiagaraScript* SpawnScript = EmitterData->SpawnScriptProps.Script)
						{
							if (UNiagaraNodeOutput* SpawnOut = FNiagaraEditorUtilities::GetScriptOutputNode(*SpawnScript))
							{
								if (UNiagaraScript* TorusScript = LoadObject<UNiagaraScript>(
									nullptr, TEXT("/Niagara/Modules/Spawn/Location/TorusLocation.TorusLocation")))
								{
									FNiagaraStackGraphUtilities::AddScriptModuleToStack(TorusScript, *SpawnOut, 1, TEXT("TorusLocation"));
								}
							}
						}

						// Add VortexForce & CurlNoiseForce to ParticleUpdateScript before SolveForcesAndVelocity
						if (UNiagaraScript* UpdateScript = EmitterData->UpdateScriptProps.Script)
						{
							if (UNiagaraNodeOutput* UpdateOut = FNiagaraEditorUtilities::GetScriptOutputNode(*UpdateScript))
							{
								if (UNiagaraScript* VortexScript = LoadObject<UNiagaraScript>(
									nullptr, TEXT("/Niagara/Modules/Update/Forces/VortexForce.VortexForce")))
								{
									FNiagaraStackGraphUtilities::AddScriptModuleToStack(VortexScript, *UpdateOut, 0, TEXT("MagicCircleVortex"));
								}
								if (UNiagaraScript* CurlScript = LoadObject<UNiagaraScript>(
									nullptr, TEXT("/Niagara/Modules/Update/Forces/V2/CurlNoiseForce.CurlNoiseForce")))
								{
									FNiagaraStackGraphUtilities::AddScriptModuleToStack(CurlScript, *UpdateOut, 0, TEXT("MagicCircleCurl"));
								}
							}
						}

						// Link User.SpawnRateScale, User.TintColor, and User.VfxScale to stack module inputs
						UNiagaraScript* MulFloatScript = LoadObject<UNiagaraScript>(
							nullptr, TEXT("/Niagara/DynamicInputs/Multiply/Multiply_Float.Multiply_Float"));
						UNiagaraScript* MulVec2FloatScript = LoadObject<UNiagaraScript>(
							nullptr, TEXT("/Niagara/DynamicInputs/Multiply/Multiply_Vector2D_ByFloat.Multiply_Vector2D_ByFloat"));

						auto FindModuleNode = [](UNiagaraScript* Script, const TCHAR* Substr) -> UNiagaraNodeFunctionCall*
						{
							if (!Script) return nullptr;
							UNiagaraScriptSource* Src = Cast<UNiagaraScriptSource>(Script->GetLatestSource());
							if (!Src || !Src->NodeGraph) return nullptr;
							TArray<UNiagaraNodeFunctionCall*> ModNodes;
							Src->NodeGraph->GetNodesOfClass<UNiagaraNodeFunctionCall>(ModNodes);
							for (UNiagaraNodeFunctionCall* Node : ModNodes)
							{
								if (Node->GetFunctionName().Contains(Substr, ESearchCase::IgnoreCase))
								{
									return Node;
								}
							}
							return nullptr;
						};

						auto GetModuleInputBySubstr = [&](UNiagaraNodeFunctionCall* Node, ENiagaraScriptUsage Usage, const TCHAR* InputSubstr, const FNiagaraTypeDefinition& ExpectedType, FNiagaraVariable& OutVar) -> bool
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
								if (V.GetType() == ExpectedType && V.GetName().ToString().Contains(InputSubstr, ESearchCase::IgnoreCase))
								{
									OutVar = V;
									return true;
								}
							}
							return false;
						};

						// Wire SpawnRate.SpawnRate = User.SpawnRateScale * 45.0f
						if (UNiagaraNodeFunctionCall* SpawnRateNode = FindModuleNode(EmitterData->EmitterUpdateScriptProps.Script, TEXT("SpawnRate")))
						{
							FNiagaraVariable SRVar;
							if (MulFloatScript && GetModuleInputBySubstr(SpawnRateNode, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("SpawnRate"), FNiagaraTypeDefinition::GetFloatDef(), SRVar))
							{
								FNiagaraParameterHandle AliasedH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
									FNiagaraParameterHandle(SRVar.GetName()), SpawnRateNode);
								UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
									*SpawnRateNode, AliasedH, SRVar.GetType(), FGuid(), FGuid());
								UNiagaraNodeFunctionCall* DynMulNode = nullptr;
								FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(OverridePin, MulFloatScript, DynMulNode);
								if (DynMulNode)
								{
									FNiagaraVariable AVar;
									if (GetModuleInputBySubstr(DynMulNode, ENiagaraScriptUsage::EmitterUpdateScript, TEXT("A"), FNiagaraTypeDefinition::GetFloatDef(), AVar))
									{
										FNiagaraParameterHandle AH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
											FNiagaraParameterHandle(AVar.GetName()), DynMulNode);
										UEdGraphPin& APin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
											*DynMulNode, AH, AVar.GetType(), FGuid(), FGuid());
										FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(
											APin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.SpawnRateScale")), KnownUserParams);
										UE_LOG(LogRanV410Bake, Display, TEXT("[R4] Wired User.SpawnRateScale -> SpawnRate.SpawnRate * A"));
									}
								}
							}
						}

						// Wire InitializeParticle.Color -> User.TintColor
						if (UNiagaraNodeFunctionCall* InitNode = FindModuleNode(EmitterData->SpawnScriptProps.Script, TEXT("InitializeParticle")))
						{
							FNiagaraVariable ColVar;
							if (GetModuleInputBySubstr(InitNode, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("Color"), FNiagaraTypeDefinition::GetColorDef(), ColVar))
							{
								FNiagaraParameterHandle CH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
									FNiagaraParameterHandle(ColVar.GetName()), InitNode);
								UEdGraphPin& CPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
									*InitNode, CH, ColVar.GetType(), FGuid(), FGuid());
								FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(
									CPin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.TintColor")), KnownUserParams);
								UE_LOG(LogRanV410Bake, Display, TEXT("[R4] Wired User.TintColor -> InitializeParticle.Color"));
							}
						}

						// Wire TorusLocation.Large Radius = User.VfxScale * 100.0f
						if (UNiagaraNodeFunctionCall* TorusNode = FindModuleNode(EmitterData->SpawnScriptProps.Script, TEXT("TorusLocation")))
						{
							FNiagaraVariable RadVar;
							if (MulFloatScript && GetModuleInputBySubstr(TorusNode, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("Large Radius"), FNiagaraTypeDefinition::GetFloatDef(), RadVar))
							{
								FNiagaraParameterHandle RH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
									FNiagaraParameterHandle(RadVar.GetName()), TorusNode);
								UEdGraphPin& RPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
									*TorusNode, RH, RadVar.GetType(), FGuid(), FGuid());
								UNiagaraNodeFunctionCall* DynMulRad = nullptr;
								FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(RPin, MulFloatScript, DynMulRad);
								if (DynMulRad)
								{
									FNiagaraVariable AVar;
									if (GetModuleInputBySubstr(DynMulRad, ENiagaraScriptUsage::ParticleSpawnScript, TEXT("A"), FNiagaraTypeDefinition::GetFloatDef(), AVar))
									{
										FNiagaraParameterHandle AH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
											FNiagaraParameterHandle(AVar.GetName()), DynMulRad);
										UEdGraphPin& APin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
											*DynMulRad, AH, AVar.GetType(), FGuid(), FGuid());
										FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(
											APin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.VfxScale")), KnownUserParams);
										UE_LOG(LogRanV410Bake, Display, TEXT("[R4] Wired User.VfxScale -> TorusLocation.Large Radius * A"));
									}
								}
							}
						}

						// Wire ScaleSpriteSize.Initial Sprite Size = Scale * User.VfxScale (or Scale Factor)
						if (UNiagaraNodeFunctionCall* ScaleSizeNode = FindModuleNode(EmitterData->UpdateScriptProps.Script, TEXT("ScaleSpriteSize")))
						{
							FNiagaraVariable SizeVar;
							if (MulVec2FloatScript && GetModuleInputBySubstr(ScaleSizeNode, ENiagaraScriptUsage::ParticleUpdateScript, TEXT("Initial Sprite Size"), FNiagaraTypeDefinition::GetVec2Def(), SizeVar))
							{
								FNiagaraParameterHandle SH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
									FNiagaraParameterHandle(SizeVar.GetName()), ScaleSizeNode);
								UEdGraphPin& SPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
									*ScaleSizeNode, SH, SizeVar.GetType(), FGuid(), FGuid());
								UNiagaraNodeFunctionCall* DynMulSize = nullptr;
								FNiagaraStackGraphUtilities::SetDynamicInputForFunctionInput(SPin, MulVec2FloatScript, DynMulSize);
								if (DynMulSize)
								{
									FNiagaraVariable FltVar;
									if (GetModuleInputBySubstr(DynMulSize, ENiagaraScriptUsage::ParticleUpdateScript, TEXT(""), FNiagaraTypeDefinition::GetFloatDef(), FltVar))
									{
										FNiagaraParameterHandle FH = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
											FNiagaraParameterHandle(FltVar.GetName()), DynMulSize);
										UEdGraphPin& FPin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
											*DynMulSize, FH, FltVar.GetType(), FGuid(), FGuid());
										FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(
											FPin, FNiagaraVariableBase(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.VfxScale")), KnownUserParams);
										UE_LOG(LogRanV410Bake, Display, TEXT("[R4] Wired User.VfxScale -> ScaleSpriteSize"));
									}
								}
							}
						}

						// Compile once so RapidIterationParameters includes newly added TorusLocation/VortexForce/CurlNoiseForce/Multiply inputs
						NiagaraSys->RequestCompile(false);
						NiagaraSys->WaitForCompilationComplete(false, false);

						auto LogRapidParams = [&](const TCHAR* StageLabel, UNiagaraScript* Script)
						{
							if (!Script) return;
							TArray<FNiagaraVariable> Vars;
							Script->RapidIterationParameters.GetParameters(Vars);
							for (const FNiagaraVariable& V : Vars)
							{
								UE_LOG(LogRanV410Bake, Display, TEXT("[R4][NiagaraRapid:%s] %s (%s)"),
									StageLabel, *V.GetName().ToString(), *V.GetType().GetName());
							}
						};
						LogRapidParams(TEXT("EmitterUpdate"), EmitterData->EmitterUpdateScriptProps.Script);
						LogRapidParams(TEXT("Spawn"), EmitterData->SpawnScriptProps.Script);
						LogRapidParams(TEXT("Update"), EmitterData->UpdateScriptProps.Script);

						// Override rapid iteration parameters using exact UE 5.8 Fountain/module parameter names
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
									UE_LOG(LogRanV410Bake, Display, TEXT("[R4] SetFloat %s = %.2f"), *V.GetName().ToString(), Val);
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
									UE_LOG(LogRanV410Bake, Display, TEXT("[R4] SetVec2 %s = (%.2f,%.2f)"), *V.GetName().ToString(), Val.X, Val.Y);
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
									UE_LOG(LogRanV410Bake, Display, TEXT("[R4] SetVec3 %s = (%.2f,%.2f,%.2f)"), *V.GetName().ToString(), Val.X, Val.Y, Val.Z);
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
									UE_LOG(LogRanV410Bake, Display, TEXT("[R4] SetColor %s = (%.2f,%.2f,%.2f,%.2f)"), *V.GetName().ToString(), Val.R, Val.G, Val.B, Val.A);
								}
							}
						};

						// EmitterUpdate: SpawnRate = 65/s (both direct .SpawnRate and Multiply_Float*.B)
						SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT(".SpawnRate"), 65.0f);
						SetRapidFloat(EmitterData->EmitterUpdateScriptProps.Script, TEXT("Multiply_Float"), 65.0f);

						// Spawn: TorusLocation ring (R=95cm, thickness=10cm, axis +Z), Sprite size 16..26cm, Lifetime 1.2..2.0s, upward velocity 55..125cm/s
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Large Radius"), 95.0f);
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Multiply_Float"), 95.0f);
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Handle Radius"), 10.0f);
						SetRapidVec(EmitterData->SpawnScriptProps.Script, TEXT("Torus Axis"), FVector3f(0.0f, 0.0f, 1.0f));
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Uniform Sprite Size Min"), 16.0f);
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Uniform Sprite Size Max"), 26.0f);
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime Min"), 1.2f);
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Lifetime Max"), 2.0f);
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Cone Angle"), 26.0f);
						SetRapidVec(EmitterData->SpawnScriptProps.Script, TEXT("Cone Axis"), FVector3f(0.0f, 0.0f, 1.0f));
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("Velocity Speed Scale"), 1.0f);
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("RandomRangeFloat.Minimum"), 55.0f);
						SetRapidFloat(EmitterData->SpawnScriptProps.Script, TEXT("RandomRangeFloat.Maximum"), 125.0f);
						SetRapidVec(EmitterData->SpawnScriptProps.Script, TEXT("AddVelocity.Velocity"), FVector3f(0.0f, 0.0f, 90.0f));
						SetRapidColor(EmitterData->SpawnScriptProps.Script, TEXT("InitializeParticle.Color"), FLinearColor(12.0f, 8.5f, 2.2f, 1.0f));

						// Update: HDR Gold emissive scale (12.0, 8.5, 2.2), gentle drag, vortex swirl & curl noise
						SetRapidVec2(EmitterData->UpdateScriptProps.Script, TEXT("Initial Sprite Size"), FVector2f(1.0f, 1.0f));
						SetRapidVec(EmitterData->UpdateScriptProps.Script, TEXT("Scale RGB"), FVector3f(12.0f, 8.5f, 2.2f));
						SetRapidColor(EmitterData->UpdateScriptProps.Script, TEXT("Scale RGB"), FLinearColor(12.0f, 8.5f, 2.2f, 1.0f));
						SetRapidColor(EmitterData->UpdateScriptProps.Script, TEXT("Scale RGBA"), FLinearColor(12.0f, 8.5f, 2.2f, 1.0f));
						SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Drag.Drag"), 0.30f);
						SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Vortex Force Amount"), 160.0f);
						SetRapidFloat(EmitterData->UpdateScriptProps.Script, TEXT("Noise Strength"), 35.0f);
					}
				}

				NiagaraSys->RequestCompile(false);
				NiagaraSys->WaitForCompilationComplete(false, false);
				SaveAssetPackage(NiagaraSys, false);
				UE_LOG(LogRanV410Bake, Display, TEXT("[R4] Baked /Game/RanEffects/Niagara/NS_Ran_MagicCircleSparks."));
			}
		}

		UE_LOG(LogRanV410Bake, Display, TEXT("[R4] Baked Magic Circle rune texture, emissive/decal materials & Niagara sparks."));
	}
}
#endif // WITH_EDITOR

int32 URanV410AssetBakeCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	FString Step = TEXT("All");
	FParse::Value(*Params, TEXT("Step="), Step);
	const bool bDryRun = FParse::Param(*Params, TEXT("DryRun"));

	const bool bAll = Step.Equals(TEXT("All"), ESearchCase::IgnoreCase);
	const bool bR1 = bAll || Step.Contains(TEXT("R1"), ESearchCase::IgnoreCase);
	const bool bR2 = bAll || Step.Contains(TEXT("R2"), ESearchCase::IgnoreCase);
	const bool bR3 = bAll || Step.Contains(TEXT("R3"), ESearchCase::IgnoreCase);
	const bool bR4 = bAll || Step.Contains(TEXT("R4"), ESearchCase::IgnoreCase);

	UE_LOG(LogRanV410Bake, Display, TEXT("=== RanV410AssetBake starting (Step=%s, DryRun=%d) ==="), *Step, bDryRun ? 1 : 0);

	if (bR1)
	{
		RanV410BakeImpl::BakeR1RiggedAnims(bDryRun);
		RanV410BakeImpl::BakeR1StaticCrowMeshes(bDryRun);
		RanV410BakeImpl::BakeR1MapStaticMeshes(bDryRun);
		RanV410BakeImpl::BakeR1CharacterSkelMeshes(bDryRun);
		RanV410BakeImpl::BakeR1FixUntexturedCrowMaterials(bDryRun);
	}

	UMaterialParameterCollection* MPC = nullptr;
	if (bR2 || bR3 || bR4)
	{
		MPC = RanV410BakeImpl::EnsureRanVisualsMPC(bDryRun);
	}

	if (bR2)
	{
		RanV410BakeImpl::BakeR2Foliage(MPC, bDryRun);
	}
	if (bR3)
	{
		RanV410BakeImpl::BakeR3WetRoadPBR(MPC, bDryRun);
	}
	if (bR4)
	{
		RanV410BakeImpl::BakeR4MagicCircleAndSparks(MPC, bDryRun);
	}

	UE_LOG(LogRanV410Bake, Display, TEXT("=== RanV410AssetBake completed successfully ==="));
	return 0;
#else
	return 0;
#endif
}
