#pragma once
//========= Gyro Lean for Half-Life ==========================================//
bool GyroStory_Available();		// is Gyro Lean for Half-Life 2 (which has the picker) installed?
bool GyroStory_Open();			// start it; the caller quits the game when this returns true
void GyroStory_TakeSettings(void (*set)(const char* name, const char* value));	// once, at startup
