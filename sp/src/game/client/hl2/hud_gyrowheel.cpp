//========= Gyro Lean for Half-Life 2 (Mapbase / Source SDK 2013) ============//
//
// Weapon wheel on the right stick (same idea as the Selaco Gyro Lean wheel):
// push the right stick to open the wheel and point at a weapon, let the stick
// go back to the middle to switch to it. Gyro / mouse aim keeps working while
// it is open and the game does not slow down.
//
// Each slice shows the weapon's own icon from Half-Life 2's weapon scripts
// (the same glyphs the normal weapon menu uses), so it works for any weapon.
//
//=============================================================================//

#include "cbase.h"
#include "hudelement.h"
#include "hud.h"
#include "hud_macros.h"
#include "iclientmode.h"
#include "iinput.h"
#include "c_baseplayer.h"
#include "c_basehlplayer.h"
#include "in_buttons.h"
#include "c_basecombatweapon.h"
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>
#include <vgui/ILocalize.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

bool GyroLean_ReadXInputRightStick( int nPreferred, float *pflX, float *pflY );
bool GyroLean_ReadXInputLeftStick( int nPreferred, float *pflX, float *pflY );
extern ConVar glean_joystick;

ConVar glean_wheel( "glean_wheel", "1", FCVAR_ARCHIVE, "Gyro Lean: right stick weapon wheel (1 = on)." );
ConVar glean_wheel_open( "glean_wheel_open", "0.5", FCVAR_ARCHIVE,
	"Gyro Lean: how far (0-1) the right stick must be pushed to open the wheel and point.", true, 0.1f, true, 0.95f );
ConVar glean_wheel_release( "glean_wheel_release", "0.25", FCVAR_ARCHIVE,
	"Gyro Lean: the wheel closes and switches when the stick comes back inside this (0-1).", true, 0.05f, true, 0.9f );
ConVar glean_wheel_size( "glean_wheel_size", "0.34", FCVAR_ARCHIVE,
	"Gyro Lean: wheel radius as a fraction of the screen height.", true, 0.15f, true, 0.48f );

ConVar glean_wheel_hold( "glean_wheel_hold", "1", FCVAR_ARCHIVE,
	"Gyro Lean: 1 = the wheel opens only while +glean_wheel is held (bind it to your L2 key); 0 = pushing the right stick opens it." );

// +glean_wheel / -glean_wheel: hold to open the weapon wheel (bind to the key your L2 sends)
static bool s_bWheelButton = false;
static void WheelDown() { s_bWheelButton = true; }
static void WheelUp() { s_bWheelButton = false; }
static ConCommand cmd_wheel_down( "+glean_wheel", WheelDown, "Gyro Lean: hold to open the weapon wheel." );
static ConCommand cmd_wheel_up( "-glean_wheel", WheelUp, "Gyro Lean: release the weapon wheel." );
// +glean_wheel2 / -glean_wheel2: the second wheel (L2): RPG, grenades, pheropods; gravity gun on a tap.
static bool s_bWheelButton2 = false;
static void Wheel2Down() { s_bWheelButton2 = true; }
static void Wheel2Up() { s_bWheelButton2 = false; }
static ConCommand cmd_wheel2_down( "+glean_wheel2", Wheel2Down, "Gyro Lean: hold to open the explosives wheel." );
static ConCommand cmd_wheel2_up( "-glean_wheel2", Wheel2Up, "Gyro Lean: release the explosives wheel." );

//-----------------------------------------------------------------------------
// Right stick = neck. Where the stick points is where the head wants to look
// (region-locked, springs back with the stick). The head turns there like a
// neck: the stick is cleaned up by an adaptive filter, then a critically
// damped spring with a top speed moves the head. Only the camera turns; the
// gun (viewmodel) and the aim stay where the gyro points.
//-----------------------------------------------------------------------------
ConVar glean_neck( "glean_neck", "1", FCVAR_ARCHIVE, "Gyro Lean: right stick looks around like a neck (1 = on)." );
ConVar glean_neck_reach_h( "glean_neck_reach_h", "0", FCVAR_ARCHIVE,
	"Gyro Lean: neck reach left/right in degrees (0 = far enough to see straight behind you at the screen edge).", true, 0.0f, true, 170.0f );
ConVar glean_neck_reach_v( "glean_neck_reach_v", "70", FCVAR_ARCHIVE, "Gyro Lean: neck reach up/down in degrees.", true, 10.0f, true, 89.0f );
ConVar glean_neck_curve( "glean_neck_curve", "1.6", FCVAR_ARCHIVE, "Gyro Lean: stick curve (1 = linear, higher = finer near the centre).", true, 1.0f, true, 4.0f );
ConVar glean_neck_curve_points( "glean_neck_curve_points", "", FCVAR_ARCHIVE,
	"Gyro Lean: custom neck curve. Evenly spaced outputs (0-1) from no tilt to full tilt, e.g. \"0 0.01 0.04 ... 1\". Empty = use glean_neck_curve." );
ConVar glean_neck_speed( "glean_neck_speed", "520", FCVAR_ARCHIVE, "Gyro Lean: neck top speed (degrees per second).", true, 30.0f, true, 3000.0f );
ConVar glean_neck_settle( "glean_neck_settle", "0.22", FCVAR_ARCHIVE, "Gyro Lean: neck settle time (seconds).", true, 0.02f, true, 2.0f );
ConVar glean_neck_steady( "glean_neck_steady", "0.2", FCVAR_ARCHIVE, "Gyro Lean: stick steadiness when held still (Hz, lower = steadier).", true, 0.05f, true, 20.0f );
ConVar glean_neck_resp( "glean_neck_resp", "0.2", FCVAR_ARCHIVE, "Gyro Lean: stick responsiveness when moving.", true, 0.0f, true, 2.0f );
ConVar glean_neck_hold( "glean_neck_hold", "0.04", FCVAR_ARCHIVE,
	"Gyro Lean: stick wobble the neck ignores while you hold the stick still (0-0.2 of full tilt, 0 = off). Raise it if a held stick still shakes the camera.", true, 0.0f, true, 0.2f );
ConVar glean_neck_lowpass( "glean_neck_lowpass", "4", FCVAR_ARCHIVE,
	"Gyro Lean: smoothing of the right stick for the neck only, in Hz (lower = smoother but slower, 0 = off). The weapon wheel always reads the stick unsmoothed.", true, 0.0f, true, 30.0f );
ConVar glean_neck_hold_settle( "glean_neck_hold_settle", "0.5", FCVAR_ARCHIVE,
	"Gyro Lean: while the stick is held still, seconds the neck takes to ease onto its exact (averaged) position.", true, 0.05f, true, 5.0f );
ConVar glean_neck_vehicle( "glean_neck_vehicle", "1", FCVAR_ARCHIVE, "Gyro Lean: 1 = the right-stick neck also works while driving a vehicle." );
ConVar glean_neck_gun( "glean_neck_gun", "0", FCVAR_ARCHIVE,
	"Gyro Lean: while looking around with the neck, 0 = the gun keeps pointing at your aim, 1 = the gun turns with your head, in between = partly. Shots always go where you aim.", true, 0.0f, true, 1.0f );
ConVar glean_neck_deadzone( "glean_neck_deadzone", "0.12", FCVAR_ARCHIVE, "Gyro Lean: right stick dead zone (0-1).", true, 0.0f, true, 0.9f );

QAngle g_angGyroAim;                             // where the gun aims (set by the view code each frame)
static bool s_bWheelOpenNow = false;             // the wheel is using the stick
static bool s_bNeckHold = false;                 // stick handed back from the wheel: wait for it to centre
static float s_fY = 0, s_fP = 0, s_sVy = 0, s_sVp = 0, s_nY = 0, s_nP = 0, s_hVy = 0, s_hVp = 0;
// Custom curve: smooth curve through evenly spaced points (monotone cubic,
// same maths as the Gyro Lean curve editor page).
static char s_szCurveCache[1024] = { 1, 0 };
static float s_CurveY[129], s_CurveM[129];
static int s_nCurve = 0;

static void GyroNeck_ParseCurve()
{
	const char *psz = glean_neck_curve_points.GetString();
	if ( !Q_strcmp( psz, s_szCurveCache ) )
		return;
	Q_strncpy( s_szCurveCache, psz, sizeof( s_szCurveCache ) );
	s_nCurve = 0;
	const char *p = psz;
	while ( *p && s_nCurve < 129 )
	{
		while ( *p == ' ' || *p == ',' || *p == '\t' ) p++;
		if ( !*p ) break;
		char *pEnd = NULL;
		float v = (float)strtod( p, &pEnd );
		if ( pEnd == p ) break;
		s_CurveY[s_nCurve++] = clamp( v, 0.0f, 1.0f );
		p = pEnd;
	}
	if ( s_nCurve < 2 ) { s_nCurve = 0; return; }
	int n = s_nCurve;
	float h = 1.0f / ( n - 1 ), d[128];
	for ( int k = 0; k < n - 1; k++ ) d[k] = ( s_CurveY[k + 1] - s_CurveY[k] ) / h;
	s_CurveM[0] = d[0]; s_CurveM[n - 1] = d[n - 2];
	for ( int k = 1; k < n - 1; k++ )
		s_CurveM[k] = ( d[k - 1] * d[k] <= 0.0f ) ? 0.0f : ( d[k - 1] + d[k] ) * 0.5f;
	for ( int k = 0; k < n - 1; k++ )
	{
		if ( d[k] == 0.0f ) { s_CurveM[k] = s_CurveM[k + 1] = 0.0f; continue; }
		float a = s_CurveM[k] / d[k], b = s_CurveM[k + 1] / d[k], q = a * a + b * b;
		if ( q > 9.0f ) { float t = 3.0f / sqrtf( q ); s_CurveM[k] = t * a * d[k]; s_CurveM[k + 1] = t * b * d[k]; }
	}
}

static float GyroNeck_Curve( float s )
{
	GyroNeck_ParseCurve();
	s = clamp( s, 0.0f, 1.0f );
	if ( s_nCurve < 2 )
		return powf( s, glean_neck_curve.GetFloat() );
	int n = s_nCurve;
	float h = 1.0f / ( n - 1 );
	int k = MIN( (int)( s / h ), n - 2 );
	float t = ( s - k * h ) / h, t2 = t * t, t3 = t2 * t;
	return ( 2 * t3 - 3 * t2 + 1 ) * s_CurveY[k] + ( t3 - 2 * t2 + t ) * h * s_CurveM[k]
		+ ( -2 * t3 + 3 * t2 ) * s_CurveY[k + 1] + ( t3 - t2 ) * h * s_CurveM[k + 1];
}

static float s_gX = 0, s_gY = 0, s_aX = 0, s_aY = 0; // held-stick filter (stick units)
static int s_nNeckFrame = -1;

static float s_flNeckHoldIn = 0.0f; // seconds the stick has stayed centred during a hold
void GyroNeck_HoldUntilCentered() { s_bNeckHold = true; s_flNeckHoldIn = 0.0f; }
// Low-pass for the neck's stick input (2nd-order Butterworth, the same filter the
// firmware used to run on the right stick). Only the neck goes through it.
struct GyroNeckLP { float x1, x2, y1, y2; };
static GyroNeckLP s_lpX, s_lpY;
static bool s_bLpReady = false;
static float GyroNeck_LPStep( GyroNeckLP &f, float x, float b0, float b1, float b2, float a1, float a2 )
{
	float y = b0 * x + b1 * f.x1 + b2 * f.x2 - a1 * f.y1 - a2 * f.y2;
	f.x2 = f.x1; f.x1 = x; f.y2 = f.y1; f.y1 = y;
	return y;
}
static void GyroNeck_LowPass( float &x, float &y, float dt )
{
	float hz = glean_neck_lowpass.GetFloat();
	if ( hz <= 0.0f || dt <= 0.0f )
	{
		s_bLpReady = false;
		return;
	}
	if ( !s_bLpReady )
	{
		s_lpX.x1 = s_lpX.x2 = s_lpX.y1 = s_lpX.y2 = x;
		s_lpY.x1 = s_lpY.x2 = s_lpY.y1 = s_lpY.y2 = y;
		s_bLpReady = true;
	}
	hz = MIN( hz, 0.4f / dt ); // stay stable at very low frame rates
	float w = tanf( M_PI_F * hz * dt ), k = w * w, q = sqrtf( 2.0f );
	float n = 1.0f / ( 1.0f + q * w + k );
	float b0 = k * n, b1 = 2.0f * k * n, b2 = k * n, a1 = 2.0f * ( k - 1.0f ) * n, a2 = ( 1.0f - q * w + k ) * n;
	x = GyroNeck_LPStep( s_lpX, x, b0, b1, b2, a1, a2 );
	y = GyroNeck_LPStep( s_lpY, y, b0, b1, b2, a1, a2 );
}

static void GyroNeck_Reset() { s_fY = s_fP = s_sVy = s_sVp = s_nY = s_nP = s_hVy = s_hVp = 0; s_gX = s_gY = s_aX = s_aY = 0; s_bLpReady = false; }

// Held-stick filter, in stick units before any mapping. The stick's own wobble
// (a few percent of travel, even when held perfectly still) is ignored: the
// filtered stick only follows once the real stick has moved further than
// glean_neck_hold, and then follows it 1:1 (minus that small margin), so moving
// the stick feels just as quick. While the stick stays inside the margin, the
// filtered stick slowly eases onto a long average of the real stick so it ends
// up exactly where you hold it, without passing the wobble on.
static void GyroNeck_HoldFilter( float &x, float &y, float dt )
{
	float R = glean_neck_hold.GetFloat();
	if ( R <= 0.0f || dt <= 0.0f )
	{
		s_gX = s_aX = x; s_gY = s_aY = y;
		return;
	}
	float ka = 1.0f - expf( -dt / 0.25f );
	s_aX += ( x - s_aX ) * ka; s_aY += ( y - s_aY ) * ka;
	float dx = x - s_gX, dy = y - s_gY, d = sqrtf( dx * dx + dy * dy );
	if ( d > R )
	{
		float f = ( d - R ) / d;
		s_gX += dx * f; s_gY += dy * f;
		s_aX = s_gX; s_aY = s_gY; // moving: the average restarts from here
	}
	else
	{
		float kc = 1.0f - expf( -dt / glean_neck_hold_settle.GetFloat() );
		s_gX += ( s_aX - s_gX ) * kc; s_gY += ( s_aY - s_gY ) * kc;
	}
	x = s_gX; y = s_gY;
}

static float GyroNeck_ReachH( C_BasePlayer *pPlayer )
{
	if ( glean_neck_reach_h.GetFloat() > 0.0f )
		return glean_neck_reach_h.GetFloat();
	// Half-Life 2's fov is horizontal at 4:3; work out the real half-width of this screen
	int w = 4, h = 3;
	engine->GetScreenSize( w, h );
	float flAspect = h > 0 ? (float)w / (float)h : 4.0f / 3.0f;
	float flFov = pPlayer ? pPlayer->GetFOV() : 90.0f;
	float flHalfV = atanf( tanf( DEG2RAD( flFov * 0.5f ) ) * 0.75f );
	float flHalfH = RAD2DEG( atanf( tanf( flHalfV ) * flAspect ) );
	return MIN( 170.0f, 180.0f - flHalfH );
}

//-----------------------------------------------------------------------------
// Sprint toggle: glean_sprint_toggle starts / stops sprinting (+speed / -speed).
// It switches itself off when you stop moving (left stick centred and no
// movement keys for glean_sprint_stoptime), and when sprinting ends on its own
// (suit power ran out), so the next click always starts a sprint.
//-----------------------------------------------------------------------------
ConVar glean_sprint_stoptime( "glean_sprint_stoptime", "0.15", FCVAR_ARCHIVE,
	"Gyro Lean: seconds without movement before a toggled sprint switches off.", true, 0.0f, true, 2.0f );
ConVar glean_sprint_stickzone( "glean_sprint_stickzone", "0.25", FCVAR_ARCHIVE,
	"Gyro Lean: left stick tilt (0-1) that counts as moving for the sprint toggle.", true, 0.05f, true, 0.9f );

ConVar glean_sprint_angle( "glean_sprint_angle", "60", FCVAR_ARCHIVE,
	"Gyro Lean: a toggled sprint stops when the left stick points more than this many degrees away from straight ahead (strafing or backing off).", true, 10.0f, true, 180.0f );

static bool s_bSprintOn = false, s_bSprintMoved = false;
static float s_flSprintIdle = 0.0f, s_flSprintNotRunning = 0.0f;

static void GyroSprint_Set( bool bOn )
{
	if ( bOn == s_bSprintOn )
		return;
	s_bSprintOn = bOn;
	s_bSprintMoved = false;
	s_flSprintIdle = s_flSprintNotRunning = 0.0f;
	engine->ClientCmd_Unrestricted( bOn ? "+speed\n" : "-speed\n" );
}

CON_COMMAND( glean_sprint_toggle, "Gyro Lean: start sprinting, or stop if already sprinting." )
{
	GyroSprint_Set( !s_bSprintOn );
}

static void GyroSprint_Frame( C_BasePlayer *pPlayer, float dt )
{
	if ( !s_bSprintOn )
		return;
	if ( !pPlayer || !pPlayer->IsAlive() )
	{
		GyroSprint_Set( false );
		return;
	}
	bool bMoving = false, bOffForward = false;
	float x = 0.0f, y = 0.0f;
	if ( GyroLean_ReadXInputLeftStick( glean_joystick.GetInt(), &x, &y ) )
	{
		float m = sqrtf( x * x + y * y );
		if ( m > glean_sprint_stickzone.GetFloat() )
		{
			bMoving = true;
			// Angle away from straight ahead (stick up): strafing too far or backing off stops the sprint
			float flAngle = RAD2DEG( acosf( clamp( y / m, -1.0f, 1.0f ) ) );
			if ( flAngle > glean_sprint_angle.GetFloat() )
				bOffForward = true;
		}
	}
	int nButtons = ::input ? ::input->GetButtonBits( 0 ) : 0;
	if ( nButtons & ( IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT ) )
	{
		bMoving = true;
		if ( ( nButtons & IN_BACK ) || !( nButtons & IN_FORWARD ) )
			bOffForward = true;
	}
	if ( bOffForward )
	{
		GyroSprint_Set( false );
		return;
	}

	if ( bMoving )
	{
		s_bSprintMoved = true;
		s_flSprintIdle = 0.0f;
		// Moving but not sprinting for a while: suit power ran out.
		C_BaseHLPlayer *pHL = dynamic_cast< C_BaseHLPlayer * >( pPlayer );
		if ( pHL && !pHL->IsSprinting() )
		{
			s_flSprintNotRunning += dt;
			if ( s_flSprintNotRunning > 0.4f )
				GyroSprint_Set( false );
		}
		else
			s_flSprintNotRunning = 0.0f;
	}
	else if ( s_bSprintMoved )
	{
		s_flSprintIdle += dt;
		if ( s_flSprintIdle >= glean_sprint_stoptime.GetFloat() )
			GyroSprint_Set( false );
	}
}

// Offset to add to the view angles this frame (pitch, yaw; Source signs).
QAngle GyroNeck_ViewOffset( C_BasePlayer *pPlayer )
{
	static int s_nSprintFrame = -1;
	if ( s_nSprintFrame != gpGlobals->framecount )
	{
		s_nSprintFrame = gpGlobals->framecount;
		GyroSprint_Frame( pPlayer, gpGlobals->frametime );
	}
	if ( !pPlayer || !pPlayer->IsAlive() || ( pPlayer->IsInAVehicle() && !glean_neck_vehicle.GetBool() ) || pPlayer->GetObserverMode() != OBS_MODE_NONE || !glean_neck.GetBool() )
	{
		GyroNeck_Reset();
		return vec3_angle;
	}
	if ( s_nNeckFrame != gpGlobals->framecount )
	{
		s_nNeckFrame = gpGlobals->framecount;
		float dt = gpGlobals->frametime;
		float x = 0.0f, y = 0.0f, tY = 0.0f, tP = 0.0f;
		if ( GyroLean_ReadXInputRightStick( glean_joystick.GetInt(), &x, &y ) )
		{
			float m = sqrtf( x * x + y * y ), dz = glean_neck_deadzone.GetFloat();
			// After a pick the neck waits until the stick has sat inside the dead zone for a
			// moment, so the stick springing back (and bouncing past centre) can't turn it.
			if ( s_bNeckHold )
			{
				if ( m < MIN( 0.15f, dz ) )
				{
					s_flNeckHoldIn += dt;
					if ( s_flNeckHoldIn >= 0.12f )
						s_bNeckHold = false;
				}
				else
					s_flNeckHoldIn = 0.0f;
			}
			if ( s_bNeckHold || s_bWheelOpenNow )
			{
				// Neck paused (wheel open, or waiting for the stick to come back after a
				// pick): keep the smoothing on the real stick so no leftover tilt from the
				// wheel turns the neck once it resumes.
				s_bLpReady = false;
				s_gX = s_aX = x; s_gY = s_aY = y;
			}
			float flRawMag = m;
			GyroNeck_LowPass( x, y, dt );
			GyroNeck_HoldFilter( x, y, dt );
			m = sqrtf( x * x + y * y );
			if ( flRawMag >= 0.95f && m > 0.001f && m < flRawMag )
			{
				// stick pushed to the rim: reach all the way out without waiting for the smoothing
				x *= flRawMag / m; y *= flRawMag / m; m = flRawMag;
			}
			if ( !s_bWheelOpenNow && !s_bNeckHold && m > dz )
			{
				float r = GyroNeck_Curve( ( m - dz ) / ( 1.0f - dz ) ) / m;
				tY = x * r * GyroNeck_ReachH( pPlayer );   // + = right
				tP = y * r * glean_neck_reach_v.GetFloat(); // + = up
			}
		}
		if ( dt > 0.0f )
		{
			// 1) adaptive filter on where the stick asks to look
			float ad = 1.0f / ( 1.0f + 1.0f / ( 2.0f * M_PI_F * 1.0f * dt ) );
			s_sVy += ( ( tY - s_fY ) / dt - s_sVy ) * ad;
			s_sVp += ( ( tP - s_fP ) / dt - s_sVp ) * ad;
			float cut = glean_neck_steady.GetFloat() + glean_neck_resp.GetFloat() * sqrtf( s_sVy * s_sVy + s_sVp * s_sVp );
			float k = 1.0f / ( 1.0f + 1.0f / ( 2.0f * M_PI_F * cut * dt ) );
			s_fY += ( tY - s_fY ) * k; s_fP += ( tP - s_fP ) * k;
			// 2) the head turns there: critically damped spring with a top speed
			float w = 4.0f / glean_neck_settle.GetFloat();
			s_hVy += ( w * w * ( s_fY - s_nY ) - 2.0f * w * s_hVy ) * dt;
			s_hVp += ( w * w * ( s_fP - s_nP ) - 2.0f * w * s_hVp ) * dt;
			float hv = sqrtf( s_hVy * s_hVy + s_hVp * s_hVp ), top = glean_neck_speed.GetFloat();
			if ( hv > top ) { s_hVy *= top / hv; s_hVp *= top / hv; }
			s_nY += s_hVy * dt; s_nP += s_hVp * dt;
		}
	}
	return QAngle( -s_nP, -s_nY, 0.0f );
}

bool GyroNeck_Active() { return fabsf( s_nY ) > 0.3f || fabsf( s_nP ) > 0.3f; }

#define GW_MAX 32

class CHudGyroWheel : public CHudElement, public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CHudGyroWheel, vgui::Panel );

public:
	CHudGyroWheel( const char *pElementName );

	virtual void ApplySchemeSettings( vgui::IScheme *pScheme );
	virtual bool ShouldDraw();
	virtual void OnThink();
	virtual void Paint();
	virtual void Reset() { Close(); }
	// Right stick click while the wheel is open: close it (the crowbar is picked by the command).
	void CloseForCrowbar() { if ( m_bOpen ) { GyroNeck_HoldUntilCentered(); Close(); m_bUsedThisPress = true; } }
	void PickPointed( C_BasePlayer *pPlayer );

private:
	void BuildList();
	void Close();
	int SliceForAngle( float flDeg ) const;
	void DrawSlice( int i, int cx, int cy, float flInner, float flOuter, Color clr );
	void DrawIcon( C_BaseCombatWeapon *pWeapon, int x, int y, float flMaxW, bool bHighlight, Color clr );

	bool m_bOpen;
	bool m_bWaitCenter;		// after switching, wait for the stick to come back first
	bool m_bUsedThisPress;	// hold mode: already picked during this press of the wheel button
	bool m_bCrowbarOnly;	// trigger held with only the centre weapon carried (no wheel shown)
	int m_iSet;		// which wheel: 0 = guns (R2, crowbar in the centre), 1 = explosives (L2, gravity gun)
	int m_nCount;
	CHandle< C_BaseCombatWeapon > m_hWeapons[ GW_MAX ];
	CHandle< C_BaseCombatWeapon > m_hPointed;
	int m_nWhiteTex;

	vgui::HFont m_hIconFont;
	vgui::HFont m_hIconGlowFont;
	vgui::HFont m_hIconSmallFont;
	vgui::HFont m_hTextFont;
};

DECLARE_HUDELEMENT( CHudGyroWheel );

static CHudGyroWheel *s_pGyroWheel = NULL;

static bool GyroWheel_IsClass( C_BaseCombatWeapon *pWeapon, const char *pszClass )
{
	return pWeapon && !Q_stricmp( pWeapon->GetWpnData().szClassName, pszClass );
}

// The weapon in the centre of each wheel, taken out by a tap of its trigger.
static bool GyroWheel_IsCenter( C_BaseCombatWeapon *pWeapon, int iSet )
{
	return GyroWheel_IsClass( pWeapon, iSet == 1 ? "weapon_physcannon" : "weapon_crowbar" );
}

// Weapons that go on the explosives wheel (L2). Everything else goes on the guns wheel (R2).
static bool GyroWheel_IsExplosive( C_BaseCombatWeapon *pWeapon )
{
	return GyroWheel_IsClass( pWeapon, "weapon_rpg" ) || GyroWheel_IsClass( pWeapon, "weapon_frag" ) || GyroWheel_IsClass( pWeapon, "weapon_bugbait" );
}

static C_BaseCombatWeapon *GyroWheel_FindCenter( C_BasePlayer *pPlayer, int iSet )
{
	if ( !pPlayer )
		return NULL;
	for ( int i = 0; i < MAX_WEAPONS; i++ )
	{
		C_BaseCombatWeapon *pWeapon = pPlayer->GetWeapon( i );
		if ( GyroWheel_IsCenter( pWeapon, iSet ) )
			return pWeapon;
	}
	return NULL;
}

static C_BaseCombatWeapon *GyroWheel_FindCrowbar( C_BasePlayer *pPlayer )
{
	return GyroWheel_FindCenter( pPlayer, 0 );
}

// Crowbar on the right stick click (bind it to JOY10). Works any time; while the
// weapon wheel is open it also closes the wheel (the crowbar sits in its centre).
CON_COMMAND( glean_crowbar, "Gyro Lean: take out the crowbar (and close the weapon wheel if it's open)." )
{
	if ( s_pGyroWheel )
		s_pGyroWheel->CloseForCrowbar();
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer || !pPlayer->IsAlive() || pPlayer->IsInAVehicle() )
		return;
	C_BaseCombatWeapon *pCrowbar = GyroWheel_FindCrowbar( pPlayer );
	if ( !pCrowbar || pCrowbar == pPlayer->GetActiveWeapon() )
		return;
	if ( pCrowbar->CanBeSelected() )
	{
		::input->MakeWeaponSelection( pCrowbar );
		pPlayer->EmitSound( "Player.WeaponSelected" );
	}
}

CHudGyroWheel::CHudGyroWheel( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudGyroWheel" )
{
	SetParent( g_pClientMode->GetViewport() );
	SetHiddenBits( HIDEHUD_PLAYERDEAD | HIDEHUD_WEAPONSELECTION );
	m_bOpen = false;
	m_bWaitCenter = false;
	m_bUsedThisPress = false;
	m_bCrowbarOnly = false;
	m_iSet = 0;
	m_nCount = 0;
	m_nWhiteTex = -1;
	m_hIconFont = m_hIconGlowFont = m_hIconSmallFont = m_hTextFont = 0;
	SetMouseInputEnabled( false );
	SetKeyBoardInputEnabled( false );
	s_pGyroWheel = this;
}

void CHudGyroWheel::ApplySchemeSettings( vgui::IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	SetPaintBackgroundEnabled( false );
	m_hIconFont = pScheme->GetFont( "WeaponIcons", true );
	m_hIconGlowFont = pScheme->GetFont( "WeaponIconsSelected", true );
	m_hIconSmallFont = pScheme->GetFont( "WeaponIconsSmall", true );
	m_hTextFont = pScheme->GetFont( "HudSelectionText", true );
	int w, h;
	surface()->GetScreenSize( w, h );
	SetBounds( 0, 0, w, h );
}

bool CHudGyroWheel::ShouldDraw()
{
	bool bDraw = CHudElement::ShouldDraw() && glean_wheel.GetBool();
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer || !pPlayer->IsAlive() || pPlayer->IsInAVehicle() || engine->IsPaused() )
		bDraw = false;
	if ( !bDraw && m_bOpen )
		Close();
	return bDraw;
}

void CHudGyroWheel::Close()
{
	m_bOpen = false;
	s_bWheelOpenNow = false;
	m_hPointed = NULL;
}

void CHudGyroWheel::BuildList()
{
	m_nCount = 0;
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer )
		return;

	for ( int i = 0; i < MAX_WEAPONS && m_nCount < GW_MAX; i++ )
	{
		C_BaseCombatWeapon *pWeapon = pPlayer->GetWeapon( i );
		if ( !pWeapon || !pWeapon->VisibleInWeaponSelection() )
			continue;
		if ( GyroWheel_IsCenter( pWeapon, 0 ) || GyroWheel_IsCenter( pWeapon, 1 ) )
			continue; // crowbar / gravity gun sit in the centres (tap R2 / L2 without moving the stick)
		if ( GyroWheel_IsExplosive( pWeapon ) != ( m_iSet == 1 ) )
			continue; // belongs on the other wheel
		m_hWeapons[ m_nCount++ ] = pWeapon;
	}

	// Order like the normal weapon menu: slot, then position in the slot.
	// Slot 1 (crowbar, gravity gun) starts at the top, going clockwise.
	for ( int a = 1; a < m_nCount; a++ )
	{
		for ( int b = a; b > 0; b-- )
		{
			C_BaseCombatWeapon *p1 = m_hWeapons[ b - 1 ];
			C_BaseCombatWeapon *p2 = m_hWeapons[ b ];
			int k1 = p1->GetSlot() * 100 + p1->GetPosition();
			int k2 = p2->GetSlot() * 100 + p2->GetPosition();
			if ( k1 <= k2 )
				break;
			CHandle< C_BaseCombatWeapon > t = m_hWeapons[ b - 1 ];
			m_hWeapons[ b - 1 ] = m_hWeapons[ b ];
			m_hWeapons[ b ] = t;
		}
	}
}

int CHudGyroWheel::SliceForAngle( float flDeg ) const
{
	if ( m_nCount <= 0 )
		return -1;
	float flStep = 360.0f / m_nCount;
	float a = flDeg + flStep * 0.5f;
	while ( a < 0.0f ) a += 360.0f;
	while ( a >= 360.0f ) a -= 360.0f;
	return clamp( (int)( a / flStep ), 0, m_nCount - 1 );
}

void CHudGyroWheel::PickPointed( C_BasePlayer *pPlayer )
{
	C_BaseCombatWeapon *pPick = m_hPointed.Get();
	if ( !pPick || pPick == pPlayer->GetActiveWeapon() )
		return;
	if ( pPick->CanBeSelected() ) { ::input->MakeWeaponSelection( pPick ); pPlayer->EmitSound( "Player.WeaponSelected" ); }
	else pPlayer->EmitSound( "Player.DenyWeaponSelection" );
}

void CHudGyroWheel::OnThink()
{
	float x = 0.0f, y = 0.0f;
	if ( !GyroLean_ReadXInputRightStick( glean_joystick.GetInt(), &x, &y ) )
	{
		Close();
		return;
	}
	float flMag = sqrtf( x * x + y * y );

	if ( glean_wheel_hold.GetBool() )
	{
		// Hold +glean_wheel (R2) to open the wheel and spin the right stick to point at
		// a weapon. The pointed weapon is taken out when either the stick is let go
		// (back to centre) or R2 is let go, whichever comes first. Letting go of R2
		// without having pointed at anything just closes the wheel.
		C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
		// Which wheel: chosen by the trigger that opened it; the other trigger is
		// ignored until this one is let go.
		if ( !m_bOpen && !m_bCrowbarOnly && !m_bUsedThisPress )
		{
			if ( s_bWheelButton ) m_iSet = 0;
			else if ( s_bWheelButton2 ) m_iSet = 1;
		}
		bool bHeld = ( m_iSet == 1 ) ? s_bWheelButton2 : s_bWheelButton;
		if ( !bHeld )
		{
			if ( m_bOpen || m_bCrowbarOnly )
			{
				if ( pPlayer && m_hPointed.Get() )
				{
					PickPointed( pPlayer );
					GyroNeck_HoldUntilCentered(); // don't let the stick coming back swing the neck
				}
				else if ( pPlayer )
				{
					// Trigger pressed and let go without moving the stick: take out the
					// centre weapon (crowbar on R2, gravity gun on L2).
					C_BaseCombatWeapon *pCrowbar = GyroWheel_FindCenter( pPlayer, m_iSet );
					if ( pCrowbar && pCrowbar != pPlayer->GetActiveWeapon() )
					{
						if ( pCrowbar->CanBeSelected() ) { ::input->MakeWeaponSelection( pCrowbar ); pPlayer->EmitSound( "Player.WeaponSelected" ); }
						else pPlayer->EmitSound( "Player.DenyWeaponSelection" );
					}
				}
				Close();
			}
			m_bCrowbarOnly = false;
			m_bUsedThisPress = false;
			return;
		}
		if ( m_bUsedThisPress )
			return; // already picked during this press of R2
		BuildList();
		if ( pPlayer && m_nCount <= 0 && !m_bOpen )
		{
			// Nothing on this wheel: no wheel to show, but a tap of the trigger (stick
			// left alone) still takes the centre weapon out on release.
			if ( flMag >= glean_wheel_open.GetFloat() ) { m_bCrowbarOnly = false; m_bUsedThisPress = true; }
			else m_bCrowbarOnly = true;
			return;
		}
		if ( !pPlayer || m_nCount <= 0 ) { Close(); return; }
		if ( !m_bOpen ) { m_bOpen = true; s_bWheelOpenNow = true; m_hPointed = NULL; }
		if ( flMag >= glean_wheel_open.GetFloat() )
		{
			int iSlice = SliceForAngle( RAD2DEG( atan2f( x, y ) ) );
			C_BaseCombatWeapon *pNew = ( iSlice >= 0 ) ? m_hWeapons[ iSlice ].Get() : NULL;
			if ( pNew && pNew != m_hPointed.Get() )
			{
				m_hPointed = pNew;
				pPlayer->EmitSound( "Player.WeaponSelectionMoveSlot" );
			}
		}
		else if ( flMag < glean_wheel_release.GetFloat() && m_hPointed.Get() )
		{
			PickPointed( pPlayer );
			GyroNeck_HoldUntilCentered();
			Close();
			m_bUsedThisPress = true;
		}
		return;
	}

	if ( m_bWaitCenter )
	{
		if ( flMag < glean_wheel_release.GetFloat() )
			m_bWaitCenter = false;
		return;
	}

	if ( !m_bOpen )
	{
		if ( flMag < glean_wheel_open.GetFloat() )
			return;
		BuildList();
		if ( m_nCount <= 0 )
		{
			m_bWaitCenter = true;
			return;
		}
		m_bOpen = true;
		s_bWheelOpenNow = true;
		m_hPointed = NULL;
	}
	else
	{
		BuildList();
	}

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer || m_nCount <= 0 )
	{
		Close();
		return;
	}

	if ( flMag >= glean_wheel_open.GetFloat() )
	{
		// Angle clockwise from straight up.
		float flDeg = RAD2DEG( atan2f( x, y ) );
		int iSlice = SliceForAngle( flDeg );
		C_BaseCombatWeapon *pNew = ( iSlice >= 0 ) ? m_hWeapons[ iSlice ].Get() : NULL;
		if ( pNew && pNew != m_hPointed.Get() )
		{
			m_hPointed = pNew;
			pPlayer->EmitSound( "Player.WeaponSelectionMoveSlot" );
		}
	}
	else if ( flMag < glean_wheel_release.GetFloat() )
	{
		// Stick let go: switch to the weapon pointed at.
		C_BaseCombatWeapon *pPick = m_hPointed.Get();
		if ( pPick && pPick != pPlayer->GetActiveWeapon() )
		{
			if ( pPick->CanBeSelected() )
			{
				::input->MakeWeaponSelection( pPick );
				pPlayer->EmitSound( "Player.WeaponSelected" );
			}
			else
			{
				pPlayer->EmitSound( "Player.DenyWeaponSelection" );
			}
		}
		Close();
	}
}

void CHudGyroWheel::DrawSlice( int i, int cx, int cy, float flInner, float flOuter, Color clr )
{
	float flStep = 360.0f / m_nCount;
	float flGap = ( m_nCount > 1 ) ? 1.2f : 0.0f;
	float a0 = i * flStep - flStep * 0.5f + flGap;
	float a1 = i * flStep + flStep * 0.5f - flGap;
	int nSeg = MAX( 2, (int)( ( a1 - a0 ) / 6.0f ) );

	surface()->DrawSetColor( clr );
	surface()->DrawSetTexture( m_nWhiteTex );
	for ( int s = 0; s < nSeg; s++ )
	{
		float b0 = DEG2RAD( a0 + ( a1 - a0 ) * s / nSeg );
		float b1 = DEG2RAD( a0 + ( a1 - a0 ) * ( s + 1 ) / nSeg );
		vgui::Vertex_t v[4];
		v[0].Init( Vector2D( cx + sinf( b0 ) * flInner, cy - cosf( b0 ) * flInner ), Vector2D( 0, 0 ) );
		v[1].Init( Vector2D( cx + sinf( b0 ) * flOuter, cy - cosf( b0 ) * flOuter ), Vector2D( 1, 0 ) );
		v[2].Init( Vector2D( cx + sinf( b1 ) * flOuter, cy - cosf( b1 ) * flOuter ), Vector2D( 1, 1 ) );
		v[3].Init( Vector2D( cx + sinf( b1 ) * flInner, cy - cosf( b1 ) * flInner ), Vector2D( 0, 1 ) );
		surface()->DrawTexturedPolygon( 4, v );
	}
}

void CHudGyroWheel::DrawIcon( C_BaseCombatWeapon *pWeapon, int x, int y, float flMaxW, bool bHighlight, Color clr )
{
	const CHudTexture *pTex = bHighlight ? pWeapon->GetSpriteActive() : pWeapon->GetSpriteInactive();
	if ( !pTex )
		pTex = pWeapon->GetSpriteInactive();
	if ( !pTex )
		return;

	if ( pTex->bRenderUsingFont )
	{
		// Draw the weapon's own glyph; use the small icon font if the big one
		// doesn't fit in the slice.
		wchar_t ch = (wchar_t)(unsigned char)pTex->cCharacterInFont;
		vgui::HFont hFont = m_hIconFont ? m_hIconFont : pTex->hFont;
		if ( surface()->GetCharacterWidth( hFont, ch ) > flMaxW && m_hIconSmallFont )
			hFont = m_hIconSmallFont;
		int w = surface()->GetCharacterWidth( hFont, ch );
		int h = surface()->GetFontTall( hFont );
		int dx = x - w / 2, dy = y - h / 2;
		if ( bHighlight && hFont == m_hIconFont && m_hIconGlowFont )
		{
			surface()->DrawSetTextFont( m_hIconGlowFont );
			surface()->DrawSetTextColor( clr );
			surface()->DrawSetTextPos( dx, dy );
			surface()->DrawUnicodeChar( ch );
		}
		surface()->DrawSetTextFont( hFont );
		surface()->DrawSetTextColor( clr );
		surface()->DrawSetTextPos( dx, dy );
		surface()->DrawUnicodeChar( ch );
	}
	else
	{
		int w = pTex->Width(), h = pTex->Height();
		if ( w > flMaxW && w > 0 )
		{
			h = (int)( h * flMaxW / w );
			w = (int)flMaxW;
		}
		pTex->DrawSelf( x - w / 2, y - h / 2, w, h, clr );
	}
}

void CHudGyroWheel::Paint()
{
	if ( !m_bOpen || m_nCount <= 0 )
		return;
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer )
		return;

	if ( m_nWhiteTex < 0 )
	{
		m_nWhiteTex = surface()->CreateNewTextureID( true );
		static const unsigned char white[4] = { 255, 255, 255, 255 };
		surface()->DrawSetTextureRGBA( m_nWhiteTex, white, 1, 1, 0, false );
	}

	int sw, sh;
	GetSize( sw, sh );
	int cx = sw / 2, cy = sh / 2;
	float flOuter = sh * glean_wheel_size.GetFloat();
	float flInner = flOuter * 0.42f;
	float flMid = ( flOuter + flInner ) * 0.5f;
	float flStep = 360.0f / m_nCount;
	float flArc = DEG2RAD( flStep ) * flMid * 0.85f;

	// HL2 HUD colours.
	Color clrIcon( 255, 220, 0, 230 );
	Color clrEmpty( 255, 48, 0, 200 );
	C_BaseCombatWeapon *pActive = pPlayer->GetActiveWeapon();
	C_BaseCombatWeapon *pPointed = m_hPointed.Get();

	for ( int i = 0; i < m_nCount; i++ )
	{
		C_BaseCombatWeapon *pWeapon = m_hWeapons[ i ].Get();
		if ( !pWeapon )
			continue;
		bool bPointed = ( pWeapon == pPointed );
		Color clrSlice = bPointed ? Color( 255, 220, 0, 70 ) : ( pWeapon == pActive ? Color( 0, 0, 0, 150 ) : Color( 0, 0, 0, 110 ) );
		DrawSlice( i, cx, cy, flInner, bPointed ? flOuter * 1.05f : flOuter, clrSlice );

		float a = DEG2RAD( i * flStep );
		int ix = cx + (int)( sinf( a ) * flMid );
		int iy = cy - (int)( cosf( a ) * flMid );
		DrawIcon( pWeapon, ix, iy, flArc, bPointed, pWeapon->CanBeSelected() ? clrIcon : clrEmpty );
	}

	// Crowbar in the centre: click the right stick to take it out.
	C_BaseCombatWeapon *pCrowbar = GyroWheel_FindCenter( pPlayer, m_iSet );
	if ( pCrowbar )
		DrawIcon( pCrowbar, cx, cy - (int)( flInner * 0.55f ), flInner * 0.9f, pCrowbar == pActive, clrIcon );

	// Name and ammo of the weapon pointed at (or the one in hand) in the middle.
	C_BaseCombatWeapon *pInfo = pPointed ? pPointed : pActive;
	if ( pInfo && m_hTextFont )
	{
		wchar_t wszName[ 128 ];
		const char *pszName = pInfo->GetPrintName();
		wchar_t *pLoc = pszName ? g_pVGuiLocalize->Find( pszName ) : NULL;
		if ( pLoc )
			V_wcsncpy( wszName, pLoc, sizeof( wszName ) );
		else
			g_pVGuiLocalize->ConvertANSIToUnicode( pszName ? pszName : "", wszName, sizeof( wszName ) );

		int tw, th;
		surface()->GetTextSize( m_hTextFont, wszName, tw, th );
		surface()->DrawSetTextFont( m_hTextFont );
		surface()->DrawSetTextColor( clrIcon );
		surface()->DrawSetTextPos( cx - tw / 2, cy - th );
		surface()->DrawPrintText( wszName, (int)wcslen( wszName ) );

		int iAmmoType = pInfo->GetPrimaryAmmoType();
		if ( iAmmoType >= 0 )
		{
			char szAmmo[ 32 ];
			int nReserve = pPlayer->GetAmmoCount( iAmmoType );
			if ( pInfo->UsesClipsForAmmo1() )
				Q_snprintf( szAmmo, sizeof( szAmmo ), "%d / %d", pInfo->Clip1(), nReserve );
			else
				Q_snprintf( szAmmo, sizeof( szAmmo ), "%d", nReserve );
			wchar_t wszAmmo[ 32 ];
			g_pVGuiLocalize->ConvertANSIToUnicode( szAmmo, wszAmmo, sizeof( wszAmmo ) );
			surface()->GetTextSize( m_hTextFont, wszAmmo, tw, th );
			surface()->DrawSetTextPos( cx - tw / 2, cy + 2 );
			surface()->DrawPrintText( wszAmmo, (int)wcslen( wszAmmo ) );
		}
	}
}
