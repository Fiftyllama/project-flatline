#include "FlatlineAudio.h"

#include "Engine/World.h"
#include "FlatlineSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWaveProcedural.h"
#include "TimerManager.h"

namespace Flatline::Sounds
{
	namespace
	{
		constexpr int32 SampleRate = 44100;
		constexpr int32 NumCues = static_cast<int32>(ECue::Count);

		/** A shot: a hard edge, a blow to the chest, the gas behind it, the action, and the land answering. */
		struct FShotSound { float Crack, CrackFade, ThumpHigh, ThumpLow, Thump, ThumpFade, Gas, GasFade, GasTone, Action, Echo, EchoSec; };
		constexpr FShotSound ShotSounds[] = {
			{ 0.95f, 190, 190, 62, 0.95f, 21, 0.75f, 27, 0.34f, 0.30f, 0.17f, 0.9f },   // pistol
			{ 1.25f, 120, 150, 40, 1.45f, 11, 1.15f, 13, 0.24f, 0.00f, 0.42f, 2.2f },   // rifle
			{ 0.90f, 230, 205, 70, 0.80f, 27, 0.65f, 34, 0.40f, 0.42f, 0.12f, 0.7f },   // SMG
			{ 1.15f, 140, 165, 46, 1.35f, 15, 1.05f, 18, 0.27f, 0.34f, 0.30f, 1.6f } }; // MG

		/** Everything else: a pitch that falls, noise through a filter, and a ring. */
		struct FKnock { float Seconds, Hz, Drop, Tone, ToneFade, Noise, NoiseFade, Filter, Ring, RingHz, RingFade, GainDb; };
		constexpr FKnock Knocks[] = {
			{ 0.15f, 650, 0.3f, 0.7f, 26, 0.3f, 40, 0.5f, 0, 0, 0, -10 },            // confirm
			{ 0.32f, 96, 0.55f, 1.0f, 15, 0.7f, 26, 0.12f, 0, 0, 0, -3 },            // struck
			{ 0.16f, 1700, 0.7f, 0.25f, 14, 0.9f, 20, 0.6f, 0, 0, 0, -8 },           // a bullet passes
			{ 0.26f, 240, 0.6f, 0.5f, 34, 1.0f, 25, 0.45f, 0, 0, 0, -8 },            // stone and wood
			{ 0.28f, 120, 0.6f, 0.7f, 28, 0.9f, 20, 0.10f, 0, 0, 0, -7 },            // earth
			{ 0.55f, 420, 0.2f, 0.4f, 40, 0.7f, 60, 0.7f, 0.5f, 2310, 9, -10 },      // sheet metal
			{ 0.20f, 82, 0.4f, 0.7f, 30, 0.55f, 24, 0.09f, 0, 0, 0, -14 },           // a step in mud
			{ 0.22f, 3100, 0.05f, 0.1f, 60, 0.15f, 120, 0.9f, 0.6f, 4650, 22, -24 }, // a case lands
			{ 0.16f, 340, 0.4f, 0.5f, 44, 0.8f, 52, 0.5f, 0.12f, 1320, 34, -13 },    // magazine out
			{ 0.20f, 190, 0.45f, 0.9f, 34, 0.9f, 46, 0.42f, 0.14f, 980, 30, -9 },    // magazine in
			{ 0.15f, 420, 0.3f, 0.5f, 46, 0.9f, 44, 0.62f, 0.2f, 1740, 32, -12 },    // bolt back
			{ 0.17f, 260, 0.4f, 0.8f, 40, 1.0f, 50, 0.55f, 0.2f, 1480, 34, -9 } };   // bolt forward
		static_assert(UE_ARRAY_COUNT(ShotSounds) + UE_ARRAY_COUNT(Knocks) == NumCues);

		TArray<float> MakeShot(const FShotSound& R, int32 Seed)
		{
			FRandomStream Random(Seed);
			TArray<float> Out;
			Out.SetNumZeroed(static_cast<int32>(R.EchoSec * SampleRate));
			float Gas = 0, Low = 0, Phase = 0, Click = 0;
			for (int32 i = 0; i < Out.Num(); ++i)
			{
				const float T = static_cast<float>(i) / SampleRate;
				const float Raw = Random.FRandRange(-1.f, 1.f);
				Gas += (Raw - Gas) * FMath::Lerp(0.09f, R.GasTone + 0.35f, FMath::Exp(-T * 60)); // bright at first, then dull
				Low += (Raw - Low) * FMath::Lerp(0.012f, 0.07f, FMath::Exp(-T * 5));
				Phase += UE_TWO_PI * FMath::Lerp(R.ThumpLow, R.ThumpHigh, FMath::Exp(-T * 38)) / SampleRate;
				float Value = R.Crack * Raw * FMath::Exp(-T * R.CrackFade);
				Value += R.Thump * FMath::Sin(Phase) * FMath::Exp(-T * R.ThumpFade);
				Value += R.Gas * Gas * 1.9f * FMath::Exp(-T * R.GasFade);
				for (const float At : { 0.028f, 0.062f }) // the action: back, and home
				{
					if (T > At)
					{
						Click += (Raw - Click) * 0.6f;
						Value += R.Action * (0.6f * Click + 0.4f * FMath::Sin(UE_TWO_PI * 1650 * (T - At))) * FMath::Exp(-(T - At) * 150);
					}
				}
				Value += R.Echo * Low * 5.5f * FMath::Min(1.f, T * 22) * FMath::Exp(-T * 3.6f / R.EchoSec);
				for (const FVector2f Wall : { FVector2f(0.11f, 0.30f), FVector2f(0.23f, 0.19f), FVector2f(0.41f, 0.12f) })
				{
					if (T > Wall.X)
					{
						Value += R.Echo * Wall.Y * 9 * Low * FMath::Exp(-(T - Wall.X) * 15);
					}
				}
				Out[i] = FMath::Tanh(Value * 1.75f) * FMath::Min(1.f, (R.EchoSec - T) * 12);
			}
			return Out;
		}

		TArray<float> MakeKnock(const FKnock& R, int32 Seed)
		{
			FRandomStream Random(Seed);
			TArray<float> Out;
			Out.SetNumZeroed(static_cast<int32>(R.Seconds * SampleRate));
			float Filtered = 0, Phase = 0;
			for (int32 i = 0; i < Out.Num(); ++i)
			{
				const float T = static_cast<float>(i) / SampleRate, U = T / R.Seconds;
				Filtered += (Random.FRandRange(-1.f, 1.f) - Filtered) * R.Filter;
				Phase += UE_TWO_PI * R.Hz * (1 - R.Drop * U) / SampleRate;
				float Value = R.Tone * FMath::Sin(Phase) * FMath::Exp(-T * R.ToneFade) + R.Noise * Filtered * (0.8f + 0.5f / FMath::Sqrt(R.Filter)) * FMath::Exp(-T * R.NoiseFade);
				Value += R.Ring * (FMath::Sin(UE_TWO_PI * R.RingHz * T) + 0.5f * FMath::Sin(UE_TWO_PI * R.RingHz * 1.53f * T)) * FMath::Exp(-T * R.RingFade);
				Out[i] = FMath::Tanh(Value * 1.3f) * FMath::Min(1.f, (1 - U) * 8);
			}
			return Out;
		}

		USoundWaveProcedural* MakeWave(ECue Cue)
		{
			static TArray<uint8> Cache[NumCues];
			const int32 Index = static_cast<int32>(Cue);
			TArray<uint8>& Bytes = Cache[Index];
			if (Bytes.IsEmpty())
			{
				const TArray<float> Samples = Index < 4 ? MakeShot(ShotSounds[Index], 207 + Index) : MakeKnock(Knocks[Index - 4], 311 + Index);
				Bytes.SetNumUninitialized(2 * Samples.Num());
				for (int32 i = 0; i < Samples.Num(); ++i)
				{
					reinterpret_cast<int16*>(Bytes.GetData())[i] = static_cast<int16>(FMath::Clamp(Samples[i], -1.f, 1.f) * 31000);
				}
			}
			USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>();
			Wave->SetSampleRate(SampleRate);
			Wave->NumChannels = 1;
			Wave->Duration = static_cast<float>(Bytes.Num() / 2) / SampleRate;
			Wave->SoundGroup = SOUNDGROUP_Effects;
			Wave->QueueAudio(Bytes.GetData(), Bytes.Num());
			return Wave;
		}

		float Gain(ECue Cue)
		{
			const int32 Index = static_cast<int32>(Cue);
			return FMath::Pow(10.f, (Index < 4 ? -2.f : Knocks[Index - 4].GainDb) / 20) * UFlatlineSettings::Get().Volume;
		}
		bool CanPlay(const UWorld* World) { return World && World->GetNetMode() != NM_DedicatedServer && World->GetAudioDeviceRaw(); }
	}

	void Play(UWorld* World, ECue Cue, float Pitch, float Volume)
	{
		if (CanPlay(World))
		{
			UGameplayStatics::PlaySound2D(World, MakeWave(Cue), Volume * Gain(Cue), Pitch);
		}
	}

	void PlayAt(UWorld* World, ECue Cue, const FVector& Location, float Pitch, float Volume)
	{
		if (CanPlay(World))
		{
			const bool bShot = static_cast<int32>(Cue) < 4;
			USoundAttenuation* Attenuation = NewObject<USoundAttenuation>();
			FSoundAttenuationSettings& Settings = Attenuation->Attenuation;
			Settings.AttenuationShapeExtents = FVector(bShot ? 900 : 300);
			Settings.FalloffDistance = bShot ? 70000 : 3000;
			Settings.DistanceAlgorithm = bShot ? EAttenuationDistanceModel::NaturalSound : EAttenuationDistanceModel::Linear;
			Settings.dBAttenuationAtMax = -52;
			Settings.bAttenuateWithLPF = bShot;
			Settings.LPFRadiusMin = 2500;
			Settings.LPFRadiusMax = 45000;
			Settings.LPFFrequencyAtMin = 18000;
			Settings.LPFFrequencyAtMax = 700;
			UGameplayStatics::PlaySoundAtLocation(World, MakeWave(Cue), Location, Volume * Gain(Cue), Pitch, 0, Attenuation);
		}
	}

	void PlayShot(UWorld* World, int32 Weapon, const FVector& Location)
	{
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		if (!CanPlay(World) || !Player || !Player->PlayerCameraManager)
		{
			return;
		}
		const ECue Cue = ShotOf(Weapon);
		const float Pitch = FMath::FRandRange(0.96f, 1.04f);
		const float Delay = FVector::Dist(Player->PlayerCameraManager->GetCameraLocation(), Location) / 34300;
		if (Delay < 0.03f)
		{
			PlayAt(World, Cue, Location, Pitch);
			return;
		}
		FTimerHandle Timer;
		World->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(World, [World, Cue, Location, Pitch] { PlayAt(World, Cue, Location, Pitch); }), Delay, false);
	}
}
