// Blackfern - engine-independent game logic.
// No Unreal types in this file, so it compiles and is tested on its own (see /Tests/core_tests.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace BFCore
{
	constexpr float Pi = 3.14159265358979f;
	inline float Clamp(float V, float Lo, float Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
	inline float Smooth01(float T) { T = Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }

	/** Small deterministic generator so a run can be reproduced from its seed. */
	struct FRng
	{
		uint32_t S;
		explicit FRng(uint32_t Seed = 1) : S(Seed ? Seed : 1) {}
		uint32_t Next() { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return S; }
		float Unit() { return (Next() >> 8) / 16777216.f; }
		float Range(float A, float B) { return A + (B - A) * Unit(); }
		int Index(int N) { return N > 0 ? int(Next() % uint32_t(N)) : 0; }
	};

	/** Smooth 1D value noise in [-1, 1]; drives camera sway and light flicker. */
	inline float Noise1(float X, uint32_t Seed)
	{
		auto H = [Seed](int32_t I) { uint32_t K = uint32_t(I) * 374761393u + Seed * 668265263u; K = (K ^ (K >> 13)) * 1274126177u; K ^= K >> 16; return (K & 0xFFFFFF) / 8388607.5f - 1.f; };
		const float F = std::floor(X); const int32_t I = int32_t(F); const float T = Smooth01(X - F);
		return H(I) + (H(I + 1) - H(I)) * T;
	}

	/** Damped spring, integrated in small fixed steps so a frame hitch cannot make it explode. */
	struct FSpring
	{
		float X = 0.f, V = 0.f, Freq = 6.f, Damp = 0.6f;
		FSpring() = default;
		FSpring(float InFreq, float InDamp) : Freq(InFreq), Damp(InDamp) {}
		void Kick(float Impulse) { V += Impulse; }
		float Step(float Target, float Dt)
		{
			Dt = Clamp(Dt, 0.f, 0.1f); const float W = 2.f * Pi * Freq; const int N = std::max(1, int(std::ceil(Dt * W / 0.25f))); const float H = Dt / N;
			for (int i = 0; i < N; ++i) { V += (W * W * (Target - X) - 2.f * Damp * W * V) * H; X += V * H; }
			return X;
		}
	};

	// ------------------------------------------------------------------ pistol
	enum class EFire : uint8_t { Fired, Empty, Busy };
	struct FPistol
	{
		static constexpr int MaxReserve = 120, PerCase = 30;
		static constexpr int MagSize = 15;
		static constexpr float ShotInterval = 0.14f, ReloadTactical = 2.05f, ReloadEmpty = 2.55f, MagSwapAt = 0.58f;
		int Mag = MagSize; bool bChambered = true; int Reserve = 45; float Cooldown = 0.f, ReloadLeft = 0.f, ReloadTotal = 0.f; bool bSwapped = false;
		bool IsReloading() const { return ReloadLeft > 0.f; }
		bool SlideLocked() const { return !bChambered && Mag == 0; }
		int Loaded() const { return Mag + (bChambered ? 1 : 0); }
		float ReloadAlpha() const { return ReloadTotal > 0.f && IsReloading() ? 1.f - ReloadLeft / ReloadTotal : 0.f; }
		EFire Fire()
		{
			if (Cooldown > 0.f || IsReloading()) return EFire::Busy;
			if (!bChambered) return EFire::Empty;
			Cooldown = ShotInterval; if (Mag > 0) --Mag; else bChambered = false; return EFire::Fired;
		}
		bool StartReload()
		{
			if (IsReloading() || Reserve <= 0 || Mag >= MagSize) return false;
			ReloadTotal = ReloadLeft = bChambered ? ReloadTactical : ReloadEmpty; bSwapped = false; return true;
		}
		void Tick(float Dt)
		{
			Cooldown = std::max(0.f, Cooldown - Dt); if (!IsReloading()) return;
			ReloadLeft -= Dt;
			if (!bSwapped && (ReloadLeft <= 0.f || ReloadAlpha() >= MagSwapAt)) { const int Pool = Mag + Reserve; Mag = std::min(MagSize, Pool); Reserve = Pool - Mag; bSwapped = true; }
			if (ReloadLeft <= 0.f) { ReloadLeft = 0.f; if (!bChambered && Mag > 0) { bChambered = true; --Mag; } }
		}
	};

	// ------------------------------------------------------------------ mission
	enum class EStage : uint8_t { Menu, FindRecorders, StartRelay, BootComputer, WaitCar, Extract, Won, Dead };
	struct FMission
	{
		static constexpr int NumRecorders = 3; static constexpr float ExtractTime = 210.f, CarTime = 38.f;
		EStage Stage = EStage::Menu; bool bGate = false; uint32_t Found = 0; float TimeLeft = 0.f, Elapsed = 0.f; int Kills = 0, Shots = 0, Hits = 0;
		bool Playing() const { return Stage > EStage::Menu && Stage < EStage::Won; }
		int FoundCount() const { int N = 0; for (int i = 0; i < NumRecorders; ++i) N += (Found >> i) & 1; return N; }
		void Start() { *this = FMission(); Stage = EStage::FindRecorders; }
		bool FindRecorder(int I)
		{
			if (Stage != EStage::FindRecorders || I < 0 || I >= NumRecorders || ((Found >> I) & 1)) return false;
			Found |= 1u << I; if (FoundCount() == NumRecorders) Stage = EStage::StartRelay; return true;
		}
		bool StartRelay() { if (Stage != EStage::StartRelay) return false; Stage = EStage::BootComputer; return true; }
		/** The terminal has been booted and has called the recovery car. */
		bool CallCar() { if (Stage != EStage::BootComputer) return false; Stage = EStage::WaitCar; TimeLeft = CarTime; return true; }
		bool CarArrived() { if (Stage != EStage::WaitCar) return false; Stage = EStage::Extract; TimeLeft = ExtractTime; return true; }
		/** The north barrier is down: nothing from the forest follows you past the trees. */
		bool BreakGate() { if (Stage != EStage::Extract || bGate) return false; bGate = true; return true; }
		bool ReachExtraction() { if (Stage != EStage::Extract || !bGate) return false; Stage = EStage::Won; return true; }
		void Kill() { if (Playing()) Stage = EStage::Dead; }
		void Tick(float Dt) { if (!Playing()) return; Elapsed += Dt; if (Stage == EStage::Extract || Stage == EStage::WaitCar) TimeLeft = std::max(0.f, TimeLeft - Dt); }
		/** 0 = quiet, 1 = everything in the bog is awake. */
		float Threat() const { switch (Stage) { case EStage::FindRecorders: return 0.12f + 0.16f * FoundCount(); case EStage::StartRelay: return 0.58f; case EStage::BootComputer: return 0.66f; case EStage::WaitCar: return 0.9f; case EStage::Extract: return 0.8f + 0.2f * (1.f - TimeLeft / ExtractTime); default: return 0.f; } }
		int MaxAlive() const { return bGate ? 0 : 9 + int(std::lround(Threat() * 9.f)); }
		/** Seconds between arrivals: a steady trickle early on, a flood once the relay is running. */
		float SpawnGap() const { return 6.f + (2.2f - 6.f) * Threat(); }
	};

	struct FV3 { float X, Y, Z; };
	// ------------------------------------------------------------------ dawn
	/**
	 * The night runs out as you do. The sun follows the mission rather than the clock, so every run ends the same way:
	 * a red line behind the trunks while you race through the forest, then the sun itself, dead ahead, on the open moor.
	 */
	struct FDawn
	{
		static constexpr float Night = -15.f; float Elevation = Night;
		/** RoadLeft: metres to the end of the road. The barrier stands 270 m before it, the crest of the moor road 165 m. */
		static float Target(const FMission& M, bool bDriving, float RoadLeft)
		{
			switch (M.Stage)
			{
			case EStage::FindRecorders: return Night + 0.6f * M.FoundCount();
			case EStage::StartRelay: return -13.f;
			case EStage::BootComputer: return -12.f;
			case EStage::WaitCar: return -10.5f;
			case EStage::Extract: if (!bDriving) return -9.5f; else { const float A = Clamp((680.f - RoadLeft) / 410.f, 0.f, 1.f), B = Clamp((270.f - RoadLeft) / 270.f, 0.f, 1.f); return -9.f + 8.f * A + 4.6f * B; }
			case EStage::Won: return 4.6f;
			default: return Night;
			}
		}
		/** Never jumps and never goes back down, whatever the player does. */
		void Tick(float Want, float Dt) { Elevation = std::max(Elevation, Elevation + Clamp(Want - Elevation, 0.f, 0.55f * Dt)); }
	};

	// ------------------------------------------------------------------ tension
	/**
	 * Fear comes from waiting, so the night moves in tides: a long uneasy build, a short peak, then real quiet.
	 * False alarms only happen in the build, and never on a rhythm the player could learn.
	 */
	struct FDirector
	{
		enum class EPhase : uint8_t { Build, Peak, Relief };
		EPhase Phase = EPhase::Build; float Stress = 0.f, Left = 0.f, CueIn = 25.f;
		/** Nearest = metres to the closest awake enemy (large if none). Shock = damage taken plus shots fired since the last call. */
		void Tick(float Nearest, float Shock, float Dt, FRng& Rng)
		{
			const float Close = Clamp(1.f - Nearest / 16.f, 0.f, 1.f); Stress = Clamp(Stress + Close * 0.16f * Dt + Shock * 0.012f - (Close < 0.05f ? 0.055f : 0.f) * Dt, 0.f, 1.f); CueIn -= Dt;
			if (Phase == EPhase::Build) { if (Stress >= 0.75f) { Phase = EPhase::Peak; Left = Rng.Range(9.f, 16.f); } }
			else { Left -= Dt; if (Left <= 0.f) { if (Phase == EPhase::Peak) { Phase = EPhase::Relief; Left = Rng.Range(9.f, 18.f); } else { Phase = EPhase::Build; Stress = 0.f; CueIn = Rng.Range(8.f, 30.f); } } }
		}
		bool MaySpawn() const { return Phase != EPhase::Relief; }
		/** True once, when it is time for something that is not there. */
		bool TakeCue(float Nearest, FRng& Rng) { if (Phase != EPhase::Build || CueIn > 0.f || Nearest < 25.f) return false; CueIn = Rng.Range(26.f, 95.f); return true; }
	};

	// ------------------------------------------------------------------ the recovery car
	/** Dynamic single-track car model in SI units, X forward and Y right. The actor adds suspension and collision. */
	struct FCar
	{
		static constexpr float Mass = 2150.f, Inertia = 3400.f, A = 1.30f, B = 1.40f, MaxSteer = 0.58f, Engine = 15500.f, Brake = 15500.f, TopSpeed = 25.f;
		float X = 0.f, Y = 0.f, Yaw = 0.f, Vx = 0.f, Vy = 0.f, R = 0.f, Steer = 0.f, Slip = 0.f, Rpm = 0.f, Wheel = 0.f;
		float Speed() const { return std::sqrt(Vx * Vx + Vy * Vy); }
		static float Tyre(float Alpha, float Load, float Mu) { return -Mu * Load * std::sin(1.45f * std::atan(7.5f * Alpha)); }
		/** Throttle -1..1, SteerIn -1..1 (right positive), Slope = downhill pull along the car and across it in m/s2. */
		void Step(float Throttle, float SteerIn, bool bHandbrake, float Mu, float SlopeX, float SlopeY, float Dt)
		{
			Dt = Clamp(Dt, 0.f, 0.1f); const int N = std::max(1, int(std::ceil(Dt / 0.004f))); const float H = Dt / N;
			for (int i = 0; i < N; ++i)
			{
				const float Limit = MaxSteer / (1.f + std::max(0.f, std::fabs(Vx) - 4.f) * 0.085f); Steer += Clamp(SteerIn * Limit - Steer, -2.4f * H, 2.4f * H);
				float Fx = 0.f; const bool bBraking = Throttle * Vx < 0.f && std::fabs(Vx) > 0.6f;
				if (bBraking) Fx = -Brake * std::fabs(Throttle) * (Vx > 0.f ? 1.f : -1.f);
				else Fx = Engine * Throttle * (Throttle < 0.f ? 0.55f : 1.f) * Clamp(1.f - std::fabs(Vx) / (Throttle < 0.f ? 7.f : TopSpeed), 0.f, 1.f);
				if (bHandbrake && std::fabs(Vx) > 0.2f) Fx -= 6200.f * (Vx > 0.f ? 1.f : -1.f);
				Fx = Clamp(Fx, -Mu * Mass * 9.81f, Mu * Mass * 9.81f);
				const float Roll = std::fabs(Vx) < 0.15f && Throttle == 0.f ? -Vx * Mass * 4.f : -(210.f * Vx + 1.1f * Vx * std::fabs(Vx) + 260.f * Clamp(Vx, -1.f, 1.f)); // rolling and air drag
				const float U = std::max(std::fabs(Vx), 1.6f), Lf = Mass * 9.81f * B / (A + B), Lr = Mass * 9.81f * A / (A + B); const float Sgn = Vx >= 0.f ? 1.f : -1.f;
				const float Af = std::atan2(Vy + A * R, U) - Steer * Sgn, Ar = std::atan2(Vy - B * R, U); const float Fade = Clamp(std::fabs(Vx) / 1.6f, 0.f, 1.f);
				const float Fyf = Tyre(Af, Lf, Mu), Fyr = Tyre(Ar, Lr, Mu * (bHandbrake ? 0.45f : 1.f)); Slip = std::max(std::fabs(Af), std::fabs(Ar)) * Fade;
				const float AxC = (Fx + Roll - Fyf * std::sin(Steer) * Fade) / Mass + SlopeX * (std::fabs(Vx) > 0.3f || Throttle != 0.f ? 1.f : 0.f) + Vy * R, AyC = (Fyf * std::cos(Steer) + Fyr) / Mass + SlopeY * Fade - Vx * R, Rd = (A * Fyf * std::cos(Steer) - B * Fyr) / Inertia;
				Vx += AxC * H; Vy += AyC * H; R += Rd * H;
				// At walking pace blend into pure rolling, where the slip model is undefined.
				if (Fade < 1.f) { const float K = 1.f - std::exp(-H * 14.f * (1.f - Fade)), Rk = Vx * std::tan(Steer) / (A + B); R += (Rk - R) * K; Vy += (Rk * B - Vy) * K; }
				const float C = std::cos(Yaw), S = std::sin(Yaw); X += (Vx * C - Vy * S) * H; Y += (Vx * S + Vy * C) * H; Yaw += R * H; Wheel += Vx / 0.40f * H;
			}
			const float Gear = std::fabs(Vx) < 5.f ? 5.f : (std::fabs(Vx) < 10.f ? 10.f : (std::fabs(Vx) < 16.f ? 16.f : TopSpeed)); const float Want = 0.18f + 0.82f * Clamp(std::fabs(Vx) / Gear, 0.f, 1.f) * 0.8f + 0.18f * std::fabs(Throttle); Rpm += (Want - Rpm) * (1.f - std::exp(-Dt * 6.f));
		}
		/** Hit something solid. Nx, Ny is the surface normal. Returns the closing speed in m/s. */
		float Bounce(float Nx, float Ny)
		{
			const float C = std::cos(Yaw), S = std::sin(Yaw); float Wx = Vx * C - Vy * S, Wy = Vx * S + Vy * C; const float Into = -(Wx * Nx + Wy * Ny); if (Into <= 0.f) return 0.f;
			Wx += Nx * Into * 1.18f; Wy += Ny * Into * 1.18f; Wx *= 0.86f; Wy *= 0.86f; Vx = Wx * C + Wy * S; Vy = -Wx * S + Wy * C; R += (C * Ny - S * Nx) * Into * 0.07f; return Into;
		}
	};
	/** Steering for the driverless arrival: aim at a point further along the road the faster it goes. */
	struct FAutopilot
	{
		static void Drive(const FCar& Car, const std::vector<FV3>& Road, size_t& Index, size_t Stop, float& Throttle, float& SteerIn)
		{
			Throttle = SteerIn = 0.f; if (Road.size() < 2) return; Stop = std::min(Stop, Road.size() - 1); const float Look = 4.5f + Car.Vx * 0.55f;
			auto D = [&](size_t I) { const float DX = Road[I].X - Car.X, DY = Road[I].Y - Car.Y; return std::sqrt(DX * DX + DY * DY); };
			while (Index < Stop && D(Index) < Look) ++Index;
			const float DX = Road[Index].X - Car.X, DY = Road[Index].Y - Car.Y, Fwd = DX * std::cos(Car.Yaw) + DY * std::sin(Car.Yaw), Side = -DX * std::sin(Car.Yaw) + DY * std::cos(Car.Yaw);
			SteerIn = Clamp(std::atan2(2.f * 2.7f * Side, std::max(1.f, Fwd * Fwd + Side * Side)) / FCar::MaxSteer * (1.f + std::max(0.f, Car.Vx - 4.f) * 0.085f), -1.f, 1.f);
			float Left = D(Index); for (size_t I = Index; I < Stop; ++I) { const float EX = Road[I + 1].X - Road[I].X, EY = Road[I + 1].Y - Road[I].Y; Left += std::sqrt(EX * EX + EY * EY); }
			const float Want = std::min(std::min(10.5f, std::sqrt(std::max(0.f, 2.f * 2.4f * (Left - 1.2f)))), 11.f / (1.f + 1.6f * std::fabs(SteerIn))); Throttle = Clamp((Want - Car.Vx) * 0.7f, -1.f, 0.85f); if (Left < 1.6f) Throttle = Car.Vx > 0.2f ? -1.f : 0.f;
		}
	};
	/** The King never quite loses you: he closes when far, holds back when near, and only lands a blow if you slow down or crash. */
	inline float KingSpeed(float Dist, float PreySpeed, float Slowed, bool bPreyDriving)
	{
		const float Base = bPreyDriving ? Clamp(7.5f + (Dist - 7.f) * 0.55f, 6.f, 21.f) : Clamp(2.6f + (Dist - 6.f) * 0.10f, 2.4f, 5.2f); const float Near = bPreyDriving && Dist < 9.f ? std::min(Base, std::max(6.f, PreySpeed * 0.96f)) : Base; return Near * (1.f - 0.65f * Clamp(Slowed, 0.f, 1.f));
	}

	// ------------------------------------------------------------------ zombie brain
	enum class EMood : uint8_t { Dormant, Rising, Wander, Investigate, Chase, Attack, Stagger, Dead };
	struct FSenses { float Dist = 1e9f; bool bSeesPlayer = false; bool bLitByTorch = false; float HeardLoudness = 0.f; bool bPlayerAlive = true; };
	struct FBrain
	{
		static constexpr float AttackRange = 1.55f, HitRange = 1.95f, AttackLen = 1.05f, HitAt = 0.52f, RiseLen = 1.9f, StaggerLen = 0.65f, LoseTime = 7.f;
		EMood Mood = EMood::Wander; float T = 0.f, Interest = 0.f, SinceSeen = 99.f, Health = 100.f, StaggerPool = 0.f; bool bDealt = false;
		void Set(EMood M) { if (Mood != M) { Mood = M; T = 0.f; bDealt = false; } }
		bool Alive() const { return Mood != EMood::Dead; }
		bool Awake() const { return Mood != EMood::Dormant; }
		bool Moving() const { return Mood == EMood::Wander || Mood == EMood::Investigate || Mood == EMood::Chase; }
		/** Returns true on the single tick in which a swing connects. */
		bool Tick(const FSenses& S, float Dt)
		{
			T += Dt; SinceSeen = S.bSeesPlayer ? 0.f : SinceSeen + Dt; Interest = std::max(0.f, Interest - Dt * 0.12f); StaggerPool = std::max(0.f, StaggerPool - Dt * 22.f);
			if (S.HeardLoudness > 0.f) Interest = std::max(Interest, Clamp(S.HeardLoudness, 0.f, 1.f));
			const bool bAggro = S.bPlayerAlive && (S.bSeesPlayer || (S.bLitByTorch && S.Dist < 28.f));
			switch (Mood)
			{
			case EMood::Dormant: if (S.bPlayerAlive && (S.Dist < 5.5f || Interest > 0.75f)) Set(EMood::Rising); break;
			case EMood::Rising: if (T >= RiseLen) { SinceSeen = 0.f; Interest = 1.f; Set(EMood::Chase); } break;
			case EMood::Wander: if (bAggro) Set(EMood::Chase); else if (Interest > 0.25f) Set(EMood::Investigate); break;
			case EMood::Investigate: if (bAggro) Set(EMood::Chase); else if (Interest <= 0.02f || T > 25.f) Set(EMood::Wander); break;
			case EMood::Chase: if (!S.bPlayerAlive) Set(EMood::Wander); else if (S.Dist < AttackRange && S.bSeesPlayer) Set(EMood::Attack); else if (SinceSeen > LoseTime) { Interest = std::max(Interest, 0.6f); Set(EMood::Investigate); } break;
			case EMood::Attack:
				if (!bDealt && T >= HitAt) { bDealt = true; if (S.bPlayerAlive && S.Dist < HitRange) return true; }
				if (T >= AttackLen) Set(S.bPlayerAlive ? EMood::Chase : EMood::Wander);
				break;
			case EMood::Stagger: if (T >= StaggerLen) Set(EMood::Chase); break;
			case EMood::Dead: break;
			}
			return false;
		}
		/** Returns true if this hit killed it. */
		bool Damage(float Amount)
		{
			if (!Alive()) return false;
			Health -= Amount; StaggerPool += Amount; SinceSeen = 0.f; Interest = 1.f;
			if (Health <= 0.f) { Set(EMood::Dead); return true; }
			if (StaggerPool >= 38.f && Mood != EMood::Rising) { StaggerPool = 0.f; Mood = EMood::Stagger; T = 0.f; bDealt = false; }
			else if (Mood == EMood::Dormant) Set(EMood::Rising);
			else if (Mood == EMood::Wander || Mood == EMood::Investigate) Set(EMood::Chase);
			return false;
		}
		float Speed(float Threat) const { switch (Mood) { case EMood::Wander: return 0.45f; case EMood::Investigate: return 0.8f; case EMood::Chase: return 1.55f + 1.35f * Clamp(Threat, 0.f, 1.f); default: return 0.f; } }
	};
	enum class EZone : uint8_t { Head, Torso, Limb };
	inline float ZoneDamage(EZone Z) { return Z == EZone::Head ? 120.f : (Z == EZone::Torso ? 27.f : 14.f); }

	// ------------------------------------------------------------------ flow field: every zombie shares one map of "which way to the player"
	struct FFlowField
	{
		int W = 0, H = 0; float Cell = 1.f, X0 = 0.f, Y0 = 0.f; std::vector<uint8_t> Cost; std::vector<float> Dist;
		void Init(int InW, int InH, float InCell, float InX0, float InY0) { W = InW; H = InH; Cell = InCell; X0 = InX0; Y0 = InY0; Cost.assign(size_t(W) * H, 1); Dist.assign(size_t(W) * H, 1e9f); }
		bool In(int X, int Y) const { return X >= 0 && Y >= 0 && X < W && Y < H; }
		int Id(int X, int Y) const { return Y * W + X; }
		void ToCell(float X, float Y, int& CX, int& CY) const { CX = int(std::floor((X - X0) / Cell)); CY = int(std::floor((Y - Y0) / Cell)); }
		/** Cost 0 = blocked, 1 = open, higher = slower ground. */
		void SetCost(int X, int Y, uint8_t C) { if (In(X, Y)) Cost[Id(X, Y)] = C; }
		bool Blocked(int X, int Y) const { return !In(X, Y) || Cost[Id(X, Y)] == 0; }
		bool Nearest(int& X, int& Y, int R = 6) const
		{
			if (!Blocked(X, Y)) return true;
			int BX = 0, BY = 0, Best = 1 << 30;
			for (int J = -R; J <= R; ++J) for (int I = -R; I <= R; ++I) if (!Blocked(X + I, Y + J) && I * I + J * J < Best) { Best = I * I + J * J; BX = X + I; BY = Y + J; }
			if (Best == 1 << 30) return false;
			X = BX; Y = BY;
			return true;
		}
		bool Build(float GoalX, float GoalY)
		{
			std::fill(Dist.begin(), Dist.end(), 1e9f); int GX, GY; ToCell(GoalX, GoalY, GX, GY); if (!Nearest(GX, GY)) return false;
			struct FN { float D; int I; bool operator<(const FN& O) const { return D > O.D; } }; std::vector<FN> Q; Q.reserve(4096); Dist[Id(GX, GY)] = 0.f; Q.push_back({0.f, Id(GX, GY)});
			while (!Q.empty())
			{
				std::pop_heap(Q.begin(), Q.end()); const FN N = Q.back(); Q.pop_back(); if (N.D > Dist[N.I]) continue; const int X = N.I % W, Y = N.I / W;
				for (int J = -1; J <= 1; ++J) for (int I = -1; I <= 1; ++I)
				{
					if ((!I && !J) || Blocked(X + I, Y + J) || (I && J && (Blocked(X + I, Y) || Blocked(X, Y + J)))) continue;
					const int K = Id(X + I, Y + J); const float D = N.D + (I && J ? 1.41421f : 1.f) * Cost[K];
					if (D < Dist[K]) { Dist[K] = D; Q.push_back({D, K}); std::push_heap(Q.begin(), Q.end()); }
				}
			}
			return true;
		}
		float At(float X, float Y) const { int A, B; ToCell(X, Y, A, B); return In(A, B) ? Dist[Id(A, B)] : 1e9f; }
		/** Unit direction downhill towards the goal. False if unreachable. */
		bool Dir(float X, float Y, float& DX, float& DY) const
		{
			int CX, CY; ToCell(X, Y, CX, CY); if (!Nearest(CX, CY, 3)) return false; const float Here = Dist[Id(CX, CY)]; if (Here >= 1e9f) return false;
			float SX = 0.f, SY = 0.f, Best = Here; int BI = 0, BJ = 0;
			for (int J = -1; J <= 1; ++J) for (int I = -1; I <= 1; ++I)
			{
				if ((!I && !J) || Blocked(CX + I, CY + J) || (I && J && (Blocked(CX + I, CY) || Blocked(CX, CY + J)))) continue;
				const float D = Dist[Id(CX + I, CY + J)]; if (D < Best) { Best = D; BI = I; BJ = J; }
			}
			if (!BI && !BJ) return false;
			// aim at the centre of the best neighbour: keeps agents off corners
			SX = X0 + (CX + BI + 0.5f) * Cell - X; SY = Y0 + (CY + BJ + 0.5f) * Cell - Y; const float L = std::sqrt(SX * SX + SY * SY); if (L < 1e-4f) return false; DX = SX / L; DY = SY / L; return true;
		}
	};

	/** Pick a spawn index: reachable and outside the player's comfort radius. Ahead of you they start far off in the dark, so you walk into them; anything nearer comes from behind or the side. */
	struct FSpawnSpot { float X, Y; bool bBog; };
	inline int PickSpawn(const std::vector<FSpawnSpot>& Spots, const FFlowField& F, float PX, float PY, float FX, float FY, FRng& R, float MinD = 18.f, float MaxD = 48.f)
	{
		int Best = -1; float BestScore = -1e9f;
		for (int i = 0; i < int(Spots.size()); ++i)
		{
			const float DX = Spots[i].X - PX, DY = Spots[i].Y - PY, D = std::sqrt(DX * DX + DY * DY); if (D < MinD || D > MaxD || F.At(Spots[i].X, Spots[i].Y) >= 1e9f) continue;
			const float Facing = (DX * FX + DY * FY) / std::max(D, 1e-3f); const bool bAhead = Facing > 0.25f; if (bAhead && D < MaxD * 0.56f) continue; const float Score = (bAhead ? 0.10f : -0.10f) - (D / MaxD) * 0.55f + R.Range(0.f, 1.4f); if (Score > BestScore) { BestScore = Score; Best = i; }
		}
		return Best;
	}

	// ------------------------------------------------------------------ bullets against bones
	inline FV3 Sub(FV3 A, FV3 B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }
	inline float Dot(FV3 A, FV3 B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	/** Distance along a ray (unit D) to a capsule A-B of radius R, or -1 for a miss. */
	inline float RayCapsule(FV3 O, FV3 D, FV3 A, FV3 B, float R, float MaxT)
	{
		const FV3 U = Sub(B, A), W = Sub(O, A); const float UU = Dot(U, U), DU = Dot(D, U), DW = Dot(D, W), UW = Dot(U, W), Den = UU - DU * DU; float S = 0.f;
		if (UU > 1e-6f) S = Den > 1e-6f * UU ? Clamp((UW - DU * DW) / Den, 0.f, 1.f) : 0.f;
		float T = std::max(0.f, S * DU - DW);
		if (UU > 1e-6f) { S = Clamp((UW + T * DU) / UU, 0.f, 1.f); T = std::max(0.f, S * DU - DW); }
		const FV3 P = {O.X + D.X * T - A.X - U.X * S, O.Y + D.Y * T - A.Y - U.Y * S, O.Z + D.Z * T - A.Z - U.Z * S}; const float D2 = Dot(P, P);
		if (D2 > R * R) return -1.f;
		const float Hit = std::max(0.f, T - std::sqrt(R * R - D2)); return Hit <= MaxT ? Hit : -1.f;
	}
}
