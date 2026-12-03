#include "../common/ChatAppearance.h"
/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
//
// saytext.cpp
//
// implementation of CHudSayText class
//

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "../public/game_controls/iviewport.h"
#include "../public/UtlVector.h"
#include "../../engine/controls.h"
#include "../../external/steamworks/isteamfriends.h"
#include <wchar.h>
#include <wctype.h>



#define MAX_LINES 10
#define MAX_CHARS_PER_LINE 256  /* it can be less than this, depending on char size */
#define LINE_START 10

// pfnGetCvarPointer looks cvars up by name on every call. Chat settings are read
// many times per rendered line, so resolve the pointers once and read them directly.
static ChatAppearance::Settings ChatSettings()
{
	using CvarPointer = decltype( gEngfuncs.pfnGetCvarPointer( "" ) );
	constexpr int kOptionCount = ChatAppearance::Count;
	constexpr int kValueCount = kOptionCount + ChatAppearance::ColorCount;
	static CvarPointer cvars[kValueCount]{};
	for ( int i = 0; i < kValueCount && !cvars[i]; ++i )
		cvars[i] = gEngfuncs.pfnGetCvarPointer( i < kOptionCount
			? ChatAppearance::Options[i].cvar : ChatAppearance::Colors[i - kOptionCount].cvar );

	ChatAppearance::Settings result;
	for ( int i = 0; i < kOptionCount; ++i )
	{
		const auto& option = ChatAppearance::Options[i];
		const float value = cvars[i] ? cvars[i]->value : float( option.initial );
		if ( std::isfinite( value ) )
			result.options[i] = int( std::lround( (std::clamp)( value, float( option.minimum ), float( option.maximum ) ) ) );
	}
	for ( int i = 0; i < ChatAppearance::ColorCount; ++i )
	{
		const auto& color = ChatAppearance::Colors[i];
		const float value = cvars[kOptionCount + i] ? cvars[kOptionCount + i]->value : float( color.initial );
		if ( std::isfinite( value ) )
			result.colors[i] = int( (std::clamp)( value, 0.0f, 16777215.0f ) );
	}
	return result;
}

static int ChatLeft( const ChatAppearance::Settings& settings )
{
	return LINE_START + settings.options[ChatAppearance::Padding] + ScreenWidth * settings.options[ChatAppearance::OffsetX] / 100;
}

static int ChatMaxLineWidth( const ChatAppearance::Settings& settings )
{
	const int usable = ScreenWidth - 2 * LINE_START - 2 * settings.options[ChatAppearance::Padding];
	return (std::max)( 1, (std::min)( usable * settings.options[ChatAppearance::Width] / 100,
		ScreenWidth - ChatLeft( settings ) - LINE_START - settings.options[ChatAppearance::Padding] ) );
}

static void ChatMeasure( wchar_t* text, int* wide, int* tall, const ChatAppearance::Settings& settings )
{
	vgui2::surface()->GetTextSize( ChatAppearance::Font( settings, ScreenHeight ), text, *wide, *tall );
}

static int ChatDraw( const wchar_t* text, int x, int y, Color foreground, vgui2::HFont font,
	const ChatAppearance::Settings& settings )
{
	wchar_t visible[MAX_CHARS_PER_LINE];
	int length = 0;
	for ( ; *text && length < MAX_CHARS_PER_LINE; ++text )
	{
		if ( *text >= L' ' )
			visible[length++] = *text;
	}
	if ( !length )
		return x;

	auto* surface = vgui2::surface();
	surface->DrawSetTextFont( font );
	int end = x;
	ChatAppearance::DecoratedText( settings, x, y, foreground,
		[&]( int px, int py, Color color )
		{
			surface->DrawSetTextColor( color );
			surface->DrawSetTextPos( px, py );
			surface->DrawPrintText( visible, length );
		} );
	surface->DrawGetTextPos( end, y );
	surface->DrawFlushText();
	return end;
}

enum TextColor
{
	COLOR_MIN,
	COLOR_NORMAL,
	COLOR_USEOLDCOLORS,
	COLOR_PLAYERNAME,
	COLOR_LOCATION,
	COLOR_MAX
};

struct TextRange
{
	int start;
	int end;
	float* color;
};

class SayTextLine
{
public:
	SayTextLine();
	void SetText( wchar_t* text, int client, bool playerChat );
	void Colorize();
	wchar_t* GetText() { return m_line; }
	int Client() const { return m_clientIndex; }
	int Timestamp() const { return (std::max)( 0, static_cast<int>( m_receivedAt ) ); }
	float ReceivedAt() const { return m_receivedAt; }
	bool IsContinuation() const { return m_continuation; }
	bool IsPlayerChat() const { return m_playerChat; }
	int SenderTeam() const { return m_senderTeam; }
	void SetContext( int client, float receivedAt, bool playerChat, int senderTeam );
	void Clear();
	void Draw( int x, int y, Color foreground, vgui2::HFont font, const ChatAppearance::Settings& settings );
	SayTextLine& operator=( const SayTextLine& other );

private:
	wchar_t m_line[MAX_CHARS_PER_LINE];
	CUtlVector<TextRange> m_textRanges;
	int m_clientIndex;
	float m_receivedAt = 0.0f;
	bool m_playerChat = false;
	int m_senderTeam = 0;
	bool m_continuation = false;
	float* m_teamColor;
};

extern float* GetClientColor( int client );
static float g_LocationColor[3] = { 0, 0.8f, 0 };

void SayTextLine::SetContext( int client, float receivedAt, bool playerChat, int senderTeam )
{
	m_clientIndex = client;
	m_receivedAt = receivedAt;
	m_playerChat = playerChat;
	m_senderTeam = senderTeam;
	m_continuation = true;
	m_teamColor = client > 0 ? GetClientColor( client ) : nullptr;
}

// wcsncat дописывает ещё и нулевой байт, поэтому длину считаем сами.
static void AppendWideString( wchar_t* buffer, int bufferChars, const wchar_t* text )
{
	if ( !buffer || !text )
		return;

	const size_t length = wcslen( buffer );
	const size_t textLength = wcslen( text );
	if ( length + textLength + 1 > static_cast<size_t>( bufferChars ) )
		return;

	memcpy( buffer + length, text, ( textLength + 1 ) * sizeof( wchar_t ) );
}

// Строка с сервера подставляется как формат вывода: разрешены только %s
// и не больше четырёх, иначе printf возьмёт лишние аргументы из стека.
static void SanitizeWideFormatString( wchar_t* format )
{
	constexpr int MAX_FORMAT_ARGUMENTS = 4;
	int conversions = 0;
	for ( wchar_t* scan = format; *scan; scan++ )
	{
		if ( *scan != L'%' )
			continue;

		const wchar_t next = scan[1];
		if ( next == L'%' )
		{
			scan++;
			continue;
		}
		if ( next == L's' && ++conversions <= MAX_FORMAT_ARGUMENTS )
		{
			scan++;
			continue;
		}
		*scan = L' ';
	}
}

float* GetTextColor( TextColor color, int client )
{
	if ( color == COLOR_PLAYERNAME )
		return GetClientColor( client );
	return color == COLOR_LOCATION ? g_LocationColor : NULL;
}

#ifdef _MSC_VER
#pragma warning( suppress : 26495 )
#endif
SayTextLine::SayTextLine()
{
	m_line[0] = 0;
	m_clientIndex = 0;
	m_teamColor = nullptr;
}

void SayTextLine::Clear()
{
	m_line[0] = 0;
	m_textRanges.RemoveAll();
	m_continuation = false;
}

SayTextLine& SayTextLine::operator=( const SayTextLine& other )
{
	memcpy( m_line, other.m_line, sizeof( m_line ) );
	m_clientIndex = other.m_clientIndex;
	m_receivedAt = other.m_receivedAt;
	m_playerChat = other.m_playerChat;
	m_senderTeam = other.m_senderTeam;
	m_continuation = other.m_continuation;
	m_teamColor = other.m_teamColor;
	m_textRanges.RemoveAll();
	for ( int i = 0; i < other.m_textRanges.Count(); i++ )
		m_textRanges.AddToTail( other.m_textRanges[i] );
	return *this;
}

void SayTextLine::SetText( wchar_t* text, int client, bool playerChat )
{
	Clear();
	if ( !text )
		return;
	wcsncpy( m_line, text, MAX_CHARS_PER_LINE );
	m_line[MAX_CHARS_PER_LINE - 1] = 0;
	m_clientIndex = client;
	m_receivedAt = gHUD.m_flTime;
	m_playerChat = playerChat;
	m_senderTeam = playerChat ? g_PlayerExtraInfo[client].teamnumber : 0;
	m_teamColor = NULL;
	if ( client <= 0 )
	{
		TextRange range = { 0, (int)wcslen( m_line ), NULL };
		m_textRanges.AddToTail( range );
	}
	else
	{
		// Индекс игрока приходит с сервера — за пределами массива он недопустим.
		if ( (unsigned int)( client - 1 ) < MAX_PLAYERS )
			gEngfuncs.pfnGetPlayerInfo( client, &g_PlayerInfoList[client] );
		m_teamColor = GetClientColor( client );
		Colorize();
	}
}

void SayTextLine::Colorize()
{
	m_textRanges.RemoveAll();
	int length = static_cast<int>( wcslen( m_line ) );
	if ( m_line[0] == COLOR_NORMAL || m_line[0] == COLOR_PLAYERNAME || m_line[0] == COLOR_LOCATION )
	{
		for ( int i = 0; m_line[i]; i++ )
		{
			if ( m_line[i] == COLOR_NORMAL || m_line[i] == COLOR_PLAYERNAME || m_line[i] == COLOR_LOCATION )
			{
				TextRange range = { i + 1, length, NULL };
				if ( m_line[i] == COLOR_PLAYERNAME )
					range.color = m_teamColor;
				else if ( m_line[i] == COLOR_LOCATION )
					range.color = g_LocationColor;
				if ( m_textRanges.Count() )
					m_textRanges[m_textRanges.Count() - 1].end = i;
				m_textRanges.AddToTail( range );
			}
		}
	}
	else if ( m_line[0] == COLOR_USEOLDCOLORS )
	{
		const char* name = ( (unsigned int)( m_clientIndex - 1 ) < MAX_PLAYERS )
			? g_PlayerInfoList[m_clientIndex].name : NULL;
		if ( name )
		{
			wchar_t unicodeName[128];
			vgui2::localize()->ConvertANSIToUnicode( name, unicodeName, sizeof( unicodeName ) );
			wchar_t* found = wcsstr( m_line, unicodeName );
			if ( found )
			{
				TextRange range = { 1, (int)( found - m_line + wcslen( unicodeName ) ), GetClientColor( m_clientIndex ) };
				m_textRanges.AddToTail( range );
				range.start = range.end;
				range.end = length;
				range.color = NULL;
				m_textRanges.AddToTail( range );
			}
		}
	}
	if ( !m_textRanges.Count() )
	{
		TextRange range = { 0, (int)wcslen( m_line ), NULL };
		m_textRanges.AddToTail( range );
	}
}

void SayTextLine::Draw( int x, int y, Color foreground, vgui2::HFont font, const ChatAppearance::Settings& settings )
{
	if ( settings.options[ChatAppearance::Timestamps] )
	{
		wchar_t prefix[32];
		swprintf( prefix, ARRAYSIZE( prefix ), L"[%02d:%02d] ", Timestamp() / 60, Timestamp() % 60 );
		const Color color = ChatAppearance::ColorFor( settings, ChatAppearance::TimestampColor );
		x = ChatDraw( prefix, x, y, color, font, settings );
	}
	if ( !m_textRanges.Count() )
	{
		ChatDraw( m_line, x, y, foreground, font, settings );
		return;
	}
	for ( int i = 0; i < m_textRanges.Count(); i++ )
	{
		TextRange& range = m_textRanges[i];
		wchar_t saved = m_line[range.end];
		m_line[range.end] = 0;
		if ( range.color && settings.options[ChatAppearance::TeamColors] )
		{
			using namespace ChatAppearance;
			const Role role = range.color == g_LocationColor ? Location :
				( m_clientIndex > 0 && m_clientIndex <= MAX_PLAYERS && g_PlayerExtraInfo[m_clientIndex].teamnumber == 1 ) ? Terrorist :
				( m_clientIndex > 0 && m_clientIndex <= MAX_PLAYERS && g_PlayerExtraInfo[m_clientIndex].teamnumber == 2 ) ? CounterTerrorist : Spectator;
			const Color color = ColorFor( settings, role );
			x = ChatDraw( m_line + range.start, x, y, color, font, settings );
		}
		else
			x = ChatDraw( m_line + range.start, x, y, foreground, font, settings );
		m_line[range.end] = saved;
	}
}

static SayTextLine g_sayTextLine[MAX_LINES + 1];
static float flScrollTime;
static float lastChatSound = -1.0f;

static bool IsPlayerChatFormat( const char* format )
{
	// A SayText sender byte can point to the recipient of a server notice.
	const char* formats[] = { "#Cstrike_Chat_All", "#Cstrike_Chat_AllDead", "#Cstrike_Chat_AllSpec",
		"#Cstrike_Chat_CT", "#Cstrike_Chat_CT_Dead", "#Cstrike_Chat_CT_Loc", "#Cstrike_Chat_T",
		"#Cstrike_Chat_T_Dead", "#Cstrike_Chat_T_Loc", "#Cstrike_Chat_Spec" };
	for ( const char* known : formats )
		if ( strcmp( format, known ) == 0 ) return true;
	return false;
}

static int FindFormattedChatSender( const wchar_t* line, int hint )
{
	// Plugins often send preformatted chat with the recipient in the sender byte.
	wchar_t plain[256] = {};
	int written = 0;
	for ( ; *line && written < ARRAYSIZE( plain ) - 1; ++line )
		if ( *line >= L' ' ) plain[written++] = *line;
	const wchar_t* start = plain;
	for ( ;; )
	{
		while ( iswspace( *start ) ) ++start;
		const wchar_t closing = *start == L'[' ? L']' : *start == L'(' ? L')' : *start == L'*' ? L'*' : 0;
		if ( !closing ) break;
		const wchar_t* end = wcschr( start + 1, closing );
		if ( !end || end - start > 24 ) break;
		start = end + 1;
	}

	int match = -1;
	size_t longestName = 0;
	for ( int client = 1; client <= MAX_PLAYERS; ++client )
	{
		hud_player_info_t info = {};
		gEngfuncs.pfnGetPlayerInfo( client, &info );
		if ( !info.name || !*info.name ) continue;
		wchar_t name[128] = {};
		vgui2::localize()->ConvertANSIToUnicode( info.name, name, sizeof( name ) );
		const size_t length = wcslen( name );
		for ( const wchar_t* candidate : { static_cast<const wchar_t*>( plain ), start } )
		{
			if ( !length || length < longestName || wcsncmp( candidate, name, length ) ) continue;
			const wchar_t* separator = candidate + length;
			while ( iswspace( *separator ) ) ++separator;
			if ( *separator != L':' ) continue;
			const wchar_t* body = separator + 1;
			while ( iswspace( *body ) ) ++body;
			if ( *body && ( length > longestName || client == hint ) )
			{
				match = client;
				longestName = length;
			}
		}
	}
	return match;
}

static bool ShouldShowChatLine( const SayTextLine& line, const ChatAppearance::Settings& settings )
{
	using namespace ChatAppearance;
	if ( !line.IsPlayerChat() ) return settings.options[ServerMessages] != 0;
	const int team = line.SenderTeam();
	if ( settings.options[HideSpectators] && team != 1 && team != 2 ) return false;
	return !settings.options[AlliesOnly] || ( g_iTeamNumber != 1 && g_iTeamNumber != 2 ) || team == g_iTeamNumber;
}
static int Y_START;
static int line_height;

DECLARE_MESSAGE( m_SayText, SayText );
DECLARE_MESSAGE( m_SayText, SendAudio );

void HudSayTextToggle()
{
	if ( gHUD.m_SayText.m_HUD_saytext->value == 0 )
		gEngfuncs.Cvar_SetValue( "hud_saytext_internal", 1 );
	else
		gEngfuncs.Cvar_SetValue( "hud_saytext_internal", 0 );
}

int CHudSayText::Init()
{
	gHUD.AddHudElem( this );
	HOOK_MESSAGE( SayText );
	HOOK_MESSAGE( SendAudio );
	InitHUDData();
	gEngfuncs.pfnAddCommand( "hud_saytext", HudSayTextToggle );
	m_HUD_saytext = CVAR_CREATE( "hud_saytext_internal", "1", FCVAR_ARCHIVE );
	m_HUD_saytext_time = CVAR_CREATE( "hud_saytext_time", "5", FCVAR_ARCHIVE );
	for ( int i = 1; i < ChatAppearance::Count; ++i )
	{
		const auto& option = ChatAppearance::Options[i];
		if ( i == ChatAppearance::Lifetime ) continue;
		char value[16]; snprintf( value, sizeof( value ), "%d", option.initial );
		CVAR_CREATE( option.cvar, value, FCVAR_ARCHIVE );
	}
	for ( const auto& color : ChatAppearance::Colors )
	{
		char value[16]; snprintf( value, sizeof( value ), "%d", color.initial );
		CVAR_CREATE( color.cvar, value, FCVAR_ARCHIVE );
	}
	m_iFlags |= HUD_INTERMISSION; // is always drawn during an intermission
	return 1;
}

void CHudSayText::InitHUDData()
{
	lastChatSound = -1.0f;
	for ( int i = 0; i <= MAX_LINES; i++ )
		g_sayTextLine[i].Clear();
}

int CHudSayText::VidInit()
{
	return 1;
}

int ScrollTextUp()
{
	if ( *g_sayTextLine[0].GetText() )
	{
		char buffer[512];
		// Места для перевода строки в конце должно хватать.
		vgui2::localize()->ConvertUnicodeToANSI( g_sayTextLine[0].GetText(), buffer, sizeof( buffer ) - 2 );
		strcat( buffer, "\n" );
		char* destination = buffer;
		for ( char* source = buffer; *source; source++ )
		{
			if ( (unsigned char)*source > COLOR_MAX )
				*destination++ = *source;
		}
		*destination = 0;
		ConsolePrint( buffer );
	}
	g_sayTextLine[MAX_LINES].Clear();
	for ( int i = 0; i < MAX_LINES - 1; i++ )
		g_sayTextLine[i] = g_sayTextLine[i + 1];
	g_sayTextLine[MAX_LINES - 1].Clear();
	if ( g_sayTextLine[0].IsContinuation() )
	{
		g_sayTextLine[0].GetText()[0] = COLOR_USEOLDCOLORS;
		return 1 + ScrollTextUp();
	}
	return 1;
}

int CHudSayText::GetTextPrintY()
{
	int y = ScreenHeight;
	if ( gViewPortInterface && ( g_iUser1 || gEngfuncs.IsSpectateOnly() ) )
		y -= gViewPortInterface->GetSpectatorBottomBarHeight() + 4;
	else
		y -= gHUD.m_iFontHeight * 3 + 8;
	return y - ( MAX_LINES * line_height + (int)( line_height * 0.5 ) );
}

int CHudSayText::Draw( float time )
{
	const auto settings = ChatSettings();
	const float lifetime = static_cast<float>( settings.options[ChatAppearance::Lifetime] );
	if ( settings.options[ChatAppearance::ExpireIndividually] )
	{
		while ( *g_sayTextLine[0].GetText() && time - g_sayTextLine[0].ReceivedAt() >= lifetime )
			ScrollTextUp();
	}
	else
	{
		const float next = time + lifetime;
		if ( flScrollTime > next )
			flScrollTime = next;
		if ( time >= flScrollTime && *g_sayTextLine[0].GetText() )
		{
			flScrollTime = next;
			ScrollTextUp();
		}
	}
	if ( !*g_sayTextLine[0].GetText() )
		m_iFlags &= ~HUD_ACTIVE;
	if ( !m_HUD_saytext->value || ( gViewPortInterface &&
		( !gViewPortInterface->AllowedToPrintText() ||
			( settings.options[ChatAppearance::HideOnScoreboard] && gViewPortInterface->IsScoreBoardVisible() ) ) ) )
		return 1;
	const auto font = ChatAppearance::Font( settings, ScreenHeight );
	line_height = vgui2::surface()->GetFontTall( font ) + settings.options[ChatAppearance::Spacing];
	const int x = ChatLeft( settings );
	const int bottom = GetTextPrintY() + MAX_LINES * line_height - ScreenHeight * settings.options[ChatAppearance::OffsetY] / 100;
	int used = 0;
	while ( used < MAX_LINES && *g_sayTextLine[used].GetText() ) ++used;
	int visible[MAX_LINES], count = 0;
	for ( int i = 0; i < used; ++i )
		if ( ShouldShowChatLine( g_sayTextLine[i], settings ) ) visible[count++] = i;
	const int fit = (std::max)( 0, bottom - settings.options[ChatAppearance::Padding] - LINE_START ) / (std::max)( 1, line_height );
	const int first = (std::max)( 0, count - (std::min)( fit, settings.options[ChatAppearance::Lines] ) );
	count -= first;
	int y = bottom - count * line_height;
	int width = ChatMaxLineWidth( settings );
	if ( settings.options[ChatAppearance::CompactBackground] && count )
	{
		int measured = 0;
		for ( int j = first; j < first + count; ++j )
		{
			int wide, tall; ChatMeasure( g_sayTextLine[visible[j]].GetText(), &wide, &tall, settings );
			measured = (std::max)( measured, wide );
		}
		if ( settings.options[ChatAppearance::Timestamps] )
		{
			wchar_t prefix[] = L"[00:00] "; int wide, tall; ChatMeasure( prefix, &wide, &tall, settings ); measured += wide;
		}
		width = (std::min)( width, measured );
	}
	if ( count ) ChatAppearance::Backdrop( settings, x, y, width, count * line_height,
		[]( int px, int py, int w, int h, Color color )
		{
			gEngfuncs.pfnFillRGBA( px, py, w, h, color.r(), color.g(), color.b(), color.a() );
		} );
	const Color color = ChatAppearance::ColorFor( settings, ChatAppearance::Text );
	const auto drawRows = [&]( int begin, int end )
	{
		for ( int j = begin; j < end; ++j )
		{
			g_sayTextLine[visible[j]].Draw( x, y, color, font, settings );
			y += line_height;
		}
	};
	if ( settings.options[ChatAppearance::NewestFirst] )
	{
		int end = first + count;
		while ( end > first )
		{
			int begin = end - 1;
			while ( begin > first && g_sayTextLine[visible[begin]].IsContinuation() ) --begin;
			drawRows( begin, end );
			end = begin;
		}
	}
	else
		drawRows( first, first + count );
	return 1;
}

void CHudSayText::FindAudMessage( const char* text, int, int pitch )
{
	char sentence[32] = "misc/talk.wav";
	char* found = (char*)strstr( text, "%!" );
	if ( !found )
	{
		gEngfuncs.pfnPlaySoundVoiceByName( (char*)text, 1, pitch );
		return;
	}
	const char* source = found + 1;
	int length = 0;
	while ( length < 31 && (unsigned char)( *source - 32 ) <= 'z' - 32 )
		sentence[length++] = *source++;
	sentence[length] = 0;
	strcpy( found, source );
	gEngfuncs.pfnPlaySoundByNameAtPitch( sentence, 1, pitch );
}

int CHudSayText::MsgFunc_SendAudio( const char*, int size, void* buffer )
{
	BEGIN_READ( buffer, size );
	int client = READ_BYTE();
	char* text = READ_STRING();
	int pitch = READ_SHORT();
	FindAudMessage( text, size, pitch );
	// Индекс игрока приходит с сервера — за пределами массива он недопустим.
	if ( (unsigned int)( client - 1 ) < MAX_PLAYERS )
	{
		g_PlayerExtraInfo[client].radarflashon = 1;
		g_PlayerExtraInfo[client].radarflash = gHUD.m_flTime;
		g_PlayerExtraInfo[client].radarflashes = 22;
	}
	return 1;
}

void CHudSayText::EnsureTextFitsInOneLineAndWrapIfHaveTo( int line )
{
	SayTextLine& string = g_sayTextLine[line];
	const int client = string.Client();
	const float receivedAt = string.ReceivedAt();
	const bool playerChat = string.IsPlayerChat();
	const int senderTeam = string.SenderTeam();
	const auto settings = ChatSettings();
	int width = 0;
	ChatMeasure( string.GetText(), &width, &line_height, settings );
	int prefixWidth = 0;
	if ( settings.options[ChatAppearance::Timestamps] )
	{
		wchar_t prefix[32];
		const int timestamp = string.Timestamp();
		_snwprintf( prefix, ARRAYSIZE( prefix ), L"[%02d:%02d] ", timestamp / 60, timestamp % 60 );
		ChatMeasure( prefix, &prefixWidth, &line_height, settings );
	}
	const int available = (std::max)( 1, ChatMaxLineWidth( settings ) - prefixWidth - settings.options[ChatAppearance::OutlineWidth] );
	if ( width <= available )
		return;
	wchar_t* lastBreak = NULL;
	int length = 0;
	for ( wchar_t* scan = string.GetText(); *scan; scan++ )
	{
		if ( *scan == ' ' && scan != string.GetText() )
			lastBreak = scan;
		wchar_t character[2] = { *scan, 0 };
		int charWidth;
		ChatMeasure( character, &charWidth, &line_height, settings );
		length += charWidth;
		if ( length < available + 1 )
			continue;
		if ( !lastBreak )
			lastBreak = scan == string.GetText() ? scan + 1 : scan;
		if ( !*lastBreak )
			break;

		// Copy the remainder before evicting a row: scrolling moves the source.
		wchar_t remainder[MAX_CHARS_PER_LINE] = L" ";
		AppendWideString( remainder, MAX_CHARS_PER_LINE, *lastBreak == L' ' ? lastBreak + 1 : lastBreak );
		*lastBreak = 0;
		string.Colorize();
		int next = 0;
		while ( next < MAX_LINES && *g_sayTextLine[next].GetText() ) ++next;
		if ( next == MAX_LINES )
			next -= ScrollTextUp();
		g_sayTextLine[next].SetContext( client, receivedAt, playerChat, senderTeam );
		AppendWideString( g_sayTextLine[next].GetText(), MAX_CHARS_PER_LINE, remainder );
		g_sayTextLine[next].Colorize();
		EnsureTextFitsInOneLineAndWrapIfHaveTo( next );
		break;
	}
}

void CHudSayText::SayTextPrint( const char* text, int, int client, char* arg1, char* arg2, char* arg3, char* arg4, const char* rawFormat )
{
	if ( gViewPortInterface && !gViewPortInterface->AllowedToPrintText() )
		return;
	// Индекс игрока приходит с сервера: за пределами массива он недопустим.
	if ( (unsigned int)( client - 1 ) >= MAX_PLAYERS )
		client = -1;
	const auto settings = ChatSettings();
	bool playerChat = client > 0 && IsPlayerChatFormat( rawFormat ? rawFormat : text );
	wchar_t finalBuffer[256] = { 0 };
	char buffer[512] = { 0 };
	int length;
	while ( ( length = static_cast<int>( strlen( text ) ) ) > 0 && ( text[length - 1] == '\r' || text[length - 1] == '\n' ) )
	{
		const size_t copyLength = (size_t)length < sizeof( buffer ) - 1 ? (size_t)length : sizeof( buffer ) - 1;
		memcpy( buffer, text, copyLength );
		buffer[copyLength] = '\0';
		if ( copyLength > 0 && ( buffer[copyLength - 1] == '\r' || buffer[copyLength - 1] == '\n' ) )
			buffer[copyLength - 1] = '\0';
		text = buffer;
	}
	wchar_t* localized = vgui2::localize()->Find( text );
	wchar_t temp[256] = { 0 };
	wchar_t output[256] = { 0 };
	if ( !localized )
	{
		vgui2::localize()->ConvertANSIToUnicode( text, temp, sizeof( temp ) );
		wchar_t word[128] = { 0 };
		char token[128];
		bool inWord = false;
		wchar_t* wordStart = NULL;
		int count = 0;
		int remaining = static_cast<int>( wcslen( temp ) );
		for ( wchar_t* scan = temp; *scan && count < 256; scan++, remaining-- )
		{
			if ( inWord )
			{
				if ( remaining == 1 || iswspace( *scan ) )
				{
					const size_t wordLength = (std::min)( static_cast<size_t>( scan - wordStart ) + ( remaining == 1 ),
						ARRAYSIZE( word ) - 1 );
					wcsncpy( word, wordStart, wordLength );
					word[wordLength] = 0;
					vgui2::localize()->ConvertUnicodeToANSI( word, token, sizeof( token ) );
					wchar_t* translated = vgui2::localize()->Find( token );
					if ( !translated )
						translated = word;
					int copy = static_cast<int>( wcslen( translated ) );
					if ( copy > 256 - count )
						copy = 256 - count;
					wcsncpy( output + count, translated, copy );
					count += copy;
					if ( remaining > 1 && count < 256 )
						output[count++] = *scan;
					inWord = false;
				}
			}
			else if ( *scan == '#' )
			{
				wordStart = scan;
				inWord = true;
			}
			else
				output[count++] = *scan;
		}
		output[count < 256 ? count : 255] = 0;
		localized = output;
	}
	char* args[4] = { arg1, arg2, arg3, arg4 };
	static wchar_t wstr[4][256];
	wchar_t* unicodeArgs[4] = { NULL, NULL, NULL, NULL };
	for ( int i = 0; i < 4; i++ )
	{
		if ( *args[i] == '#' )
			unicodeArgs[i] = vgui2::localize()->Find( args[i] );
		if ( !unicodeArgs[i] )
		{
			vgui2::localize()->ConvertANSIToUnicode( args[i], wstr[i], sizeof( wstr[i] ) );
			unicodeArgs[i] = wstr[i];
		}
	}
	// Формат приходит с сервера: копия нужна, чтобы не портить строку
	// локализации и не дать лишним %s читать мусор из стека.
	wchar_t formatBuffer[256] = { 0 };
	wcsncpy( formatBuffer, localized, ARRAYSIZE( formatBuffer ) - 1 );
	formatBuffer[ARRAYSIZE( formatBuffer ) - 1] = 0;
	SanitizeWideFormatString( formatBuffer );
	wchar_t* format = wcsstr( formatBuffer, L"%s" );
	if ( format && format[2] >= '0' && format[2] <= '9' )
		vgui2::localize()->ConstructString( finalBuffer, sizeof( finalBuffer ), formatBuffer, 4,
			unicodeArgs[0], unicodeArgs[1], unicodeArgs[2], unicodeArgs[3] );
	else
	{
#ifndef _WIN32
		for ( wchar_t* scan = formatBuffer; *scan; scan++ )
		{
			if ( *scan == '%' )
			{
				if ( towlower( scan[1] ) == 's' )
				{
					scan[1] = 'S';
					scan++;
				}
				else if ( scan[1] == '.' && (unsigned int)( scan[2] - '0' ) <= 9 )
				{
					if ( towlower( scan[3] ) == 's' )
						scan[3] = 'S';
					else if ( (unsigned int)( scan[3] - '0' ) <= 9 && towlower( scan[4] ) == 's' )
						scan[4] = 'S';
				}
			}
		}
		swprintf( finalBuffer, ARRAYSIZE( finalBuffer ), formatBuffer,
			unicodeArgs[0], unicodeArgs[1], unicodeArgs[2], unicodeArgs[3] );
#else
		_snwprintf( finalBuffer, ARRAYSIZE( finalBuffer ), formatBuffer,
			unicodeArgs[0], unicodeArgs[1], unicodeArgs[2], unicodeArgs[3] );
#endif
	}
	finalBuffer[ARRAYSIZE( finalBuffer ) - 1] = 0;
	if ( !playerChat )
	{
		const int sender = FindFormattedChatSender( finalBuffer, client );
		if ( sender > 0 )
		{
			client = sender;
			playerChat = true;
		}
	}
	if ( !*finalBuffer || ( !playerChat && !settings.options[ChatAppearance::ServerMessages] ) )
		return;
	if ( (unsigned int)( client - 1 ) < MAX_PLAYERS )
	{
		gEngfuncs.pfnGetPlayerInfo( client, &g_PlayerInfoList[client] );
		if ( SteamFriends() )
		{
			EFriendRelationship relationship = SteamFriends()->GetFriendRelationship( CSteamID( g_PlayerInfoList[client].m_nSteamID ) );
			if ( relationship == k_EFriendRelationshipBlocked || relationship == k_EFriendRelationshipIgnored
				|| relationship == k_EFriendRelationshipIgnoredFriend )
				return;
		}
	}
	else
		SteamFriends();
	int line;
	for ( line = 0; line < MAX_LINES && *g_sayTextLine[line].GetText(); line++ )
		;
	if ( line == MAX_LINES )
		line -= ScrollTextUp();
	auto& message = g_sayTextLine[line];
	message.SetText( finalBuffer, client, playerChat );
	const auto* local = gEngfuncs.GetLocalPlayer();
	if ( playerChat && settings.options[ChatAppearance::Enabled] && settings.options[ChatAppearance::MessageSound] &&
		local && client != local->index && ShouldShowChatLine( message, settings ) &&
		( !settings.options[ChatAppearance::HideOnScoreboard] || !gViewPortInterface || !gViewPortInterface->IsScoreBoardVisible() ) &&
		gHUD.m_flTime - lastChatSound >= 0.4f )
	{
		gEngfuncs.pfnPlaySoundByName( (char*)"misc/talk.wav", 0.35f );
		lastChatSound = gHUD.m_flTime;
	}
	EnsureTextFitsInOneLineAndWrapIfHaveTo( line );
	if ( !line )
		flScrollTime = m_HUD_saytext_time->value + gHUD.m_flTime;
	m_iFlags |= HUD_ACTIVE;
	Y_START = GetTextPrintY();
}

int CHudSayText::MsgFunc_SayText( const char*, int size, void* buffer )
{
	BEGIN_READ( buffer, size );
	int client = READ_BYTE();
	static char szMsg[1024];
	strncpy( szMsg, READ_STRING(), sizeof( szMsg ) );
	szMsg[sizeof( szMsg ) - 1] = 0;
	int arguments = 0;
	for ( char* scan = szMsg; *scan; scan++ )
	{
		if ( *scan != '%' )
			continue;
		if ( scan[1] == '%' )
			scan++;
		else if ( arguments < 4 && scan[1] == 's' )
		{
			arguments++;
			scan++;
		}
		else
			*scan = ' ';
	}
	char* args[4];
	// Индекс игрока приходит с сервера — за пределами массива он недопустим.
	const bool validClient = (unsigned int)( client - 1 ) < MAX_PLAYERS;
	for ( int i = 0; i < 3; i++ )
	{
		const char* argument = READ_STRING();
		if ( !i && !*argument )
			argument = validClient ? g_PlayerInfoList[client].name : "";
		if ( !argument )
			argument = "";
		args[i] = new char[strlen( argument ) + 1];
		strcpy( args[i], argument );
	}
	args[3] = READ_STRING();
	SayTextPrint( szMsg, size - 1, client, args[0], args[1], args[2], args[3] );
	delete[] args[0];
	delete[] args[1];
	delete[] args[2];
	return 1;
}
