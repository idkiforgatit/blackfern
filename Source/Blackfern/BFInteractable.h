// Everything the player can pick up or operate.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BFInteractable.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UAudioComponent;
class ABFCharacter;

UENUM(BlueprintType)
enum class EBFItem : uint8 { Recorder, Ammo, Medkit, Relay, Extraction, Computer, Car };

UCLASS()
class BLACKFERN_API ABFInteractable : public AActor
{
	GENERATED_BODY()
public:
	ABFInteractable();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool CanUse() const;
	virtual void Use(ABFCharacter* By);
	virtual FText Prompt() const;
	FVector FocusPoint() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blackfern") EBFItem Item = EBFItem::Ammo;
	/** Which recorder this is (0-2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blackfern") int32 Index = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blackfern") float HoldTime = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blackfern") float UseRadius = 210.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Blackfern") TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Blackfern") TObjectPtr<UPointLightComponent> Light;

protected:
	UPROPERTY() TObjectPtr<UAudioComponent> Hum;
	float Clock = 0.f, BeepTimer = 0.f;
	bool bTaken = false;
};
