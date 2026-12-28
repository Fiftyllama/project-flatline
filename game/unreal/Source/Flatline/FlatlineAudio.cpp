#include "FlatlineAudio.h"

#include "FlatlineSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWaveProcedural.h"

namespace Flatline::Sounds
{
	namespace
	{
		constexpr int32 SampleRate = 22050;

		struct FRecipe { float Seconds, Hz, Noise, GainDb; };
		constexpr FRecipe Recipes[] = {
			{ 0.43f, 116, 0.70f, -7 }, { 0.082f, 980, 0.86f, -9 }, { 0.59f, 110, 0.93f, -13 }, { 0.15f, 650, 0.28f, -9 },
			{ 0.21f, 77, 0.55f, -5 }, { 0.17f, 1460, 0.74f, -14 }, { 0.12f, 420, 0.80f, -15 }, { 0.14f, 92, 0.32f, -15 } };
		static_assert(UE_ARRAY_COUNT(Recipes) == static_cast<int32>(ECue::Count));

		TArray<uint8> Synthesise(ECue Cue)
		{
			const FRecipe& R = Recipes[static_cast<int32>(Cue)];
			FRandomStream Random(207);
			TArray<uint8> Bytes;
			Bytes.SetNumUninitialized(2 * static_cast<int32>(R.Seconds * SampleRate));
			int16* Samples = reinterpret_cast<int16*>(Bytes.GetData());
			float Low = 0;
			for (int32 i = 0; i < Bytes.Num() / 2; ++i)
			{
				const float T = static_cast<float>(i) / SampleRate;
				const float U = T / R.Seconds;
				const float Raw = Random.FRandRange(-1.f, 1.f);
				Low = FMath::Lerp(Low, Raw, 0.23f);
				const float Tone = FMath::Sin(UE_TWO_PI * R.Hz * T * (1 - 0.42f * U));
				float Value = (Tone * (1 - R.Noise) + R.Noise * FMath::Lerp(Low, Raw, FMath::Exp(-28 * U))) * FMath::Exp(-6 * U);
				if (Cue == ECue::Tail)
				{
					Value = Low * FMath::Exp(-3 * U) * FMath::Sin(UE_PI * U) * 2;
				}
				else if (Cue == ECue::Pass)
				{
					Value = (Tone * 0.25f + Low * 0.62f) * FMath::Sin(UE_PI * U);
				}
				else if (Cue == ECue::Shot)
				{
					const float Thump = FMath::Sin(UE_TWO_PI * (87 - 28 * U) * T) * FMath::Exp(-10 * U);
					Value = FMath::Tanh(Value * 2.1f + Thump * 0.66f + Low * 0.4f * FMath::Exp(-3.8f * U));
				}
				Samples[i] = static_cast<int16>(FMath::Clamp(Value, -1.f, 1.f) * 30000);
			}
			return Bytes;
		}

		USoundWaveProcedural* MakeWave(ECue Cue)
		{
			static TArray<uint8> Cache[static_cast<int32>(ECue::Count)];
			TArray<uint8>& Bytes = Cache[static_cast<int32>(Cue)];
			if (Bytes.IsEmpty())
			{
				Bytes = Synthesise(Cue);
			}
			USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>();
			Wave->SetSampleRate(SampleRate);
			Wave->NumChannels = 1;
			Wave->Duration = Recipes[static_cast<int32>(Cue)].Seconds;
			Wave->SoundGroup = SOUNDGROUP_Effects;
			Wave->QueueAudio(Bytes.GetData(), Bytes.Num());
			return Wave;
		}

		float Gain(ECue Cue) { return FMath::Pow(10.f, Recipes[static_cast<int32>(Cue)].GainDb / 20) * UFlatlineSettings::Get().Volume; }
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
			USoundAttenuation* Attenuation = NewObject<USoundAttenuation>();
			Attenuation->Attenuation.AttenuationShapeExtents = FVector(400);
			Attenuation->Attenuation.FalloffDistance = Cue == ECue::Shot || Cue == ECue::Tail ? 15000 : 2500;
			UGameplayStatics::PlaySoundAtLocation(World, MakeWave(Cue), Location, Volume * Gain(Cue), Pitch, 0, Attenuation);
		}
	}
}
