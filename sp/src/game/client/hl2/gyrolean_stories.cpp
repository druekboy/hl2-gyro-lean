//========= Gyro Lean for Half-Life 2 (Mapbase / Source SDK 2013) ============//
//
// The story picker: Half-Life, Half-Life 2, Episode One and Episode Two in one place.
// It opens when Half-Life 2 starts, and from "Change story" in every game's menu
// (console: glean_stories). The pictures are Valve's own, from the Orange Box's
// game chooser; they are in Half-Life 2's files, which all three games load.
//
//=============================================================================//

#include "cbase.h"
#include "ienginevgui.h"
#include "filesystem.h"
#include "tier0/icommandline.h"
#include <vgui_controls/Panel.h>
#include <vgui/IInput.h>
#include <vgui/IScheme.h>
#include <vgui/ISurface.h>
#include <vgui/ISystem.h>
#include <KeyValues.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

bool GyroLean_SyncSettings( const char *pszGameDir );
bool GyroLean_StartStory( const char *pszThisGameDir, const char *pszFolder, const char *pszPicture );
bool GyroLean_HasStory( const char *pszThisGameDir, const char *pszFolder );

struct GyroStory_t
{
	const char *pszFolder;	// next to this game's folder (Half-Life: inside its own game)
	const char *pszArt;		// vgui/gyrolean/<art> (tile) and <art>_wide (full screen)
	const char *pszPicture;	// the same full-screen picture, shown while the game restarts
};

static const GyroStory_t s_Stories[] =
{
	{ "gyrolean_hl1", "hl1", "materials/vgui/gyrolean/hl1_wide.vtf" },
	{ "gyrolean_hl2", "hl2", "materials/vgui/appchooser/background_hl2_widescreen.vtf" },
	{ "gyrolean_ep1", "ep1", "materials/vgui/appchooser/background_episodic_widescreen.vtf" },
	{ "gyrolean_ep2", "ep2", "materials/vgui/appchooser/background_ep2_widescreen.vtf" },
};
static const int MAX_STORIES = ARRAYSIZE( s_Stories );

static const char *GyroStories_Self()
{
	const char *pszDir = engine->GetGameDirectory(), *pszName = pszDir;
	for ( const char *p = pszDir; *p; p++ )
	{
		if ( ( *p == '/' || *p == '\\' ) && p[1] )
			pszName = p + 1;
	}
	return pszName;
}

class CGyroStories : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGyroStories, vgui::Panel );

public:
	CGyroStories( VPANEL parent );

	void Open();
	void Close();

	virtual void OnThink();
	virtual void Paint();
	virtual void OnKeyCodePressed( KeyCode code );
	virtual void OnMousePressed( MouseCode code );
	virtual void OnCursorMoved( int x, int y );
	virtual void OnScreenSizeChanged( int iOldWide, int iOldTall );

private:
	static bool InRealGame() { return engine->IsInGame() && !engine->IsLevelMainMenuBackground(); }
	void TileRect( int i, int &x, int &y, int &w, int &h );
	int TileAt( int x, int y );
	void Select( int i );
	void Move( int nDir );
	void Choose();
	void MakeFont();
	void DrawArt( int nTexture, float flAlpha );

	int m_nCount, m_iSel, m_iPrev, m_iSelf;
	int m_Index[ MAX_STORIES ];
	int m_nTile[ MAX_STORIES ], m_nWide[ MAX_STORIES ], m_nWhite;
	float m_flSelTime, m_flLastThink;
	bool m_bWarn;		// in the middle of a game: ask for a second press
	bool m_bLeaving;	// chosen, the game is closing
	bool m_bFailed;
	HFont m_hFont;
};

static CGyroStories *s_pStories = NULL;

CGyroStories::CGyroStories( VPANEL parent ) : BaseClass( NULL, "GyroStories" )
{
	SetParent( parent );
	SetVisible( false );
	SetPaintBackgroundEnabled( false );
	SetPaintBorderEnabled( false );
	SetCursor( dc_arrow );

	m_iSel = m_iPrev = 0;
	m_iSelf = -1;
	m_flSelTime = m_flLastThink = 0.0f;
	m_bWarn = m_bLeaving = m_bFailed = false;
	m_hFont = 0;
	m_nCount = 0;
	const char *pszSelf = GyroStories_Self();
	for ( int i = 0; i < MAX_STORIES; i++ )
	{
		if ( !GyroLean_HasStory( engine->GetGameDirectory(), s_Stories[i].pszFolder ) || !filesystem->FileExists( s_Stories[i].pszPicture, "GAME" ) )
			continue;
		if ( !Q_stricmp( pszSelf, s_Stories[i].pszFolder ) )
			m_iSelf = m_nCount;
		m_Index[ m_nCount ] = i;
		m_nTile[ m_nCount ] = surface()->CreateNewTextureID();
		surface()->DrawSetTextureFile( m_nTile[ m_nCount ], VarArgs( "vgui/gyrolean/%s", s_Stories[i].pszArt ), true, false );
		m_nWide[ m_nCount ] = surface()->CreateNewTextureID();
		surface()->DrawSetTextureFile( m_nWide[ m_nCount ], VarArgs( "vgui/gyrolean/%s_wide", s_Stories[i].pszArt ), true, false );
		m_nCount++;
	}
	m_nWhite = surface()->CreateNewTextureID();
	surface()->DrawSetTextureFile( m_nWhite, "vgui/white", true, false );
}

void CGyroStories::MakeFont()
{
	int w, h;
	surface()->GetScreenSize( w, h );
	m_hFont = surface()->CreateFont();
	surface()->SetFontGlyphSet( m_hFont, "Verdana", MAX( 14, h / 45 ), 700, 0, 0, ISurface::FONTFLAG_ANTIALIAS | ISurface::FONTFLAG_DROPSHADOW );
}

void CGyroStories::Open()
{
	if ( m_nCount < 2 || m_bLeaving )
		return;
	int w, h;
	surface()->GetScreenSize( w, h );
	SetBounds( 0, 0, w, h );
	if ( !m_hFont )
		MakeFont();
	m_iSel = m_iPrev = MAX( m_iSelf, 0 );
	m_flSelTime = 0.0f;
	m_flLastThink = system()->GetCurrentTime();
	m_bWarn = m_bFailed = false;
	MakePopup( false );
	SetKeyBoardInputEnabled( true );
	SetMouseInputEnabled( true );
	SetVisible( true );
	MoveToFront();
	RequestFocus();
	input()->SetAppModalSurface( GetVPanel() );
}

void CGyroStories::Close()
{
	if ( !IsVisible() )
		return;
	if ( input()->GetAppModalSurface() == GetVPanel() )
		input()->ReleaseAppModalSurface();
	SetVisible( false );
}

// Only runs while the picker is showing.
void CGyroStories::OnThink()
{
	BaseClass::OnThink();
	float flNow = system()->GetCurrentTime();
	// Escape in the middle of a game goes straight to the engine, which closes the
	// menu with the picker in it. Don't come back up when the menu is opened again.
	if ( InRealGame() && flNow - m_flLastThink > 0.5f && !m_bLeaving )
	{
		Close();
		return;
	}
	m_flLastThink = flNow;
	if ( input()->GetAppModalSurface() != GetVPanel() )
	{
		// Something else (the menu, once it has loaded) took over: stay in front.
		input()->SetAppModalSurface( GetVPanel() );
		MoveToFront();
		RequestFocus();
	}
}

void CGyroStories::OnScreenSizeChanged( int iOldWide, int iOldTall )
{
	BaseClass::OnScreenSizeChanged( iOldWide, iOldTall );
	int w, h;
	surface()->GetScreenSize( w, h );
	SetBounds( 0, 0, w, h );
	MakeFont();
}

void CGyroStories::TileRect( int i, int &x, int &y, int &w, int &h )
{
	int sw, sh;
	GetSize( sw, sh );
	h = sh * 15 / 100;
	w = h * 16 / 9;
	int nGap = h / 7;
	int nTotal = m_nCount * w + ( m_nCount - 1 ) * nGap;
	x = ( sw - nTotal ) / 2 + i * ( w + nGap );
	y = sh * 81 / 100;
}

int CGyroStories::TileAt( int mx, int my )
{
	for ( int i = 0; i < m_nCount; i++ )
	{
		int x, y, w, h;
		TileRect( i, x, y, w, h );
		if ( mx >= x && mx < x + w && my >= y && my < y + h )
			return i;
	}
	return -1;
}

void CGyroStories::Select( int i )
{
	if ( i == m_iSel || i < 0 || i >= m_nCount || m_bLeaving )
		return;
	m_iPrev = m_iSel;
	m_iSel = i;
	m_flSelTime = system()->GetCurrentTime();
	m_bWarn = m_bFailed = false;
	surface()->PlaySound( "ui/buttonrollover.wav" );
}

void CGyroStories::Move( int nDir )
{
	Select( clamp( m_iSel + nDir, 0, m_nCount - 1 ) );
}

void CGyroStories::Choose()
{
	if ( m_bLeaving )
		return;
	surface()->PlaySound( "ui/buttonclickrelease.wav" );
	if ( m_iSel == m_iSelf )
	{
		Close();	// already this one: on to its menu (or back to the game)
		return;
	}
	if ( InRealGame() && !m_bWarn )
	{
		m_bWarn = true;
		return;
	}
	const GyroStory_t &story = s_Stories[ m_Index[ m_iSel ] ];

	// Put the story's picture in a plain file for the program that covers the restart.
	char szPicture[ MAX_PATH ];
	Q_snprintf( szPicture, sizeof( szPicture ), "%s/gyrolean_switch.vtf", engine->GetGameDirectory() );
	CUtlBuffer buf;
	if ( filesystem->ReadFile( story.pszPicture, "GAME", buf ) )
		filesystem->WriteFile( "gyrolean_switch.vtf", "MOD", buf );
	// ... and Half-Life 2's, for the way back from Half-Life.
	CUtlBuffer home;
	if ( !Q_stricmp( story.pszFolder, "gyrolean_hl1" ) && filesystem->ReadFile( "materials/vgui/appchooser/background_hl2_widescreen.vtf", "GAME", home ) )
		filesystem->WriteFile( "../gyrolean_hl2/gyrolean_home.vtf", "MOD", home );

	if ( !GyroLean_StartStory( engine->GetGameDirectory(), story.pszFolder, szPicture ) )
	{
		m_bFailed = true;
		Warning( "Gyro Lean: couldn't start bin/gyrolean_switch.exe\n" );
		return;
	}
	m_bLeaving = true;
	engine->ClientCmd_Unrestricted( "quit\n" );
}

void CGyroStories::OnKeyCodePressed( KeyCode code )
{
	switch ( GetBaseButtonCode( code ) )
	{
	case KEY_LEFT: case KEY_A: case KEY_XBUTTON_LEFT: case KEY_XSTICK1_LEFT:
		Move( -1 );
		break;
	case KEY_RIGHT: case KEY_D: case KEY_XBUTTON_RIGHT: case KEY_XSTICK1_RIGHT:
		Move( 1 );
		break;
	case KEY_ENTER: case KEY_PAD_ENTER: case KEY_SPACE: case KEY_XBUTTON_A: case KEY_XBUTTON_START:
		Choose();
		break;
	case KEY_ESCAPE: case KEY_XBUTTON_B: case KEY_XBUTTON_BACK:
		if ( !m_bLeaving )
			Close();
		break;
	default:
		break;	// everything else is ignored (the triggers only lean)
	}
}

void CGyroStories::OnMousePressed( MouseCode code )
{
	if ( code != MOUSE_LEFT )
		return;
	int x, y;
	input()->GetCursorPos( x, y );
	ScreenToLocal( x, y );
	int i = TileAt( x, y );
	if ( i < 0 )
		return;
	Select( i );
	Choose();
}

void CGyroStories::OnCursorMoved( int x, int y )
{
	int i = TileAt( x, y );
	if ( i >= 0 )
		Select( i );
}

void CGyroStories::DrawArt( int nTexture, float flAlpha )
{
	int w, h;
	GetSize( w, h );
	surface()->DrawSetColor( 255, 255, 255, (int)( 255 * flAlpha ) );
	surface()->DrawSetTexture( nTexture );
	surface()->DrawTexturedRect( 0, 0, w, h );
}

void CGyroStories::Paint()
{
	int w, h;
	GetSize( w, h );
	surface()->DrawSetColor( 0, 0, 0, 255 );
	surface()->DrawFilledRect( 0, 0, w, h );

	float flFade = clamp( ( system()->GetCurrentTime() - m_flSelTime ) / 0.25f, 0.0f, 1.0f );
	if ( flFade < 1.0f )
		DrawArt( m_nWide[ m_iPrev ], 1.0f );
	DrawArt( m_nWide[ m_iSel ], flFade );
	if ( m_bLeaving )
		return;	// just the picture, which stays up through the restart

	for ( int i = 0; i < m_nCount; i++ )
	{
		int x, y, tw, th;
		TileRect( i, x, y, tw, th );
		bool bSel = ( i == m_iSel );
		int b = MAX( 2, h / 360 );
		if ( bSel )
			surface()->DrawSetColor( 255, 176, 0, 255 );	// Half-Life 2's HUD orange
		else
			surface()->DrawSetColor( 0, 0, 0, 160 );
		surface()->DrawFilledRect( x - b, y - b, x + tw + b, y + th + b );
		int c = bSel ? 255 : 120;
		surface()->DrawSetColor( c, c, c, 255 );
		surface()->DrawSetTexture( m_nTile[i] );
		surface()->DrawTexturedRect( x, y, x + tw, y + th );
	}

	const wchar_t *pszText = NULL;
	if ( m_bFailed )
		pszText = L"The game couldn't be switched. Open it from Steam instead.";
	else if ( m_bWarn )
		pszText = L"Anything since your last save will be lost. Press again to switch.";
	if ( pszText )
	{
		int tw, th;
		surface()->GetTextSize( m_hFont, pszText, tw, th );
		int y = h * 4 / 100;
		surface()->DrawSetColor( 0, 0, 0, 190 );
		surface()->DrawFilledRect( ( w - tw ) / 2 - th, y - th / 2, ( w + tw ) / 2 + th, y + th + th / 2 );
		surface()->DrawSetTextFont( m_hFont );
		surface()->DrawSetTextColor( 255, 220, 120, 255 );
		surface()->DrawSetTextPos( ( w - tw ) / 2, y );
		surface()->DrawPrintText( pszText, Q_wcslen( pszText ) );
	}
}

CON_COMMAND( glean_stories, "Gyro Lean: choose which Half-Life story to play." )
{
	if ( s_pStories )
		s_pStories->Open();
}

// Before the engine reads config.cfg: use the settings of the story played last.
void GyroStories_SyncSettings()
{
	if ( GyroLean_SyncSettings( engine->GetGameDirectory() ) )
		Msg( "Gyro Lean: settings taken over from the story you played last\n" );
}

void GyroStories_Create( VPANEL parent )
{
	if ( s_pStories )
		return;
	s_pStories = new CGyroStories( parent );
	// Half-Life 2 opens with the picker, unless a story was just chosen or a map asked for.
	if ( !Q_stricmp( GyroStories_Self(), "gyrolean_hl2" )
		&& !CommandLine()->FindParm( "-gleanstory" ) && !CommandLine()->FindParm( "+map" ) && !CommandLine()->FindParm( "+load" ) )
	{
		s_pStories->Open();
	}
}

void GyroStories_Destroy()
{
	if ( s_pStories )
	{
		s_pStories->Close();
		s_pStories->SetParent( (vgui::Panel *)NULL );
		delete s_pStories;
		s_pStories = NULL;
	}
}
