// The ranger station terminal. Boot it, then use it to call the recovery car.
#pragma once
#include "CoreMinimal.h"
#include "BFInteractable.h"
#include "BFComputer.generated.h"

class UWidgetComponent;

UCLASS()
class BLACKFERN_API ABFComputer : public ABFInteractable
{
	GENERATED_BODY()
public:
	ABFComputer();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool CanUse() const override;
	virtual void Use(ABFCharacter* By) override;
	virtual FText Prompt() const override;

private:
	bool Powered() const;
	enum class EPc : uint8 { Off, Booting, Ready, Calling, Done } Pc = EPc::Off;
	UPROPERTY() TObjectPtr<UWidgetComponent> Screen;
	FString Script, Shown;
	float Typed = 0.f, Pause = 0.f, ScreenClock = 0.f;
};
