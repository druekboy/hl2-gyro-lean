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
#include "c_basecombatweapon.h"
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>
#include <vgui/ILocalize.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

bool GyroLean_ReadXInputRightStick( int nPreferred, float *pflX, float *pflY );
extern ConVar glean_joystick;

ConVar glean_wheel( "glean_wheel", "1", FCVAR_ARCHIVE, "Gyro Lean: right stick weapon wheel (1 = on)." );
ConVar glean_wheel_open( "glean_wheel_open", "0.5", FCVAR_ARCHIVE,
	"Gyro Lean: how far (0-1) the right stick must be pushed to open the wheel and point.", true, 0.1f, true, 0.95f );
ConVar glean_wheel_release( "glean_wheel_release", "0.25", FCVAR_ARCHIVE,
	"Gyro Lean: the wheel closes and switches when the stick comes back inside this (0-1).", true, 0.05f, true, 0.9f );
ConVar glean_wheel_size( "glean_wheel_size", "0.34", FCVAR_ARCHIVE,
	"Gyro Lean: wheel radius as a fraction of the screen height.", true, 0.15f, true, 0.48f );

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

private:
	void BuildList();
	void Close();
	int SliceForAngle( float flDeg ) const;
	void DrawSlice( int i, int cx, int cy, float flInner, float flOuter, Color clr );
	void DrawIcon( C_BaseCombatWeapon *pWeapon, int x, int y, float flMaxW, bool bHighlight, Color clr );

	bool m_bOpen;
	bool m_bWaitCenter;		// after switching, wait for the stick to come back first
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

CHudGyroWheel::CHudGyroWheel( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudGyroWheel" )
{
	SetParent( g_pClientMode->GetViewport() );
	SetHiddenBits( HIDEHUD_PLAYERDEAD | HIDEHUD_WEAPONSELECTION );
	m_bOpen = false;
	m_bWaitCenter = false;
	m_nCount = 0;
	m_nWhiteTex = -1;
	m_hIconFont = m_hIconGlowFont = m_hIconSmallFont = m_hTextFont = 0;
	SetMouseInputEnabled( false );
	SetKeyBoardInputEnabled( false );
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

void CHudGyroWheel::OnThink()
{
	float x = 0.0f, y = 0.0f;
	if ( !GyroLean_ReadXInputRightStick( glean_joystick.GetInt(), &x, &y ) )
	{
		Close();
		return;
	}
	float flMag = sqrtf( x * x + y * y );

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
