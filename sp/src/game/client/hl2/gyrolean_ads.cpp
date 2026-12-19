//========= Gyro Lean for Half-Life 2 (Mapbase / Source SDK 2013) ============//
//
// Aim down sights for weapons that have no secondary fire (pistol, .357).
// Hold the secondary-fire button to aim.
//
// The sight position is worked out from each gun model's "muzzle" attachment:
// the barrel is turned to point straight down the view and moved to the
// centre of the screen, glean_ads_height below the eye. Per-weapon fine tuning
// (glean_ads_forward/right/up/pitch/yaw/roll/height) is added on top and can
// be saved to cfg/glean_ads.txt with glean_ads_save.
//
//=============================================================================//
#include "cbase.h"
#include "gyrolean_shared.h"
#include "c_baseplayer.h"
#include "c_basecombatweapon.h"
#include "baseviewmodel_shared.h"
#include "iinput.h"
#include "in_buttons.h"
#include "filesystem.h"
#include "KeyValues.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar glean_ads_time( "glean_ads_time", "0.2", FCVAR_ARCHIVE, "Gyro Lean: seconds to raise the gun to the sights.", true, 0.01f, true, 2.0f );
ConVar glean_ads_zoom( "glean_ads_zoom", "1.2", FCVAR_ARCHIVE, "Gyro Lean: zoom while aiming down the sights (1 = none).", true, 1.0f, true, 4.0f );
ConVar glean_ads_mindist( "glean_ads_mindist", "14", FCVAR_ARCHIVE, "Gyro Lean: closest the muzzle may come to the eye while aiming (stops the gun clipping).", true, 0.0f, true, 64.0f );
ConVar glean_ads_crosshair( "glean_ads_crosshair", "0", FCVAR_ARCHIVE, "Gyro Lean: 1 = keep the crosshair while aiming down the sights." );

// Per-weapon fine tuning, for the weapon in your hands. glean_ads_save stores them.
ConVar glean_ads_forward( "glean_ads_forward", "0", 0, "Gyro Lean ADS tuning: move the gun forward (+) / back (-)." );
ConVar glean_ads_right( "glean_ads_right", "0", 0, "Gyro Lean ADS tuning: move the gun right (+) / left (-)." );
ConVar glean_ads_up( "glean_ads_up", "0", 0, "Gyro Lean ADS tuning: move the gun up (+) / down (-)." );
ConVar glean_ads_pitch( "glean_ads_pitch", "0", 0, "Gyro Lean ADS tuning: tip the gun down (+) / up (-), degrees." );
ConVar glean_ads_yaw( "glean_ads_yaw", "0", 0, "Gyro Lean ADS tuning: turn the gun left (+) / right (-), degrees." );
ConVar glean_ads_roll( "glean_ads_roll", "0", 0, "Gyro Lean ADS tuning: roll the gun, degrees." );
ConVar glean_ads_height( "glean_ads_height", "1.4", 0, "Gyro Lean ADS tuning: how far below the eye the barrel sits (the sight height)." );

static float s_flAds = 0.0f;			// raw 0..1
static int s_nAdsFrame = -1;
static char s_szAdsWeapon[64] = "";
static KeyValues *s_pAdsKV = NULL;

// Muzzle sample per gun model, in the gun model's own space at the hip pose.
struct AdsSample_t { int nModel; Vector vecPos; Vector vecDir; bool bValid; };
static AdsSample_t s_Samples[16];
static int s_nNextSample = 0;

static const char *s_pszTuneKeys[] = { "forward", "right", "up", "pitch", "yaw", "roll", "height" };
static ConVar *s_pTuneVars[] = { &glean_ads_forward, &glean_ads_right, &glean_ads_up, &glean_ads_pitch, &glean_ads_yaw, &glean_ads_roll, &glean_ads_height };
static const char *s_pszTuneDefaults[] = { "0", "0", "0", "0", "0", "0", "1.4" };

static KeyValues *GyroAds_KV()
{
	if ( !s_pAdsKV )
	{
		s_pAdsKV = new KeyValues( "GyroLeanADS" );
		if ( !s_pAdsKV->LoadFromFile( g_pFullFileSystem, "cfg/glean_ads.txt", "MOD" ) )
			s_pAdsKV->Clear();
	}
	return s_pAdsKV;
}

// Weapon in hand changed: load its saved tuning into the glean_ads_* convars.
static void GyroAds_LoadWeapon( const char *pszClass )
{
	KeyValues *pW = GyroAds_KV()->FindKey( pszClass );
	for ( int i = 0; i < ARRAYSIZE( s_pszTuneKeys ); i++ )
		s_pTuneVars[i]->SetValue( pW ? pW->GetString( s_pszTuneKeys[i], s_pszTuneDefaults[i] ) : s_pszTuneDefaults[i] );
}

CON_COMMAND( glean_ads_save, "Gyro Lean: save the aim-down-sights tuning for the weapon in your hands to cfg/glean_ads.txt." )
{
	if ( !s_szAdsWeapon[0] )
	{
		Msg( "Gyro Lean: hold a weapon that aims down the sights first.\n" );
		return;
	}
	KeyValues *pW = GyroAds_KV()->FindKey( s_szAdsWeapon, true );
	for ( int i = 0; i < ARRAYSIZE( s_pszTuneKeys ); i++ )
		pW->SetString( s_pszTuneKeys[i], s_pTuneVars[i]->GetString() );
	if ( GyroAds_KV()->SaveToFile( g_pFullFileSystem, "cfg/glean_ads.txt", "MOD" ) )
		Msg( "Gyro Lean: saved aim-down-sights tuning for %s\n", s_szAdsWeapon );
	else
		Warning( "Gyro Lean: couldn't write cfg/glean_ads.txt\n" );
}

CON_COMMAND( glean_ads_reset, "Gyro Lean: reset the aim-down-sights tuning for the weapon in your hands (not saved until glean_ads_save)." )
{
	for ( int i = 0; i < ARRAYSIZE( s_pszTuneKeys ); i++ )
		s_pTuneVars[i]->SetValue( s_pszTuneDefaults[i] );
}

float GyroAds_Fraction()
{
	float t = clamp( s_flAds, 0.0f, 1.0f );
	return t * t * ( 3.0f - 2.0f * t );
}

static bool GyroAds_Reloading( C_BaseViewModel *pVM )
{
	if ( !pVM )
		return false;
	Activity act = pVM->GetSequenceActivity( pVM->GetSequence() );
	return act == ACT_VM_RELOAD;
}

static void GyroAds_Update( C_BaseViewModel *pVM )
{
	if ( s_nAdsFrame == gpGlobals->framecount )
		return;
	s_nAdsFrame = gpGlobals->framecount;

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	C_BaseCombatWeapon *pWeapon = pPlayer ? pPlayer->GetActiveWeapon() : NULL;
	bool bAllowed = pPlayer && pPlayer->IsAlive() && !pPlayer->IsInAVehicle() && GyroAds_WeaponAllowed( pWeapon );

	// Track the weapon in hand for the tuning convars
	const char *pszClass = bAllowed ? pWeapon->GetWpnData().szClassName : "";
	if ( Q_strcmp( pszClass, s_szAdsWeapon ) )
	{
		Q_strncpy( s_szAdsWeapon, pszClass, sizeof( s_szAdsWeapon ) );
		if ( pszClass[0] )
			GyroAds_LoadWeapon( pszClass );
		s_flAds = 0.0f;
	}

	bool bAim = bAllowed && ::input && ( ::input->GetButtonBits( 0 ) & IN_ATTACK2 ) && !GyroAds_Reloading( pVM );
	float flStep = gpGlobals->frametime / glean_ads_time.GetFloat();
	s_flAds = clamp( s_flAds + ( bAim ? flStep : -flStep ), 0.0f, 1.0f );
}

static AdsSample_t *GyroAds_FindSample( int nModel, bool bCreate )
{
	for ( int i = 0; i < ARRAYSIZE( s_Samples ); i++ )
	{
		if ( s_Samples[i].bValid && s_Samples[i].nModel == nModel )
			return &s_Samples[i];
	}
	if ( !bCreate )
		return NULL;
	AdsSample_t *p = &s_Samples[s_nNextSample];
	s_nNextSample = ( s_nNextSample + 1 ) % ARRAYSIZE( s_Samples );
	p->bValid = false;
	p->nModel = nModel;
	return p;
}

// Where the barrel is, in the gun model's own space, at the hip pose.
static void GyroAds_SampleMuzzle( C_BaseViewModel *pVM )
{
	int iAtt = pVM->LookupAttachment( "muzzle" );
	if ( iAtt <= 0 )
		iAtt = 1;
	Vector vecPos;
	QAngle angAtt;
	bool bOk = pVM->GetAttachment( iAtt, vecPos, angAtt );
	// Reading the attachment set the gun's bones up for last frame's position;
	// throw that away so this frame draws from the new position (otherwise the
	// gun lags a frame behind and ghosts when you move).
	pVM->InvalidateBoneCache();
	if ( !bOk )
		return;
	// Viewmodel attachments come back squashed to match the world's wider field
	// of view; undo that to get the real position on the gun model.
	pVM->UncorrectViewModelAttachment( vecPos );
	const matrix3x4_t &toWorld = pVM->EntityToWorldTransform();
	Vector vecLocal, vecFwd, vecDirLocal;
	VectorITransform( vecPos, toWorld, vecLocal );
	AngleVectors( angAtt, &vecFwd );
	VectorIRotate( vecFwd, toWorld, vecDirLocal );
	if ( vecLocal.Length() > 64.0f )
		return; // not a sensible attachment
	AdsSample_t *p = GyroAds_FindSample( pVM->GetModelIndex(), true );
	p->vecPos = vecLocal;
	p->vecDir = vecDirLocal.Normalized();
	p->bValid = true;
}

void GyroAds_ApplyViewModel( C_BaseViewModel *pVM, const Vector &eyePos, const QAngle &eyeAng, Vector &vmOrigin, QAngle &vmAngles )
{
	if ( !pVM || pVM->ViewModelIndex() != 0 )
		return;
	GyroAds_Update( pVM );
	if ( !s_szAdsWeapon[0] )
		return;

	float a = GyroAds_Fraction();
	if ( a <= 0.0f )
	{
		// At the hip: keep the barrel sample fresh (not mid-reload)
		if ( !GyroAds_Reloading( pVM ) )
			GyroAds_SampleMuzzle( pVM );
		return;
	}

	AdsSample_t *pSample = GyroAds_FindSample( pVM->GetModelIndex(), false );
	if ( !pSample )
		return;

	// Turn the barrel to point straight ahead (if the attachment's direction is believable)
	Vector d = pSample->vecDir;
	matrix3x4_t matUndo;
	SetIdentityMatrix( matUndo );
	if ( d.x > 0.85f )
	{
		QAngle angDir;
		VectorAngles( d, angDir );
		matrix3x4_t matDir;
		AngleMatrix( angDir, matDir );
		MatrixInvert( matDir, matUndo );
	}
	matrix3x4_t matTune, matRot;
	AngleMatrix( QAngle( glean_ads_pitch.GetFloat(), glean_ads_yaw.GetFloat(), glean_ads_roll.GetFloat() ), matTune );
	ConcatTransforms( matTune, matUndo, matRot );

	// Where the barrel ends up after turning, and the shift that centres it
	Vector vecTurned;
	VectorRotate( pSample->vecPos, matRot, vecTurned );
	Vector vecTarget( vecTurned.x + glean_ads_forward.GetFloat(),
					  -glean_ads_right.GetFloat(),
					  -glean_ads_height.GetFloat() + glean_ads_up.GetFloat() );
	// Never pull the barrel so close that the gun clips through the camera
	vecTarget.x = MAX( vecTarget.x, glean_ads_mindist.GetFloat() );
	Vector vecShift = vecTarget - vecTurned;

	// Sight pose in the world (from the un-bobbed eye)
	matrix3x4_t matEye, matAds;
	AngleMatrix( eyeAng, eyePos, matEye );
	MatrixSetColumn( vecShift, 3, matRot );
	ConcatTransforms( matEye, matRot, matAds );
	Vector vecAdsOrigin;
	QAngle angAds;
	MatrixAngles( matAds, angAds, vecAdsOrigin );

	// Blend from the hip pose (with its bob and sway) to the sight pose
	vmOrigin = vmOrigin + ( vecAdsOrigin - vmOrigin ) * a;
	Quaternion qHip, qAds, qOut;
	AngleQuaternion( vmAngles, qHip );
	AngleQuaternion( angAds, qAds );
	QuaternionSlerp( qHip, qAds, a, qOut );
	QuaternionAngles( qOut, vmAngles );
}

float GyroAds_ZoomFov( float flFov )
{
	float a = GyroAds_Fraction();
	if ( a <= 0.0f || !s_szAdsWeapon[0] )
		return flFov;
	float flZoom = 1.0f + ( glean_ads_zoom.GetFloat() - 1.0f ) * a;
	return RAD2DEG( 2.0f * atanf( tanf( DEG2RAD( flFov * 0.5f ) ) / flZoom ) );
}

bool GyroAds_HideCrosshair()
{
	return !glean_ads_crosshair.GetBool() && s_szAdsWeapon[0] && GyroAds_Fraction() > 0.5f;
}
