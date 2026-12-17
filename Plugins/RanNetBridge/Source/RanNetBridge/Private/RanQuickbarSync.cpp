#include "RanQuickbarSync.h"
#include "RanGameMode.h"
#include "RanNetBridgeSubsystem.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	struct FStep6QuickbarTestState
	{
		enum class EPhase : uint8
		{
			Idle = 0,
			WaitingInitialSync,
			WaitingPreReset,
			WaitingBindAcks,
			Completed
		};

		bool bInitialized = false;
		bool bEnabled = false;
		bool bVerifyMode = false;
		EPhase Phase = EPhase::Idle;
		float WaitElapsed = 0.0f;
		float PhaseElapsed = 0.0f;

		int32 TargetSkillMainID = -1;
		int32 TargetSkillSubID = -1;
		int32 TargetActionMainID = -1;
		int32 TargetActionSubID = -1;
		int32 TargetActionPosX = -1;
		int32 TargetActionPosY = -1;

		bool bNeedSkillReset = false;
		bool bNeedActionReset = false;
		bool bGotSkillPreReset = false;
		bool bGotActionPreReset = false;

		bool bGotSkillFB = false;
		bool bGotActionFB = false;
		bool bGotInvenReturn = false;
		bool bSawHoldFalse = false;

		void ResetAll()
		{
			Phase = EPhase::Idle;
			WaitElapsed = 0.0f;
			PhaseElapsed = 0.0f;
			TargetSkillMainID = -1;
			TargetSkillSubID = -1;
			TargetActionMainID = -1;
			TargetActionSubID = -1;
			TargetActionPosX = -1;
			TargetActionPosY = -1;
			bNeedSkillReset = false;
			bNeedActionReset = false;
			bGotSkillPreReset = false;
			bGotActionPreReset = false;
			bGotSkillFB = false;
			bGotActionFB = false;
			bGotInvenReturn = false;
			bSawHoldFalse = false;
		}
	};

	FStep6QuickbarTestState GStep6Test;

	FString GetQuickbarLogPath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanStep6Quickbar.txt"));
	}

	FString GetQuickbarExpectedPath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logs"), TEXT("RanStep6QuickbarExpected.txt"));
	}

	void WriteQuickbarLogLine(const FString& Line)
	{
		const FString Path = GetQuickbarLogPath();
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}

	void SaveExpectedTargets(int32 SkillM, int32 SkillS, int32 ActM, int32 ActS)
	{
		const FString Path = GetQuickbarExpectedPath();
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		const FString Content = FString::Printf(TEXT("Skill0=%d,%d\nAction0=%d,%d\n"), SkillM, SkillS, ActM, ActS);
		FFileHelper::SaveStringToFile(Content, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	bool LoadExpectedTargets(int32& OutSkillM, int32& OutSkillS, int32& OutActM, int32& OutActS)
	{
		OutSkillM = OutSkillS = OutActM = OutActS = -1;
		FString Content;
		if (!FFileHelper::LoadFileToString(Content, *GetQuickbarExpectedPath()))
		{
			return false;
		}
		TArray<FString> Lines;
		Content.ParseIntoArrayLines(Lines);
		for (const FString& Line : Lines)
		{
			FString K, V;
			if (Line.Split(TEXT("="), &K, &V))
			{
				FString A, B;
				if (V.Split(TEXT(","), &A, &B))
				{
					if (K == TEXT("Skill0"))
					{
						OutSkillM = FCString::Atoi(*A);
						OutSkillS = FCString::Atoi(*B);
					}
					else if (K == TEXT("Action0"))
					{
						OutActM = FCString::Atoi(*A);
						OutActS = FCString::Atoi(*B);
					}
				}
			}
		}
		return (OutSkillM >= 0 && OutSkillS >= 0 && OutActM >= 0 && OutActS >= 0);
	}
}

// ============================================================================
// FRanQuickbarDragDropOp
// ============================================================================

TSharedRef<FRanQuickbarDragDropOp> FRanQuickbarDragDropOp::Create(
	ERanQuickSlotKind InSourceKind,
	int32 InMainID,
	int32 InSubID,
	int32 InPosX,
	int32 InPosY,
	int32 InSourceSlot,
	int32 InItemType,
	bool bInAllowedActionQuick,
	const FString& InName,
	const TSharedPtr<FSlateBrush>& InIconBrush,
	const FVector2D& InStartScreenPos)
{
	TSharedRef<FRanQuickbarDragDropOp> Op = MakeShared<FRanQuickbarDragDropOp>();
	Op->SourceKind = InSourceKind;
	Op->MainID = InMainID;
	Op->SubID = InSubID;
	Op->PosX = InPosX;
	Op->PosY = InPosY;
	Op->SourceSlot = InSourceSlot;
	Op->ItemType = InItemType;
	Op->bAllowedActionQuick = bInAllowedActionQuick;
	Op->Name = InName;
	Op->DecoratorPosition = InStartScreenPos + FVector2D(10.0f, 10.0f);
	if (InIconBrush.IsValid())
	{
		Op->IconBrushCopy = MakeShared<FSlateBrush>(*InIconBrush);
	}
	Op->Construct();
	return Op;
}

void FRanQuickbarDragDropOp::OnDragged(const FDragDropEvent& DragDropEvent)
{
	DecoratorPosition = DragDropEvent.GetScreenSpacePosition() + FVector2D(10.0f, 10.0f);
}

TSharedPtr<SWidget> FRanQuickbarDragDropOp::GetDefaultDecorator() const
{
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	return SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(FLinearColor(0.08f, 0.10f, 0.14f, 0.90f))
		.Padding(FMargin(3.0f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(32.0f).HeightOverride(32.0f)
				[
					IconBrushCopy.IsValid()
					? StaticCastSharedRef<SWidget>(SNew(SImage).Image(IconBrushCopy.Get()))
					: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(WhiteBrush).BorderBackgroundColor(FLinearColor(0.25f, 0.35f, 0.55f, 0.90f)))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5.0f, 0.0f, 2.0f, 0.0f)
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
				.Text(FText::FromString(Name.IsEmpty() ? FString::Printf(TEXT("(%d,%d)"), MainID, SubID) : Name))
				.ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.94f, 0.72f, 1.0f)))
			]
		];
}

// ============================================================================
// SRanQuickSlotCell
// ============================================================================

void SRanQuickSlotCell::Construct(const FArguments& InArgs)
{
	Controller = InArgs._Controller;
	SlotKind = InArgs._SlotKind;
	SlotIndex = InArgs._SlotIndex;
	MainID = InArgs._MainID;
	SubID = InArgs._SubID;
	PosX = InArgs._PosX;
	PosY = InArgs._PosY;
	ItemType = InArgs._ItemType;
	bAllowedActionQuick = InArgs._bAllowedActionQuick;
	bHasDisguise = InArgs._bHasDisguise;
	Grade = InArgs._Grade;
	StackCount = InArgs._StackCount;
	ItemName = InArgs._ItemName;
	IconBrush = InArgs._IconBrush;
	OnSlotClicked = InArgs._OnSlotClicked;
	OnSlotRightClicked = InArgs._OnSlotRightClicked;
	OnCanAcceptDrop = InArgs._OnCanAcceptDrop;
	OnSlotDropped = InArgs._OnSlotDropped;

	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const FSlateFontInfo BadgeFont = Controller.IsValid()
		? Controller->GetThaiFont(7)
		: FCoreStyle::GetDefaultFontStyle("Bold", 7);

	ChildSlot
	[
		SAssignNew(CellFrameBorder, SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f))
		.Padding(FMargin(0.0f))
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				InArgs._Content.Widget
			]
			// Top-left: +N Upgrade Grade badge (optional)
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(2.0f, 1.0f))
			[
				SAssignNew(GradeBadgeText, STextBlock)
				.Visibility(Grade > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				.Font(BadgeFont)
				.Text(Grade > 0 ? FText::FromString(FString::Printf(TEXT("+%d"), Grade)) : FText::GetEmpty())
				.ColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(140, 235, 255, 255))))
				.ShadowOffset(FVector2D(1.0f, 1.0f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			]
			// Top-right: Cyan-gold "C" Disguise / Costume indicator badge
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(1.0f))
			[
				SAssignNew(DisguiseBadgeBorder, SBorder)
				.Visibility(bHasDisguise ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(18, 56, 74, 240)))
				.Padding(FMargin(2.5f, 0.0f))
				[
					SNew(STextBlock)
					.Font(BadgeFont)
					.Text(FText::FromString(TEXT("C")))
					.ColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(120, 242, 255, 255))))
					.ShadowOffset(FVector2D(1.0f, 1.0f))
					.ShadowColorAndOpacity(FLinearColor::FromSRGBColor(FColor(40, 28, 0, 255)))
				]
			]
			// Bottom-right: Stack count badge (optional)
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(2.0f, 1.0f))
			[
				SAssignNew(StackCountText, STextBlock)
				.Visibility(StackCount > 1 ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				.Font(BadgeFont)
				.Text(StackCount > 1 ? FText::FromString(FString::FromInt(StackCount)) : FText::GetEmpty())
				.ColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(255, 242, 120, 255))))
				.ShadowOffset(FVector2D(1.0f, 1.0f))
				.ShadowColorAndOpacity(FLinearColor::Black)
			]
		]
	];
}

void SRanQuickSlotCell::SetDisguiseBadge(bool bInHasDisguise)
{
	bHasDisguise = bInHasDisguise;
	if (DisguiseBadgeBorder.IsValid())
	{
		DisguiseBadgeBorder->SetVisibility(bHasDisguise ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
}

void SRanQuickSlotCell::SetGradeBadge(int32 InGrade)
{
	Grade = InGrade;
	if (GradeBadgeText.IsValid())
	{
		if (Grade > 0)
		{
			GradeBadgeText->SetText(FText::FromString(FString::Printf(TEXT("+%d"), Grade)));
			GradeBadgeText->SetVisibility(EVisibility::HitTestInvisible);
		}
		else
		{
			GradeBadgeText->SetText(FText::GetEmpty());
			GradeBadgeText->SetVisibility(EVisibility::Collapsed);
		}
	}
}

void SRanQuickSlotCell::SetStackCount(int32 InStackCount)
{
	StackCount = InStackCount;
	if (StackCountText.IsValid())
	{
		if (StackCount > 1)
		{
			StackCountText->SetText(FText::FromString(FString::FromInt(StackCount)));
			StackCountText->SetVisibility(EVisibility::HitTestInvisible);
		}
		else
		{
			StackCountText->SetText(FText::GetEmpty());
			StackCountText->SetVisibility(EVisibility::Collapsed);
		}
	}
}

void SRanQuickSlotCell::UpdateSlotPayload(
	int32 InMainID,
	int32 InSubID,
	int32 InPosX,
	int32 InPosY,
	int32 InItemType,
	bool bInAllowedActionQuick,
	const FString& InItemName,
	const TSharedPtr<FSlateBrush>& InIconBrush)
{
	MainID = InMainID;
	SubID = InSubID;
	PosX = InPosX;
	PosY = InPosY;
	ItemType = InItemType;
	bAllowedActionQuick = bInAllowedActionQuick;
	ItemName = InItemName;
	IconBrush = InIconBrush.IsValid() ? TSharedPtr<FSlateBrush>(MakeShared<FSlateBrush>(*InIconBrush)) : TSharedPtr<FSlateBrush>();
}

bool SRanQuickSlotCell::CanDrag() const
{
	switch (SlotKind)
	{
	case ERanQuickSlotKind::SkillBook:
	case ERanQuickSlotKind::SkillQuickSlot:
	case ERanQuickSlotKind::InventoryItem:
	case ERanQuickSlotKind::ActionQuickSlot:
	case ERanQuickSlotKind::PutOnSlot:
	case ERanQuickSlotKind::StorageItem:
	case ERanQuickSlotKind::TradeMyOffer:
	case ERanQuickSlotKind::PMarketMySlot:
		return (MainID >= 0 && SubID >= 0);
	case ERanQuickSlotKind::TradePartnerOffer:
	case ERanQuickSlotKind::PMarketBrowseSlot:
	case ERanQuickSlotKind::ItemBankSlot:
	default:
		return false;
	}
}

bool SRanQuickSlotCell::CanAcceptDrop(const TSharedPtr<FRanQuickbarDragDropOp>& Op) const
{
	if (!Op.IsValid()) return false;
	if (OnCanAcceptDrop.IsBound())
	{
		return OnCanAcceptDrop.Execute(Op);
	}
	if (SlotKind == ERanQuickSlotKind::SkillQuickSlot)
	{
		return (Op->SourceKind == ERanQuickSlotKind::SkillBook || Op->SourceKind == ERanQuickSlotKind::SkillQuickSlot);
	}
	if (SlotKind == ERanQuickSlotKind::ActionQuickSlot)
	{
		if (Op->SourceKind == ERanQuickSlotKind::InventoryItem)
		{
			return Op->bAllowedActionQuick;
		}
		return (Op->SourceKind == ERanQuickSlotKind::ActionQuickSlot);
	}
	if (SlotKind == ERanQuickSlotKind::InventoryItem)
	{
		if (Op->SourceKind == ERanQuickSlotKind::InventoryItem)
		{
			return (Op->PosX != PosX || Op->PosY != PosY);
		}
		return (Op->SourceKind == ERanQuickSlotKind::PutOnSlot
			|| Op->SourceKind == ERanQuickSlotKind::StorageItem);
	}
	if (SlotKind == ERanQuickSlotKind::PutOnSlot)
	{
		return (Op->SourceKind == ERanQuickSlotKind::InventoryItem);
	}
	if (SlotKind == ERanQuickSlotKind::StorageItem)
	{
		return (Op->SourceKind == ERanQuickSlotKind::InventoryItem);
	}
	if (SlotKind == ERanQuickSlotKind::TradeMyOffer)
	{
		return (Op->SourceKind == ERanQuickSlotKind::InventoryItem);
	}
	if (SlotKind == ERanQuickSlotKind::PMarketMySlot)
	{
		return (Op->SourceKind == ERanQuickSlotKind::InventoryItem);
	}
	return false;
}

void SRanQuickSlotCell::RefreshHoverVisual()
{
	if (!CellFrameBorder.IsValid()) return;
	if (bIsDragTargetValid)
	{
		CellFrameBorder->SetBorderBackgroundColor(FLinearColor(0.28f, 0.85f, 0.45f, 0.36f));
	}
	else if (bIsHovered)
	{
		CellFrameBorder->SetBorderBackgroundColor(FLinearColor(0.65f, 0.78f, 1.0f, 0.16f));
	}
	else
	{
		CellFrameBorder->SetBorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
	}
}

FReply SRanQuickSlotCell::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bPendingLeftClick = true;
		bPendingRightClick = false;
		if (CanDrag())
		{
			return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
		}
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		bPendingRightClick = true;
		bPendingLeftClick = false;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return FReply::Unhandled();
}

FReply SRanQuickSlotCell::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const bool bDoClick = bPendingLeftClick && MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition());
		bPendingLeftClick = false;
		if (bDoClick)
		{
			if (OnSlotClicked.IsBound())
			{
				return OnSlotClicked.Execute();
			}
			FRanQuickbarSync::HandleCellLeftClick(Controller.Get(), SlotKind, SlotIndex, MainID, SubID, PosX, PosY);
		}
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		const bool bDoClick = bPendingRightClick && MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition());
		bPendingRightClick = false;
		if (bDoClick)
		{
			if (OnSlotRightClicked.IsBound())
			{
				OnSlotRightClicked.Execute();
			}
			else
			{
				FRanQuickbarSync::HandleCellRightClick(Controller.Get(), SlotKind, SlotIndex, MainID, SubID, PosX, PosY, ItemType, bAllowedActionQuick);
			}
		}
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Unhandled();
}

void SRanQuickSlotCell::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	bPendingLeftClick = false;
	bPendingRightClick = false;
	SCompoundWidget::OnMouseCaptureLost(CaptureLostEvent);
}

FReply SRanQuickSlotCell::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bPendingLeftClick = false;
	bPendingRightClick = false;
	if (!CanDrag())
	{
		return FReply::Unhandled();
	}

	int32 SrcSlot = SlotIndex;
	if (SlotKind == ERanQuickSlotKind::SkillQuickSlot && Controller.IsValid())
	{
		// Resolve global 0..39 slot (ActiveSkillTrayPage * 10 + SlotIndex) via friend helper
		SrcSlot = FRanQuickbarSync::FindSkillLevel(Controller.Get(), -1000, SlotIndex);
	}

	// Build self-contained value-copy drag-drop operation
	TSharedRef<FRanQuickbarDragDropOp> Op = FRanQuickbarDragDropOp::Create(
		SlotKind,
		MainID,
		SubID,
		PosX,
		PosY,
		SrcSlot,
		ItemType,
		bAllowedActionQuick,
		ItemName,
		IconBrush,
		MouseEvent.GetScreenSpacePosition());

	return FReply::Handled().BeginDragDrop(Op);
}

void SRanQuickSlotCell::OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	TSharedPtr<FRanQuickbarDragDropOp> Op = DragDropEvent.GetOperationAs<FRanQuickbarDragDropOp>();
	bIsDragTargetValid = CanAcceptDrop(Op);
	RefreshHoverVisual();
}

void SRanQuickSlotCell::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	bIsDragTargetValid = false;
	RefreshHoverVisual();
}

FReply SRanQuickSlotCell::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	TSharedPtr<FRanQuickbarDragDropOp> Op = DragDropEvent.GetOperationAs<FRanQuickbarDragDropOp>();
	if (CanAcceptDrop(Op))
	{
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SRanQuickSlotCell::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	bIsDragTargetValid = false;
	RefreshHoverVisual();
	TSharedPtr<FRanQuickbarDragDropOp> Op = DragDropEvent.GetOperationAs<FRanQuickbarDragDropOp>();
	if (!Op.IsValid())
	{
		return FReply::Unhandled();
	}
	if (!CanAcceptDrop(Op))
	{
		return FReply::Unhandled();
	}
	if (OnSlotDropped.IsBound())
	{
		return OnSlotDropped.Execute(Op);
	}
	return FRanQuickbarSync::HandleCellDrop(Controller.Get(), SlotKind, SlotIndex, PosX, PosY, Op);
}

void SRanQuickSlotCell::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bIsHovered = true;
	RefreshHoverVisual();
}

void SRanQuickSlotCell::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	bIsHovered = false;
	RefreshHoverVisual();
}

// ============================================================================
// FRanQuickbarSync
// ============================================================================

bool FRanQuickbarSync::IsAllowedActionQuickItemType(int32 ItemType)
{
	// 2=ITEM_CURE, 4=ITEM_RECALL, 26=ITEM_QITEM, 35=ITEM_PET_CARD, 51=ITEM_TELEPORT_CARD
	return (ItemType == 2 || ItemType == 4 || ItemType == 26 || ItemType == 35 || ItemType == 51);
}

bool FRanQuickbarSync::IsCureItem(const ARanPlayerController* Controller, int32 MainID, int32 SubID)
{
	if (!Controller || MainID < 0 || SubID < 0) return false;
	if (const UGameInstance* GI = Controller->GetGameInstance())
	{
		if (const URanNetBridgeSubsystem* Net = GI->GetSubsystem<URanNetBridgeSubsystem>())
		{
			FString Stem;
			int32 IX = 0, IY = 0, ItemType = -1;
			if (Net->GetItemIconInfo(MainID, SubID, Stem, IX, IY, ItemType))
			{
				return (ItemType == 2);
			}
		}
	}
	return false;
}

bool FRanQuickbarSync::ResolveInventorySlotForItem(
	const ARanPlayerController* Controller,
	int32 MainID,
	int32 SubID,
	int32& OutPosX,
	int32& OutPosY,
	int32& OutTotalCount)
{
	OutPosX = -1;
	OutPosY = -1;
	OutTotalCount = 0;
	if (!Controller || MainID < 0 || SubID < 0) return false;

	int32 BestOrder = INT32_MAX;
	for (const FRanInvenItemInfo& Item : Controller->LocalInventory)
	{
		if (Item.MainID == MainID && Item.SubID == SubID && Item.TurnNum > 0)
		{
			OutTotalCount += Item.TurnNum;
			const int32 Order = Item.PosY * 16 + Item.PosX;
			if (Order < BestOrder)
			{
				BestOrder = Order;
				OutPosX = Item.PosX;
				OutPosY = Item.PosY;
			}
		}
	}
	return (OutPosX >= 0 && OutPosY >= 0 && OutTotalCount > 0);
}

void FRanQuickbarSync::RecomputePotionHotbarCounts(ARanPlayerController* Controller)
{
	if (!Controller) return;
	for (int32 i = 0; i < Controller->PotionHotbar.Num(); ++i)
	{
		ARanPlayerController::FPotionSlot& P = Controller->PotionHotbar[i];
		if (P.MainID >= 0 && P.SubID >= 0)
		{
			int32 LiveX = -1, LiveY = -1, TotalCount = 0;
			if (ResolveInventorySlotForItem(Controller, P.MainID, P.SubID, LiveX, LiveY, TotalCount))
			{
				P.PosX = LiveX;
				P.PosY = LiveY;
				P.Count = TotalCount;
			}
			else
			{
				P.PosX = -1;
				P.PosY = -1;
				P.Count = 0;
			}
		}
		else
		{
			P.PosX = -1;
			P.PosY = -1;
			P.Count = 0;
		}
	}
}

int32 FRanQuickbarSync::FindSkillLevel(const ARanPlayerController* Controller, int32 MainID, int32 SubID)
{
	if (!Controller) return 0;
	// Internal sentinel (-1000, LocalSlot) returns global SkillQuick slot ActiveSkillTrayPage * 10 + LocalSlot
	if (MainID == -1000)
	{
		return Controller->ActiveSkillTrayPage * 10 + SubID;
	}
	if (MainID < 0 || SubID < 0) return 0;
	for (const FRanSkillInfo& S : Controller->LocalSkills)
	{
		if (S.MainID == MainID && S.SubID == SubID)
		{
			return S.Level;
		}
	}
	return 0;
}

void FRanQuickbarSync::HandleCellLeftClick(
	ARanPlayerController* Controller,
	ERanQuickSlotKind SlotKind,
	int32 SlotIndex,
	int32 MainID,
	int32 SubID,
	int32 PosX,
	int32 PosY)
{
	if (!Controller) return;
	URanNetBridgeSubsystem* Net = Controller->GetGameInstance()
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;

	switch (SlotKind)
	{
	case ERanQuickSlotKind::SkillQuickSlot:
		Controller->TriggerSkillSlot(SlotIndex);
		break;
	case ERanQuickSlotKind::ActionQuickSlot:
		Controller->TriggerPotionSlot(SlotIndex);
		break;
	case ERanQuickSlotKind::SkillBook:
		if (MainID >= 0 && SubID >= 0)
		{
			Controller->OnSkillCardCastClicked(MainID, SubID);
		}
		break;
	case ERanQuickSlotKind::InventoryItem:
		if (MainID < 0 && PosX >= 0 && PosY >= 0)
		{
			if (Net && Net->HasHoldItem())
			{
				Net->SendHoldToInven(PosX, PosY);
			}
		}
		else if (MainID >= 0 && PosX >= 0 && PosY >= 0)
		{
			Controller->OnInventoryItemClicked(PosX, PosY);
		}
		break;
	case ERanQuickSlotKind::PutOnSlot:
		if (SlotIndex >= 0 && SlotIndex < 20)
		{
			Controller->OnEquipSlotClicked(SlotIndex);
		}
		break;
	default:
		break;
	}
}

void FRanQuickbarSync::HandleCellRightClick(
	ARanPlayerController* Controller,
	ERanQuickSlotKind SlotKind,
	int32 SlotIndex,
	int32 MainID,
	int32 SubID,
	int32 PosX,
	int32 PosY,
	int32 ItemType,
	bool bAllowedActionQuick)
{
	if (!Controller) return;
	URanNetBridgeSubsystem* Net = Controller->GetGameInstance()
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;
	const bool bOnline = (Net && Net->IsFieldConnected());

	if (SlotKind == ERanQuickSlotKind::SkillBook)
	{
		if (MainID < 0 || SubID < 0) return;

		int32 TargetLocalSlot = 0;
		const int32 BaseGlobal = Controller->ActiveSkillTrayPage * 10;
		for (int32 i = 0; i < 10; ++i)
		{
			const bool bEmpty = Controller->bQuickbarSyncedFromServer
				? (!Controller->SkillQuickSlots.IsValidIndex(BaseGlobal + i) || !Controller->SkillQuickSlots[BaseGlobal + i].IsValid())
				: (!Controller->SkillHotbar.IsValidIndex(i) || Controller->SkillHotbar[i].MainID < 0);
			if (bEmpty)
			{
				TargetLocalSlot = i;
				break;
			}
		}

		if (bOnline)
		{
			Net->SendSkillQuickSet(BaseGlobal + TargetLocalSlot, MainID, SubID);
		}
		else if (Controller->SkillHotbar.IsValidIndex(TargetLocalSlot))
		{
			Controller->SkillHotbar[TargetLocalSlot].MainID = MainID;
			Controller->SkillHotbar[TargetLocalSlot].SubID = SubID;
			Controller->SkillHotbar[TargetLocalSlot].Level = FindSkillLevel(Controller, MainID, SubID);
			Controller->SkillHotbar[TargetLocalSlot].IconBrush.Reset();
			Controller->RefreshHotbarUI();
		}
		return;
	}

	if (SlotKind == ERanQuickSlotKind::InventoryItem)
	{
		if (MainID < 0 || PosX < 0 || PosY < 0) return;

		if (!bAllowedActionQuick)
		{
			if (ItemType == 0) // Equipment: preserve equip behavior on right-click
			{
				Controller->OnInventoryItemClicked(PosX, PosY);
			}
			else if (ItemType == 54) // ITEM_TAXI_CARD: open Taxi destination modal
			{
				Controller->OnInventoryCellRightClicked(PosX, PosY);
			}
			else
			{
				Controller->AppendChatLine(TEXT("[QuickBar] ไอเท็มชนิดนี้ไม่สามารถวางในช่อง Q W E A S D ได้"), 6);
			}
			return;
		}

		int32 TargetActionSlot = 0;
		for (int32 i = 0; i < 6; ++i)
		{
			const bool bEmpty = Controller->bQuickbarSyncedFromServer
				? (!Controller->ActionQuickSlots.IsValidIndex(i) || !Controller->ActionQuickSlots[i].IsValid())
				: (!Controller->PotionHotbar.IsValidIndex(i) || Controller->PotionHotbar[i].MainID < 0);
			if (bEmpty)
			{
				TargetActionSlot = i;
				break;
			}
		}

		if (bOnline)
		{
			Net->SendActionQuickBindFromInven(TargetActionSlot, PosX, PosY);
		}
		else if (Controller->PotionHotbar.IsValidIndex(TargetActionSlot))
		{
			Controller->PotionHotbar[TargetActionSlot].MainID = MainID;
			Controller->PotionHotbar[TargetActionSlot].SubID = SubID;
			Controller->PotionHotbar[TargetActionSlot].IconBrush.Reset();
			RecomputePotionHotbarCounts(Controller);
			Controller->RefreshHotbarUI();
		}
		return;
	}

	if (SlotKind == ERanQuickSlotKind::SkillQuickSlot)
	{
		if (SlotIndex < 0 || SlotIndex >= 10) return;
		const int32 GlobalSlot = Controller->ActiveSkillTrayPage * 10 + SlotIndex;
		if (bOnline)
		{
			if (Controller->SkillQuickSlots.IsValidIndex(GlobalSlot) && Controller->SkillQuickSlots[GlobalSlot].IsValid())
			{
				Net->SendSkillQuickReset(GlobalSlot);
			}
		}
		else if (Controller->SkillHotbar.IsValidIndex(SlotIndex))
		{
			Controller->SkillHotbar[SlotIndex].MainID = -1;
			Controller->SkillHotbar[SlotIndex].SubID = -1;
			Controller->SkillHotbar[SlotIndex].Level = 0;
			Controller->SkillHotbar[SlotIndex].IconBrush.Reset();
			Controller->RefreshHotbarUI();
		}
		return;
	}

	if (SlotKind == ERanQuickSlotKind::ActionQuickSlot)
	{
		if (SlotIndex < 0 || SlotIndex >= 6) return;
		if (bOnline)
		{
			if (Controller->ActionQuickSlots.IsValidIndex(SlotIndex) && Controller->ActionQuickSlots[SlotIndex].IsValid())
			{
				Net->SendActionQuickReset(SlotIndex);
			}
		}
		else if (Controller->PotionHotbar.IsValidIndex(SlotIndex))
		{
			Controller->PotionHotbar[SlotIndex].PosX = -1;
			Controller->PotionHotbar[SlotIndex].PosY = -1;
			Controller->PotionHotbar[SlotIndex].MainID = -1;
			Controller->PotionHotbar[SlotIndex].SubID = -1;
			Controller->PotionHotbar[SlotIndex].Count = 0;
			Controller->PotionHotbar[SlotIndex].IconBrush.Reset();
			Controller->RefreshHotbarUI();
		}
	}
}

FReply FRanQuickbarSync::HandleCellDrop(
	ARanPlayerController* Controller,
	ERanQuickSlotKind TargetKind,
	int32 TargetSlotIndex,
	const TSharedPtr<FRanQuickbarDragDropOp>& Op)
{
	return HandleCellDrop(Controller, TargetKind, TargetSlotIndex, -1, -1, Op);
}

FReply FRanQuickbarSync::HandleCellDrop(
	ARanPlayerController* Controller,
	ERanQuickSlotKind TargetKind,
	int32 TargetSlotIndex,
	int32 TargetPosX,
	int32 TargetPosY,
	const TSharedPtr<FRanQuickbarDragDropOp>& Op)
{
	if (!Controller || !Op.IsValid()) return FReply::Unhandled();

	URanNetBridgeSubsystem* Net = Controller->GetGameInstance()
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;
	const bool bOnline = (Net && Net->IsFieldConnected());

	if (TargetKind == ERanQuickSlotKind::SkillQuickSlot && TargetSlotIndex >= 0 && TargetSlotIndex < 10)
	{
		if (Op->SourceKind != ERanQuickSlotKind::SkillBook && Op->SourceKind != ERanQuickSlotKind::SkillQuickSlot)
		{
			return FReply::Unhandled();
		}
		if (Op->MainID < 0 || Op->SubID < 0) return FReply::Handled();

		const int32 DstGlobal = Controller->ActiveSkillTrayPage * 10 + TargetSlotIndex;
		if (Op->SourceKind == ERanQuickSlotKind::SkillQuickSlot && Op->SourceSlot == DstGlobal)
		{
			return FReply::Handled();
		}

		if (bOnline)
		{
			if (Op->SourceKind == ERanQuickSlotKind::SkillQuickSlot && Op->SourceSlot >= 0 && Op->SourceSlot < 40)
			{
				const FRanQuickbarSkillSlot DstOld = Controller->SkillQuickSlots.IsValidIndex(DstGlobal)
					? Controller->SkillQuickSlots[DstGlobal]
					: FRanQuickbarSkillSlot();
				Net->SendSkillQuickSet(DstGlobal, Op->MainID, Op->SubID);
				if (DstOld.IsValid())
				{
					Net->SendSkillQuickSet(Op->SourceSlot, DstOld.MainID, DstOld.SubID);
				}
				else
				{
					Net->SendSkillQuickReset(Op->SourceSlot);
				}
			}
			else
			{
				Net->SendSkillQuickSet(DstGlobal, Op->MainID, Op->SubID);
			}
		}
		else if (Controller->SkillHotbar.IsValidIndex(TargetSlotIndex))
		{
			if (Op->SourceKind == ERanQuickSlotKind::SkillQuickSlot)
			{
				const int32 SrcLocal = Op->SourceSlot % 10;
				if (Controller->SkillHotbar.IsValidIndex(SrcLocal) && (Op->SourceSlot / 10) == Controller->ActiveSkillTrayPage)
				{
					const int32 OldM = Controller->SkillHotbar[TargetSlotIndex].MainID;
					const int32 OldS = Controller->SkillHotbar[TargetSlotIndex].SubID;
					Controller->SkillHotbar[SrcLocal].MainID = OldM;
					Controller->SkillHotbar[SrcLocal].SubID = OldS;
					Controller->SkillHotbar[SrcLocal].Level = FindSkillLevel(Controller, OldM, OldS);
					Controller->SkillHotbar[SrcLocal].IconBrush.Reset();
				}
			}
			Controller->SkillHotbar[TargetSlotIndex].MainID = Op->MainID;
			Controller->SkillHotbar[TargetSlotIndex].SubID = Op->SubID;
			Controller->SkillHotbar[TargetSlotIndex].Level = FindSkillLevel(Controller, Op->MainID, Op->SubID);
			Controller->SkillHotbar[TargetSlotIndex].IconBrush.Reset();
			Controller->RefreshHotbarUI();
		}
		return FReply::Handled();
	}

	if (TargetKind == ERanQuickSlotKind::ActionQuickSlot && TargetSlotIndex >= 0 && TargetSlotIndex < 6)
	{
		if (Op->SourceKind == ERanQuickSlotKind::InventoryItem)
		{
			if (!Op->bAllowedActionQuick)
			{
				Controller->AppendChatLine(TEXT("[QuickBar] ไอเท็มชนิดนี้ไม่สามารถลากวางในช่อง Q W E A S D ได้"), 6);
				return FReply::Handled();
			}
			if (bOnline)
			{
				Net->SendActionQuickBindFromInven(TargetSlotIndex, Op->PosX, Op->PosY);
			}
			else if (Controller->PotionHotbar.IsValidIndex(TargetSlotIndex))
			{
				Controller->PotionHotbar[TargetSlotIndex].MainID = Op->MainID;
				Controller->PotionHotbar[TargetSlotIndex].SubID = Op->SubID;
				Controller->PotionHotbar[TargetSlotIndex].IconBrush.Reset();
				RecomputePotionHotbarCounts(Controller);
				Controller->RefreshHotbarUI();
			}
			return FReply::Handled();
		}

		if (Op->SourceKind == ERanQuickSlotKind::ActionQuickSlot)
		{
			if (Op->SourceSlot < 0 || Op->SourceSlot >= 6 || Op->SourceSlot == TargetSlotIndex)
			{
				return FReply::Handled();
			}
			if (bOnline)
			{
				const int32 DstPosX = Controller->PotionHotbar.IsValidIndex(TargetSlotIndex) ? Controller->PotionHotbar[TargetSlotIndex].PosX : -1;
				const int32 DstPosY = Controller->PotionHotbar.IsValidIndex(TargetSlotIndex) ? Controller->PotionHotbar[TargetSlotIndex].PosY : -1;
				Net->SendActionQuickSwap(Op->SourceSlot, TargetSlotIndex, Op->PosX, Op->PosY, DstPosX, DstPosY);
			}
			else if (Controller->PotionHotbar.IsValidIndex(Op->SourceSlot) && Controller->PotionHotbar.IsValidIndex(TargetSlotIndex))
			{
				const int32 DstM = Controller->PotionHotbar[TargetSlotIndex].MainID;
				const int32 DstS = Controller->PotionHotbar[TargetSlotIndex].SubID;
				Controller->PotionHotbar[TargetSlotIndex].MainID = Op->MainID;
				Controller->PotionHotbar[TargetSlotIndex].SubID = Op->SubID;
				Controller->PotionHotbar[TargetSlotIndex].IconBrush.Reset();
				Controller->PotionHotbar[Op->SourceSlot].MainID = DstM;
				Controller->PotionHotbar[Op->SourceSlot].SubID = DstS;
				Controller->PotionHotbar[Op->SourceSlot].IconBrush.Reset();
				RecomputePotionHotbarCounts(Controller);
				Controller->RefreshHotbarUI();
			}
			return FReply::Handled();
		}
	}

	if (TargetKind == ERanQuickSlotKind::PutOnSlot && TargetSlotIndex >= 0 && TargetSlotIndex < 20)
	{
		if (Op->SourceKind == ERanQuickSlotKind::InventoryItem && Op->PosX >= 0 && Op->PosY >= 0)
		{
			if (bOnline)
			{
				Net->SendEquipInvenToSlot(Op->PosX, Op->PosY, TargetSlotIndex);
			}
			return FReply::Handled();
		}
		return FReply::Handled();
	}

	if (TargetKind == ERanQuickSlotKind::InventoryItem && TargetPosX >= 0 && TargetPosY >= 0)
	{
		if (Op->SourceKind == ERanQuickSlotKind::InventoryItem)
		{
			if (Op->PosX == TargetPosX && Op->PosY == TargetPosY)
			{
				return FReply::Handled();
			}
			if (bOnline)
			{
				if (Net->HasHoldItem())
				{
					FRanInvenItemInfo Existing;
					if (Net->GetItemAtGridCell(Controller->LocalInventory, TargetPosX, TargetPosY, Existing))
					{
						Net->SendInvenExHold(TargetPosX, TargetPosY);
					}
					else
					{
						Net->SendHoldToInven(TargetPosX, TargetPosY);
					}
				}
				else if (Op->PosX >= 0 && Op->PosY >= 0)
				{
					Net->SendInvenToHold(Op->PosX, Op->PosY);
				}
			}
			return FReply::Handled();
		}
		if (Op->SourceKind == ERanQuickSlotKind::PutOnSlot && Op->SourceSlot >= 0 && Op->SourceSlot < 20)
		{
			if (bOnline)
			{
				Net->SendSlotToHold(Op->SourceSlot);
			}
			return FReply::Handled();
		}
		if (Op->SourceKind == ERanQuickSlotKind::StorageItem && Op->SourceSlot >= 0 && Op->PosX >= 0 && Op->PosY >= 0)
		{
			if (bOnline)
			{
				Net->SendStorageWithdrawItem(Op->SourceSlot, Op->PosX, Op->PosY);
			}
			return FReply::Handled();
		}
		return FReply::Handled();
	}

	if (TargetKind == ERanQuickSlotKind::StorageItem && TargetSlotIndex >= 0 && TargetPosX >= 0 && TargetPosY >= 0)
	{
		if (Op->SourceKind == ERanQuickSlotKind::InventoryItem && Op->PosX >= 0 && Op->PosY >= 0)
		{
			if (bOnline)
			{
				Net->SendStorageDepositItem(TargetSlotIndex, Op->PosX, Op->PosY);
			}
			return FReply::Handled();
		}
		return FReply::Handled();
	}

	if (TargetKind == ERanQuickSlotKind::TradeMyOffer)
	{
		if (Op->SourceKind == ERanQuickSlotKind::InventoryItem && Op->PosX >= 0 && Op->PosY >= 0)
		{
			Controller->OnTradeOfferBagItemClicked(Op->PosX, Op->PosY);
			return FReply::Handled();
		}
		return FReply::Handled();
	}

	if (TargetKind == ERanQuickSlotKind::PMarketMySlot)
	{
		if (Op->SourceKind == ERanQuickSlotKind::InventoryItem && Op->PosX >= 0 && Op->PosY >= 0)
		{
			Controller->OnPMarketRegisterBagItem(Op->PosX, Op->PosY);
			return FReply::Handled();
		}
		return FReply::Handled();
	}

	return FReply::Unhandled();
}

// ============================================================================
// Delegate Notifications & -RanTestQuickbar Deterministic Verification Hook
// ============================================================================

void FRanQuickbarSync::NotifyQuickbarReset()
{
	GStep6Test.ResetAll();
}

void FRanQuickbarSync::NotifySkillQuickUpdated(int32 Slot, int32 MainID, int32 SubID)
{
	if (!GStep6Test.bEnabled || GStep6Test.bVerifyMode) return;
	if (Slot != 0) return;

	if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::WaitingPreReset)
	{
		if (MainID < 0 || SubID < 0)
		{
			GStep6Test.bGotSkillPreReset = true;
		}
	}
	else if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::WaitingBindAcks)
	{
		if (MainID == GStep6Test.TargetSkillMainID && SubID == GStep6Test.TargetSkillSubID)
		{
			GStep6Test.bGotSkillFB = true;
		}
	}
}

void FRanQuickbarSync::NotifyActionQuickUpdated(int32 Slot, int32 Act, int32 MainID, int32 SubID)
{
	if (!GStep6Test.bEnabled || GStep6Test.bVerifyMode) return;
	if (Slot != 0) return;

	if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::WaitingPreReset)
	{
		if (Act == 0 || MainID < 0 || SubID < 0)
		{
			GStep6Test.bGotActionPreReset = true;
		}
	}
	else if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::WaitingBindAcks)
	{
		if (Act != 0 && MainID == GStep6Test.TargetActionMainID && SubID == GStep6Test.TargetActionSubID)
		{
			GStep6Test.bGotActionFB = true;
		}
	}
}

void FRanQuickbarSync::NotifyInvenItemReceived(int32 PosX, int32 PosY, int32 MainID, int32 SubID, int32 TurnNum)
{
	(void)PosX;
	(void)PosY;
	(void)TurnNum;
	if (!GStep6Test.bEnabled || GStep6Test.bVerifyMode) return;
	if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::WaitingBindAcks)
	{
		if (MainID == GStep6Test.TargetActionMainID && SubID == GStep6Test.TargetActionSubID)
		{
			GStep6Test.bGotInvenReturn = true;
		}
	}
}

void FRanQuickbarSync::NotifyHoldItemChanged(bool bHolding, int32 MainID, int32 SubID)
{
	(void)MainID;
	(void)SubID;
	if (!GStep6Test.bEnabled || GStep6Test.bVerifyMode) return;
	if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::WaitingBindAcks && !bHolding)
	{
		GStep6Test.bSawHoldFalse = true;
	}
}

void FRanQuickbarSync::TickTestHook(ARanPlayerController* Controller, float DeltaTime)
{
	if (!GStep6Test.bInitialized)
	{
		GStep6Test.bInitialized = true;
		GStep6Test.bEnabled = FParse::Param(FCommandLine::Get(), TEXT("RanTestQuickbar"));
		if (GStep6Test.bEnabled)
		{
			FString ModeStr = TEXT("bind");
			FParse::Value(FCommandLine::Get(), TEXT("RanTestQuickbarMode="), ModeStr);
			GStep6Test.bVerifyMode = ModeStr.TrimStartAndEnd().Equals(TEXT("verify"), ESearchCase::IgnoreCase);
			UE_LOG(LogTemp, Display, TEXT("[Step6Quickbar] CLI Hook Armed: Mode=%s"), GStep6Test.bVerifyMode ? TEXT("verify") : TEXT("bind"));
		}
	}

	if (!GStep6Test.bEnabled || !Controller || Controller->UIPhase != 2) return;
	if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::Completed) return;

	URanNetBridgeSubsystem* Net = Controller->GetGameInstance()
		? Controller->GetGameInstance()->GetSubsystem<URanNetBridgeSubsystem>()
		: nullptr;
	if (!Net) return;

	if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::Idle)
	{
		GStep6Test.Phase = FStep6QuickbarTestState::EPhase::WaitingInitialSync;
		GStep6Test.WaitElapsed = 0.0f;
	}

	if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::WaitingInitialSync)
	{
		if (!Controller->bQuickbarSyncedFromServer || Controller->LocalSkills.Num() == 0 || Controller->LocalInventory.Num() == 0)
		{
			return;
		}

		GStep6Test.WaitElapsed += DeltaTime;
		const bool bAllItemsArrived =
			(Controller->LocalInventory.Num() >= Net->GetLastCharJoinNumInven()) &&
			(Controller->LocalSkills.Num() >= Net->GetLastCharJoinNumSkill());
		if (!bAllItemsArrived && GStep6Test.WaitElapsed < 2.5f)
		{
			return;
		}
		if (GStep6Test.WaitElapsed < 0.4f)
		{
			return;
		}

		if (GStep6Test.bVerifyMode)
		{
			const int32 JoinSize = Net->GetLastCharJoinPacketSize();
			const int32 JoinInven = Net->GetLastCharJoinNumInven();
			const int32 JoinSkill = Net->GetLastCharJoinNumSkill();
			const int32 LobbyInven = Controller->LocalInventory.Num();
			const int32 LobbySkill = Controller->LocalSkills.Num();

			const FRanQuickbarSkillSlot Skill0 = Controller->SkillQuickSlots.IsValidIndex(0)
				? Controller->SkillQuickSlots[0]
				: FRanQuickbarSkillSlot();
			const FRanQuickbarActionSlot Action0 = Controller->ActionQuickSlots.IsValidIndex(0)
				? Controller->ActionQuickSlots[0]
				: FRanQuickbarActionSlot();

			int32 ExpSkillM = -1, ExpSkillS = -1, ExpActM = -1, ExpActS = -1;
			const bool bHasExpected = LoadExpectedTargets(ExpSkillM, ExpSkillS, ExpActM, ExpActS);

			int32 DynX = -1, DynY = -1, DynCount = 0;
			const bool bDynLookupOK = Action0.IsValid()
				&& ResolveInventorySlotForItem(Controller, Action0.MainID, Action0.SubID, DynX, DynY, DynCount);

			const bool bHotbar0Matches =
				(Controller->SkillHotbar.IsValidIndex(0) &&
				 Controller->SkillHotbar[0].MainID == Skill0.MainID &&
				 Controller->SkillHotbar[0].SubID == Skill0.SubID) &&
				(Controller->PotionHotbar.IsValidIndex(0) &&
				 Controller->PotionHotbar[0].MainID == Action0.MainID &&
				 Controller->PotionHotbar[0].SubID == Action0.SubID &&
				 Controller->PotionHotbar[0].PosX == DynX &&
				 Controller->PotionHotbar[0].PosY == DynY);

			// Verify F1 -> F2 (stride 10) -> F1 page switching
			Controller->SwitchSkillTrayPage(1);
			const FRanQuickbarSkillSlot F2Slot0 = Controller->SkillQuickSlots.IsValidIndex(10)
				? Controller->SkillQuickSlots[10]
				: FRanQuickbarSkillSlot();
			const bool bF2OK = (Controller->ActiveSkillTrayPage == 1)
				&& Controller->SkillHotbar.IsValidIndex(0)
				&& (Controller->SkillHotbar[0].MainID == F2Slot0.MainID)
				&& (Controller->SkillHotbar[0].SubID == F2Slot0.SubID);
			Controller->SwitchSkillTrayPage(0);
			const bool bF1RestoreOK = (Controller->ActiveSkillTrayPage == 0)
				&& Controller->SkillHotbar.IsValidIndex(0)
				&& (Controller->SkillHotbar[0].MainID == Skill0.MainID)
				&& (Controller->SkillHotbar[0].SubID == Skill0.SubID);

			const bool bSizeOK = (JoinSize == 1006 || JoinSize >= 923);
			const bool bTailOK = (JoinInven == LobbyInven) && (JoinSkill == LobbySkill);
			const bool bSkill0OK = Skill0.IsValid() && (!bHasExpected || (Skill0.MainID == ExpSkillM && Skill0.SubID == ExpSkillS));
			const bool bAction0OK = Action0.IsValid() && (!bHasExpected || (Action0.MainID == ExpActM && Action0.SubID == ExpActS));

			const bool bAllPass = bSizeOK && bTailOK && bSkill0OK && bAction0OK && bDynLookupOK && bHotbar0Matches && bF2OK && bF1RestoreOK;
			const FString VerifyLine = FString::Printf(
				TEXT("[Step6QuickbarVerify] Mode=verify %s Size=%d NumInven=%d/%d NumSkill=%d/%d Skill0=(%d,%d) Action0=(%d,%d) DynamicPos=(%d,%d) Count=%d F2PageCheck=%s"),
				bAllPass ? TEXT("PASS") : TEXT("FAIL"),
				JoinSize,
				LobbyInven, JoinInven,
				LobbySkill, JoinSkill,
				Skill0.MainID, Skill0.SubID,
				Action0.MainID, Action0.SubID,
				DynX, DynY, DynCount,
				(bF2OK && bF1RestoreOK) ? TEXT("PASS") : TEXT("FAIL"));

			Controller->AppendChatLine(VerifyLine, 6);
			UE_LOG(LogTemp, Display, TEXT("%s"), *VerifyLine);
			WriteQuickbarLogLine(VerifyLine);
			GStep6Test.Phase = FStep6QuickbarTestState::EPhase::Completed;
			return;
		}

		// bind mode: choose alternating learned skill & ITEM_CURE potion so DB write is provably fresh
		const FRanQuickbarSkillSlot CurSkill0 = Controller->SkillQuickSlots.IsValidIndex(0)
			? Controller->SkillQuickSlots[0]
			: FRanQuickbarSkillSlot();
		const FRanQuickbarActionSlot CurAction0 = Controller->ActionQuickSlots.IsValidIndex(0)
			? Controller->ActionQuickSlots[0]
			: FRanQuickbarActionSlot();

		int32 ChosenSkillM = Controller->LocalSkills[0].MainID;
		int32 ChosenSkillS = Controller->LocalSkills[0].SubID;
		for (const FRanSkillInfo& S : Controller->LocalSkills)
		{
			if (S.MainID != CurSkill0.MainID || S.SubID != CurSkill0.SubID)
			{
				ChosenSkillM = S.MainID;
				ChosenSkillS = S.SubID;
				break;
			}
		}

		int32 ChosenPotM = -1, ChosenPotS = -1, ChosenPotX = -1, ChosenPotY = -1;
		for (const FRanInvenItemInfo& Item : Controller->LocalInventory)
		{
			if (Item.TurnNum <= 0) continue;
			if (IsCureItem(Controller, Item.MainID, Item.SubID))
			{
				if (ChosenPotM < 0)
				{
					ChosenPotM = Item.MainID;
					ChosenPotS = Item.SubID;
					ChosenPotX = Item.PosX;
					ChosenPotY = Item.PosY;
				}
				if (Item.MainID != CurAction0.MainID || Item.SubID != CurAction0.SubID)
				{
					ChosenPotM = Item.MainID;
					ChosenPotS = Item.SubID;
					ChosenPotX = Item.PosX;
					ChosenPotY = Item.PosY;
					break;
				}
			}
		}

		if (ChosenSkillM < 0 || ChosenPotM < 0)
		{
			const FString FailLine = FString::Printf(
				TEXT("[Step6QuickbarAudit] Mode=bind FAIL MissingSkillOrCurePotion Skill=(%d,%d) Potion=(%d,%d)"),
				ChosenSkillM, ChosenSkillS, ChosenPotM, ChosenPotS);
			Controller->AppendChatLine(FailLine, 6);
			UE_LOG(LogTemp, Error, TEXT("%s"), *FailLine);
			WriteQuickbarLogLine(FailLine);
			GStep6Test.Phase = FStep6QuickbarTestState::EPhase::Completed;
			return;
		}

		GStep6Test.TargetSkillMainID = ChosenSkillM;
		GStep6Test.TargetSkillSubID = ChosenSkillS;
		GStep6Test.TargetActionMainID = ChosenPotM;
		GStep6Test.TargetActionSubID = ChosenPotS;
		GStep6Test.TargetActionPosX = ChosenPotX;
		GStep6Test.TargetActionPosY = ChosenPotY;

		GStep6Test.bNeedSkillReset = (CurSkill0.MainID == ChosenSkillM && CurSkill0.SubID == ChosenSkillS);
		GStep6Test.bNeedActionReset = (CurAction0.IsValid() && CurAction0.MainID == ChosenPotM && CurAction0.SubID == ChosenPotS);
		GStep6Test.bGotSkillPreReset = !GStep6Test.bNeedSkillReset;
		GStep6Test.bGotActionPreReset = !GStep6Test.bNeedActionReset;

		if (GStep6Test.bNeedSkillReset || GStep6Test.bNeedActionReset)
		{
			if (GStep6Test.bNeedSkillReset) Net->SendSkillQuickReset(0);
			if (GStep6Test.bNeedActionReset) Net->SendActionQuickReset(0);
			GStep6Test.Phase = FStep6QuickbarTestState::EPhase::WaitingPreReset;
			GStep6Test.PhaseElapsed = 0.0f;
			return;
		}

		GStep6Test.bGotSkillFB = false;
		GStep6Test.bGotActionFB = false;
		GStep6Test.bGotInvenReturn = false;
		GStep6Test.bSawHoldFalse = !Net->HasHoldItem();
		Net->SendSkillQuickSet(0, ChosenSkillM, ChosenSkillS);
		Net->SendActionQuickBindFromInven(0, ChosenPotX, ChosenPotY);
		GStep6Test.Phase = FStep6QuickbarTestState::EPhase::WaitingBindAcks;
		GStep6Test.PhaseElapsed = 0.0f;
		return;
	}

	if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::WaitingPreReset)
	{
		GStep6Test.PhaseElapsed += DeltaTime;
		if ((GStep6Test.bGotSkillPreReset && GStep6Test.bGotActionPreReset) || GStep6Test.PhaseElapsed >= 3.0f)
		{
			GStep6Test.bGotSkillFB = false;
			GStep6Test.bGotActionFB = false;
			GStep6Test.bGotInvenReturn = false;
			GStep6Test.bSawHoldFalse = !Net->HasHoldItem();
			Net->SendSkillQuickSet(0, GStep6Test.TargetSkillMainID, GStep6Test.TargetSkillSubID);
			Net->SendActionQuickBindFromInven(0, GStep6Test.TargetActionPosX, GStep6Test.TargetActionPosY);
			GStep6Test.Phase = FStep6QuickbarTestState::EPhase::WaitingBindAcks;
			GStep6Test.PhaseElapsed = 0.0f;
		}
		return;
	}

	if (GStep6Test.Phase == FStep6QuickbarTestState::EPhase::WaitingBindAcks)
	{
		GStep6Test.PhaseElapsed += DeltaTime;
		const bool bHoldReleased = !Net->HasHoldItem() && !Net->IsActionBindBusy();
		const bool bHotbarSynced =
			Controller->SkillHotbar.IsValidIndex(0) &&
			Controller->SkillHotbar[0].MainID == GStep6Test.TargetSkillMainID &&
			Controller->SkillHotbar[0].SubID == GStep6Test.TargetSkillSubID &&
			Controller->PotionHotbar.IsValidIndex(0) &&
			Controller->PotionHotbar[0].MainID == GStep6Test.TargetActionMainID &&
			Controller->PotionHotbar[0].SubID == GStep6Test.TargetActionSubID &&
			Controller->PotionHotbar[0].PosX >= 0 &&
			Controller->PotionHotbar[0].Count > 0;

		if (GStep6Test.bGotSkillFB && GStep6Test.bGotActionFB && GStep6Test.bGotInvenReturn && bHoldReleased && bHotbarSynced)
		{
			SaveExpectedTargets(
				GStep6Test.TargetSkillMainID, GStep6Test.TargetSkillSubID,
				GStep6Test.TargetActionMainID, GStep6Test.TargetActionSubID);

			const FString AuditLine = FString::Printf(
				TEXT("[Step6QuickbarAudit] Mode=bind PASS Skill0=(%d,%d) Action0=(%d,%d) CharJoinSize=%d InvenReturn=1 HoldEmpty=1"),
				GStep6Test.TargetSkillMainID, GStep6Test.TargetSkillSubID,
				GStep6Test.TargetActionMainID, GStep6Test.TargetActionSubID,
				Net->GetLastCharJoinPacketSize());

			Controller->AppendChatLine(AuditLine, 6);
			UE_LOG(LogTemp, Display, TEXT("%s"), *AuditLine);
			WriteQuickbarLogLine(AuditLine);
			GStep6Test.Phase = FStep6QuickbarTestState::EPhase::Completed;
			return;
		}

		if (GStep6Test.PhaseElapsed >= 10.0f)
		{
			const FString FailLine = FString::Printf(
				TEXT("[Step6QuickbarAudit] Mode=bind FAIL Timeout SkillFB=%d ActionFB=%d InvenRet=%d HoldEmpty=%d HotbarOK=%d"),
				GStep6Test.bGotSkillFB ? 1 : 0,
				GStep6Test.bGotActionFB ? 1 : 0,
				GStep6Test.bGotInvenReturn ? 1 : 0,
				bHoldReleased ? 1 : 0,
				bHotbarSynced ? 1 : 0);
			Controller->AppendChatLine(FailLine, 6);
			UE_LOG(LogTemp, Error, TEXT("%s"), *FailLine);
			WriteQuickbarLogLine(FailLine);
			GStep6Test.Phase = FStep6QuickbarTestState::EPhase::Completed;
		}
	}
}
