// All screens, in Slate: body-camera overlay, main menu, options, pause, endings.
#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "BFPlayerController.h"

class SBox;
class SVerticalBox;
class ABFGameMode;
class ABFCharacter;

class SBFHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBFHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ABFPlayerController>, Owner)
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
private:
	ABFGameMode* Game() const;
	ABFCharacter* Player() const;
	EVisibility InPlay() const;
	FText Stamp() const;
	FText AmmoText() const;
	FText Heading() const;
	FText PromptText() const;
	FSlateColor AmmoColor() const;
	FSlateColor Fade() const;
	TWeakObjectPtr<ABFPlayerController> Owner;
	double Start = 0.0;
};

class SBFMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBFMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ABFPlayerController>, Owner)
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	void Show(EBFPage Page);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Key) override;
private:
	using FAction = TFunction<void(ABFPlayerController&)>;
	TSharedRef<SWidget> Title(const FText& Text, int32 Size);
	TSharedRef<SWidget> Body(const FText& Text, float Width = 560.f);
	TSharedRef<SWidget> Button(const FText& Text, FAction Action);
	TSharedRef<SWidget> Slider(const FText& Label, float Min, float Max, float* Value, const FText& Hint);
	TSharedRef<SWidget> Toggle(const FText& Label, bool* Value);
	TSharedRef<SWidget> Row(const FText& Key, const FText& Does);
	TSharedRef<SWidget> Build(EBFPage Page);
	TWeakObjectPtr<ABFPlayerController> Owner;
	TSharedPtr<SBox> Holder;
	EBFPage Current = EBFPage::None;
};
