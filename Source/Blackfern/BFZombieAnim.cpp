#include "BFZombieAnim.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"

void UBFZombieAnim::Play(UAnimSequence* Seq, bool bLoop, float Fade, float Rate, float StartTime)
{
	if (!Seq) { return; }
	if (Cur.Seq == Seq && bLoop) { Cur.Rate = Rate; return; }
	Prev = Cur; PrevRef = CurRef;
	Cur.Seq = Seq; Cur.Time = StartTime; Cur.Rate = Rate; Cur.bLoop = bLoop; CurRef = Seq;
	FadeLen = FMath::Max(Fade, 0.01f);
	Alpha = Prev.Seq ? 0.f : 1.f;
}

static void AdvanceClip(FBFClip& C, float Dt)
{
	if (!C.Seq) { return; }
	const float Len = FMath::Max(C.Seq->GetPlayLength(), 0.01f);
	C.Time += Dt * C.Rate;
	C.Time = C.bLoop ? FMath::Fmod(C.Time, Len) : FMath::Min(C.Time, Len - 0.001f);
}

void UBFZombieAnim::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	AdvanceClip(Cur, DeltaSeconds);
	if (Alpha < 1.f) { AdvanceClip(Prev, DeltaSeconds); Alpha = FMath::Min(1.f, Alpha + DeltaSeconds / FadeLen); }
}

void FBFZombieAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (const UBFZombieAnim* A = Cast<UBFZombieAnim>(InAnimInstance)) { Cur = A->Cur; Prev = A->Prev; Alpha = A->Alpha; Look = A->Look; }
}

bool FBFZombieAnimProxy::Evaluate(FPoseContext& Output)
{
	if (!Cur.Seq) { Output.ResetToRefPose(); return true; }
	auto Sample = [](const FBFClip& C, FPoseContext& Ctx)
	{
		FAnimationPoseData Data(Ctx);
		C.Seq->GetAnimationPose(Data, FAnimExtractContext(double(C.Time), false, FDeltaTimeRecord(), C.bLoop));
	};
	if (Alpha >= 1.f || !Prev.Seq) { Sample(Cur, Output); }
	else
	{
		FPoseContext A(Output), B(Output);
		Sample(Prev, A); Sample(Cur, B);
		const float T = Alpha * Alpha * (3.f - 2.f * Alpha);
		FAnimationPoseData DA(A), DB(B), Out(Output);
		FAnimationRuntime::BlendTwoPosesTogether(DA, DB, 1.f - T, Out);
	}
	return true;
}
