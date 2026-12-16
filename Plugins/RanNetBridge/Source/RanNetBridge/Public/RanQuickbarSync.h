#pragma once

#include "CoreMinimal.h"
#include "Input/DragAndDrop.h"
#include "Styling/SlateBrush.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class ARanPlayerController;
class SBorder;

enum class ERanQuickSlotKind : uint8
{
	None = 0,
	SkillBook,
	SkillQuickSlot,
	InventoryItem,
	ActionQuickSlot,
	PutOnSlot,
	StorageItem,
	TradeMyOffer,
	TradePartnerOffer,
	PMarketMySlot,
	PMarketBrowseSlot,
	ItemBankSlot
};

/**
 * Self-contained value-copy Drag & Drop operation for Step 6 Quickbar, Inventory [I], and Skill [K].
 * Stores zero pointers/references to SRanQuickSlotCell or LocalInventory so UI rebuilds mid-drag cannot dangle.
 */
class RANNETBRIDGE_API FRanQuickbarDragDropOp : public FDragDropOperation
{
public:
	DRAG_DROP_OPERATOR_TYPE(FRanQuickbarDragDropOp, FDragDropOperation)

	ERanQuickSlotKind SourceKind = ERanQuickSlotKind::None;
	int32 MainID = -1;
	int32 SubID = -1;
	int32 PosX = -1;
	int32 PosY = -1;
	int32 SourceSlot = -1;
	int32 ItemType = -1;
	bool bAllowedActionQuick = false;
	FString Name;
	TSharedPtr<FSlateBrush> IconBrushCopy;
	FVector2D DecoratorPosition = FVector2D::ZeroVector;

	FRanQuickbarDragDropOp()
	{
		bCreateNewWindow = false;
	}

	static TSharedRef<FRanQuickbarDragDropOp> Create(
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
		const FVector2D& InStartScreenPos);

	virtual void OnDragged(const FDragDropEvent& DragDropEvent) override;
	virtual FVector2D GetDecoratorPosition() const override { return DecoratorPosition; }
	virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
};

/**
 * Interactive Slate quickslot / inventory / skill card cell.
 * Consumes both LeftMouseButton and RightMouseButton so right-clicks never leak into PlayerTick camera orbit.
 */
class RANNETBRIDGE_API SRanQuickSlotCell : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_RetVal_OneParam(bool, FOnRanQuickSlotCanAcceptDrop, const TSharedPtr<FRanQuickbarDragDropOp>&);
	DECLARE_DELEGATE_RetVal_OneParam(FReply, FOnRanQuickSlotDropped, const TSharedPtr<FRanQuickbarDragDropOp>&);

	SLATE_BEGIN_ARGS(SRanQuickSlotCell)
		: _SlotKind(ERanQuickSlotKind::None)
		, _SlotIndex(-1)
		, _MainID(-1)
		, _SubID(-1)
		, _PosX(-1)
		, _PosY(-1)
		, _ItemType(-1)
		, _bAllowedActionQuick(false)
		, _bHasDisguise(false)
		, _Grade(0)
		, _StackCount(0)
	{}
		SLATE_ARGUMENT(TWeakObjectPtr<ARanPlayerController>, Controller)
		SLATE_ARGUMENT(ERanQuickSlotKind, SlotKind)
		SLATE_ARGUMENT(int32, SlotIndex)
		SLATE_ARGUMENT(int32, MainID)
		SLATE_ARGUMENT(int32, SubID)
		SLATE_ARGUMENT(int32, PosX)
		SLATE_ARGUMENT(int32, PosY)
		SLATE_ARGUMENT(int32, ItemType)
		SLATE_ARGUMENT(bool, bAllowedActionQuick)
		SLATE_ARGUMENT(bool, bHasDisguise)
		SLATE_ARGUMENT(int32, Grade)
		SLATE_ARGUMENT(int32, StackCount)
		SLATE_ARGUMENT(FString, ItemName)
		SLATE_ARGUMENT(TSharedPtr<FSlateBrush>, IconBrush)
		SLATE_EVENT(FOnClicked, OnSlotClicked)
		SLATE_EVENT(FOnClicked, OnSlotRightClicked)
		SLATE_EVENT(FOnRanQuickSlotCanAcceptDrop, OnCanAcceptDrop)
		SLATE_EVENT(FOnRanQuickSlotDropped, OnSlotDropped)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void UpdateSlotPayload(
		int32 InMainID,
		int32 InSubID,
		int32 InPosX,
		int32 InPosY,
		int32 InItemType,
		bool bInAllowedActionQuick,
		const FString& InItemName,
		const TSharedPtr<FSlateBrush>& InIconBrush);

	void SetDisguiseBadge(bool bInHasDisguise);
	void SetGradeBadge(int32 InGrade);
	void SetStackCount(int32 InStackCount);
	void SetSlotIndex(int32 InSlotIndex) { SlotIndex = InSlotIndex; }

	int32 GetMainID() const { return MainID; }
	int32 GetSubID() const { return SubID; }
	int32 GetPosX() const { return PosX; }
	int32 GetPosY() const { return PosY; }
	int32 GetSlotIndex() const { return SlotIndex; }
	ERanQuickSlotKind GetSlotKind() const { return SlotKind; }

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

private:
	bool CanDrag() const;
	bool CanAcceptDrop(const TSharedPtr<FRanQuickbarDragDropOp>& Op) const;
	void RefreshHoverVisual();

	TWeakObjectPtr<ARanPlayerController> Controller;
	ERanQuickSlotKind SlotKind = ERanQuickSlotKind::None;
	int32 SlotIndex = -1;
	int32 MainID = -1;
	int32 SubID = -1;
	int32 PosX = -1;
	int32 PosY = -1;
	int32 ItemType = -1;
	bool bAllowedActionQuick = false;
	bool bHasDisguise = false;
	int32 Grade = 0;
	int32 StackCount = 0;
	FString ItemName;
	TSharedPtr<FSlateBrush> IconBrush;

	FOnClicked OnSlotClicked;
	FOnClicked OnSlotRightClicked;
	FOnRanQuickSlotCanAcceptDrop OnCanAcceptDrop;
	FOnRanQuickSlotDropped OnSlotDropped;

	TSharedPtr<SBorder> CellFrameBorder;
	TSharedPtr<SBorder> DisguiseBadgeBorder;
	TSharedPtr<class STextBlock> GradeBadgeText;
	TSharedPtr<class STextBlock> StackCountText;
	bool bPendingLeftClick = false;
	bool bPendingRightClick = false;
	bool bIsHovered = false;
	bool bIsDragTargetValid = false;
};

/**
 * Step 6 (v3.6.0) + Phase A (v4.3.0): Authoritative Server-Synced Quickbar Helper (10 skill slots 1..9,0 x 4 pages + 6 action slots), Drag-Drop / Right-Click Router,
 * Live Inventory (MainID, SubID) Resolver, and Deterministic -RanTestQuickbar CLI Hook.
 */
class RANNETBRIDGE_API FRanQuickbarSync
{
public:
	static bool IsAllowedActionQuickItemType(int32 ItemType);
	static bool IsCureItem(const ARanPlayerController* Controller, int32 MainID, int32 SubID);

	static void RecomputePotionHotbarCounts(ARanPlayerController* Controller);
	static bool ResolveInventorySlotForItem(
		const ARanPlayerController* Controller,
		int32 MainID,
		int32 SubID,
		int32& OutPosX,
		int32& OutPosY,
		int32& OutTotalCount);

	static int32 FindSkillLevel(const ARanPlayerController* Controller, int32 MainID, int32 SubID);

	static void HandleCellLeftClick(
		ARanPlayerController* Controller,
		ERanQuickSlotKind SlotKind,
		int32 SlotIndex,
		int32 MainID,
		int32 SubID,
		int32 PosX,
		int32 PosY);

	static void HandleCellRightClick(
		ARanPlayerController* Controller,
		ERanQuickSlotKind SlotKind,
		int32 SlotIndex,
		int32 MainID,
		int32 SubID,
		int32 PosX,
		int32 PosY,
		int32 ItemType,
		bool bAllowedActionQuick);

	static FReply HandleCellDrop(
		ARanPlayerController* Controller,
		ERanQuickSlotKind TargetKind,
		int32 TargetSlotIndex,
		const TSharedPtr<FRanQuickbarDragDropOp>& Op);

	static FReply HandleCellDrop(
		ARanPlayerController* Controller,
		ERanQuickSlotKind TargetKind,
		int32 TargetSlotIndex,
		int32 TargetPosX,
		int32 TargetPosY,
		const TSharedPtr<FRanQuickbarDragDropOp>& Op);

	static void NotifyQuickbarReset();
	static void NotifySkillQuickUpdated(int32 Slot, int32 MainID, int32 SubID);
	static void NotifyActionQuickUpdated(int32 Slot, int32 Act, int32 MainID, int32 SubID);
	static void NotifyInvenItemReceived(int32 PosX, int32 PosY, int32 MainID, int32 SubID, int32 TurnNum);
	static void NotifyHoldItemChanged(bool bHolding, int32 MainID, int32 SubID);

	static void TickTestHook(ARanPlayerController* Controller, float DeltaTime);
};
