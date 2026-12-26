#include "../Source/Blackfern/BFCore.h"
#include <cstdio>
#include <cstdlib>
using namespace BFCore;
static int Fails = 0, Checks = 0;
#define CHECK(X) do { ++Checks; if (!(X)) { ++Fails; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #X); } } while (0)
int main()
{
	{ // pistol: 16 shots from a topped-off gun, then empty; ammo is conserved through any reload pattern
		FPistol P; P.Reserve = 15; int N = 0; for (int i = 0; i < 40; ++i) { if (P.Fire() == EFire::Fired) ++N; P.Tick(0.2f); } CHECK(N == 16); CHECK(P.SlideLocked()); CHECK(P.Fire() == EFire::Empty);
		CHECK(P.StartReload()); CHECK(P.Fire() == EFire::Busy); for (int i = 0; i < 300; ++i) P.Tick(0.016f); CHECK(!P.IsReloading()); CHECK(P.Loaded() == 15); CHECK(P.Reserve == 0); CHECK(!P.StartReload());
		FRng R(9); for (int k = 0; k < 2000; ++k) { FPistol Q; Q.Reserve = R.Index(60); const int T0 = Q.Loaded() + Q.Reserve; int Shot = 0; for (int i = 0; i < 400; ++i) { const float U = R.Unit(); if (U < .3f) { if (Q.Fire() == EFire::Fired) ++Shot; } else if (U < .34f) Q.StartReload(); Q.Tick(R.Range(0.f, .12f)); } CHECK(Q.Loaded() + Q.Reserve + Shot == T0); CHECK(Q.Mag <= 15 && Q.Mag >= 0 && Q.Reserve >= 0); }
	}
	{ // mission order cannot be skipped
		FMission M; CHECK(!M.FindRecorder(0)); M.Start(); CHECK(!M.StartRelay()); CHECK(!M.ReachExtraction()); CHECK(M.FindRecorder(2)); CHECK(!M.FindRecorder(2)); CHECK(!M.FindRecorder(7)); CHECK(M.FindRecorder(0)); CHECK(M.Stage == EStage::FindRecorders); CHECK(M.FindRecorder(1)); CHECK(M.Stage == EStage::StartRelay);
		const float T1 = M.Threat(); CHECK(M.StartRelay()); CHECK(!M.ReachExtraction()); CHECK(M.CallCar()); CHECK(!M.CallCar()); CHECK(M.CarArrived()); CHECK(M.Threat() > T1); for (int i = 0; i < 3000; ++i) M.Tick(.1f); CHECK(M.TimeLeft == 0.f); CHECK(M.Threat() <= 1.001f); CHECK(M.MaxAlive() == 18); CHECK(M.SpawnGap() < 4.f); CHECK(!M.ReachExtraction()); CHECK(M.BreakGate()); CHECK(!M.BreakGate()); CHECK(M.MaxAlive() == 0); CHECK(M.ReachExtraction()); CHECK(!FMission().BreakGate()); M.Kill(); CHECK(M.Stage == EStage::Won);
	}
	{ // dawn: dark until you drive, red at the barrier, sun up on the moor; it never sets or jumps
		FMission M; M.Start(); FDawn D; auto Run = [&](bool bDrive, float Left, float Sec) { for (float T = 0; T < Sec; T += .05f) { const float E = D.Elevation; D.Tick(FDawn::Target(M, bDrive, Left), .05f); CHECK(D.Elevation >= E); CHECK(D.Elevation - E < .03f); } };
		Run(false, 0, 60); CHECK(D.Elevation < -14.9f); for (int i = 0; i < 3; ++i) M.FindRecorder(i); M.StartRelay(); Run(false, 0, 60); CHECK(D.Elevation < -11.f); M.CallCar(); Run(false, 0, 40); M.CarArrived(); Run(false, 0, 20); CHECK(D.Elevation < -9.f);
		for (float L = 680; L > 270; L -= .5f) Run(true, L, .05f); CHECK(D.Elevation > -1.6f && D.Elevation < -.5f); for (float L = 270; L > 0; L -= .7f) Run(true, L, .05f); CHECK(D.Elevation > 2.5f); Run(true, 600, 5); CHECK(D.Elevation > 2.5f);
	}
	{ // brain
		FBrain B; FSenses S; S.Dist = 30; for (int i = 0; i < 100; ++i) B.Tick(S, .05f); CHECK(B.Mood == EMood::Wander); S.HeardLoudness = .9f; B.Tick(S, .05f); CHECK(B.Mood == EMood::Investigate); S.HeardLoudness = 0; S.bSeesPlayer = true; B.Tick(S, .05f); CHECK(B.Mood == EMood::Chase);
		S.Dist = 1.2f; int Hits = 0; for (int i = 0; i < 210; ++i) Hits += B.Tick(S, .01f); CHECK(Hits == 2); // one hit per swing, ~1.05 s apart
		CHECK(!B.Damage(27)); CHECK(!B.Damage(27)); CHECK(B.Mood == EMood::Stagger); CHECK(!B.Damage(27)); CHECK(B.Damage(27)); CHECK(!B.Alive()); CHECK(!B.Damage(500)); CHECK(!B.Tick(S, 5.f)); FBrain H; CHECK(H.Damage(ZoneDamage(EZone::Head)));
		FBrain D; D.Mood = EMood::Dormant; FSenses Q; Q.Dist = 20; for (int i = 0; i < 50; ++i) D.Tick(Q, .1f); CHECK(D.Mood == EMood::Dormant); Q.Dist = 4; D.Tick(Q, .1f); CHECK(D.Mood == EMood::Rising); for (int i = 0; i < 25; ++i) D.Tick(Q, .1f); CHECK(D.Mood == EMood::Chase);
		FBrain L; L.Mood = EMood::Chase; L.SinceSeen = 0; Q.Dist = 40; for (int i = 0; i < 80; ++i) L.Tick(Q, .1f); CHECK(L.Mood == EMood::Investigate);
		for (float T = 0; T <= 1.f; T += .1f) { FBrain C; C.Mood = EMood::Chase; CHECK(C.Speed(T) < 3.4f); } // a sprint (4.6 m/s) always outpaces them
	}
	{ // spring stability under a bad frame
		FSpring K(9.f, .45f); K.Kick(60.f); float Mx = 0; for (int i = 0; i < 400; ++i) { K.Step(0.f, i % 7 == 0 ? .1f : .016f); Mx = std::max(Mx, std::fabs(K.X)); } CHECK(Mx < 5.f); CHECK(std::fabs(K.X) < 1e-3f);
		for (float X = -50; X < 50; X += .037f) CHECK(std::fabs(Noise1(X, 5)) <= 1.0001f);
	}
	{ // flow field: random mazes. Walking downhill always arrives and never enters a blocked cell
		FRng R(77); int Arrived = 0, Reach = 0;
		for (int k = 0; k < 60; ++k)
		{
			FFlowField F; F.Init(60, 60, 1.5f, -45.f, -45.f); for (int i = 0; i < 900; ++i) F.SetCost(R.Index(60), R.Index(60), 0); for (int i = 0; i < 500; ++i) { const int A = R.Index(60), B = R.Index(60); if (!F.Blocked(A, B)) F.SetCost(A, B, 4); }
			const float GX = R.Range(-40, 40), GY = R.Range(-40, 40); if (!F.Build(GX, GY)) continue; float X = R.Range(-40, 40), Y = R.Range(-40, 40); int CX, CY; F.ToCell(X, Y, CX, CY); if (F.Blocked(CX, CY) || F.At(X, Y) >= 1e9f) continue; ++Reach; bool bBad = false;
			for (int s = 0; s < 6000; ++s) { float DX, DY; if (!F.Dir(X, Y, DX, DY)) break; X += DX * .1f; Y += DY * .1f; F.ToCell(X, Y, CX, CY); if (F.Blocked(CX, CY)) { bBad = true; break; } }
			CHECK(!bBad); if (F.At(X, Y) <= 1.5f) ++Arrived;
		}
		CHECK(Reach > 25); CHECK(Arrived == Reach); std::printf("flow field: %d/%d walks arrived\n", Arrived, Reach);
	}
	{ // rays against capsules, compared with brute force sampling
		FRng R(5); int Agree = 0, N = 4000; for (int i = 0; i < N; ++i)
		{
			auto V = [&](float K) { return FV3{R.Range(-K, K), R.Range(-K, K), R.Range(-K, K)}; }; const FV3 A = V(50), B = V(50); FV3 O = V(300), T = V(60); FV3 D = Sub(T, O); const float L = std::sqrt(Dot(D, D)); D = {D.X / L, D.Y / L, D.Z / L}; const float Rad = R.Range(5, 25); const float H = RayCapsule(O, D, A, B, Rad, 1000.f);
			float Best = 1e9f; for (float t = 0; t < 700; t += 1.f) { const FV3 P{O.X + D.X * t, O.Y + D.Y * t, O.Z + D.Z * t}; const FV3 U = Sub(B, A); const float S = Clamp(Dot(Sub(P, A), U) / std::max(1e-6f, Dot(U, U)), 0.f, 1.f); const FV3 Q = Sub(P, {A.X + U.X * S, A.Y + U.Y * S, A.Z + U.Z * S}); Best = std::min(Best, std::sqrt(Dot(Q, Q))); }
			if ((H >= 0.f) == (Best <= Rad) || std::fabs(Best - Rad) < .6f) ++Agree;
		}
		CHECK(Agree == N); CHECK(RayCapsule({0, 0, 0}, {1, 0, 0}, {100, 0, -10}, {100, 0, 10}, 10, 1000) == 90.f); CHECK(RayCapsule({0, 0, 0}, {1, 0, 0}, {100, 0, -10}, {100, 0, 10}, 10, 50) < 0.f); CHECK(RayCapsule({0, 0, 0}, {-1, 0, 0}, {100, 0, 0}, {100, 0, 0}, 10, 500) < 0.f);
	}
	{ // spawn picking: same choice in metres and in centimetres, never too near or too far, usually behind the player
		int Same = 0, Behind = 0, Used = 0; const int N = 400;
		FFlowField FM, FC; FM.Init(100, 100, 1.5f, -75.f, -75.f); FC.Init(100, 100, 150.f, -7500.f, -7500.f); FM.Build(0.f, 0.f); FC.Build(0.f, 0.f);
		for (int k = 0; k < N; ++k)
		{
			FRng R(uint32_t(k) * 7919u + 3u); std::vector<FSpawnSpot> M, C; for (int i = 0; i < 40; ++i) { const float X = R.Range(-70, 70), Y = R.Range(-70, 70); M.push_back({X, Y, false}); C.push_back({X * 100.f, Y * 100.f, false}); }
			FRng A(uint32_t(k) + 9u), B(uint32_t(k) + 9u); const int I = PickSpawn(M, FM, 0, 0, 1, 0, A, 19.f, 52.f), J = PickSpawn(C, FC, 0, 0, 1, 0, B, 1900.f, 5200.f);
			if (I < 0) { continue; }
			++Used; const float D = std::sqrt(M[size_t(I)].X * M[size_t(I)].X + M[size_t(I)].Y * M[size_t(I)].Y); CHECK(D >= 19.f && D <= 52.f); Same += I == J; const bool bAhead = M[size_t(I)].X > 0.25f * D; Behind += !bAhead; CHECK(!bAhead || D >= 52.f * 0.56f - 0.01f);
		}
		CHECK(Used > N * 9 / 10); CHECK(Same >= Used - 1); CHECK(Behind > Used / 5 && Behind < Used * 4 / 5); std::printf("spawns: %d picked, %d the same in cm, %d behind or beside the player, the rest far ahead\n", Used, Same, Behind);
	}
	std::printf("%d checks, %d failed\n", Checks, Fails); return Fails ? 1 : 0;
}
