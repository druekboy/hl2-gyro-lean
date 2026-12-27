#pragma once
//========= Gyro Lean for Half-Life ==========================================//
//
// Footsteps and view bob slow down with your speed, as in Gyro Lean for Doom 3: half
// stick is about half the pace. The left stick's curve makes speed grow with the square
// of its tilt, so the square root of the speed gives the tilt back.
//
//============================================================================//
#include <math.h>

#define GLEAN_STEPS_MIN 0.3f // slowest pace, 1 = running

inline float GyroLean_StepPace(float speed, float maxspeed, bool ducking)
{
	float full = maxspeed > 1.0f ? maxspeed : 320.0f;
	if (ducking)
		full *= 0.333f; // PLAYER_DUCKING_MULTIPLIER
	const float pace = sqrtf(speed / full);
	return pace > 1.0f ? 1.0f : pace < GLEAN_STEPS_MIN ? GLEAN_STEPS_MIN : pace;
}
