//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"
#include "hud.h"
#include "hud_crosshair.h"
#include "iclientmode.h"
#include "view.h"
#include "vgui_controls/Controls.h"
#include "vgui/ISurface.h"
#include "ivrenderview.h"
#include "materialsystem/imaterialsystem.h"
#include "VGuiMatSurface/IMatSystemSurface.h"
#include "client_virtualreality.h"
#include "sourcevr/isourcevirtualreality.h"

#ifdef SIXENSE
#include "sixense/in_sixense.h"
#endif

#ifdef PORTAL
#include "c_portal_player.h"
#endif // PORTAL

// memdbgon must be the last include file in a .cpp file!!!
bool GyroNeck_Active();
extern QAngle g_angGyroAim;

#include "tier0/memdbgon.h"

ConVar crosshair( "crosshair", "1", FCVAR_ARCHIVE );
ConVar cl_observercrosshair( "cl_observercrosshair", "1", FCVAR_ARCHIVE );

// Gyro Lean: custom crosshair (designed with the crosshair designer page)
ConVar glean_xhair( "glean_xhair", "0", FCVAR_ARCHIVE, "Gyro Lean: 1 = draw the custom crosshair (glean_xhair_*) instead of Half-Life 2's." );
ConVar glean_xhair_lines( "glean_xhair_lines", "1", FCVAR_ARCHIVE, "Gyro Lean crosshair: show the four lines." );
ConVar glean_xhair_tstyle( "glean_xhair_tstyle", "0", FCVAR_ARCHIVE, "Gyro Lean crosshair: 1 = no top line (T shape)." );
ConVar glean_xhair_length( "glean_xhair_length", "10", FCVAR_ARCHIVE, "Gyro Lean crosshair: line length in pixels." );
ConVar glean_xhair_thickness( "glean_xhair_thickness", "2", FCVAR_ARCHIVE, "Gyro Lean crosshair: line thickness in pixels." );
ConVar glean_xhair_gap( "glean_xhair_gap", "6", FCVAR_ARCHIVE, "Gyro Lean crosshair: gap from the centre in pixels." );
ConVar glean_xhair_dot( "glean_xhair_dot", "2", FCVAR_ARCHIVE, "Gyro Lean crosshair: centre dot size in pixels (0 = none)." );
ConVar glean_xhair_circle( "glean_xhair_circle", "0", FCVAR_ARCHIVE, "Gyro Lean crosshair: ring radius in pixels (0 = none)." );
ConVar glean_xhair_circle_thickness( "glean_xhair_circle_thickness", "2", FCVAR_ARCHIVE, "Gyro Lean crosshair: ring thickness in pixels." );
ConVar glean_xhair_color( "glean_xhair_color", "255 210 58", FCVAR_ARCHIVE, "Gyro Lean crosshair: colour \"r g b\"." );
ConVar glean_xhair_alpha( "glean_xhair_alpha", "255", FCVAR_ARCHIVE, "Gyro Lean crosshair: opacity 0-255." );
ConVar glean_xhair_outline( "glean_xhair_outline", "1", FCVAR_ARCHIVE, "Gyro Lean crosshair: dark outline in pixels (0 = none)." );
ConVar glean_xhair_brackets( "glean_xhair_brackets", "1", FCVAR_ARCHIVE, "Gyro Lean crosshair: 1 = keep Half-Life 2's health/ammo brackets." );

static void GyroXhair_Rects( int cx, int cy, int (*pRects)[4], int &n )
{
	n = 0;
	int t = MAX( 1, glean_xhair_thickness.GetInt() ), h = t / 2;
	if ( glean_xhair_lines.GetBool() )
	{
		int L = MAX( 1, glean_xhair_length.GetInt() ), G = MAX( 0, glean_xhair_gap.GetInt() );
		int r0[4] = { cx + G, cy - h, L, t };          memcpy( pRects[n++], r0, sizeof( r0 ) );
		int r1[4] = { cx - G - L, cy - h, L, t };      memcpy( pRects[n++], r1, sizeof( r1 ) );
		int r2[4] = { cx - h, cy + G, t, L };          memcpy( pRects[n++], r2, sizeof( r2 ) );
		if ( !glean_xhair_tstyle.GetBool() )
		{
			int r3[4] = { cx - h, cy - G - L, t, L };  memcpy( pRects[n++], r3, sizeof( r3 ) );
		}
	}
	int d = glean_xhair_dot.GetInt();
	if ( d > 0 )
	{
		int hd = d / 2;
		int r4[4] = { cx - hd, cy - hd, d, d };        memcpy( pRects[n++], r4, sizeof( r4 ) );
	}
}

static void GyroXhair_Ring( int cx, int cy, int nRadius, int nThick, Color clr )
{
	vgui::surface()->DrawSetColor( clr );
	for ( int i = 0; i < nThick; i++ )
	{
		int r = nRadius - nThick / 2 + i;
		if ( r > 0 )
			vgui::surface()->DrawOutlinedCircle( cx, cy, r, MAX( 24, r * 3 ) );
	}
}

void GyroXhair_Draw( int cx, int cy )
{
	int r = 255, g = 210, b = 58;
	sscanf( glean_xhair_color.GetString(), "%d %d %d", &r, &g, &b );
	int a = clamp( glean_xhair_alpha.GetInt(), 0, 255 );
	Color clr( clamp( r, 0, 255 ), clamp( g, 0, 255 ), clamp( b, 0, 255 ), a );
	Color clrShadow( 0, 0, 0, a );
	int O = MAX( 0, glean_xhair_outline.GetInt() );
	int rects[5][4], n;
	GyroXhair_Rects( cx, cy, rects, n );
	int nRing = glean_xhair_circle.GetInt(), nRingT = MAX( 1, glean_xhair_circle_thickness.GetInt() );
	if ( O > 0 )
	{
		vgui::surface()->DrawSetColor( clrShadow );
		for ( int i = 0; i < n; i++ )
			vgui::surface()->DrawFilledRect( rects[i][0] - O, rects[i][1] - O, rects[i][0] + rects[i][2] + O, rects[i][1] + rects[i][3] + O );
		if ( nRing > 0 )
			GyroXhair_Ring( cx, cy, nRing, nRingT + 2 * O, clrShadow );
	}
	vgui::surface()->DrawSetColor( clr );
	for ( int i = 0; i < n; i++ )
		vgui::surface()->DrawFilledRect( rects[i][0], rects[i][1], rects[i][0] + rects[i][2], rects[i][1] + rects[i][3] );
	if ( nRing > 0 )
		GyroXhair_Ring( cx, cy, nRing, nRingT, clr );
}

using namespace vgui;

int ScreenTransform( const Vector& point, Vector& screen );

#ifdef TF_CLIENT_DLL
// If running TF, we use CHudTFCrosshair instead (which is derived from CHudCrosshair)
#else
DECLARE_HUDELEMENT( CHudCrosshair );
#endif

CHudCrosshair::CHudCrosshair( const char *pElementName ) :
		CHudElement( pElementName ), BaseClass( NULL, "HudCrosshair" )
{
	vgui::Panel *pParent = g_pClientMode->GetViewport();
	SetParent( pParent );

	m_pCrosshair = 0;

	m_clrCrosshair = Color( 0, 0, 0, 0 );

	m_vecCrossHairOffsetAngle.Init();

	SetHiddenBits( HIDEHUD_PLAYERDEAD | HIDEHUD_CROSSHAIR );
}

CHudCrosshair::~CHudCrosshair()
{
}

void CHudCrosshair::ApplySchemeSettings( IScheme *scheme )
{
	BaseClass::ApplySchemeSettings( scheme );

	m_pDefaultCrosshair = gHUD.GetIcon("crosshair_default");
	SetPaintBackgroundEnabled( false );

    SetSize( ScreenWidth(), ScreenHeight() );

	SetForceStereoRenderToFrameBuffer( true );
}

//-----------------------------------------------------------------------------
// Purpose: Save CPU cycles by letting the HUD system early cull
// costly traversal.  Called per frame, return true if thinking and 
// painting need to occur.
//-----------------------------------------------------------------------------
bool CHudCrosshair::ShouldDraw( void )
{
	bool bNeedsDraw;

	if ( m_bHideCrosshair )
		return false;

	C_BasePlayer* pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer )
		return false;

	C_BaseCombatWeapon *pWeapon = pPlayer->GetActiveWeapon();
	if ( pWeapon && !pWeapon->ShouldDrawCrosshair() )
		return false;

#ifdef PORTAL
	C_Portal_Player *portalPlayer = ToPortalPlayer(pPlayer);
	if ( portalPlayer && portalPlayer->IsSuppressingCrosshair() )
		return false;
#endif // PORTAL

	/* disabled to avoid assuming it's an HL2 player.
	// suppress crosshair in zoom.
	if ( pPlayer->m_HL2Local.m_bZooming )
		return false;
	*/

	// draw a crosshair only if alive or spectating in eye
	if ( IsX360() )
	{
		bNeedsDraw = m_pCrosshair && 
			!engine->IsDrawingLoadingImage() &&
			!engine->IsPaused() && 
			( !pPlayer->IsSuitEquipped() || g_pGameRules->IsMultiplayer() ) &&
			g_pClientMode->ShouldDrawCrosshair() &&
			!( pPlayer->GetFlags() & FL_FROZEN ) &&
			( pPlayer->entindex() == render->GetViewEntity() ) &&
			( pPlayer->IsAlive() ||	( pPlayer->GetObserverMode() == OBS_MODE_IN_EYE ) || ( cl_observercrosshair.GetBool() && pPlayer->GetObserverMode() == OBS_MODE_ROAMING ) );
	}
	else
	{
		bNeedsDraw = m_pCrosshair && 
			crosshair.GetInt() &&
			!engine->IsDrawingLoadingImage() &&
			!engine->IsPaused() && 
			g_pClientMode->ShouldDrawCrosshair() &&
			!( pPlayer->GetFlags() & FL_FROZEN ) &&
			( pPlayer->entindex() == render->GetViewEntity() ) &&
			!pPlayer->IsInVGuiInputMode() &&
			( pPlayer->IsAlive() ||	( pPlayer->GetObserverMode() == OBS_MODE_IN_EYE ) || ( cl_observercrosshair.GetBool() && pPlayer->GetObserverMode() == OBS_MODE_ROAMING ) );
	}

	return ( bNeedsDraw && CHudElement::ShouldDraw() );
}

#ifdef TF_CLIENT_DLL
extern ConVar cl_crosshair_red;
extern ConVar cl_crosshair_green;
extern ConVar cl_crosshair_blue;
extern ConVar cl_crosshair_scale;
#endif


void CHudCrosshair::GetDrawPosition ( float *pX, float *pY, bool *pbBehindCamera, QAngle angleCrosshairOffset )
{
	QAngle curViewAngles = CurrentViewAngles();
	Vector curViewOrigin = CurrentViewOrigin();

	int vx, vy, vw, vh;
	vgui::surface()->GetFullscreenViewport( vx, vy, vw, vh );

	float screenWidth = vw;
	float screenHeight = vh;

	float x = screenWidth / 2;
	float y = screenHeight / 2;

	bool bBehindCamera = false;

	C_BasePlayer* pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( ( pPlayer != NULL ) && ( pPlayer->GetObserverMode()==OBS_MODE_NONE ) )
	{
		bool bUseOffset = false;
		
		Vector vecStart;
		Vector vecEnd;

		if ( UseVR() )
		{
			// These are the correct values to use, but they lag the high-speed view data...
			vecStart = pPlayer->Weapon_ShootPosition();
			Vector vecAimDirection = pPlayer->GetAutoaimVector( 1.0f );
			// ...so in some aim modes, they get zapped by something completely up-to-date.
			g_ClientVirtualReality.OverrideWeaponHudAimVectors ( &vecStart, &vecAimDirection );
			vecEnd = vecStart + vecAimDirection * MAX_TRACE_LENGTH;

			bUseOffset = true;
		}

#ifdef SIXENSE
		// TODO: actually test this Sixsense code interaction with things like HMDs & stereo.
        if ( g_pSixenseInput->IsEnabled() && !UseVR() )
		{
			// Never autoaim a predicted weapon (for now)
			vecStart = pPlayer->Weapon_ShootPosition();
			Vector aimVector;
			AngleVectors( CurrentViewAngles() - g_pSixenseInput->GetViewAngleOffset(), &aimVector );
			// calculate where the bullet would go so we can draw the cross appropriately
			vecEnd = vecStart + aimVector * MAX_TRACE_LENGTH;
			bUseOffset = true;
		}
#endif

		if ( bUseOffset )
		{
			trace_t tr;
			UTIL_TraceLine( vecStart, vecEnd, MASK_SHOT, pPlayer, COLLISION_GROUP_NONE, &tr );

			Vector screen;
			screen.Init();
			bBehindCamera = ScreenTransform(tr.endpos, screen) != 0;

			x = 0.5f * ( 1.0f + screen[0] ) * screenWidth + 0.5f;
			y = 0.5f * ( 1.0f - screen[1] ) * screenHeight + 0.5f;
		}
	}

	// Gyro Lean: while the neck looks away, draw the crosshair where the gun aims (pinned to the screen edge)
	if ( GyroNeck_Active() && pPlayer && pPlayer->GetObserverMode() == OBS_MODE_NONE )
	{
		Vector vecFwd, screen;
		AngleVectors( g_angGyroAim, &vecFwd );
		bBehindCamera = ScreenTransform( curViewOrigin + vecFwd * 4096.0f, screen ) != 0;
		x = 0.5f * ( 1.0f + clamp( screen[0], -0.96f, 0.96f ) ) * screenWidth;
		y = 0.5f * ( 1.0f - clamp( screen[1], -0.96f, 0.96f ) ) * screenHeight;
		*pX = x; *pY = y; *pbBehindCamera = bBehindCamera;
		return;
	}

	// MattB - angleCrosshairOffset is the autoaim angle.
	// if we're not using autoaim, just draw in the middle of the 
	// screen
	if ( angleCrosshairOffset != vec3_angle )
	{
		QAngle angles;
		Vector forward;
		Vector point, screen;

		// this code is wrong
		angles = curViewAngles + angleCrosshairOffset;
		AngleVectors( angles, &forward );
		VectorAdd( curViewOrigin, forward, point );
		ScreenTransform( point, screen );

		x += 0.5f * screen[0] * screenWidth + 0.5f;
		y += 0.5f * screen[1] * screenHeight + 0.5f;
	}

	*pX = x;
	*pY = y;
	*pbBehindCamera = bBehindCamera;
}


void CHudCrosshair::Paint( void )
{
	if ( !m_pCrosshair )
		return;

	if ( !IsCurrentViewAccessAllowed() )
		return;

	C_BasePlayer* pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer )
		return;

	float x, y;
	bool bBehindCamera;
	GetDrawPosition ( &x, &y, &bBehindCamera, m_vecCrossHairOffsetAngle );

	if( bBehindCamera )
		return;

	float flWeaponScale = 1.f;
	int iTextureW = m_pCrosshair->Width();
	int iTextureH = m_pCrosshair->Height();
	C_BaseCombatWeapon *pWeapon = pPlayer->GetActiveWeapon();
	if ( pWeapon )
	{
		pWeapon->GetWeaponCrosshairScale( flWeaponScale );
	}

	float flPlayerScale = 1.0f;
#ifdef TF_CLIENT_DLL
	Color clr( cl_crosshair_red.GetInt(), cl_crosshair_green.GetInt(), cl_crosshair_blue.GetInt(), 255 );
	flPlayerScale = cl_crosshair_scale.GetFloat() / 32.0f;  // the player can change the scale in the options/multiplayer tab
#else
	Color clr = m_clrCrosshair;
#endif
	float flWidth = flWeaponScale * flPlayerScale * (float)iTextureW;
	float flHeight = flWeaponScale * flPlayerScale * (float)iTextureH;
	int iWidth = (int)( flWidth + 0.5f );
	int iHeight = (int)( flHeight + 0.5f );
	int iX = (int)( x + 0.5f );
	int iY = (int)( y + 0.5f );

	// Gyro Lean: custom crosshair replaces the weapon's
	if ( glean_xhair.GetBool() )
	{
		GyroXhair_Draw( iX, iY );
		return;
	}

	// Gyro Lean: crosshair visibility (glean_crosshair_*, shared with the quick info)
	extern ConVar glean_crosshair_alpha, glean_crosshair_outline, glean_crosshair_color;
	{
		int r, g, b;
		if ( sscanf( glean_crosshair_color.GetString(), "%d %d %d", &r, &g, &b ) == 3 )
			clr.SetColor( clamp( r, 0, 255 ), clamp( g, 0, 255 ), clamp( b, 0, 255 ), clr[3] );
		clr[3] = MIN( clr[3], clamp( glean_crosshair_alpha.GetInt(), 0, 255 ) );
		int nOutline = glean_crosshair_outline.GetInt();
		if ( nOutline > 0 && clr[3] > 0 )
		{
			Color clrShadow( 0, 0, 0, clr[3] );
			for ( int ox = -nOutline; ox <= nOutline; ox++ )
				for ( int oy = -nOutline; oy <= nOutline; oy++ )
					if ( ox || oy )
						m_pCrosshair->DrawSelfCropped( iX-(iWidth/2)+ox, iY-(iHeight/2)+oy, 0, 0, iTextureW, iTextureH, iWidth, iHeight, clrShadow );
		}
	}

	m_pCrosshair->DrawSelfCropped (
		iX-(iWidth/2), iY-(iHeight/2),
		0, 0,
		iTextureW, iTextureH,
		iWidth, iHeight,
		clr );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CHudCrosshair::SetCrosshairAngle( const QAngle& angle )
{
	VectorCopy( angle, m_vecCrossHairOffsetAngle );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CHudCrosshair::SetCrosshair( CHudTexture *texture, const Color& clr )
{
	m_pCrosshair = texture;
	m_clrCrosshair = clr;
}

//-----------------------------------------------------------------------------
// Purpose: Resets the crosshair back to the default
//-----------------------------------------------------------------------------
void CHudCrosshair::ResetCrosshair()
{
	SetCrosshair( m_pDefaultCrosshair, Color(255, 255, 255, 255) );
}
