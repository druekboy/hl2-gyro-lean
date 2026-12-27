#pragma once
//========= Gyro Lean for Half-Life ==========================================//
struct ref_params_s;

void GyroLean_Init();
void GyroLean_TakeSettings();								// once every setting exists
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

void GyroWheel_Init();
void GyroWheel_VidInit();
bool GyroWheel_Frame(bool can, float x, float y);			// true = the wheel is using the stick
void GyroWheel_Holding(int id);								// the weapon in hand
void GyroWheel_Draw();

struct GyroPad
{
	float lt, rt;			// 0 to 1
	float lx, ly, rx, ry;	// -1 to 1, + = right / up
	unsigned int buttons;	// one bit each, in the order the game numbers them (SDL's)
	int source;				// 1 = XInput, 2 = its driver
};
bool GyroLean_ReadPad(GyroPad& pad);
void GyroMenu_Frame();										// every frame, in a map or not
unsigned int GyroMenu_ForGame(unsigned int buttons);		// without what was meant for a menu
