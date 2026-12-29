#pragma once

#include "CoreMinimal.h"

/** The path of a bullet. The server and every screen use this same one, so what is seen is what hits. */
namespace Flatline::Ballistics
{
	constexpr double Gravity = 981; // cm per second squared

	inline FVector At(const FVector& Origin, const FVector& Velocity, double Seconds)
	{
		return Origin + Velocity * Seconds - FVector(0, 0, Gravity / 2 * Seconds * Seconds);
	}

	/** Where to aim so that a bullet meets something moving steadily. */
	inline FVector Lead(const FVector& Origin, const FVector& Target, const FVector& TargetVelocity, double Speed)
	{
		FVector Meet = Target;
		double Seconds = 0;
		for (int32 i = 0; i < 5; ++i)
		{
			Seconds = FVector::Dist(Origin, Meet) / Speed;
			Meet = Target + TargetVelocity * Seconds;
		}
		return Meet + FVector(0, 0, Gravity / 2 * Seconds * Seconds);
	}
}
