//========= Gyro Lean for Half-Life ==========================================//
//
// Lean (degrees, + = right) -> how far the eyes move sideways. The camera (client)
// and the shots and hits (server) use this same code, so they always agree.
//
//============================================================================//
#pragma once

#define GLEAN_MAX 45.0f			// largest lean, degrees
#define GLEAN_PEEK 16.0f		// how far the eyes move sideways at full lean (the player is 32 wide)
#define GLEAN_DIP 3.0f			// how far the eyes drop at full lean
#define GLEAN_CLEARANCE 12.0f	// gap kept between the eyes and any wall
#define GLEAN_PIVOT 0.55f		// the body bends from here (fraction of eye height)

// clear( start, end ) returns how much of that line is free (0-1).
template <typename Trace>
Vector GyroLean_EyeOffset(const Vector& eye, float yaw, float lean, Trace clear)
{
	float frac = lean / GLEAN_MAX;
	if (frac > 1.0f) frac = 1.0f;
	if (frac < -1.0f) frac = -1.0f;
	const float want = fabs(frac) * GLEAN_PEEK;
	if (want < 0.01f)
		return Vector(0, 0, 0);

	// sideways, level: looking up or down doesn't change where you lean
	const float a = yaw * (3.14159265f / 180.0f), side = frac < 0.0f ? -1.0f : 1.0f;
	const Vector fwd(cos(a), sin(a), 0), dir(sin(a) * side, -cos(a) * side, 0);

	// Half-Life can only trace lines this thin, so check a small bundle of them
	// (front, middle, back at three heights) instead of a box.
	float room = want;
	for (int f = -1; f <= 1; f++)
	{
		for (int h = -1; h <= 1; h++)
		{
			const Vector start = eye + fwd * (f * GLEAN_CLEARANCE * 0.8f) + Vector(0, 0, h * 6.0f);
			const float len = want + GLEAN_CLEARANCE;
			const float free = clear(start, start + dir * len) * len - GLEAN_CLEARANCE;
			if (free < room)
				room = free;
		}
	}
	if (room <= 0.0f)
		return Vector(0, 0, 0);
	Vector offset = dir * room;
	offset.z = -GLEAN_DIP * (room / GLEAN_PEEK);
	return offset;
}
