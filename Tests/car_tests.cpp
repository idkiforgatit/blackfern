// The recovery car: does it start, stop, turn, stay stable, and can the driverless mode reach the station on the real road?
#include "BFCore.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
using namespace BFCore; static int Fail = 0, N = 0;
#define CHECK(x) do { ++N; if (!(x)) { ++Fail; std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)
int main(int argc, char** argv)
{
	FCar C; float T = 0; while (C.Vx < 13.9f && T < 60) { C.Step(1, 0, false, .66f, 0, 0, 1 / 60.f); T += 1 / 60.f; } std::printf("0-50 km/h %.1f s\n", T); CHECK(T > 2 && T < 12); CHECK(std::fabs(C.Y) < .01f);
	for (int i = 0; i < 3600; ++i) C.Step(1, 0, false, .66f, 0, 0, 1 / 60.f); std::printf("top speed %.0f km/h\n", C.Vx * 3.6f); CHECK(C.Vx > 15 && C.Vx < 24);
	const float X0 = C.X; T = 0; while (C.Vx > .3f && T < 20) { C.Step(-1, 0, false, .66f, 0, 0, 1 / 60.f); T += 1 / 60.f; } std::printf("stops in %.0f m\n", C.X - X0); CHECK(C.X - X0 < 60 && T < 12);
	for (float Dt : {1 / 30.f, 1 / 60.f, 1 / 144.f}) for (float Mu : {.42f, .66f}) for (int Seed = 1; Seed < 40; ++Seed) { FCar K; FRng R{uint32_t(Seed)}; float Th = 1, St = 0; bool H = false; for (int i = 0; i < int(30 / Dt); ++i) { if (i % 20 == 0) { Th = R.Range(-1, 1); St = R.Range(-1, 1); H = R.Range(0, 1) > .85f; } K.Step(Th, St, H, Mu, R.Range(-2, 2), R.Range(-2, 2), Dt); if (R.Range(0, 1) > .995f) K.Bounce(std::cos(float(i)), std::sin(float(i))); if (!(K.Speed() < 32) || !(std::fabs(K.R) < 8) || K.X != K.X) { CHECK(false); break; } } ++N; }
	{ FCar A, B; for (int i = 0; i < 300; ++i) A.Step(.7f, .5f, false, .66f, 0, 0, 1 / 30.f); for (int i = 0; i < 1440; ++i) B.Step(.7f, .5f, false, .66f, 0, 0, 1 / 144.f); const float D = std::hypot(A.X - B.X, A.Y - B.Y); std::printf("30 vs 144 fps drift after 10 s: %.2f m\n", D); CHECK(D < 2.5f); }
	{ FCar K; K.Vx = 10; CHECK(K.Bounce(-1, 0) > 9.9f); CHECK(K.Vx < 0); }
	CHECK(KingSpeed(30, 14, 0, true) > 14); CHECK(KingSpeed(8, 14, 0, true) < 14); CHECK(KingSpeed(30, 0, 1, false) < KingSpeed(30, 0, 0, false));
	{ // tension: every night must contain build, peak and quiet, and false alarms must not fall into a rhythm
		for (int Seed = 1; Seed < 60; ++Seed) { FRng R{uint32_t(Seed)}; FDirector D; int Peaks = 0, Quiet = 0, Cues = 0; float Last = -1.f, Min = 1e9f, Max = 0.f, Tm = 0.f; auto Old = D.Phase; for (int i = 0; i < 30 * 60 * 20; ++i) { Tm += 0.05f; const bool bFight = std::fmod(Tm, 240.f) > 200.f; D.Tick(bFight ? 4.f : 60.f, 0.f, 0.05f, R); if (D.Phase != Old) { Peaks += D.Phase == FDirector::EPhase::Peak; Quiet += D.Phase == FDirector::EPhase::Relief; Old = D.Phase; } if (D.TakeCue(bFight ? 4.f : 60.f, R)) { CHECK(!bFight); CHECK(D.MaySpawn()); ++Cues; if (Last >= 0.f) { Min = std::min(Min, Tm - Last); Max = std::max(Max, Tm - Last); } Last = Tm; } }
			CHECK(Peaks >= 5); CHECK(Quiet >= 5); CHECK(Cues >= 8 && Cues <= 60); CHECK(Max > 2.f * Min); if (Seed == 1) std::printf("30 minutes: %d peaks, %d false alarms, %.0f to %.0f s apart\n", Peaks, Cues, Min, Max); }
	}
	if (argc > 1)
	{
		std::ifstream F(argv[1]); int Station; F >> Station; std::vector<FV3> Road; float X, Y; while (F >> X >> Y) Road.push_back({X, Y, 0});
		for (int Leg = 0; Leg < 2; ++Leg)
		{
			const size_t From = Leg ? size_t(Station) : 0, Stop = Leg ? Road.size() - 1 : size_t(Station); FCar K; K.X = Road[From].X; K.Y = Road[From].Y; K.Yaw = std::atan2(Road[From + 1].Y - Road[From].Y, Road[From + 1].X - Road[From].X); size_t I = From + 1; float Off = 0, Clock = 0; T = 0;
			while (Clock < 150) { float Th, St; FAutopilot::Drive(K, Road, I, Stop, Th, St); K.Step(Th, St, false, .66f, 0, 0, 1 / 60.f); Clock += 1 / 60.f; float Best = 1e9f; for (size_t J = 0; J + 1 < Road.size(); ++J) { const float DX = Road[J + 1].X - Road[J].X, DY = Road[J + 1].Y - Road[J].Y, U = Clamp(((K.X - Road[J].X) * DX + (K.Y - Road[J].Y) * DY) / (DX * DX + DY * DY), 0.f, 1.f); Best = std::min(Best, std::hypot(K.X - Road[J].X - U * DX, K.Y - Road[J].Y - U * DY)); } Off = std::max(Off, Best); if (std::hypot(K.X - Road[Stop].X, K.Y - Road[Stop].Y) < 4 && K.Speed() < .6f) break; }
			std::printf("%s: %.0f s, at most %.1f m off the centre line\n", Leg ? "station to the end of the moor road" : "arrival", Clock, Off); CHECK(Clock < 130); CHECK(Off < 2.4f);
		}
	}
	std::printf("%d checks, %d failed\n", N, Fail); return Fail != 0;
}
