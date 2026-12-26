#pragma once
//========= Gyro Lean for Half-Life ==========================================//
struct ref_params_s;

void GyroLean_Init();
void GyroLean_Frame(struct ref_params_s* pparams);			// reads the controller, once per frame
float GyroLean_CommandLean();								// lean to send to the server, degrees
void GyroLean_GetOffset(float* offset);						// how far the eyes are moved
float GyroLean_CameraRoll();
float GyroLean_GunRoll();
float GyroLean_CounterRoll();								// what the camera rolls less than the controller
void GyroNeck_Get(float& pitch, float& yaw);				// head turn, added to the camera only
bool GyroNeck_Enabled();
float GyroLean_StickCurve(float x);							// left stick
void GyroLean_SetCrosshair(int hspr, struct Rect rc, int r, int g, int b);
void GyroLean_DrawCrosshair();

bool GyroLean_ReadPad(float* lt, float* rt, float* rx, float* ry);	// 0-1, sticks -1 to 1, + = up
