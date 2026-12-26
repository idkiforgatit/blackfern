// Plays one clip at a time and cross-fades between them in native code, so no Animation Blueprint asset is needed.
#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BFZombieAnim.generated.h"

class UAnimSequence;

struct FBFClip { UAnimSequence* Seq = nullptr; float Time = 0.f; float Rate = 1.f; bool bLoop = true; };

struct FBFZombieAnimProxy : public FAnimInstanceProxy
{
	FBFZombieAnimProxy() = default;
	explicit FBFZombieAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;
	FBFClip Cur, Prev;
	float Alpha = 1.f;
	FRotator Look = FRotator::ZeroRotator;
};

UCLASS(Transient, NotBlueprintable)
class BLACKFERN_API UBFZombieAnim : public UAnimInstance
{
	GENERATED_BODY()
public:
	void Play(UAnimSequence* Seq, bool bLoop, float Fade, float Rate, float StartTime = 0.f);
	void SetRate(float Rate) { Cur.Rate = Rate; }
	/** Extra head rotation (component space) so they keep staring at you. */
	void SetLook(const FRotator& R) { Look = R; }
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	FBFClip Cur, Prev;
	float Alpha = 1.f, FadeLen = 0.2f;
	FRotator Look = FRotator::ZeroRotator;
protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FBFZombieAnimProxy(this); }
private:
	/** Keeps the sequences referenced while they play. */
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> CurRef;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> PrevRef;
};
