#pragma once

#include "GameUIPalette.h"
#include "Button.h"
#include "RichText.h"
#include "ScrollBar.h"
#include "ScrollBarSlider.h"
#include "TextEntry.h"
#include "vgui/IScheme.h"
#include "vgui_controls/Controls.h"

#include <algorithm>
#include <array>

namespace ConsoleAppearance
{
enum ColorRole
{
	Frame, Title, Background, Output, Debug, InputBackground, InputText, CloseGlyph, CloseFill,
	ResizeGrip, ScrollTrack, ScrollThumb, SubmitFill, SubmitText, Caret, SelectionFill, SelectionText,
	SuggestionFill, SuggestionText, ColorCount
};
enum Option { Opacity, FontSize, Monospace, ScrollWidth, Scrollback, Suggestions, Echo, OptionCount };

inline constexpr struct
{
	const char* cvar;
	const char* label;
	const char* scheme;
} Colors[ColorCount] = {
	{ "con_ui_frame", "#CS16_ConsoleFrame", "BgColor" },
	{ "con_ui_title", "#CS16_ConsoleTitleColor", "TitleBarFgColor" },
	{ "con_ui_background", "#CS16_ConsoleBackground", "WindowBgColor" },
	{ "con_ui_text", "#CS16_ConsoleText", "FgColor" },
	{ "con_ui_debug", "#CS16_ConsoleDebug", "BrightControlText" },
	{ "con_ui_input_background", "#CS16_ConsoleInputBackground", "WindowBgColor" },
	{ "con_ui_input_text", "#CS16_ConsoleInputText", "WindowFgColor" },
	{ "con_ui_close_glyph", "#CS16_ConsoleCloseGlyph", nullptr },
	{ "con_ui_close_fill", "#CS16_ConsoleCloseFill", "ButtonBgColor" },
	{ "con_ui_resize_grip", "#CS16_ConsoleResizeGrip", "BorderBright" },
	{ "con_ui_scroll_track", "#CS16_ConsoleScrollTrack", "ScrollBarSlider/ScrollBarSliderBgColor" },
	{ "con_ui_scroll_thumb", "#CS16_ConsoleScrollThumb", "ScrollBarSlider/ScrollBarSliderFgColor" },
	{ "con_ui_submit_fill", "#CS16_ConsoleSubmitFill", "ButtonBgColor" },
	{ "con_ui_submit_text", "#CS16_ConsoleSubmitText", "ButtonFgColor" },
	{ "con_ui_caret", "#CS16_ConsoleCaret", "TextCursorColor" },
	{ "con_ui_selection", "#CS16_ConsoleSelectionFill", "SelectionBgColor" },
	{ "con_ui_selection_text", "#CS16_ConsoleSelectionText", "SelectionFgColor" },
	{ "con_ui_suggestion_fill", "#CS16_ConsoleSuggestionFill", "Menu/BgColor" },
	{ "con_ui_suggestion_text", "#CS16_ConsoleSuggestionText", "Menu/FgColor" },
};

inline constexpr struct
{
	const char* cvar;
	const char* label;
	int minimum, maximum, initial;
} Options[OptionCount] = {
	{ "con_ui_opacity", "#CS16_ConsoleOpacity", 40, 100, 100 },
	{ "con_ui_fontsize", "#CS16_ConsoleFontSize", -2, 8, 0 },
	{ "con_mono", "#CS16_ConsoleMonospace", 0, 1, 0 },
	{ "con_ui_scroll_width", "#CS16_ConsoleScrollWidth", 12, 24, 18 },
	{ "con_ui_scrollback", "#CS16_ConsoleScrollback", 0, 1, 1 },
	{ "con_ui_suggestions", "#CS16_ConsoleSuggestions", 0, 1, 1 },
	{ "con_ui_echo", "#CS16_ConsoleEcho", 0, 1, 1 },
};

constexpr int SchemeColor = -1;

struct Settings
{
	std::array<int, ColorCount> colors{};
	std::array<int, OptionCount> options{};

	Settings()
	{
		colors.fill( SchemeColor );
		for ( int i = 0; i < OptionCount; ++i )
			options[i] = Options[i].initial;
	}

	bool operator==( const Settings& other ) const { return colors == other.colors && options == other.options; }
};

Settings ReadSettings();

inline Color ResolveColor( const Settings& settings, ColorRole role, vgui2::IScheme* scheme );

inline Color ResolveInheritedColor( const Settings& settings, ColorRole role, vgui2::IScheme* scheme )
{
	const auto opaque = [&]( ColorRole source )
	{
		Color color = ResolveColor( settings, source, scheme );
		color[3] = 255;
		return color;
	};
	const Color frame = opaque( Frame ), accent = opaque( Debug );
	const Color panel = GameUIPalette::Mix( frame, accent, 15 );
	switch ( role )
	{
	case Title: return opaque( Output );
	case CloseGlyph:
	case Caret:
	case SelectionFill: return accent;
	case CloseFill:
	case SubmitFill:
	case SuggestionFill: return panel;
	case ResizeGrip: return GameUIPalette::Mix( frame, accent, 60 );
	case ScrollTrack: return opaque( InputBackground );
	case ScrollThumb: return GameUIPalette::Mix( frame, accent, 36 );
	case SubmitText:
	case SuggestionText: return opaque( InputText );
	case SelectionText: return opaque( Background );
	default: return frame;
	}
}

inline Color ResolveColor( const Settings& settings, ColorRole role, vgui2::IScheme* scheme )
{
	const auto index = static_cast<unsigned int>( role );
	if ( index >= ColorCount )
		return GameUIPalette::kMenuText;
	const int value = settings.colors[index];
	Color color;
	if ( value != SchemeColor )
		color = Color( value >> 16, ( value >> 8 ) & 255, value & 255, 255 );
	else if ( ( role == Title || role >= CloseGlyph ) &&
		( settings.colors[Frame] != SchemeColor || settings.colors[Background] != SchemeColor ) )
		color = ResolveInheritedColor( settings, role, scheme );
	else if ( role == CloseGlyph )
		color = GameUIPalette::kCloseGlyph;
	else if ( const auto* palette = GameUIPalette::FindColor( Colors[index].scheme ) )
		color = *palette;
	else
		color = scheme->GetColor( Colors[index].scheme, GameUIPalette::kMenuText );
	if ( role == Frame || role == Background || role == InputBackground )
		color[3] = static_cast<unsigned char>( color.a() * settings.options[Opacity] / 100 );
	return color;
}

#ifdef CreateFont
#pragma push_macro("CreateFont")
#undef CreateFont
#define CONSOLE_RESTORE_CREATEFONT
#endif
inline vgui2::HFont ResolveFont( const Settings& settings, vgui2::IScheme* scheme, bool proportional, bool hd )
{
	auto* surface = vgui2::surface();
	const auto base = scheme->GetFontEx( "Default", proportional, hd );
	const int minimum = hd ? GameUIPalette::ControlFontMinimum( surface ) : 10;
	const bool mono = settings.options[Monospace] != 0;
	const int offset = settings.options[FontSize];
	if ( !mono && !offset )
		return GameUIPalette::ReadableFont( surface, base, minimum );
	const int height = (std::clamp)( (std::max)( minimum, surface->GetFontTall( base ) ) + offset, 9, 47 );
	static vgui2::HFont fonts[2][48]{};
	auto& font = fonts[mono][height];
	if ( !font )
	{
		const auto handle = surface->CreateFont();
		font = surface->AddGlyphSetToFont( handle, mono ? "Consolas" : "Tahoma", height, 500, 0, 0,
			vgui2::ISurface::FONTFLAG_ANTIALIAS, 0, 0 ) ? handle : base;
	}
	return font;
}
#ifdef CONSOLE_RESTORE_CREATEFONT
#pragma pop_macro("CreateFont")
#undef CONSOLE_RESTORE_CREATEFONT
#endif

inline void StyleEntry( vgui2::TextEntry& entry, const Settings& settings, vgui2::IScheme* scheme )
{
	entry.SetBgColor( ResolveColor( settings, InputBackground, scheme ) );
	entry.SetFgColor( ResolveColor( settings, InputText, scheme ) );
	entry.SetFont( ResolveFont( settings, scheme, entry.IsProportional(), entry.IsHDProportional() ) );
	entry.SetCaretColor( ResolveColor( settings, Caret, scheme ) );
	entry.SetSelectionColors( ResolveColor( settings, SelectionText, scheme ), ResolveColor( settings, SelectionFill, scheme ) );
}

inline void StyleButton( vgui2::Button& button, Color text, Color fill )
{
	button.SetDefaultColor( text, fill );
	button.SetArmedColor( text, GameUIPalette::Mix( fill, text, 13 ) );
	button.SetDepressedColor( text, GameUIPalette::Mix( fill, Color( 0, 0, 0, 255 ), 22 ) );
	button.InvalidateLayout( false, false );
	button.Repaint();
}

inline void StyleSubmit( vgui2::Button& button, const Settings& settings, vgui2::IScheme* scheme )
{
	StyleButton( button, ResolveColor( settings, SubmitText, scheme ), ResolveColor( settings, SubmitFill, scheme ) );
}

struct ContentLayout
{
	int inset, outputY, inputY, inputHeight, submitWidth;
};

inline ContentLayout MeasureContent( vgui2::Panel& window, vgui2::Button& submit, vgui2::HFont font )
{
	const int inset = window.GetProportionalScaledValue( 8 );
	const int height = (std::max)( window.GetProportionalScaledValue( 24 ),
		vgui2::surface()->GetFontTall( font ) + window.GetProportionalScaledValue( 6 ) );
	int textWidth, textHeight;
	submit.GetContentSize( textWidth, textHeight );
	return { inset, window.GetProportionalScaledValue( 34 ), window.GetTall() - height - inset,
		height, (std::max)( window.GetProportionalScaledValue( 64 ), textWidth + 2 * inset ) };
}

inline void LayoutContent( const ContentLayout& layout, int wide, vgui2::RichText& output, vgui2::TextEntry& entry, vgui2::Button& submit )
{
	const auto [inset, outputY, inputY, height, submitWidth] = layout;
	output.SetBounds( inset, outputY, (std::max)( 1, wide - 2 * inset ), (std::max)( 1, inputY - outputY - inset ) );
	entry.SetBounds( inset, inputY, (std::max)( 1, wide - submitWidth - 3 * inset ), height );
	submit.SetBounds( wide - submitWidth - inset, inputY, submitWidth, height );
}

class History : public vgui2::RichText
{
public:
	History( vgui2::Panel* parent, const char* name ) : vgui2::RichText( parent, name, true ) {}

	void Style( const Settings& settings, vgui2::IScheme* scheme )
	{
		m_output = ResolveColor( settings, Output, scheme );
		m_debug = ResolveColor( settings, Debug, scheme );
		SetBgColor( ResolveColor( settings, Background, scheme ) );
		SetFont( ResolveFont( settings, scheme, IsProportional(), IsHDProportional() ) );
		SetSelectionColors( ResolveColor( settings, SelectionText, scheme ), ResolveColor( settings, SelectionFill, scheme ) );
		SetVerticalScrollbar( settings.options[Scrollback] != 0 );
		SetScrollBarWidth( GetProportionalScaledValue( settings.options[ScrollWidth] ) );
		auto* bar = GetVerticalScrollBar();
		auto* slider = bar->GetSlider();
		const Color track = ResolveColor( settings, ScrollTrack, scheme );
		const Color thumb = ResolveColor( settings, ScrollThumb, scheme );
		slider->SetBgColor( track );
		slider->SetFgColor( thumb );
		slider->Repaint();
		const Color arrowFill = settings.colors[ScrollThumb] == SchemeColor &&
			settings.colors[Frame] == SchemeColor && settings.colors[Background] == SchemeColor ?
			GameUIPalette::kControlBackground : thumb;
		for ( int i = 0; i < 2; ++i )
			StyleButton( *bar->GetButton( i ), GameUIPalette::kMenuText, arrowFill );
		Repaint();
	}

	void BeginOutput( bool debug ) { InsertColorChange( debug ? DebugRole : OutputRole ); }

protected:
	Color GetTextRenderColor( Color color ) const override
	{
		if ( color == OutputRole )
			return m_output;
		if ( color == DebugRole )
			return m_debug;
		return color;
	}

private:
	// Format changes store roles, so already printed lines follow the current theme.
	inline static const Color OutputRole{ 1, 0, 0, 0 };
	inline static const Color DebugRole{ 2, 0, 0, 0 };
	Color m_output = GameUIPalette::kMenuText;
	Color m_debug = GameUIPalette::kMenuText;
};
}
