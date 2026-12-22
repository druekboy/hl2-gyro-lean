//========= Gyro Lean for Half-Life 2 (Mapbase / Source SDK 2013) ============//
//
// See gyrolean_shared.h. Ported from the Selaco "Gyro Lean" mod.
//
//=============================================================================//
#include "cbase.h"
#include "gyrolean_shared.h"
#ifdef CLIENT_DLL
#include "c_baseplayer.h"
#include "filesystem.h"
#include "KeyValues.h"
#include "inputsystem/iinputsystem.h"
#include "inputsystem/AnalogCode.h"
#include "inputsystem/InputEnums.h"
#include "inputsystem/ButtonCode.h"
#else
#include "player.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// Settings shared by client and server (the server's values win in-game).
//-----------------------------------------------------------------------------
ConVar glean_max( "glean_max", "45", FCVAR_REPLICATED | FCVAR_ARCHIVE,
	"Gyro Lean: largest lean angle in degrees (camera roll and full peek).", true, 1.0f, true, 90.0f );
ConVar glean_peek( "glean_peek", "16", FCVAR_REPLICATED | FCVAR_ARCHIVE,
	"Gyro Lean: how far the eye moves sideways at full lean (units; the player is 32 wide, 0 = tilt only).", true, 0.0f, true, 40.0f );
ConVar glean_dip( "glean_dip", "3", FCVAR_REPLICATED | FCVAR_ARCHIVE,
	"Gyro Lean: how far the eye drops at full lean (units).", true, 0.0f, true, 16.0f );

static float s_flLean[ MAX_PLAYERS + 1 ];		// degrees, + = right
static Vector s_vecOffset[ MAX_PLAYERS + 1 ];	// current eye offset

static bool GyroLean_CanLean( GyroLeanPlayer_t *pPlayer )
{
	if ( !pPlayer || !pPlayer->IsAlive() )
		return false;
	if ( pPlayer->GetVehicle() != NULL || pPlayer->IsObserver() )
		return false;
	if ( pPlayer->GetMoveType() == MOVETYPE_NOCLIP )
		return false;
	return true;
}

ConVar glean_clearance( "glean_clearance", "12", FCVAR_REPLICATED | FCVAR_ARCHIVE,
	"Gyro Lean: how close (units) a peek may bring the camera to a wall. Higher stops clipping sooner.", true, 2.0f, true, 15.0f );

ConVar glean_hitbox( "glean_hitbox", "1", FCVAR_REPLICATED | FCVAR_ARCHIVE,
	"Gyro Lean: 1 = leaning moves where enemies aim and bends your bullet hit area. 0 = stock Half-Life 2." );

Vector GyroLean_ComputeEyeOffset( GyroLeanPlayer_t *pPlayer, float flLeanDeg )
{
	if ( !GyroLean_CanLean( pPlayer ) || flLeanDeg == 0.0f )
		return vec3_origin;

	float flFrac = clamp( flLeanDeg / MAX( glean_max.GetFloat(), 1.0f ), -1.0f, 1.0f );

	// Sideways along the view's level right vector (yaw only, so looking up or
	// down doesn't change where you peek).
	QAngle angYaw( 0.0f, pPlayer->EyeAngles().y, 0.0f );
	Vector vecRight;
	AngleVectors( angYaw, NULL, &vecRight, NULL );

	Vector vecBase = pPlayer->GetAbsOrigin() + pPlayer->GetViewOffset();
	Vector vecWant = vecRight * ( flFrac * glean_peek.GetFloat() );
	vecWant.z -= fabsf( flFrac ) * glean_dip.GetFloat();

	if ( vecWant.IsZero() )
		return vec3_origin;

	// Stop at walls: a box from the normal eye to the peeked eye. Its size is
	// the gap kept between the camera and any wall; too small and the screen
	// edges (which reach out further than the camera point, more so when
	// rolled) cut into the wall and show through it.
	float flC = glean_clearance.GetFloat();
	trace_t tr;
	UTIL_TraceHull( vecBase, vecBase + vecWant, Vector( -flC, -flC, -6 ), Vector( flC, flC, 6 ),
		MASK_PLAYERSOLID, pPlayer, COLLISION_GROUP_PLAYER_MOVEMENT, &tr );
	if ( tr.startsolid || tr.allsolid )
		return vec3_origin;

	return tr.endpos - vecBase;
}

Vector GyroLean_GetEyeOffset( const GyroLeanPlayer_t *pPlayer )
{
	if ( !pPlayer )
		return vec3_origin;
	int i = pPlayer->entindex();
	if ( i < 1 || i > MAX_PLAYERS )
		return vec3_origin;
	if ( !GyroLean_CanLean( const_cast< GyroLeanPlayer_t * >( pPlayer ) ) )
		return vec3_origin;
	return s_vecOffset[ i ];
}

#ifdef CLIENT_DLL
//-----------------------------------------------------------------------------
// Client: read the triggers, make the lean, tilt the camera.
//-----------------------------------------------------------------------------
ConVar glean_enabled( "glean_enabled", "1", FCVAR_ARCHIVE, "Gyro Lean: 1 = lean with the triggers, 0 = off." );
ConVar glean_swap( "glean_swap", "0", FCVAR_ARCHIVE, "Gyro Lean: 1 = swap left and right." );
ConVar glean_fullscale( "glean_fullscale", "45", FCVAR_ARCHIVE,
	"Gyro Lean: lean in degrees when a trigger is fully pressed (match the firmware: 45).", true, 1.0f, true, 180.0f );
ConVar glean_deadzone( "glean_deadzone", "0", FCVAR_ARCHIVE,
	"Gyro Lean: leans smaller than this many degrees count as level.", true, 0.0f, true, 20.0f );
ConVar glean_axisscale( "glean_axisscale", "1", FCVAR_ARCHIVE,
	"Gyro Lean: multiplies the raw trigger axis (use if a full trigger doesn't read 1.0 with glean_debug 1).", true, 0.1f, true, 10.0f );
ConVar glean_joystick( "glean_joystick", "0", FCVAR_ARCHIVE,
	"Gyro Lean: which XInput controller to read first (0-3; the first connected one from there is used).", true, 0.0f, true, 3.0f );
ConVar glean_viewroll( "glean_viewroll", "1", FCVAR_ARCHIVE,
	"Gyro Lean: camera roll per degree of lean (1 = match the lean, 0 = no camera tilt, -1 = opposite).", true, -2.0f, true, 2.0f );
ConVar glean_ocr( "glean_ocr", "10", FCVAR_ARCHIVE,
	"Gyro Lean: counter-roll zone in degrees. Leans this small move you but don't tilt the camera; past it the camera tilts this much less than the lean (0 = off).", true, 0.0f, true, 30.0f );
ConVar glean_ocr_soft( "glean_ocr_soft", "4", FCVAR_ARCHIVE,
	"Gyro Lean: width in degrees of the gentle blend at the edge of the counter-roll zone (0 = hard edge).", true, 0.0f, true, 20.0f );
static float GyroLean_CameraLean( float flLean );
ConVar glean_gun_ocr( "glean_gun_ocr", "1", FCVAR_ARCHIVE,
	"Gyro Lean: 1 = the gun tilts by the full lean (including the counter-roll zone), so it leads the camera by up to glean_ocr degrees." );
ConVar glean_weapontilt( "glean_weapontilt", "1", FCVAR_ARCHIVE,
	"Gyro Lean: 1 = the weapon tilts with the camera, 0 = it stays upright." );
ConVar glean_filter( "glean_filter", "1", FCVAR_ARCHIVE,
	"Gyro Lean: adaptive smoothing (1 = on). Smooths small slow changes, passes fast leans.", true, 0.0f, true, 1.0f );
ConVar glean_filter_min( "glean_filter_min", "1.5", FCVAR_ARCHIVE,
	"Gyro Lean: smoothing cutoff in Hz while holding still (lower = steadier, more lag on slow rolls).", true, 0.1f, true, 30.0f );
ConVar glean_filter_beta( "glean_filter_beta", "0.15", FCVAR_ARCHIVE,
	"Gyro Lean: how fast smoothing drops away as the lean speeds up (higher = less lag, more jitter).", true, 0.0f, true, 5.0f );
ConVar glean_smooth( "glean_smooth", "0", FCVAR_ARCHIVE,
	"Gyro Lean: fixed smoothing time in seconds, used only when glean_filter is 0 (0 = none).", true, 0.0f, true, 0.5f );
ConVar glean_debug( "glean_debug", "0", 0, "Gyro Lean: 1 = show the raw trigger axis and lean on screen." );
ConVar glean_unbind( "glean_unbind", "1", FCVAR_ARCHIVE,
	"Gyro Lean: 1 = keep the triggers unbound so leaning never fires anything (the triggers only lean)." );

// Keep L_TRIGGER / R_TRIGGER free of binds (Source's controller config may bind
// them to attack). Checked once a second.
static void GyroLean_KeepTriggersFree()
{
	static float s_flNextCheck = 0.0f;
	if ( !glean_enabled.GetBool() || !glean_unbind.GetBool() )
		return;
	if ( gpGlobals->realtime < s_flNextCheck )
		return;
	s_flNextCheck = gpGlobals->realtime + 1.0f;

	// Ask the engine for the triggers' bind names (on PC they are "Z AXIS POS"
	// and "Z AXIS NEG", not L_TRIGGER / R_TRIGGER).
	static const ButtonCode_t s_Triggers[] = { KEY_XBUTTON_LTRIGGER, KEY_XBUTTON_RTRIGGER };
	for ( int i = 0; i < ARRAYSIZE( s_Triggers ); i++ )
	{
		const char *pszBind = engine->Key_BindingForKey( s_Triggers[i] );
		if ( !pszBind || !pszBind[0] )
			continue;
		const char *pszName = inputsystem->ButtonCodeToString( s_Triggers[i] );
		if ( !pszName || !pszName[0] )
			continue;
		char szCmd[64];
		Q_snprintf( szCmd, sizeof( szCmd ), "unbind \"%s\"\n", pszName );
		engine->ClientCmd_Unrestricted( szCmd );
	}
}

static float s_flClientLean = 0.0f;

// In gyrolean_xinput.cpp (client only): both triggers straight from XInput.
bool GyroLean_ReadXInputTriggers( int nPreferred, float *pflLeft, float *pflRight );

static float GyroLean_ReadTriggers( float *pflRaw )
{
	// Lean right = right trigger, lean left = left trigger. Read them one by
	// one through XInput; the engine's joystick axis merges both triggers and
	// loses the direction, so it's only a fallback.
	float flRaw = 0.0f;
	float flLeft = 0.0f, flRight = 0.0f;
	if ( GyroLean_ReadXInputTriggers( glean_joystick.GetInt(), &flLeft, &flRight ) )
	{
		flRaw = flRight - flLeft;
	}
	else
	{
		int nJoy = clamp( glean_joystick.GetInt(), 0, MAX_JOYSTICKS - 1 );
		flRaw = -(float)inputsystem->GetAnalogValue( JOYSTICK_AXIS( nJoy, JOY_AXIS_Z ) ) / 32767.0f;
	}
	flRaw = clamp( flRaw * glean_axisscale.GetFloat(), -1.0f, 1.0f );
	if ( pflRaw )
		*pflRaw = flRaw;
	if ( glean_swap.GetBool() )
		flRaw = -flRaw;

	float flFull = glean_fullscale.GetFloat();
	float flDeg = flRaw * flFull;
	float flDead = MIN( glean_deadzone.GetFloat(), flFull - 0.5f );
	float flMag = fabsf( flDeg );
	if ( flMag <= flDead )
		return 0.0f;
	// Rescale so the lean starts from 0 just past the dead zone (no jump).
	flMag = ( flMag - flDead ) * flFull / ( flFull - flDead );
	flDeg = ( flDeg < 0.0f ) ? -flMag : flMag;

	float flMax = glean_max.GetFloat();
	return clamp( flDeg, -flMax, flMax );
}

float GyroLean_ClientFrame( C_BasePlayer *pPlayer )
{
	if ( !pPlayer || !pPlayer->IsLocalPlayer() )
		return 0.0f;

	GyroLean_KeepTriggersFree();

	float flRaw = 0.0f;
	float flTarget = 0.0f;
	if ( glean_enabled.GetBool() && GyroLean_CanLean( pPlayer ) && engine->IsInGame() && !engine->IsPaused() )
		flTarget = GyroLean_ReadTriggers( &flRaw );

	// Adaptive smoothing (One Euro filter): heavy smoothing while the lean
	// barely moves (hides trigger steps and sensor noise), almost none while
	// it moves fast (quick peeks stay instant).
	float flDt = gpGlobals->frametime;
	if ( glean_filter.GetBool() && flDt > 0.0f )
	{
		static float s_flPrev = 0.0f, s_flSpeed = 0.0f;
		static bool s_bInit = false;
		if ( !s_bInit ) { s_flPrev = flTarget; s_flSpeed = 0.0f; s_bInit = true; }

		// Smoothed speed (deg/s) with a fixed 1 Hz cutoff.
		float flRawSpeed = ( flTarget - s_flPrev ) / flDt;
		float flTauD = 1.0f / ( 2.0f * M_PI_F * 1.0f );
		s_flSpeed += ( flRawSpeed - s_flSpeed ) * ( flDt / ( flDt + flTauD ) );

		float flCutoff = glean_filter_min.GetFloat() + glean_filter_beta.GetFloat() * fabsf( s_flSpeed );
		float flTau = 1.0f / ( 2.0f * M_PI_F * flCutoff );
		s_flPrev += ( flTarget - s_flPrev ) * ( flDt / ( flDt + flTau ) );
		s_flClientLean = s_flPrev;
	}
	else if ( glean_smooth.GetFloat() > 0.0f && flDt > 0.0f )
		s_flClientLean += ( flTarget - s_flClientLean ) * ( 1.0f - expf( -flDt / glean_smooth.GetFloat() ) );
	else if ( flDt > 0.0f || !glean_filter.GetBool() )
		s_flClientLean = flTarget;

	int i = pPlayer->entindex();
	if ( i >= 1 && i <= MAX_PLAYERS )
	{
		s_flLean[ i ] = s_flClientLean;
		s_vecOffset[ i ] = GyroLean_ComputeEyeOffset( pPlayer, s_flClientLean );
	}

	if ( glean_debug.GetBool() )
	{
		engine->Con_NPrintf( 0, "Gyro Lean: trigger axis %+.3f  lean %+.1f deg  peek %.1f units",
			flRaw, s_flClientLean, ( i >= 1 && i <= MAX_PLAYERS ) ? s_vecOffset[ i ].Length() : 0.0f );
	}

	return GyroLean_CameraLean( s_flClientLean ) * glean_viewroll.GetFloat();
}

// Ocular counter-roll: the camera tilts by the lean minus glean_ocr degrees, with a
// smooth (quadratic) start over glean_ocr_soft degrees around the edge of the zone.
static float GyroLean_CameraLean( float flLean )
{
	float z = glean_ocr.GetFloat();
	if ( z <= 0.0f )
		return flLean;
	float x = fabsf( flLean );
	float w = MIN( glean_ocr_soft.GetFloat(), 2.0f * z );
	float flOut;
	if ( w <= 0.0f )
		flOut = MAX( 0.0f, x - z );
	else if ( x <= z - 0.5f * w )
		flOut = 0.0f;
	else if ( x >= z + 0.5f * w )
		flOut = x - z;
	else
	{
		float t = x - ( z - 0.5f * w );
		flOut = t * t / ( 2.0f * w );
	}
	return ( flLean < 0.0f ) ? -flOut : flOut;
}

ConVar glean_ocr_aimfix( "glean_ocr_aimfix", "1", FCVAR_ARCHIVE,
	"Gyro Lean: 1 = turn the gyro aim back by the counter-roll, so moving the controller along its own axes moves the crosshair along the screen's axes (-1 if it made it worse, 0 = off)." );

// Degrees the camera is rolled less than the lean (the counter-roll). The
// firmware turns the gyro aim by the full lean; the camera is only rolled by the
// lean minus this, so the mouse code turns the aim back by this much.
float GyroLean_CounterRoll()
{
	if ( glean_ocr_aimfix.GetFloat() == 0.0f )
		return 0.0f;
	float flD = s_flClientLean - GyroLean_CameraLean( s_flClientLean ) * glean_viewroll.GetFloat();
	return flD * glean_ocr_aimfix.GetFloat();
}

float GyroLean_ClientLean()
{
	return s_flClientLean;
}

ConVar glean_gun_weight( "glean_gun_weight", "7", FCVAR_ARCHIVE,
	"Gyro Lean: how quickly the gun's tilt follows your lean, in Hz (lower = heavier, trails more; 0 = no weight, follows exactly).", true, 0.0f, true, 30.0f );
ConVar glean_gun_bounce( "glean_gun_bounce", "0.65", FCVAR_ARCHIVE,
	"Gyro Lean: damping of the gun's tilt (1 = settles with no overshoot, lower = overshoots and wobbles more).", true, 0.2f, true, 2.0f );

ConVar glean_gun_heft( "glean_gun_heft", "1", FCVAR_ARCHIVE,
	"Gyro Lean: 1 = each weapon has its own weight for the lean tilt (pistol light and quick, RPG heavy and slow); 0 = all the same." );

// How quickly each weapon's tilt follows the lean, as a multiple of glean_gun_weight.
// Lower = heavier (trails more and settles slower).
static float GyroLean_WeaponHeft()
{
	if ( !glean_gun_heft.GetBool() )
		return 1.0f;
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	C_BaseCombatWeapon *pWeapon = pPlayer ? pPlayer->GetActiveWeapon() : NULL;
	if ( !pWeapon )
		return 1.0f;
	static const struct { const char *pszClass; float flMul; } s_Heft[] =
	{
		{ "weapon_frag",       1.40f },
		{ "weapon_bugbait",    1.40f },
		{ "weapon_pistol",     1.30f },
		{ "weapon_crowbar",    1.15f },
		{ "weapon_357",        1.00f },
		{ "weapon_smg1",       1.00f },
		{ "weapon_ar2",        0.85f },
		{ "weapon_shotgun",    0.85f },
		{ "weapon_crossbow",   0.75f },
		{ "weapon_physcannon", 0.65f },
		{ "weapon_rpg",        0.60f },
	};
	const char *pszName = pWeapon->GetWpnData().szClassName;
	for ( int i = 0; i < ARRAYSIZE( s_Heft ); i++ )
	{
		if ( !Q_stricmp( pszName, s_Heft[i].pszClass ) )
			return s_Heft[i].flMul;
	}
	return 1.0f;
}

float GyroLean_WeaponRoll()
{
	// The view angles the weapon model is placed with already include the camera
	// roll, so the gun tilts with the camera by itself; the value returned here is
	// only the difference between the gun's tilt and the camera's.
	// glean_weapontilt 0 keeps the gun upright instead (undoes the camera roll).
	float flCam = GyroLean_CameraLean( s_flClientLean ) * glean_viewroll.GetFloat();
	if ( !glean_weapontilt.GetBool() )
		return -flCam;

	// glean_gun_ocr: the gun tilts by the full lean (through the counter-roll zone),
	// so it leads the camera by up to glean_ocr degrees.
	float flTarget = glean_gun_ocr.GetBool() ? s_flClientLean * glean_viewroll.GetFloat() : flCam;

	// Weight: the gun's tilt is pulled toward the target by a damped spring, so on
	// quick rolls it trails a moment, slightly overshoots and settles, and at rest
	// it sits exactly on the target.
	static float s_flGun = 0.0f, s_flGunVel = 0.0f;
	static int s_nFrame = -1;
	float flHz = glean_gun_weight.GetFloat() * GyroLean_WeaponHeft();
	if ( flHz <= 0.0f )
	{
		s_flGun = flTarget; s_flGunVel = 0.0f;
	}
	else if ( s_nFrame != gpGlobals->framecount )
	{
		s_nFrame = gpGlobals->framecount;
		float dt = gpGlobals->frametime;
		if ( dt <= 0.0f || dt > 0.1f )
		{
			s_flGun = flTarget; s_flGunVel = 0.0f; // paused, loading or a hitch: just snap
		}
		else
		{
			float w = 2.0f * M_PI_F * flHz, z = glean_gun_bounce.GetFloat();
			int nSteps = (int)ceilf( dt / 0.002f );
			float h = dt / nSteps;
			for ( int i = 0; i < nSteps; i++ )
			{
				float acc = w * w * ( flTarget - s_flGun ) - 2.0f * z * w * s_flGunVel;
				s_flGunVel += acc * h;
				s_flGun += s_flGunVel * h;
			}
		}
	}
	return s_flGun - flCam;
}

//-----------------------------------------------------------------------------
// Button prompts: rename the key names shown in on-screen hints ("Press X to
// ...") to match the controller, e.g. MOUSE1 -> RB, A_BUTTON -> A. The table
// is cfg/glean_prompts.txt in the mod folder (edit it, then glean_prompts_reload).
//-----------------------------------------------------------------------------
ConVar glean_prompts( "glean_prompts", "1", FCVAR_ARCHIVE,
	"Gyro Lean: 1 = rename button prompts using cfg/glean_prompts.txt." );

static KeyValues *s_pPromptNames = NULL;
static bool s_bPromptsLoaded = false;

static void GyroLean_LoadPrompts()
{
	if ( s_pPromptNames )
	{
		s_pPromptNames->deleteThis();
		s_pPromptNames = NULL;
	}
	s_bPromptsLoaded = true;
	KeyValues *pKV = new KeyValues( "GyroLeanPrompts" );
	if ( pKV->LoadFromFile( filesystem, "cfg/glean_prompts.txt", "MOD" ) )
		s_pPromptNames = pKV;
	else
		pKV->deleteThis();
}

CON_COMMAND( glean_prompts_reload, "Gyro Lean: reload cfg/glean_prompts.txt (button prompt names)." )
{
	GyroLean_LoadPrompts();
	Msg( "Gyro Lean: button prompt names %s.\n", s_pPromptNames ? "loaded" : "not found (cfg/glean_prompts.txt)" );
}

// Finds the key for an action named in an on-screen prompt (%+speed% etc.),
// knowing where this mod moved things: sprint (and the buggy's boost) is the
// sprint toggle on the left stick, and in a vehicle the handbrake is crouch.
const char *GyroLean_LookupBinding( const char *pszBinding )
{
	if ( !pszBinding )
		return NULL;
	if ( *pszBinding == '+' )
		pszBinding++;
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	bool bVehicle = pPlayer && pPlayer->IsInAVehicle();
	if ( !Q_stricmp( pszBinding, "speed" ) )
	{
		const char *pszKey = engine->Key_LookupBinding( "glean_sprint_toggle" );
		if ( pszKey )
			return pszKey;
	}
	if ( bVehicle && !Q_stricmp( pszBinding, "jump" ) )
	{
		const char *pszKey = engine->Key_LookupBinding( "duck" );
		if ( pszKey )
			return pszKey;
	}
	return engine->Key_LookupBinding( pszBinding );
}

const char *GyroLean_PromptName( const char *pszKey )
{
	if ( !pszKey || !pszKey[0] || !glean_prompts.GetBool() )
		return pszKey;
	if ( !s_bPromptsLoaded )
		GyroLean_LoadPrompts();
	if ( !s_pPromptNames )
		return pszKey;
	// Key names compare without case (MOUSE1 / mouse1, E / e).
	const char *pszName = s_pPromptNames->GetString( pszKey, NULL );
	return ( pszName && pszName[0] ) ? pszName : pszKey;
}

#else
//-----------------------------------------------------------------------------
// Server: the lean arrives with every user command.
//-----------------------------------------------------------------------------
void GyroLean_ServerCommand( CBasePlayer *pPlayer, float flLeanDeg )
{
	if ( !pPlayer )
		return;
	int i = pPlayer->entindex();
	if ( i < 1 || i > MAX_PLAYERS )
		return;

	if ( !IsFinite( flLeanDeg ) )
		flLeanDeg = 0.0f;
	float flMax = glean_max.GetFloat();
	flLeanDeg = clamp( flLeanDeg, -flMax, flMax );

	s_flLean[ i ] = flLeanDeg;
	s_vecOffset[ i ] = GyroLean_ComputeEyeOffset( pPlayer, flLeanDeg );

	// While leaning, the bent upper body reaches outside the normal box that
	// bullets are first checked against, so widen that box (it only decides
	// which shots get the detailed hit test; movement is unchanged).
	static bool s_bWide[ MAX_PLAYERS + 1 ];
	static EHANDLE s_hChecked[ MAX_PLAYERS + 1 ];
	if ( s_hChecked[ i ].Get() != pPlayer )
	{
		// New player entity (level load / save restore): start from the normal
		// box, even if a save remembered a widened one.
		s_hChecked[ i ] = pPlayer;
		s_bWide[ i ] = false;
		pPlayer->CollisionProp()->SetSurroundingBoundsType( USE_OBB_COLLISION_BOUNDS );
	}
	bool bWide = glean_hitbox.GetBool() && !s_vecOffset[ i ].IsZero();
	if ( bWide != s_bWide[ i ] )
	{
		s_bWide[ i ] = bWide;
		if ( bWide )
		{
			float flM = 16.0f + glean_peek.GetFloat() * 1.3f + 4.0f;
			Vector vecMins( -flM, -flM, 0.0f ), vecMaxs( flM, flM, 76.0f );
			pPlayer->CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &vecMins, &vecMaxs );
		}
		else
		{
			pPlayer->CollisionProp()->SetSurroundingBoundsType( USE_OBB_COLLISION_BOUNDS );
		}
	}
}

bool GyroLean_HitboxEnabled()
{
	return glean_hitbox.GetBool();
}

// The body bends from about hip height (55% of eye height).
#define GLEAN_PIVOT_FRAC 0.55f

Vector GyroLean_BodyOffsetAt( const CBasePlayer *pPlayer, float flWorldZ )
{
	if ( !pPlayer || !glean_hitbox.GetBool() )
		return vec3_origin;
	Vector vecLean = GyroLean_GetEyeOffset( pPlayer );
	if ( vecLean.IsZero() )
		return vec3_origin;
	float flEye = pPlayer->GetViewOffset().z;
	if ( flEye < 4.0f )
		return vec3_origin;
	float flPivot = flEye * GLEAN_PIVOT_FRAC;
	float t = ( flWorldZ - pPlayer->GetAbsOrigin().z - flPivot ) / ( flEye - flPivot );
	t = clamp( t, 0.0f, 1.3f );
	return vecLean * t;
}
#endif

//-----------------------------------------------------------------------------
// Engine partition fix (see gyrolean_partitionfix.cpp): after each map loads,
// make the engine re-size its pooled search contexts for the new map.
//-----------------------------------------------------------------------------
int GyroLean_ResetPartitionQueryContexts();

ConVar glean_partitionfix( "glean_partitionfix", "1", 0,
	"Gyro Lean: 1 = after each map loads, refresh the engine's reusable search data so level changes don't crash." );

class CGyroLeanPartitionFix : public CAutoGameSystem
{
public:
	CGyroLeanPartitionFix() : CAutoGameSystem( "GyroLeanPartitionFix" ) {}

	virtual void LevelInitPreEntity()
	{
		if ( !glean_partitionfix.GetBool() )
			return;
		int nReset = GyroLean_ResetPartitionQueryContexts();
		if ( nReset < 0 )
			Warning( "Gyro Lean: partition fix not applied (engine didn't match, code %d)\n", nReset );
		else
			Msg( "Gyro Lean: refreshed %d engine search contexts for this map\n", nReset );
	}
};
static CGyroLeanPartitionFix s_GyroLeanPartitionFix;
