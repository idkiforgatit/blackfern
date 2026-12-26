// One of the Mired.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BFCore.h"
#include "BFZombie.generated.h"

class UAnimSequence;
class ABFForest;
class ABFGameMode;

UCLASS()
class BLACKFERN_API ABFZombie : public ACharacter
{
	GENERATED_BODY()
public:
	ABFZombie();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Call right after spawning. Variant 0-2 picks the body; a dormant one lies under the peat. */
	void Setup(int32 InVariant, bool bDormant);
	void Hear(const FVector& Where, float Loudness, float Radius);
	/** Distance along the ray to this body, or -1. Tests the animated bones, not the capsule. */
	float TraceBody(const FVector& From, const FVector& Dir, float MaxDist, BFCore::EZone& OutZone, FName& OutBone) const;
	void TakeBullet(const FVector& Where, const FVector& Dir, BFCore::EZone Zone, FName Bone);
	bool IsAlive() const { return Brain.Alive(); }
	bool IsAwake() const { return Brain.Awake(); }
	const BFCore::FBrain& GetBrain() const { return Brain; }

private:
	void Sense(float Dt);
	void Move(float Dt);
	void Animate();
	void Die(const FVector& Dir, FName Bone);
	void PlayClip(const TCHAR* Clip, bool bLoop, float Fade, float Rate);

	UPROPERTY() TMap<FName, TObjectPtr<UAnimSequence>> Clips;
	TWeakObjectPtr<ABFForest> Forest;
	TWeakObjectPtr<ABFGameMode> Game;
	BFCore::FBrain Brain;
	BFCore::FSenses Senses;
	BFCore::EMood Shown = BFCore::EMood::Dead;
	int32 Variant = 0;
	float SenseTimer = 0.f, VoiceTimer = 2.f, StepTimer = 0.f, WanderYaw = 0.f, WanderTimer = 0.f, Unique = 1.f, DeadTime = 0.f, WalkClipSpeed = 60.f, ChargeClipSpeed = 90.f;
	FVector Smooth = FVector::ZeroVector;
	bool bCustomAnim = false, bRagdoll = false;
};
