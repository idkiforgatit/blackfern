// Player options, saved to disk.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "BFSettings.generated.h"

class UWorld;

UCLASS()
class BLACKFERN_API UBFSettings : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() float Sensitivity = 1.f;
	/** Lens distortion, compression and sensor noise. */
	UPROPERTY() float LensEffect = 1.f;
	/** Head and body movement. Set to 0 to ease motion sickness. */
	UPROPERTY() float CameraShake = 1.f;
	UPROPERTY() float Brightness = 0.f;
	UPROPERTY() float Volume = 1.f;
	UPROPERTY() int32 Quality = 2;
	UPROPERTY() bool bInvertY = false;
	UPROPERTY() bool bCaptions = true;
	static UBFSettings* Get();
	void Store();
	void Apply(UWorld* World);
	/** Slower: changes the scalability level. Call when the quality choice changes. */
	void ApplyQuality(UWorld* World);
};
