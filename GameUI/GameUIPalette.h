#pragma once

#include "Color.h"
#include "vgui/ISurface.h"

#include <cstring>

namespace GameUIPalette
{
inline const Color kBackground( 69, 80, 59, 255 );
inline const Color kListBackground( 56, 67, 49, 255 );
inline const Color kFieldBackground( 53, 63, 46, 255 );
inline const Color kControlBackground( 79, 91, 68, 255 );
inline const Color kHoverBackground( 91, 105, 77, 255 );
inline const Color kMenuText( 220, 227, 213, 255 );
inline const Color kCloseGlyph( 241, 244, 235, 255 );

inline Color Mix( Color a, Color b, int percent )
{
	return Color( ( a.r() * ( 100 - percent ) + b.r() * percent ) / 100,
		( a.g() * ( 100 - percent ) + b.g() * percent ) / 100,
		( a.b() * ( 100 - percent ) + b.b() * percent ) / 100, a.a() );
}

inline void DrawCloseButton( vgui2::ISurface* surface, int wide, int tall, Color glyph, Color fill, int x0 = 0, int y0 = 0 )
{
	const int side = wide < tall ? wide : tall;
	if ( side < 6 )
		return;
	const int left = x0 + ( wide - side ) / 2, top = y0 + ( tall - side ) / 2;
	surface->DrawSetColor( fill );
	surface->DrawFilledRect( left, top, left + side, top + side );
	surface->DrawSetColor( Mix( fill, glyph, 27 ) );
	surface->DrawOutlinedRect( left, top, left + side, top + side );
	const int width = side >= 22 ? 3 : 2;
	const int travel = side / 2 - width;
	const int x = left + ( side - travel - width ) / 2;
	const int y = top + ( side - travel - width ) / 2;
	surface->DrawSetColor( glyph );
	for ( int row = 0; row <= travel; ++row )
	{
		surface->DrawFilledRect( x + row, y + row, x + row + width, y + row + width );
		surface->DrawFilledRect( x + travel - row, y + row, x + travel - row + width, y + row + width );
	}
}

inline void DrawResizeGrip( vgui2::ISurface* surface, int right, int bottom, int dot, Color color )
{
	surface->DrawSetColor( color );
	for ( int row = 0; row < 3; ++row )
	{
		const int y = bottom - 2 * dot * row;
		for ( int column = 0; column < 3 - row; ++column )
		{
			const int x = right - 2 * dot * column;
			surface->DrawFilledRect( x - dot, y - dot, x, y );
		}
	}
}

inline const Color* FindColor( const char* name )
{
	const struct
	{
		const char* name;
		const Color* color;
	} colors[] = {
		{ "BgColor", &kBackground },
		{ "LabelBgColor", &kBackground },
		{ "SubPanelBgColor", &kBackground },
		{ "TitleButtonBgColor", &kBackground },
		{ "ControlBG", &kControlBackground },
		{ "ButtonBgColor", &kControlBackground },
		{ "Menu/BgColor", &kControlBackground },
		{ "Menu/FgColor", &kMenuText },
		{ "ButtonArmedBgColor", &kHoverBackground },
		{ "ButtonDepressedBgColor", &kFieldBackground },
		{ "WindowBgColor", &kFieldBackground },
		{ "MenuButton/ButtonBgColor", &kFieldBackground },
		{ "CheckBgColor", &kFieldBackground },
		{ "WindowDisabledBgColor", &kListBackground },
		{ "ListBgColor", &kListBackground },
		{ "BuddyListBgColor", &kListBackground },
	};
	for ( const auto& entry : colors )
	{
		if ( std::strcmp( entry.name, name ) == 0 )
			return entry.color;
	}
	return nullptr;
}

#ifdef CreateFont
#pragma push_macro("CreateFont")
#undef CreateFont
#define GAMEUI_RESTORE_CREATEFONT
#endif
inline int ControlFontMinimum( vgui2::ISurface* backend )
{
	int wide, tall;
	backend->GetScreenSize( wide, tall );
	const int scaled = ( tall + 30 ) / 60;
	return scaled < 12 ? 12 : ( scaled > 20 ? 20 : scaled );
}

inline vgui2::HFont ReadableFont( vgui2::ISurface* backend, vgui2::HFont original, int minimum = 10 )
{
	if ( !original )
		return original;

	static vgui2::HFont fonts[32] = {};
	const int originalHeight = backend->GetFontTall( original );
	const int height = originalHeight > minimum ? originalHeight : minimum;
	if ( originalHeight < 10 && minimum <= 10 )
		return original;
	if ( height >= 32 )
		return original;

	auto& font = fonts[height];
	if ( !font )
	{
		const auto handle = backend->CreateFont();
		font = backend->AddGlyphSetToFont( handle, "Tahoma", height, 500, 0, 0,
			vgui2::ISurface::FONTFLAG_ANTIALIAS, 0, 0 ) ? handle : original;
	}
	return font;
}
#ifdef GAMEUI_RESTORE_CREATEFONT
#pragma pop_macro("CreateFont")
#undef GAMEUI_RESTORE_CREATEFONT
#endif
}
