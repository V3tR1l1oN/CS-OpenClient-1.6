#pragma once
#include <algorithm>
#include <cmath>
#include "vgui/ISurface.h"
#include "vgui_controls/Controls.h"

namespace ChatAppearance
{
enum Option { Enabled, Size, Width, Lines, Lifetime, OffsetX, OffsetY, Spacing, BackgroundOpacity, Shadow, Bold, TeamColors,
	FontFamily, Padding, BorderWidth, ShadowOffset, OutlineWidth, Timestamps, ServerMessages, CompactBackground,
	ExpireIndividually, HideOnScoreboard, NewestFirst, BorderOpacity, AlliesOnly, HideSpectators, MessageSound, Count };
inline constexpr struct { const char* cvar; const char* label; int minimum, maximum, initial; } Options[] = {
	{ "hud_saytext_internal", "#CS16_ChatEnabled", 0, 1, 1 },
	{ "cl_chat_size", "#CS16_ChatSize", 12, 32, 18 },
	{ "cl_chat_width", "#CS16_ChatWidth", 30, 100, 100 },
	{ "cl_chat_lines", "#CS16_ChatLines", 2, 10, 5 },
	{ "hud_saytext_time", "#CS16_ChatLifetime", 2, 30, 5 },
	{ "cl_chat_x", "#CS16_ChatX", 0, 35, 0 },
	{ "cl_chat_y", "#CS16_ChatY", 0, 55, 0 },
	{ "cl_chat_spacing", "#CS16_ChatSpacing", 0, 10, 2 },
	{ "cl_chat_background_opacity", "#CS16_ChatBackgroundOpacity", 0, 220, 0 },
	{ "cl_chat_shadow", "#CS16_ChatShadow", 0, 1, 1 },
	{ "cl_chat_bold", "#CS16_ChatBold", 0, 1, 1 },
	{ "cl_chat_teamcolors", "#CS16_ChatTeamColors", 0, 1, 1 },
	{ "cl_chat_font", "#CS16_ChatFontFamily", 0, 2, 0 },
	{ "cl_chat_padding", "#CS16_ChatPadding", 0, 16, 5 },
	{ "cl_chat_border", "#CS16_ChatBorderWidth", 0, 4, 0 },
	{ "cl_chat_shadow_offset", "#CS16_ChatShadowOffset", 1, 4, 1 },
	{ "cl_chat_outline", "#CS16_ChatOutlineWidth", 0, 2, 0 },
	{ "cl_chat_timestamps", "#CS16_ChatTimestamps", 0, 1, 0 },
	{ "cl_chat_server_messages", "#CS16_ChatServerMessages", 0, 1, 1 },
	{ "cl_chat_compact_background", "#CS16_ChatCompactBackground", 0, 1, 0 },
	{ "cl_chat_expire_individually", "#CS16_ChatExpireIndividually", 0, 1, 1 },
	{ "cl_chat_hide_on_tab", "#CS16_ChatHideOnScoreboard", 0, 1, 1 },
	{ "cl_chat_newest_first", "#CS16_ChatNewestFirst", 0, 1, 0 },
	{ "cl_chat_border_opacity", "#CS16_ChatBorderOpacity", 0, 255, 145 },
	{ "cl_chat_allies_only", "#CS16_ChatAlliesOnly", 0, 1, 0 },
	{ "cl_chat_hide_spectators", "#CS16_ChatHideSpectators", 0, 1, 0 },
	{ "cl_chat_message_sound", "#CS16_ChatMessageSound", 0, 1, 0 },
};
enum Role { Text, Terrorist, CounterTerrorist, Spectator, Location, Background, Border, ShadowColor, OutlineColor, TimestampColor, ColorCount };
inline constexpr struct { const char* cvar; const char* label; int initial; } Colors[] = {
	{ "cl_chat_text", "#CS16_ChatText", 0xe6e6e6 },
	{ "cl_chat_t", "#CS16_ChatT", 0xff6060 },
	{ "cl_chat_ct", "#CS16_ChatCT", 0x70baff },
	{ "cl_chat_spec", "#CS16_ChatSpec", 0xcccccc },
	{ "cl_chat_location", "#CS16_ChatLocation", 0x59d98e },
	{ "cl_chat_background", "#CS16_ChatBackground", 0x111923 },
	{ "cl_chat_border_color", "#CS16_ChatBorderColor", 0x68879c },
	{ "cl_chat_shadow_color", "#CS16_ChatShadowColor", 0x000000 },
	{ "cl_chat_outline_color", "#CS16_ChatOutlineColor", 0x000000 },
	{ "cl_chat_timestamp_color", "#CS16_ChatTimestampColor", 0xa4b3c0 },
};
struct Settings
{
	int options[Count]{}, colors[ColorCount]{};
	Settings()
	{
		for ( int i = 0; i < Count; ++i ) options[i] = Options[i].initial;
		for ( int i = 0; i < ColorCount; ++i ) colors[i] = Colors[i].initial;
	}
	bool operator==( const Settings& rhs ) const
	{
		for ( int i = 0; i < Count; ++i ) if ( options[i] != rhs.options[i] ) return false;
		for ( int i = 0; i < ColorCount; ++i ) if ( colors[i] != rhs.colors[i] ) return false;
		return true;
	}
};
template<class Get> Settings Read( Get get )
{
	Settings result;
	for ( int i = 0; i < Count; ++i )
	{
		const float value = get( Options[i].cvar, float( Options[i].initial ) );
		if ( std::isfinite( value ) )
			result.options[i] = int( std::lround( (std::clamp)( value, float( Options[i].minimum ), float( Options[i].maximum ) ) ) );
	}
	for ( int i = 0; i < ColorCount; ++i )
	{
		const float value = get( Colors[i].cvar, float( Colors[i].initial ) );
		if ( std::isfinite( value ) ) result.colors[i] = int( (std::clamp)( value, 0.0f, 16777215.0f ) );
	}
	return result;
}
inline Color ColorFor( const Settings& settings, Role role, int alpha = 255 )
{
	const int c = settings.colors[role];
	return Color( c >> 16, ( c >> 8 ) & 255, c & 255, alpha );
}
#ifdef CreateFont
#pragma push_macro("CreateFont")
#undef CreateFont
#define CHAT_RESTORE_CREATEFONT
#endif
inline vgui2::HFont Font( const Settings& settings, int screenHeight )
{
	auto* surface = vgui2::surface();
	const int height = (std::clamp)( settings.options[Size] * screenHeight / 720, 12, 64 );
	const int bold = settings.options[Bold];
	const int family = settings.options[FontFamily];
	const char* names[] = { "Tahoma", "Consolas", "Verdana" };
	static vgui2::HFont fonts[3][2][65]{};
	auto& font = fonts[family][bold][height];
	if ( !font )
	{
		const auto handle = surface->CreateFont();
		if ( surface->AddGlyphSetToFont( handle, names[family], height, bold ? 600 : 400, 0, 0,
			vgui2::ISurface::FONTFLAG_ANTIALIAS, 0, 0 ) ) font = handle;
	}
	return font;
}
#ifdef CHAT_RESTORE_CREATEFONT
#pragma pop_macro("CreateFont")
#undef CHAT_RESTORE_CREATEFONT
#endif

template<class Draw> void DecoratedText( const Settings& settings, int x, int y, Color foreground, Draw draw )
{
	const int offset = settings.options[ShadowOffset];
	if ( settings.options[Shadow] ) draw( x + offset, y + offset, ColorFor( settings, ShadowColor ) );
	const int outline = settings.options[OutlineWidth];
	if ( outline )
	{
		const Color color = ColorFor( settings, OutlineColor );
		draw( x - outline, y, color ); draw( x + outline, y, color );
		draw( x, y - outline, color ); draw( x, y + outline, color );
	}
	draw( x, y, foreground );
}

template<class Rect> void Backdrop( const Settings& settings, int x, int y, int width, int height, Rect rect )
{
	const int padding = settings.options[Padding], border = settings.options[BorderWidth];
	x -= padding; y -= padding; width += 2 * padding; height += 2 * padding;
	const Color fill = ColorFor( settings, Background, settings.options[BackgroundOpacity] );
	rect( x, y, width, height, fill );
	if ( border )
	{
		const Color color = ColorFor( settings, Border, settings.options[BorderOpacity] );
		rect( x, y, width, border, color ); rect( x, y + height - border, width, border, color );
		rect( x, y, border, height, color ); rect( x + width - border, y, border, height, color );
	}
}
}
