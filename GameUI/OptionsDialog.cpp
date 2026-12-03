//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#include "OptionsDialog.h"

#include "GameUI_Interface.h"
#include "ModInfo.h"
#include "MultiplayerAdvancedDialog.h"
#include "OptionsSubAdvanced.h"
#include "OptionsSubAudio.h"
#include "OptionsSubKeyboard.h"
#include "OptionsSubMouse.h"
#include "OptionsSubMultiplayer.h"
#include "OptionsSubVideo.h"
#include "OptionsSubVoice.h"
#include "Taskbar.h"

#include "PropertySheet.h"
#include "ComboBox.h"
#include "vgui/IBorder.h"
#include "vgui/IScheme.h"
#include "Label.h"
#include "Button.h"
#include "CheckButton.h"
#include "RadarColorPicker.h"
#include "ConsoleAppearance.h"
#include "../cstrike/common/ChatAppearance.h"
#include "../cstrike/common/SimpleCrosshair.h"
#include "vgui/ISystem.h"
#include "vgui/IImage.h"
#include "GameUIPalette.h"
#include <random>
#include <cstdio>
#include "Slider.h"
#include "ScrollBar.h"
#include "vgui/KeyValues.h"
#include "wrect.h"
#include "cl_dll.h"
#ifdef PropertySheet
#undef PropertySheet
#endif
#include "../cstrike/common/SimpleRadar.h"
#include "vgui/ILocalize.h"
#include "vgui_controls/Controls.h"

#include <string.h>

#undef PostMessage
#ifndef _WIN32
#include <strings.h>
#define stricmp strcasecmp
#endif

namespace
{
int RandomCustomizationValue( int minimum, int maximum )
{
	static std::mt19937 random( std::random_device{}() );
	return std::uniform_int_distribution<int>( minimum, maximum )( random );
}

const Color kRadarHeadingAccent( 234, 215, 134, 255 );

class CRadarHeading : public vgui2::Label
{
	DECLARE_CLASS_SIMPLE( CRadarHeading, vgui2::Label );
public:
	using BaseClass::BaseClass;

	void ApplySchemeSettings( vgui2::IScheme* scheme ) override
	{
		BaseClass::ApplySchemeSettings( scheme );
		SetFgColor( kRadarHeadingAccent );
	}

	void PaintBackground() override
	{
		auto* surface = vgui2::surface();
		surface->DrawSetColor( GameUIPalette::kFieldBackground );
		surface->DrawFilledRect( 0, 0, GetWide(), GetTall() );
		surface->DrawSetColor( kRadarHeadingAccent );
		surface->DrawFilledRect( 0, 0, GetProportionalScaledValue( 2 ), GetTall() );
	}
};

class CRadarOptions : public vgui2::PropertyPage
{
	DECLARE_CLASS_SIMPLE( CRadarOptions, vgui2::PropertyPage );
public:
	CRadarOptions( vgui2::Panel* parent )
		: BaseClass( parent, "RadarOptions", true )
	{
		m_previewTitle = new vgui2::Label( this, "RadarPreviewTitle", "#CS16_RadarPreview" );
		m_previewTitle->SetPaintBackgroundEnabled( false );
		m_previewTitle->SetContentAlignment( vgui2::Label::a_center );
		m_randomize = new vgui2::Button( this, "RadarRandomize", "#CS16_RandomizeAppearance" );
		m_randomize->SetCommand( "RadarRandomize" );
		m_randomize->SetContentAlignment( vgui2::Label::a_center );
		m_randomize->AddActionSignalTarget( this );
		m_defaults = new vgui2::Button( this, "RadarDefaults", "#CS16_RadarDefaults" );
		m_defaults->SetCommand( "RadarDefaults" );
		m_defaults->SetContentAlignment( vgui2::Label::a_center );
		m_defaults->AddActionSignalTarget( this );
		m_controls = new vgui2::Panel( this, "RadarControls" );
		m_controls->SetPaintBackgroundEnabled( false );
		m_scroll = new vgui2::ScrollBar( this, "RadarScroll", true );
		m_scroll->AddActionSignalTarget( this );
		const char* headings[] = { "#CS16_RadarGeneral", "#CS16_RadarAppearance", "#CS16_RadarMarkers" };
		for ( int i = 0; i < 3; ++i )
		{
			m_headings[i] = new CRadarHeading( m_controls, nullptr, headings[i] );
			m_headings[i]->SetPaintBackgroundEnabled( false );
			m_headings[i]->SetTextInset( GetProportionalScaledValue( 9 ), 0 );
		}
		for ( auto& setting : m_settings )
		{
			setting.value = new vgui2::Label( m_controls, nullptr, "" );
			setting.value->SetContentAlignment( vgui2::Label::a_center );
			setting.label = new vgui2::Label( m_controls, nullptr, setting.title );
			setting.label->SetPaintBackgroundEnabled( false );
			setting.value->SetPaintBackgroundEnabled( false );
			setting.slider = new vgui2::Slider( m_controls, setting.cvar );
			setting.slider->SetRange( setting.minimum, setting.maximum );
			setting.slider->SetNumTicks( 8 );
			setting.slider->AddActionSignalTarget( this );
		}
		m_showCone = new vgui2::CheckButton( m_controls, "RadarCone", "#CS16_RadarCone" );
		m_showCone->AddActionSignalTarget( this );
		for ( auto& setting : m_colors )
		{
			setting.label = new vgui2::Label( m_controls, nullptr, setting.title );
			setting.label->SetPaintBackgroundEnabled( false );
			setting.button = new vgui2::Button( m_controls, nullptr, "#CS16_RadarChooseColor" );
			setting.button->SetCommand( setting.cvar );
			setting.button->AddActionSignalTarget( this );
		}
		OnResetData();
	}

	void OnResetData() override
	{
		for ( auto& setting : m_settings )
		{
			const int value = engine->pfnGetCvarPointer( setting.cvar ) ?
				static_cast<int>( engine->pfnGetCvarFloat( const_cast<char*>( setting.cvar ) ) ) : setting.initial;
			setting.slider->SetValue( value, false );
			setting.saved = setting.slider->GetValue();
		}
		m_coneSaved = engine->pfnGetCvarFloat( "cl_radar_cone" ) != 0;
		m_showCone->SetSelected( m_coneSaved );
		for ( auto& setting : m_colors )
		{
			setting.saved = engine->pfnGetCvarPointer( setting.cvar ) ?
				SimpleRadar::ColorFromValue( engine->pfnGetCvarFloat( const_cast<char*>( setting.cvar ) ) ) : setting.initial;
			setting.draft = setting.saved;
		}
		UpdatePreview();
	}

	void OnApplyChanges() override
	{
		for ( auto& setting : m_settings )
		{
			const int value = setting.slider->GetValue();
			if ( value != setting.saved )
			{
				engine->Cvar_SetValue( const_cast<char*>( setting.cvar ), static_cast<float>( value ) );
				setting.saved = value;
			}
		}
		if ( m_showCone->IsSelected() != m_coneSaved )
		{
			m_coneSaved = m_showCone->IsSelected();
			engine->Cvar_SetValue( "cl_radar_cone", m_coneSaved ? 1.0f : 0.0f );
		}
		for ( auto& setting : m_colors )
		{
			const auto color = setting.draft;
			if ( color.Packed() != setting.saved.Packed() )
			{
				engine->Cvar_SetValue( const_cast<char*>( setting.cvar ), static_cast<float>( color.Packed() ) );
				setting.saved = color;
			}
			setting.draft = setting.saved;
		}
	}

	void PerformLayout() override
	{
		BaseClass::PerformLayout();
		const int margin = GetProportionalScaledValue( 16 );
		const int gap = GetProportionalScaledValue( 12 );
		const int rowHeight = GetProportionalScaledValue( 24 );
		const int headingHeight = GetProportionalScaledValue( 21 );
		const int sectionGap = GetProportionalScaledValue( 6 );
		const int side = PreviewSide();
		const int controlsX = margin + side + gap;
		const int viewportHeight = (std::max)( 1, GetTall() - 2 * margin );
		const int scrollWidth = GetProportionalScaledValue( 16 );
		const int controlsWidth = (std::max)( 1, GetWide() - controlsX - scrollWidth - 2 * margin );
		m_controls->SetBounds( controlsX, margin, controlsWidth, viewportHeight );
		m_scroll->SetBounds( GetWide() - margin - scrollWidth, margin, scrollWidth, viewportHeight );
		const int contentHeight = rowHeight * ( ARRAYSIZE( m_settings ) + ARRAYSIZE( m_colors ) + 1 )
			+ headingHeight * ARRAYSIZE( m_headings ) + 2 * sectionGap;
		m_scroll->SetRange( 0, contentHeight );
		m_scroll->SetRangeWindow( viewportHeight );
		m_scroll->SetButtonPressedScrollValue( rowHeight );
		m_scroll->SetVisible( contentHeight > viewportHeight );

		const int valueWidth = GetProportionalScaledValue( 48 );
		const int labelWidth = GetProportionalScaledValue( 108 );
		const int sliderX = labelWidth + margin;
		const int valueX = controlsWidth - valueWidth;
		int y = -m_scroll->GetValue();
		const auto sliderRow = [&]( const Setting& setting )
		{
			setting.label->SetBounds( 0, y, labelWidth, rowHeight );
			setting.slider->SetBounds( sliderX, y + 1, (std::max)( 1, valueX - margin - sliderX ), rowHeight - 2 );
			setting.value->SetBounds( valueX, y + 2, valueWidth, rowHeight - 4 );
			y += rowHeight;
		};
		const auto colorRow = [&]( const ColorSetting& setting )
		{
			setting.label->SetBounds( 0, y, labelWidth + margin, rowHeight );
			setting.button->SetBounds( sliderX, y + 3, GetProportionalScaledValue( 88 ), rowHeight - 6 );
			y += rowHeight;
		};
		const auto heading = [&]( int index )
		{
			m_headings[index]->SetBounds( 0, y, controlsWidth, headingHeight );
			y += headingHeight;
		};
		heading( 0 );
		for ( int i = 0; i < 3; ++i )
			sliderRow( m_settings[i] );
		y += sectionGap;
		heading( 1 );
		m_showCone->SetBounds( 0, y, controlsWidth, rowHeight );
		y += rowHeight;
		sliderRow( m_settings[3] );
		for ( int i = 0; i < 3; ++i )
			colorRow( m_colors[i] );
		y += sectionGap;
		heading( 2 );
		for ( int i = 4; i < 7; ++i )
			sliderRow( m_settings[i] );
		for ( int i = 3; i < 7; ++i )
			colorRow( m_colors[i] );
		const int buttonY = margin + side + rowHeight + GetProportionalScaledValue( 8 );
		m_previewTitle->SetBounds( margin, margin + side, side, rowHeight );
		m_randomize->SetBounds( margin, buttonY, side, rowHeight );
		m_defaults->SetBounds( margin, buttonY + rowHeight + GetProportionalScaledValue( 4 ), side, rowHeight );
	}

	void OnMouseWheeled( int delta ) override
	{
		m_scroll->SetValue( m_scroll->GetValue() - delta * GetProportionalScaledValue( 58 ) );
	}

	void PaintBackground() override
	{
		BaseClass::PaintBackground();
		auto* surface = vgui2::surface();
		const int margin = GetProportionalScaledValue( 16 );
		const int side = PreviewSide();
		const int contentInset = GetProportionalScaledValue( 8 );
		auto* scheme = vgui2::scheme()->GetIScheme( GetScheme() );
		if ( auto* border = scheme->GetBorder( "ButtonDepressedBorder" ) )
			border->Paint( contentInset, contentInset, GetWide() - contentInset, GetTall() - contentInset );
		surface->DrawSetColor( 109, 121, 100, 255 );
		surface->DrawOutlinedRect( margin, margin, margin + side, margin + side );
		surface->DrawSetColor( 30, 39, 37, 255 );
		surface->DrawFilledRect( margin + 1, margin + 1, margin + side - 1, margin + side - 1 );
		if ( auto* scene = vgui2::scheme()->GetImage( "gfx/vgui/radar_preview", true ) )
		{
			scene->SetColor( Color( 255, 255, 255, 255 ) );
			scene->SetPos( margin + 1, margin + 1 );
			scene->SetSize( side - 2, side - 2 );
			scene->Paint();
		}
		int controlsX, controlsY, controlsWide, controlsTall;
		m_controls->GetBounds( controlsX, controlsY, controlsWide, controlsTall );
		for ( auto* heading : m_headings )
		{
			int x, y, wide, tall;
			heading->GetBounds( x, y, wide, tall );
			const int top = ( std::max )( y, 0 );
			const int bottom = ( std::min )( y + tall, controlsTall );
			if ( bottom <= top )
				continue;
			const int screenTop = controlsY + top;
			const int screenBottom = controlsY + bottom;
			surface->DrawSetColor( GameUIPalette::kFieldBackground );
			surface->DrawFilledRect( controlsX, screenTop, controlsX + controlsWide, screenBottom );
			surface->DrawSetColor( kRadarHeadingAccent );
			surface->DrawFilledRect( controlsX, screenTop, controlsX + GetProportionalScaledValue( 2 ), screenBottom );
		}
		for ( const auto& setting : m_settings )
		{
			int x, y, wide, tall;
			setting.value->GetBounds( x, y, wide, tall );
			if ( y < 0 || y + tall > controlsTall )
				continue;
			x += controlsX;
			y += controlsY;
			surface->DrawSetColor( GameUIPalette::kFieldBackground );
			surface->DrawFilledRect( x, y, x + wide, y + tall );
			surface->DrawSetColor( 109, 121, 100, 255 );
			surface->DrawOutlinedRect( x, y, x + wide, y + tall );
		}
		for ( const auto& setting : m_colors )
		{
			int x, y, wide, tall;
			setting.button->GetBounds( x, y, wide, tall );
			if ( y < 0 || y + tall > controlsTall )
				continue;
			x += controlsX;
			y += controlsY;
			x = controlsX + controlsWide - GetProportionalScaledValue( 48 );
			const auto color = setting.draft;
			surface->DrawSetColor( color.r, color.g, color.b, 255 );
			surface->DrawFilledRect( x, y, controlsX + controlsWide, y + tall );
			surface->DrawSetColor( 109, 121, 100, 255 );
			surface->DrawOutlinedRect( x, y, controlsX + controlsWide, y + tall );
		}
		const auto& size = m_settings[0];
		const int radiusPercent = 32 + 14 * ( size.slider->GetValue() - size.minimum ) / ( size.maximum - size.minimum );
		const int radius = side * radiusPercent / 100;
		if ( radius < 5 )
			return;
		const int x = margin + side / 2, y = x;
		const auto rect = [surface]( int x, int y, int w, int h, int r, int g, int b, int a )
		{
			surface->DrawSetColor( r, g, b, a );
			surface->DrawFilledRect( x, y, x + w, y + h );
		};
		const int coneAlpha = ( m_showCone->IsSelected() || m_editingCone ) ? m_settings[3].slider->GetValue() : 0;
		SimpleRadar::DrawBackground( rect, x, y, radius, m_settings[1].slider->GetValue(),
			m_colors[0].draft, m_colors[1].draft, m_colors[2].draft, coneAlpha );
		const int range = m_settings[2].slider->GetValue();
		const int spread = ( radius - 7 ) * 850 / (std::max)( range, 950 );
		const int dot = SimpleRadar::ScaleMarker( (std::max)( 3, radius / 20 ), m_settings[4].slider->GetValue() );
		const int self = SimpleRadar::ScaleMarker( (std::max)( 4, radius / 11 ), m_settings[5].slider->GetValue() );
		const int edge = SimpleRadar::ScaleMarker( (std::max)( 4, radius / 20 + 1 ), m_settings[6].slider->GetValue() );
		const auto ct = m_colors[4].draft, enemy = m_colors[5].draft;
		SimpleRadar::DrawMarker( rect, x - spread / 2, y - spread, dot, ct.r, ct.g, ct.b );
		SimpleRadar::DrawEdgeArrow( rect, x + radius - edge - 3, y, edge, 1.0f, 0.0f, m_colors[3].draft );
		SimpleRadar::DrawMarker( rect, x - spread / 3, y + spread, dot, enemy.r, enemy.g, enemy.b );
		SimpleRadar::DrawLocalPlayer( rect, x, y, self, m_colors[6].draft );
	}

private:
	struct ColorSetting
	{
		const char* cvar;
		const char* title;
		SimpleRadar::Rgb initial;
		SimpleRadar::Rgb saved{}, draft{};
		vgui2::Label* label = nullptr;
		vgui2::Button* button = nullptr;
	};

	int PreviewSide()
	{
		return (std::min)( GetProportionalScaledValue( 150 ), GetWide() / 3 );
	}

	void UpdatePreview()
	{
		const int size = m_settings[0].slider->GetValue();
		const int opacity = ( m_settings[1].slider->GetValue() * 100 + 127 ) / 255;
		const int range = m_settings[2].slider->GetValue();
		char text[24];
		std::snprintf( text, sizeof( text ), "%d%%", ( size * 100 + SimpleRadar::Size / 2 ) / SimpleRadar::Size );
		m_settings[0].value->SetText( text );
		std::snprintf( text, sizeof( text ), "%d%%", opacity );
		m_settings[1].value->SetText( text );
		std::snprintf( text, sizeof( text ), "%d", range );
		m_settings[2].value->SetText( text );
		std::snprintf( text, sizeof( text ), "%d%%", ( m_settings[3].slider->GetValue() * 100 + 127 ) / 255 );
		m_settings[3].value->SetText( text );
		for ( int i = 4; i < 7; ++i )
		{
			std::snprintf( text, sizeof( text ), "%d%%", m_settings[i].slider->GetValue() );
			m_settings[i].value->SetText( text );
		}
		Repaint();
	}

	void RandomizeAppearance()
	{
		// Keep the three marker roles visually distinct and the background subdued.
		constexpr SimpleRadar::Rgb cool[] = { { 70, 202, 247 }, { 95, 245, 215 }, { 140, 184, 255 } };
		constexpr SimpleRadar::Rgb warm[] = { { 253, 94, 112 }, { 255, 127, 78 }, { 250, 112, 188 } };
		constexpr SimpleRadar::Rgb arrow[] = { { 255, 185, 64 }, { 250, 216, 97 }, { 247, 174, 112 } };
		const auto team = cool[RandomCustomizationValue( 0, ARRAYSIZE( cool ) - 1 )];
		const auto enemy = warm[RandomCustomizationValue( 0, ARRAYSIZE( warm ) - 1 )];
		m_colors[0].draft = { team.r / 5, team.g / 6, team.b / 6 };
		m_colors[1].draft = { ( team.r + 180 ) / 2, ( team.g + 180 ) / 2, ( team.b + 180 ) / 2 };
		m_colors[2].draft = team;
		m_colors[3].draft = arrow[RandomCustomizationValue( 0, ARRAYSIZE( arrow ) - 1 )];
		m_colors[4].draft = team;
		m_colors[5].draft = enemy;
		m_colors[6].draft = { 250, RandomCustomizationValue( 235, 250 ), RandomCustomizationValue( 200, 250 ) };
		constexpr int ranges[][2] = { { 108, 174 }, { 124, 210 }, { 1450, 3000 }, { 35, 112 },
			{ 82, 139 }, { 85, 143 }, { 85, 140 } };
		for ( int i = 0; i < ARRAYSIZE( m_settings ); ++i )
			m_settings[i].slider->SetValue( RandomCustomizationValue( ranges[i][0], ranges[i][1] ), false );
		m_showCone->SetSelected( RandomCustomizationValue( 0, 1 ) != 0 );
		OnSliderMoved();
	}

	void OnCommand( const char* command ) override
	{
		if ( !strcmp( command, "RadarRandomize" ) )
		{
			RandomizeAppearance();
			return;
		}
		for ( auto& setting : m_colors )
		{
			if ( strcmp( command, setting.cvar ) )
				continue;
			m_editingCone = &setting == &m_colors[2];
			const auto original = setting.draft;
			auto* dialog = new CRadarColorPicker( this, setting.title, original, setting.initial,
				[this, target = &setting, original]( SimpleRadar::Rgb color, bool closed )
				{
					target->draft = color;
					if ( closed )
					{
						m_editingCone = false;
						if ( color.Packed() != original.Packed() )
							PostActionSignal( new KeyValues( "ApplyButtonEnable" ) );
					}
					Repaint();
				} );
			dialog->OpenBeside( this, PreviewSide() + GetProportionalScaledValue( 8 ) );
			return;
		}
		if ( strcmp( command, "RadarDefaults" ) )
		{
			BaseClass::OnCommand( command );
			return;
		}
		if ( !IsVisible() )
			return;
		for ( auto& setting : m_settings )
			setting.slider->SetValue( setting.initial, false );
		m_showCone->SetSelected( false );
		for ( auto& setting : m_colors )
			setting.draft = setting.initial;
		OnSliderMoved();
	}

	MESSAGE_FUNC( OnSliderMoved, "SliderMoved" )
	{
		UpdatePreview();
		PostActionSignal( new KeyValues( "ApplyButtonEnable" ) );
	}

	MESSAGE_FUNC( OnConeChanged, "CheckButtonChecked" ) { OnSliderMoved(); }

	MESSAGE_FUNC( OnScrollMoved, "ScrollBarSliderMoved" ) { InvalidateLayout( false, false ); Repaint(); }

	vgui2::Panel* m_controls;
	vgui2::ScrollBar* m_scroll;
	vgui2::Label* m_headings[3]{};
	vgui2::Label* m_previewTitle;
	vgui2::Button* m_randomize;
	vgui2::Button* m_defaults;
	vgui2::CheckButton* m_showCone;
	bool m_coneSaved = false;
	bool m_editingCone = false;
	ColorSetting m_colors[7] = {
		{ "cl_radar_background", "#CS16_RadarBackgroundRGB", SimpleRadar::Background },
		{ "cl_radar_outline", "#CS16_RadarOutlineRGB", SimpleRadar::Outline },
		{ "cl_radar_cone_color", "#CS16_RadarConeRGB", SimpleRadar::Cone },
		{ "cl_radar_team_t", "#CS16_RadarTColor", SimpleRadar::Terrorist },
		{ "cl_radar_team_ct", "#CS16_RadarCTColor", SimpleRadar::CounterTerrorist },
		{ "cl_radar_enemy", "#CS16_RadarEnemyColor", SimpleRadar::Enemy },
		{ "cl_radar_self", "#CS16_RadarSelfColor", SimpleRadar::Self },
	};

	struct Setting
	{
		const char* cvar;
		const char* title;
		int minimum, maximum, initial;
		int saved = 0;
		vgui2::Label* label = nullptr;
		vgui2::Label* value = nullptr;
		vgui2::Slider* slider = nullptr;
	};
	Setting m_settings[7] = {
		{ "cl_radar_size", "#CS16_RadarSize", 90, 190, SimpleRadar::Size },
		{ "cl_radar_opacity", "#CS16_RadarOpacity", 60, 255, SimpleRadar::Opacity },
		{ "cl_radar_range", "#CS16_RadarRange", 768, 4096, SimpleRadar::Range },
		{ "cl_radar_cone_alpha", "#CS16_RadarConeOpacity", 0, 160, SimpleRadar::ConeOpacity },
		{ "cl_radar_marker_scale", "#CS16_RadarMarkerSize", 60, 160, SimpleRadar::DefaultScale },
		{ "cl_radar_arrow_scale", "#CS16_RadarSelfSize", 60, 160, SimpleRadar::DefaultScale },
		{ "cl_radar_edge_scale", "#CS16_RadarEdgeSize", 60, 160, SimpleRadar::DefaultScale },
	};

};

class CPrecisionCrosshairSlider : public vgui2::Slider
{
	DECLARE_CLASS_SIMPLE( CPrecisionCrosshairSlider, vgui2::Slider );
public:
	using BaseClass::BaseClass;

	void OnKeyCodeTyped( vgui2::KeyCode code ) override
	{
		if ( code == vgui2::KEY_LEFT || code == vgui2::KEY_RIGHT )
			SetValue( GetValue() + ( code == vgui2::KEY_LEFT ? -1 : 1 ), true );
		else
			BaseClass::OnKeyCodeTyped( code );
	}
};

class CCrosshairOptions : public vgui2::PropertyPage
{
	DECLARE_CLASS_SIMPLE( CCrosshairOptions, vgui2::PropertyPage );
public:
	explicit CCrosshairOptions( vgui2::Panel* parent ) : BaseClass( parent, "CrosshairOptions", true )
	{
		m_preview = new vgui2::Label( this, "PreviewTitle", "#CS16_RadarPreview" );
		m_preview->SetContentAlignment( vgui2::Label::a_center );
		m_preview->SetPaintBackgroundEnabled( false );
		m_testSpread = new vgui2::CheckButton( this, "TestSpread", "#CS16_CrosshairTestSpread" );
		m_randomize = new vgui2::Button( this, "CrosshairRandomize", "#CS16_RandomizeAppearance" );
		m_randomize->SetCommand( "CrosshairRandomize" );
		m_randomize->SetContentAlignment( vgui2::Label::a_center );
		m_randomize->AddActionSignalTarget( this );
		m_defaults = new vgui2::Button( this, "CrosshairDefaults", "#CS16_RadarDefaults" );
		m_defaults->SetCommand( "CrosshairDefaults" );
		m_defaults->SetContentAlignment( vgui2::Label::a_center );
		m_defaults->AddActionSignalTarget( this );
		m_precisionHint = new vgui2::Label( this, "PrecisionHint", "#CS16_CrosshairPrecisionHint" );
		m_precisionHint->SetPaintBackgroundEnabled( false );
		m_precisionHint->SetContentAlignment( vgui2::Label::a_center );
		m_controls = new vgui2::Panel( this, "CrosshairControls" );
		m_controls->SetPaintBackgroundEnabled( false );
		m_scroll = new vgui2::ScrollBar( this, "CrosshairScroll", true );
		m_scroll->AddActionSignalTarget( this );

		const char* sections[] = { "#CS16_CrosshairGeometry", "#CS16_RadarAppearance", "#CS16_CrosshairBehavior" };
		for ( int i = 0; i < ARRAYSIZE( sections ); ++i )
		{
			m_headings[i] = new CRadarHeading( m_controls, nullptr, sections[i] );
			m_headings[i]->SetPaintBackgroundEnabled( false );
			m_headings[i]->SetTextInset( GetProportionalScaledValue( 9 ), 0 );
		}
		m_sizeLabel = CreateLabel( "#CS16_CrosshairBaseSize" );
		m_size = new vgui2::ComboBox( m_controls, "Size", 4, false );
		for ( const char* label : { "#GameUI_Auto", "#GameUI_Small", "#GameUI_Medium", "#GameUI_Large" } )
			m_size->AddItem( label, nullptr );
		m_shape = new vgui2::ComboBox( m_controls, "Shape", 6, false );
		for ( const char* label : { "#CS16_CrosshairClassic", "#CS16_CrosshairT", "#CS16_CrosshairX",
			"#CS16_CrosshairDotOnly", "#CS16_CrosshairCircle", "#CS16_CrosshairBrackets" } )
			m_shape->AddItem( label, nullptr );
		for ( int i = 0; i < SimpleCrosshair::Count; ++i )
		{
			const auto& info = SimpleCrosshair::Settings[i];
			auto& row = m_rows[i];
			row.label = CreateLabel( info.label );
			if ( i == SimpleCrosshair::Shape )
				continue;
			row.slider = new CPrecisionCrosshairSlider( m_controls, info.cvar );
			row.slider->SetRange( info.minimum * SimpleCrosshair::StepsPerUnit, info.maximum * SimpleCrosshair::StepsPerUnit );
			row.slider->SetNumTicks( 8 );
			row.slider->AddActionSignalTarget( this );
			row.value = CreateLabel( "" );
			row.value->SetContentAlignment( vgui2::Label::a_center );
		}
		for ( auto& color : m_colors )
		{
			color.label = CreateLabel( color.title );
			color.button = new vgui2::Button( m_controls, nullptr, "#CS16_RadarChooseColor" );
			color.button->SetCommand( color.cvar );
			color.button->AddActionSignalTarget( this );
		}
		m_translucent = CreateCheck( "#GameUI_Translucent" );
		m_dynamic = CreateCheck( "#CS16_CrosshairDynamic" );
		m_observer = CreateCheck( "#CS16_CrosshairObserver" );
		m_size->AddActionSignalTarget( this );
		m_shape->AddActionSignalTarget( this );
		OnResetData();
	}

	void OnResetData() override
	{
		m_savedSize = 0;
		const char* size = engine->pfnGetCvarString( "cl_crosshair_size" );
		for ( int i = 1; size && i < ARRAYSIZE( m_sizes ); ++i )
		{
			if ( ( size[0] == '0' + i && !size[1] ) || !stricmp( size, m_sizes[i] ) )
				m_savedSize = i;
		}
		m_size->ActivateItemByRow( m_savedSize );
		for ( int i = 0; i < SimpleCrosshair::Count; ++i )
		{
			const auto& info = SimpleCrosshair::Settings[i];
			const auto* cvar = engine->pfnGetCvarPointer( info.cvar );
			const float value = cvar ? engine->pfnGetCvarFloat( const_cast<char*>( info.cvar ) ) : static_cast<float>( info.initial );
			const float valid = std::isfinite( value ) ? ( std::clamp )( value,
				static_cast<float>( info.minimum ), static_cast<float>( info.maximum ) ) : static_cast<float>( info.initial );
			const int steps = i == SimpleCrosshair::Shape ? 1 : SimpleCrosshair::StepsPerUnit;
			m_savedStyle[i] = static_cast<int>( std::lround( valid * steps ) );
			SetStyleValue( i, m_savedStyle[i] );
		}
		for ( auto& color : m_colors )
		{
			color.saved = color.initial;
			const char* value = engine->pfnGetCvarString( const_cast<char*>( color.cvar ) );
			int r, g, b;
			if ( value && sscanf( value, "%d %d %d", &r, &g, &b ) == 3 )
				color.saved = { ( std::clamp )( r, 0, 255 ), ( std::clamp )( g, 0, 255 ), ( std::clamp )( b, 0, 255 ) };
			color.draft = color.saved;
		}
		m_savedTranslucent = engine->pfnGetCvarFloat( "cl_crosshair_translucent" ) != 0;
		m_savedDynamic = engine->pfnGetCvarFloat( "cl_dynamiccrosshair" ) != 0;
		m_savedObserver = engine->pfnGetCvarFloat( "cl_observercrosshair" ) != 0;
		m_translucent->SetSelected( m_savedTranslucent );
		m_dynamic->SetSelected( m_savedDynamic );
		m_observer->SetSelected( m_savedObserver );
		RefreshValues();
	}

	void OnApplyChanges() override
	{
		const int size = m_size->GetActiveItem();
		if ( size >= 0 && size < ARRAYSIZE( m_sizes ) && size != m_savedSize )
			engine->Cvar_Set( "cl_crosshair_size", const_cast<char*>( m_sizes[size] ) );
		for ( int i = 0; i < SimpleCrosshair::Count; ++i )
		{
			const int value = StyleValue( i );
			if ( value != m_savedStyle[i] )
				engine->Cvar_SetValue( const_cast<char*>( SimpleCrosshair::Settings[i].cvar ), RenderValue( i ) );
		}
		for ( const auto& color : m_colors )
		{
			if ( color.draft.Packed() == color.saved.Packed() )
				continue;
			char value[16];
			snprintf( value, sizeof( value ), "%d %d %d", color.draft.r, color.draft.g, color.draft.b );
			engine->Cvar_Set( const_cast<char*>( color.cvar ), value );
		}
		if ( m_translucent->IsSelected() != m_savedTranslucent )
			engine->Cvar_SetValue( "cl_crosshair_translucent", m_translucent->IsSelected() );
		if ( m_dynamic->IsSelected() != m_savedDynamic )
			engine->Cvar_SetValue( "cl_dynamiccrosshair", m_dynamic->IsSelected() );
		if ( m_observer->IsSelected() != m_savedObserver )
			engine->Cvar_SetValue( "cl_observercrosshair", m_observer->IsSelected() );
		OnResetData();
	}

	void PerformLayout() override
	{
		BaseClass::PerformLayout();
		const int margin = GetProportionalScaledValue( 16 );
		const int rowHeight = GetProportionalScaledValue( 24 );
		const int headingHeight = GetProportionalScaledValue( 21 );
		const int gap = GetProportionalScaledValue( 8 );
		const int side = PreviewSide();
		const int start = margin + side + GetProportionalScaledValue( 12 );
		const int scrollWide = GetProportionalScaledValue( 16 );
		const int wide = ( std::max )( 1, GetWide() - start - margin - scrollWide - gap );
		const int tall = ( std::max )( 1, GetTall() - 2 * margin );
		m_preview->SetBounds( margin, margin + side, side, rowHeight );
		m_testSpread->SetBounds( margin, margin + side + rowHeight, side, rowHeight );
		m_randomize->SetBounds( margin, margin + side + 2 * rowHeight + gap, side, rowHeight );
		const int defaultsY = margin + side + 3 * rowHeight + gap + GetProportionalScaledValue( 4 );
		m_defaults->SetBounds( margin, defaultsY, side, rowHeight );
		m_precisionHint->SetBounds( margin, defaultsY + rowHeight, side, rowHeight );
		m_controls->SetBounds( start, margin, wide, tall );
		m_scroll->SetBounds( GetWide() - margin - scrollWide, margin, scrollWide, tall );
		const int rows = SimpleCrosshair::Count + 1 + ARRAYSIZE( m_colors ) + 3;
		m_scroll->SetRange( 0, rows * rowHeight + ARRAYSIZE( m_headings ) * headingHeight + 2 * gap );
		m_scroll->SetRangeWindow( tall );
		m_scroll->SetButtonPressedScrollValue( rowHeight );
		const int labelWide = ( std::min )( GetProportionalScaledValue( 132 ), wide / 2 );
		const int valueWide = ( std::min )( GetProportionalScaledValue( 42 ), wide / 4 );
		const int valueX = wide - valueWide;
		int y = -m_scroll->GetValue();
		const auto heading = [&]( int index )
		{
			m_headings[index]->SetBounds( 0, y, wide, headingHeight );
			y += headingHeight;
		};
		const auto combo = [&]( vgui2::Label* label, vgui2::ComboBox* control )
		{
			label->SetBounds( 0, y, labelWide, rowHeight );
			control->SetBounds( labelWide, y + 1, wide - labelWide, rowHeight - 2 );
			y += rowHeight;
		};
		const auto slider = [&]( SimpleCrosshair::Setting setting )
		{
			const auto& row = m_rows[setting];
			row.label->SetBounds( 0, y, labelWide, rowHeight );
			row.slider->SetBounds( labelWide, y + 1, ( std::max )( 1, valueX - labelWide - gap ), rowHeight - 2 );
			row.value->SetBounds( valueX, y + 2, valueWide, rowHeight - 4 );
			y += rowHeight;
		};
		const auto check = [&]( vgui2::CheckButton* control )
		{
			control->SetBounds( 0, y, wide, rowHeight );
			y += rowHeight;
		};
		heading( 0 );
		combo( m_rows[SimpleCrosshair::Shape].label, m_shape );
		combo( m_sizeLabel, m_size );
		for ( auto setting : { SimpleCrosshair::Length, SimpleCrosshair::Gap, SimpleCrosshair::Thickness,
			SimpleCrosshair::Horizontal, SimpleCrosshair::Vertical, SimpleCrosshair::Dot, SimpleCrosshair::Ring } )
			slider( setting );
		y += gap;
		heading( 1 );
		for ( const auto& color : m_colors )
		{
			color.label->SetBounds( 0, y, labelWide, rowHeight );
			color.button->SetBounds( labelWide, y + 2, ( std::max )( 1, valueX - labelWide - gap ), rowHeight - 4 );
			y += rowHeight;
		}
		for ( auto setting : { SimpleCrosshair::Opacity, SimpleCrosshair::Outline, SimpleCrosshair::OutlineOpacity } )
			slider( setting );
		check( m_translucent );
		y += gap;
		heading( 2 );
		check( m_dynamic );
		slider( SimpleCrosshair::Spread );
		check( m_observer );
	}

	void OnThink() override
	{
		BaseClass::OnThink();
		if ( m_testSpread->IsSelected() )
			Repaint();
	}

	void OnMouseWheeled( int delta ) override
	{
		m_scroll->SetValue( m_scroll->GetValue() - delta * GetProportionalScaledValue( 48 ) );
	}

	void OnCommand( const char* command ) override
	{
		if ( !strcmp( command, "CrosshairRandomize" ) )
		{
			RandomizeAppearance();
			return;
		}
		for ( auto& color : m_colors )
		{
			if ( strcmp( command, color.cvar ) )
				continue;
			auto* picker = new CRadarColorPicker( this, color.title, color.draft, color.initial,
				[this, target = &color]( SimpleRadar::Rgb rgb, bool closed )
				{
					target->draft = rgb;
					if ( closed )
						NotifyChanged();
					Repaint();
				} );
			picker->OpenBeside( this, PreviewSide() + GetProportionalScaledValue( 8 ) );
			return;
		}
		if ( strcmp( command, "CrosshairDefaults" ) )
		{
			BaseClass::OnCommand( command );
			return;
		}
		m_size->ActivateItemByRow( 0 );
		for ( int i = 0; i < SimpleCrosshair::Count; ++i )
			SetStyleValue( i, SimpleCrosshair::Settings[i].initial * ( i == SimpleCrosshair::Shape ? 1 : SimpleCrosshair::StepsPerUnit ) );
		for ( auto& color : m_colors )
			color.draft = color.initial;
		m_translucent->SetSelected( true );
		m_dynamic->SetSelected( true );
		m_observer->SetSelected( true );
		NotifyChanged();
	}

	void PaintBackground() override
	{
		BaseClass::PaintBackground();
		auto* surface = vgui2::surface();
		const int margin = GetProportionalScaledValue( 16 );
		const int side = PreviewSide();
		const int inset = GetProportionalScaledValue( 8 );
		auto* scheme = vgui2::scheme()->GetIScheme( GetScheme() );
		if ( auto* border = scheme->GetBorder( "ButtonDepressedBorder" ) )
			border->Paint( inset, inset, GetWide() - inset, GetTall() - inset );
		int controlX, controlY, controlWide, controlTall;
		m_controls->GetBounds( controlX, controlY, controlWide, controlTall );
		const auto paintRow = [&]( vgui2::Panel* panel, int left, int right, Color color )
		{
			int x, y, wide, tall;
			panel->GetBounds( x, y, wide, tall );
			const int top = ( std::max )( 0, y );
			const int bottom = ( std::min )( controlTall, y + tall );
			if ( top < bottom )
			{
				surface->DrawSetColor( color );
				surface->DrawFilledRect( controlX + left, controlY + top, controlX + right, controlY + bottom );
			}
		};
		for ( auto* heading : m_headings )
		{
			paintRow( heading, 0, controlWide, GameUIPalette::kFieldBackground );
			paintRow( heading, 0, GetProportionalScaledValue( 2 ), kRadarHeadingAccent );
		}
		for ( const auto& row : m_rows )
		{
			if ( row.value )
				paintRow( row.value, controlWide - row.value->GetWide(), controlWide, GameUIPalette::kFieldBackground );
		}
		for ( const auto& color : m_colors )
			paintRow( color.button, controlWide - m_rows[SimpleCrosshair::Opacity].value->GetWide(), controlWide,
				Color( color.draft.r, color.draft.g, color.draft.b, 255 ) );
		surface->DrawSetColor( 109, 121, 100, 255 );
		surface->DrawOutlinedRect( margin, margin, margin + side, margin + side );
		surface->DrawSetColor( GameUIPalette::kFieldBackground );
		surface->DrawFilledRect( margin + 1, margin + 1, margin + side - 1, margin + side - 1 );
		if ( auto* scene = vgui2::scheme()->GetImage( "gfx/vgui/radar_preview", true ) )
		{
			scene->SetColor( Color( 255, 255, 255, 255 ) );
			scene->SetPos( margin + 1, margin + 1 );
			scene->SetSize( side - 2, side - 2 );
			scene->Paint();
		}
		SimpleCrosshair::Style style;
		for ( int i = 0; i < SimpleCrosshair::Count; ++i )
			style.values[i] = RenderValue( i );
		style.outlineColor = m_colors[1].draft;
		int screenWide, screenTall;
		surface->GetScreenSize( screenWide, screenTall );
		const int scaleBase = SimpleCrosshair::ScaleBase( m_size->GetActiveItem(), screenWide );
		const float scale = ( std::min )( side / 128.0f, screenWide / 640.0f ) * 640.0f / scaleBase;
		const float phase = ( vgui2::system()->GetTimeMillis() % 1200 ) / 1200.0f;
		const float pulse = m_testSpread->IsSelected() ? 1.0f - phase : 0.0f;
		const float baseGap = 4;
		const float liveGap = baseGap + pulse * ( m_dynamic->IsSelected() ? 9 : 5 );
		const int center = margin + side / 2;
		const auto fill = [&]( int x, int y, int w, int h, SimpleRadar::Rgb color, int alpha, bool )
		{
			const int left = ( std::max )( margin + 1, x );
			const int top = ( std::max )( margin + 1, y );
			const int right = ( std::min )( margin + side - 1, x + w );
			const int bottom = ( std::min )( margin + side - 1, y + h );
			if ( left < right && top < bottom )
			{
				surface->DrawSetColor( color.r, color.g, color.b, alpha );
				surface->DrawFilledRect( left, top, right, bottom );
			}
		};
		SimpleCrosshair::Draw( fill, center, center, scale, baseGap, liveGap, 5 + static_cast<int>( pulse * 3 ),
			m_translucent->IsSelected() ? 180 : 255, m_colors[0].draft, style );
	}

private:
	void RandomizeAppearance()
	{
		using namespace SimpleCrosshair;
		const int shapeCount = Settings[Shape].maximum + 1;
		const int shape = ( StyleValue( Shape ) + RandomCustomizationValue( 1, shapeCount - 1 ) ) % shapeCount;
		SetStyleValue( Shape, shape );
		m_size->ActivateItemByRow( RandomCustomizationValue( 0, ARRAYSIZE( m_sizes ) - 1 ) );
		const auto randomize = [&]( Setting setting, int minimum, int maximum )
		{
			SetStyleValue( setting, RandomCustomizationValue( minimum, maximum ) );
		};
		randomize( Length, 550, 1450 );
		randomize( Gap, -28, 55 );
		randomize( Thickness, 10, 38 );
		randomize( Horizontal, 680, 1310 );
		randomize( Vertical, 680, 1310 );
		randomize( Dot, shape == 3 ? 19 : 0, shape == 3 ? 46 : 23 );
		randomize( Ring, 48, 128 );
		randomize( Opacity, 780, 1000 );
		randomize( Outline, 4, 19 );
		randomize( OutlineOpacity, 680, 1000 );
		randomize( Spread, 500, 1380 );

		constexpr SimpleRadar::Rgb accents[] = { { 90, 244, 125 }, { 64, 218, 255 }, { 255, 200, 65 },
			{ 255, 108, 163 }, { 249, 248, 229 }, { 185, 151, 255 } };
		const auto base = accents[RandomCustomizationValue( 0, ARRAYSIZE( accents ) - 1 )];
		m_colors[0].draft = { (std::min)( 255, base.r + RandomCustomizationValue( 0, 16 ) ),
			(std::min)( 255, base.g + RandomCustomizationValue( 0, 16 ) ),
			(std::min)( 255, base.b + RandomCustomizationValue( 0, 16 ) ) };
		m_colors[1].draft = { base.r / 7, base.g / 7, base.b / 7 };
		NotifyChanged();
	}

	vgui2::Label* CreateLabel( const char* text )
	{
		auto* label = new vgui2::Label( m_controls, nullptr, text );
		label->SetPaintBackgroundEnabled( false );
		return label;
	}
	vgui2::CheckButton* CreateCheck( const char* text )
	{
		auto* check = new vgui2::CheckButton( m_controls, nullptr, text );
		check->AddActionSignalTarget( this );
		return check;
	}
	int PreviewSide()
	{
		const int spaceBelow = 5 * GetProportionalScaledValue( 24 ) +
			GetProportionalScaledValue( 8 ) + GetProportionalScaledValue( 4 );
		const int available = GetTall() - 2 * GetProportionalScaledValue( 16 ) - spaceBelow;
		return ( std::max )( 1, ( std::min )( { GetProportionalScaledValue( 150 ), GetWide() / 3, available } ) );
	}
	int StyleValue( int index ) const
	{
		return index == SimpleCrosshair::Shape ? ( std::max )( 0, m_shape->GetActiveItem() ) : m_rows[index].slider->GetValue();
	}
	float RenderValue( int index ) const
	{
		const float value = static_cast<float>( StyleValue( index ) );
		return index == SimpleCrosshair::Shape ? value : value / SimpleCrosshair::StepsPerUnit;
	}
	void SetStyleValue( int index, int value )
	{
		if ( index == SimpleCrosshair::Shape )
			m_shape->ActivateItemByRow( value );
		else
			m_rows[index].slider->SetValue( value );
	}
	void RefreshValues()
	{
		for ( const auto& row : m_rows )
		{
			if ( row.value )
			{
				char value[16];
				snprintf( value, sizeof( value ), "%.1f", static_cast<double>( row.slider->GetValue() ) / SimpleCrosshair::StepsPerUnit );
				row.value->SetText( value );
			}
		}
		Repaint();
	}
	void NotifyChanged()
	{
		RefreshValues();
		bool changed = m_size->GetActiveItem() != m_savedSize || m_translucent->IsSelected() != m_savedTranslucent ||
			m_dynamic->IsSelected() != m_savedDynamic || m_observer->IsSelected() != m_savedObserver;
		for ( int i = 0; i < SimpleCrosshair::Count; ++i )
			changed |= StyleValue( i ) != m_savedStyle[i];
		for ( const auto& color : m_colors )
			changed |= color.draft.Packed() != color.saved.Packed();
		if ( changed )
			PostActionSignal( new KeyValues( "ApplyButtonEnable" ) );
	}
	MESSAGE_FUNC( OnTextChanged, "TextChanged" ) { NotifyChanged(); }
	MESSAGE_FUNC( OnSliderChanged, "SliderMoved" ) { NotifyChanged(); }
	MESSAGE_FUNC( OnCheckChanged, "CheckButtonChecked" ) { NotifyChanged(); }
	MESSAGE_FUNC( OnScrollMoved, "ScrollBarSliderMoved" ) { InvalidateLayout( true, false ); Repaint(); }

	struct Row { vgui2::Label* label; vgui2::Slider* slider; vgui2::Label* value; };
	struct ColorRow
	{
		const char* cvar;
		const char* title;
		SimpleRadar::Rgb initial, saved{}, draft{};
		vgui2::Label* label = nullptr;
		vgui2::Button* button = nullptr;
	};
	ColorRow m_colors[2] = {
		{ "cl_crosshair_color", "#CS16_CrosshairColor", { 50, 250, 50 } },
		{ "cl_crosshair_outline_color", "#CS16_CrosshairOutlineColor", { 0, 0, 0 } },
	};
	const char* const m_sizes[4] = { "auto", "small", "medium", "large" };
	Row m_rows[SimpleCrosshair::Count]{};
	CRadarHeading* m_headings[3]{};
	vgui2::Label *m_preview, *m_sizeLabel, *m_precisionHint;
	vgui2::ComboBox *m_size, *m_shape;
	vgui2::CheckButton *m_translucent, *m_dynamic, *m_observer, *m_testSpread;
	vgui2::Button* m_defaults;
	vgui2::Button* m_randomize;
	vgui2::Panel* m_controls;
	vgui2::ScrollBar* m_scroll;
	int m_savedSize = 0, m_savedStyle[SimpleCrosshair::Count]{};
	bool m_savedTranslucent = false, m_savedDynamic = false, m_savedObserver = false;
};

class CConsolePreviewFrame : public vgui2::Panel
{
public:
	CConsolePreviewFrame( vgui2::Panel* parent ) : vgui2::Panel( parent, "ConsolePreview" ) {}

	void Style( const ConsoleAppearance::Settings& settings, vgui2::IScheme* scheme )
	{
		using namespace ConsoleAppearance;
		SetBgColor( ResolveColor( settings, Frame, scheme ) );
		m_glyph = ResolveColor( settings, CloseGlyph, scheme );
		m_fill = ResolveColor( settings, CloseFill, scheme );
		m_grip = ResolveColor( settings, ResizeGrip, scheme );
		Repaint();
	}

	void Paint() override
	{
		auto* surface = vgui2::surface();
		const int side = GetProportionalScaledValue( 18 );
		GameUIPalette::DrawCloseButton( surface, side, side, m_glyph, m_fill,
			GetWide() - GetProportionalScaledValue( 25 ), GetProportionalScaledValue( 8 ) );
		const int edge = GetProportionalScaledValue( 1 );
		GameUIPalette::DrawResizeGrip( surface, GetWide() - edge, GetTall() - edge, GetProportionalScaledValue( 2 ), m_grip );
	}

private:
	Color m_glyph, m_fill, m_grip;
};

class CConsolePreviewEntry : public vgui2::TextEntry
{
public:
	CConsolePreviewEntry( vgui2::Panel* parent ) : vgui2::TextEntry( parent, "PreviewEntry" ) {}

	void Paint() override
	{
		vgui2::TextEntry::Paint();
		PaintCaret();
	}
};

class CConsoleColorSwatch : public vgui2::Panel
{
public:
	CConsoleColorSwatch( vgui2::Panel* parent ) : vgui2::Panel( parent, "ConsoleColorSwatch" )
	{
		SetMouseInputEnabled( false );
	}

	void SetColor( Color color ) { m_color = color; Repaint(); }

	void PaintBackground() override
	{
		auto* surface = vgui2::surface();
		surface->DrawSetColor( m_color );
		surface->DrawFilledRect( 0, 0, GetWide(), GetTall() );
		surface->DrawSetColor( 109, 121, 100, 255 );
		surface->DrawOutlinedRect( 0, 0, GetWide(), GetTall() );
	}

private:
	Color m_color;
};

class CConsoleOptions : public vgui2::PropertyPage
{
	DECLARE_CLASS_SIMPLE( CConsoleOptions, vgui2::PropertyPage );
	using Settings = ConsoleAppearance::Settings;
public:
	CConsoleOptions( vgui2::Panel* parent ) : BaseClass( parent, "ConsoleOptions", true )
	{
		using namespace ConsoleAppearance;
		m_preview = new CConsolePreviewFrame( this );
		m_preview->SetKeyBoardInputEnabled( false );
		m_title = new vgui2::Label( m_preview, nullptr, "#GameUI_Console" );
		m_title->SetPaintBackgroundEnabled( false );
		m_history = new History( m_preview, "PreviewHistory" );
		m_entry = new CConsolePreviewEntry( m_preview );
		m_entry->SetEditable( false );
		m_entry->SetText( "sta" );
		m_entry->GotoTextEnd();
		m_submit = new vgui2::Button( m_preview, nullptr, "#GameUI_Submit" );
		m_submit->SetContentAlignment( vgui2::Label::a_center );
		m_submit->SetTextInset( 0, 0 );
		m_suggestion = new vgui2::Label( m_preview, nullptr, "status" );
		m_suggestion->SetTextInset( GetProportionalScaledValue( 5 ), 0 );
		m_submit->SetMouseInputEnabled( false );
		m_suggestion->SetMouseInputEnabled( false );
		m_caption = new vgui2::Label( this, nullptr, "#CS16_RadarPreview" );
		m_caption->SetContentAlignment( vgui2::Label::a_center );
		m_caption->SetPaintBackgroundEnabled( false );
		m_randomize = MakeButton( this, "#CS16_RandomizeAppearance", "ConsoleRandomize" );
		m_defaults = MakeButton( this, "#CS16_RadarDefaults", "ConsoleDefaults" );
		m_controls = new vgui2::Panel( this, "ConsoleControls" );
		m_controls->SetPaintBackgroundEnabled( false );
		m_scroll = new vgui2::ScrollBar( this, "ConsoleSettingsScroll", true );
		m_scroll->AddActionSignalTarget( this );
		m_group = new vgui2::ComboBox( this, "ConsoleSettingsGroup", 4, false );
		for ( const char* label : { "#CS16_ConsoleColors", "#CS16_ConsoleChrome", "#CS16_ConsoleSelectionSuggestions", "#CS16_ConsoleTypographyBehavior" } )
			m_group->AddItem( label, nullptr );
		m_group->ActivateItemByRow( 0 );
		m_group->AddActionSignalTarget( this );
		const char* headings[] = { "#CS16_ConsoleColors", "#CS16_ConsoleChrome", "#CS16_ConsoleSelectionSuggestions", "#CS16_ConsoleTypography", "#CS16_ConsoleBehavior" };
		for ( int i = 0; i < ARRAYSIZE( headings ); ++i )
		{
			m_headings[i] = new CRadarHeading( m_controls, nullptr, headings[i] );
			m_headings[i]->SetTextInset( GetProportionalScaledValue( 9 ), 0 );
			m_headings[i]->SetPaintBackgroundEnabled( true );
		}
		for ( int i = 0; i < ColorCount; ++i )
		{
			auto& row = m_colors[i];
			row.label = new vgui2::Label( m_controls, nullptr, Colors[i].label );
			row.button = MakeButton( m_controls, "#CS16_RadarChooseColor", Colors[i].cvar );
			row.swatch = new CConsoleColorSwatch( m_controls );
		}
		for ( int i = 0; i < OptionCount; ++i )
		{
			auto& row = m_options[i];
			const auto& option = Options[i];
			if ( option.maximum == 1 )
			{
				row.check = new vgui2::CheckButton( m_controls, nullptr, option.label );
				row.check->AddActionSignalTarget( this );
			}
			else
			{
				row.label = new vgui2::Label( m_controls, nullptr, option.label );
				row.slider = new vgui2::Slider( m_controls, nullptr );
				row.slider->SetRange( option.minimum, option.maximum );
				row.slider->AddActionSignalTarget( this );
				row.value = new vgui2::Label( m_controls, nullptr, "" );
				row.value->SetContentAlignment( vgui2::Label::a_center );
			}
		}
		OnResetData();
	}

	void OnResetData() override
	{
		m_saved = ConsoleAppearance::ReadSettings();
		SetDraft( m_saved );
	}

	void OnApplyChanges() override
	{
		using namespace ConsoleAppearance;
		for ( int i = 0; i < ColorCount; ++i )
		{
			if ( m_draft.colors[i] == m_saved.colors[i] )
				continue;
			char value[16] = "default";
			if ( m_draft.colors[i] != SchemeColor )
			{
				const int packed = m_draft.colors[i];
				std::snprintf( value, sizeof( value ), "%d %d %d", packed >> 16, ( packed >> 8 ) & 255, packed & 255 );
			}
			engine->Cvar_Set( const_cast<char*>( Colors[i].cvar ), value );
		}
		for ( int i = 0; i < OptionCount; ++i )
			if ( m_draft.options[i] != m_saved.options[i] )
				engine->Cvar_SetValue( const_cast<char*>( Options[i].cvar ), static_cast<float>( m_draft.options[i] ) );
		m_saved = m_draft;
	}

	void PerformLayout() override
	{
		using namespace ConsoleAppearance;
		BaseClass::PerformLayout();
		const int margin = GetProportionalScaledValue( 16 );
		const int gap = GetProportionalScaledValue( 8 );
		const int row = GetProportionalScaledValue( 19 );
		const int headingHeight = GetProportionalScaledValue( 19 );
		const int captionHeight = GetProportionalScaledValue( 21 );
		const int buttonHeight = GetProportionalScaledValue( 24 );
		const int sectionGap = GetProportionalScaledValue( 4 );
		const int scrollWidth = GetProportionalScaledValue( 16 );
		const int groupHeight = GetProportionalScaledValue( 24 );
		const int left = PreviewWidth();
		const int viewHeight = (std::max)( 1, GetTall() - 2 * margin );
		const int previewHeight = (std::max)( 1, (std::min)( GetProportionalScaledValue( 177 ), viewHeight - captionHeight - 2 * buttonHeight - 2 * gap ) );
		const int rightX = margin + left + GetProportionalScaledValue( 12 );
		m_preview->SetBounds( margin, margin, left, previewHeight );
		const int titleInset = GetProportionalScaledValue( 8 );
		m_title->SetBounds( titleInset, 0, left - GetProportionalScaledValue( 40 ), GetProportionalScaledValue( 33 ) );
		LayoutPreviewContent();
		m_caption->SetBounds( margin, margin + previewHeight, left, captionHeight );
		const int buttonY = margin + previewHeight + captionHeight + gap;
		m_randomize->SetBounds( margin, buttonY, left, buttonHeight );
		m_defaults->SetBounds( margin, buttonY + buttonHeight + GetProportionalScaledValue( 4 ), left, buttonHeight );

		const int category = m_group->GetActiveItem();
		const int bodyY = margin + groupHeight + gap;
		const int bodyHeight = (std::max)( 1, viewHeight - groupHeight - gap );
		const int contentHeight = category == 0 ? headingHeight + ( InputText + 2 ) * row :
			category == 1 ? headingHeight + ( SelectionFill - CloseGlyph + 1 ) * row :
			category == 2 ? headingHeight + ( ColorCount - SelectionFill ) * row :
			2 * headingHeight + 5 * row + sectionGap;
		const bool scroll = contentHeight > bodyHeight;
		const int groupWidth = (std::max)( 1, GetWide() - rightX - margin );
		const int wide = (std::max)( 1, groupWidth - ( scroll ? scrollWidth + gap : 0 ) );
		m_group->SetBounds( rightX, margin, groupWidth, groupHeight );
		m_controls->SetBounds( rightX, bodyY, wide, bodyHeight );
		m_scroll->SetBounds( GetWide() - margin - scrollWidth, bodyY, scrollWidth, bodyHeight );
		m_scroll->SetRange( 0, contentHeight );
		m_scroll->SetRangeWindow( bodyHeight );
		m_scroll->SetVisible( scroll );
		m_scroll->SetButtonPressedScrollValue( row );
		for ( auto* title : m_headings )
			title->SetVisible( false );
		for ( const auto& control : m_colors )
		{
			control.label->SetVisible( false );
			control.button->SetVisible( false );
			control.swatch->SetVisible( false );
		}
		for ( const auto& control : m_options )
		{
			if ( control.check )
				control.check->SetVisible( false );
			else
			{
				control.label->SetVisible( false );
				control.slider->SetVisible( false );
				control.value->SetVisible( false );
			}
		}
		const int labelWidth = wide * 53 / 100;
		const int swatchWidth = (std::min)( GetProportionalScaledValue( 30 ), wide / 6 );
		int y = scroll ? -(std::clamp)( m_scroll->GetValue(), 0, contentHeight - bodyHeight ) : 0;
		const auto heading = [&]( int index )
		{
			m_headings[index]->SetVisible( true );
			m_headings[index]->SetBounds( 0, y, wide, headingHeight );
			y += headingHeight;
		};
		const auto option = [&]( Option index )
		{
			const auto& control = m_options[index];
			if ( control.check )
			{
				control.check->SetVisible( true );
				control.check->SetBounds( 0, y, wide, row );
			}
			else
			{
				control.label->SetVisible( true );
				control.slider->SetVisible( true );
				control.value->SetVisible( true );
				control.label->SetBounds( 0, y, labelWidth, row );
				control.slider->SetBounds( labelWidth, y, (std::max)( 1, wide - labelWidth - swatchWidth - gap ), row );
				control.value->SetBounds( wide - swatchWidth, y, swatchWidth, row );
			}
			y += row;
		};
		const auto colorRows = [&]( int first, int end )
		{
			for ( int i = first; i < end; ++i )
			{
				const auto& control = m_colors[i];
				control.label->SetVisible( true );
				control.button->SetVisible( true );
				control.swatch->SetVisible( true );
				control.label->SetBounds( 0, y, labelWidth, row );
				control.button->SetBounds( labelWidth, y + 2, (std::max)( 1, wide - labelWidth - swatchWidth - gap ), row - 4 );
				control.swatch->SetBounds( wide - swatchWidth, y + 3, swatchWidth, row - 6 );
				y += row;
			}
		};
		if ( category == 0 )
		{
			heading( 0 );
			colorRows( 0, CloseGlyph );
			option( Opacity );
		}
		else if ( category == 1 )
		{
			heading( 1 );
			colorRows( CloseGlyph, ScrollThumb + 1 );
			option( ScrollWidth );
			colorRows( ScrollThumb + 1, SelectionFill );
		}
		else if ( category == 2 )
		{
			heading( 2 );
			colorRows( SelectionFill, ColorCount );
		}
		else
		{
			heading( 3 );
			option( FontSize );
			option( Monospace );
			y += sectionGap;
			heading( 4 );
			option( Scrollback );
			option( Suggestions );
			option( Echo );
		}
		RefreshPreview();
	}

	void PaintBackground() override
	{
		BaseClass::PaintBackground();
		auto* scheme = vgui2::scheme()->GetIScheme( GetScheme() );
		const int inset = GetProportionalScaledValue( 8 );
		if ( auto* border = scheme->GetBorder( "ButtonDepressedBorder" ) )
			border->Paint( inset, inset, GetWide() - inset, GetTall() - inset );
	}

	void OnMouseWheeled( int delta ) override
	{
		m_scroll->SetValue( m_scroll->GetValue() - delta * GetProportionalScaledValue( 42 ) );
	}

	void OnCommand( const char* command ) override
	{
		using namespace ConsoleAppearance;
		if ( !strcmp( command, "ConsoleDefaults" ) )
		{
			SetDraft( Settings{} );
			return;
		}
		if ( !strcmp( command, "ConsoleRandomize" ) )
		{
			// Continuous HSV palettes: independent surface, text and accent hues.
			const auto rgb = []( int hue, int saturation, int value )
			{
				const float h = ( hue % 360 ) / 60.0f;
				const float s = saturation / 100.0f, v = value / 100.0f;
				const float c = v * s, x = c * ( 1 - std::fabs( std::fmod( h, 2.0f ) - 1 ) ), m = v - c;
				float r = 0, g = 0, b = 0;
				if ( h < 1 ) { r = c; g = x; } else if ( h < 2 ) { r = x; g = c; }
				else if ( h < 3 ) { g = c; b = x; } else if ( h < 4 ) { g = x; b = c; }
				else if ( h < 5 ) { r = x; b = c; } else { r = c; b = x; }
				return SimpleRadar::Rgb{ int( ( r + m ) * 255 ), int( ( g + m ) * 255 ), int( ( b + m ) * 255 ) }.Packed();
			};
			const int hue = RandomCustomizationValue( 0, 359 );
			const int accent = ( hue + RandomCustomizationValue( 35, 295 ) ) % 360;
			Settings draft = m_draft;
			draft.colors.fill( SchemeColor );
			draft.colors[Frame] = rgb( hue, RandomCustomizationValue( 15, 55 ), RandomCustomizationValue( 17, 27 ) );
			draft.colors[Background] = rgb( hue, RandomCustomizationValue( 10, 65 ), RandomCustomizationValue( 5, 13 ) );
			draft.colors[InputBackground] = rgb( hue, RandomCustomizationValue( 15, 55 ), RandomCustomizationValue( 10, 19 ) );
			draft.colors[Output] = rgb( RandomCustomizationValue( 0, 359 ), RandomCustomizationValue( 0, 14 ), RandomCustomizationValue( 90, 100 ) );
			draft.colors[Debug] = rgb( accent, RandomCustomizationValue( 25, 65 ), RandomCustomizationValue( 86, 100 ) );
			draft.colors[InputText] = rgb( accent, RandomCustomizationValue( 5, 22 ), RandomCustomizationValue( 94, 100 ) );
			draft.options[Opacity] = RandomCustomizationValue( 90, 100 );
			draft.options[FontSize] = RandomCustomizationValue( -1, 4 );
			draft.options[Monospace] = RandomCustomizationValue( 0, 1 );
			SetDraft( draft );
			return;
		}
		for ( int i = 0; i < ColorCount; ++i )
		{
			if ( strcmp( command, Colors[i].cvar ) )
				continue;
			auto* scheme = vgui2::scheme()->GetIScheme( GetScheme() );
			const auto role = static_cast<ColorRole>( i );
			const int original = m_draft.colors[i];
			Settings inherited = m_draft;
			inherited.colors[i] = SchemeColor;
			const Color initial = ResolveColor( inherited, role, scheme );
			const Color current = ResolveColor( m_draft, role, scheme );
			const SimpleRadar::Rgb currentRgb{ current.r(), current.g(), current.b() };
			const SimpleRadar::Rgb inheritedRgb{ initial.r(), initial.g(), initial.b() };
			auto* picker = new CRadarColorPicker( this, Colors[i].label, currentRgb, inheritedRgb,
				[this, i, original, currentRgb, inheritedRgb]( SimpleRadar::Rgb color, bool closed )
				{
					const int packed = color.Packed();
					m_draft.colors[i] = packed == currentRgb.Packed() ? original :
						packed == inheritedRgb.Packed() ? ConsoleAppearance::SchemeColor : packed;
					if ( closed )
						NotifyChanged();
					else
						RefreshPreview();
				} );
			picker->OpenBeside( this, PreviewWidth() );
			return;
		}
		BaseClass::OnCommand( command );
	}

private:
	int PreviewWidth() { return (std::max)( 1, ( GetWide() - 2 * GetProportionalScaledValue( 16 ) ) * 44 / 100 ); }

	vgui2::Button* MakeButton( vgui2::Panel* parent, const char* text, const char* command )
	{
		auto* button = new vgui2::Button( parent, nullptr, text );
		button->SetCommand( command );
		button->SetContentAlignment( vgui2::Label::a_center );
		button->SetTextInset( 0, 0 );
		button->AddActionSignalTarget( this );
		return button;
	}

	void SetDraft( const Settings& settings )
	{
		m_draft = settings;
		for ( int i = 0; i < ConsoleAppearance::OptionCount; ++i )
		{
			if ( m_options[i].check )
				m_options[i].check->SetSelected( settings.options[i] != 0 );
			else
				m_options[i].slider->SetValue( settings.options[i], false );
		}
		NotifyChanged();
	}

	void LayoutPreviewContent()
	{
		using namespace ConsoleAppearance;
		auto* scheme = vgui2::scheme()->GetIScheme( GetScheme() );
		const auto font = ResolveFont( m_draft, scheme, IsProportional(), IsHDProportional() );
		const auto layout = MeasureContent( *m_preview, *m_submit, font );
		LayoutContent( layout, m_preview->GetWide(), *m_history, *m_entry, *m_submit );
		const int height = GetProportionalScaledValue( 20 );
		m_suggestion->SetBounds( layout.inset, layout.inputY - height, GetProportionalScaledValue( 65 ), height );
	}

	void RefreshPreview()
	{
		using namespace ConsoleAppearance;
		auto* scheme = vgui2::scheme()->GetIScheme( GetScheme() );
		m_preview->Style( m_draft, scheme );
		m_title->SetFgColor( ResolveColor( m_draft, Title, scheme ) );
		m_preview->SetBorder( scheme->GetBorder( "DepressedButtonBorder" ) );
		m_history->SetBorder( scheme->GetBorder( "DepressedButtonBorder" ) );
		m_history->Style( m_draft, scheme );
		StyleEntry( *m_entry, m_draft, scheme );
		StyleSubmit( *m_submit, m_draft, scheme );
		m_suggestion->SetVisible( m_draft.options[Suggestions] != 0 );
		m_suggestion->SetBgColor( ResolveColor( m_draft, SuggestionFill, scheme ) );
		m_suggestion->SetFgColor( ResolveColor( m_draft, SuggestionText, scheme ) );
		m_suggestion->SetBorder( scheme->GetBorder( "DepressedButtonBorder" ) );
		if ( m_sampleEcho != m_draft.options[Echo] )
		{
			m_sampleEcho = m_draft.options[Echo];
			m_history->SetText( "" );
			const auto sample = [&]( const wchar_t* command, const char* outputToken, const char* debugToken )
			{
				m_history->BeginOutput( false );
				if ( m_sampleEcho )
					m_history->InsertString( command );
				if ( const auto* output = vgui2::localize()->Find( outputToken ) )
					m_history->InsertString( output );
				m_history->InsertString( L"\n" );
				m_history->BeginOutput( true );
				if ( const auto* debug = vgui2::localize()->Find( debugToken ) )
					m_history->InsertString( debug );
				m_history->InsertString( L"\n\n" );
			};
			sample( L"] status\n", "#CS16_ConsoleSampleOutput", "#CS16_ConsoleSampleDebug" );
			sample( L"] version\n", "#CS16_ConsoleSampleVersion", "#CS16_ConsoleSampleRenderer" );
			sample( L"] echo CS 1.6\n", "#CS16_ConsoleSampleEcho", "#CS16_ConsoleSampleDone" );
		}
		LayoutPreviewContent();
		for ( int i = 0; i < ColorCount; ++i )
		{
			Color color = ResolveColor( m_draft, static_cast<ColorRole>( i ), scheme );
			color[3] = 255;
			m_colors[i].swatch->SetColor( color );
		}
		char value[12];
		std::snprintf( value, sizeof( value ), "%d%%", m_draft.options[Opacity] );
		m_options[Opacity].value->SetText( value );
		std::snprintf( value, sizeof( value ), m_draft.options[FontSize] > 0 ? "+%d" : "%d", m_draft.options[FontSize] );
		m_options[FontSize].value->SetText( value );
		std::snprintf( value, sizeof( value ), "%d", m_draft.options[ScrollWidth] );
		m_options[ScrollWidth].value->SetText( value );
		m_preview->Repaint();
	}

	void NotifyChanged()
	{
		RefreshPreview();
		if ( !( m_draft == m_saved ) )
			PostActionSignal( new KeyValues( "ApplyButtonEnable" ) );
	}

	void ReadControls()
	{
		for ( int i = 0; i < ConsoleAppearance::OptionCount; ++i )
		{
			const auto& row = m_options[i];
			m_draft.options[i] = row.check ? row.check->IsSelected() : row.slider->GetValue();
		}
		NotifyChanged();
	}

	MESSAGE_FUNC_PTR( OnGroupChanged, "TextChanged", panel )
	{
		if ( panel == m_group )
		{
			m_group->SelectNone();
			m_scroll->SetValue( 0 );
			InvalidateLayout( true, false );
		}
	}
	MESSAGE_FUNC( OnSliderChanged, "SliderMoved" ) { ReadControls(); }
	MESSAGE_FUNC( OnCheckChanged, "CheckButtonChecked" ) { ReadControls(); }
	MESSAGE_FUNC( OnScrollMoved, "ScrollBarSliderMoved" ) { InvalidateLayout( true, false ); }

	struct ColorRow { vgui2::Label* label; vgui2::Button* button; CConsoleColorSwatch* swatch; };
	struct OptionRow { vgui2::Label* label; vgui2::Label* value; vgui2::Slider* slider; vgui2::CheckButton* check; };
	ColorRow m_colors[ConsoleAppearance::ColorCount]{};
	OptionRow m_options[ConsoleAppearance::OptionCount]{};
	CRadarHeading* m_headings[5]{};
	vgui2::ComboBox* m_group;
	CConsolePreviewFrame* m_preview;
	vgui2::Panel* m_controls;
	vgui2::Label *m_title, *m_caption, *m_suggestion;
	ConsoleAppearance::History* m_history;
	vgui2::TextEntry* m_entry;
	vgui2::Button *m_submit, *m_randomize, *m_defaults;
	vgui2::ScrollBar* m_scroll;
	Settings m_saved, m_draft;
	int m_sampleEcho = -1;
};

#include "ChatOptions.h"

class CCustomizationOptions : public vgui2::PropertyPage
{
	DECLARE_CLASS_SIMPLE( CCustomizationOptions, vgui2::PropertyPage );
public:
	CCustomizationOptions( vgui2::Panel* parent )
		: BaseClass( parent, "CustomizationOptions", true )
	{
		m_tabs = new vgui2::PropertySheet( this, "CustomizationTabs" );
		m_tabs->AddActionSignalTarget( this );
		m_radar = new CRadarOptions( m_tabs );
		m_radar->AddActionSignalTarget( this );
		m_tabs->AddPage( m_radar, "#CS16_Radar" );
		m_crosshair = new CCrosshairOptions( m_tabs );
		m_crosshair->AddActionSignalTarget( this );
		m_tabs->AddPage( m_crosshair, "#CS16_Crosshair" );
		m_console = new CConsoleOptions( m_tabs );
		m_console->AddActionSignalTarget( this );
		m_tabs->AddPage( m_console, "#GameUI_Console" );
		m_chat = new CChatOptions( m_tabs );
		m_chat->AddActionSignalTarget( this );
		m_tabs->AddPage( m_chat, "#CS16_Chat" );
	}

	void OnResetData() override
	{
		m_radar->OnResetData();
		m_crosshair->OnResetData();
		m_console->OnResetData();
		m_chat->OnResetData();
	}

	void OnApplyChanges() override
	{
		m_radar->OnApplyChanges();
		m_crosshair->OnApplyChanges();
		m_console->OnApplyChanges();
		m_chat->OnApplyChanges();
	}

	void PerformLayout() override
	{
		BaseClass::PerformLayout();
		m_tabs->SetBounds( 0, 0, GetWide(), GetTall() );
	}

private:
	MESSAGE_FUNC( OnApplyButtonEnable, "ApplyButtonEnable" )
	{
		PostActionSignal( new KeyValues( "ApplyButtonEnable" ) );
	}
	vgui2::PropertySheet* m_tabs;
	CRadarOptions* m_radar;
	CCrosshairOptions* m_crosshair;
	CConsoleOptions* m_console;
	CChatOptions* m_chat;
};
}

//-----------------------------------------------------------------------------
// Purpose: Basic help dialog
//-----------------------------------------------------------------------------
COptionsDialog::COptionsDialog( vgui2::Panel* parent )
	: vgui2::PropertyDialog( parent, "OptionsDialog" )
{
	SetHDProportional( true );
	int tall = GetProportionalScaledValue( 420 );
	const bool counterStrike = !stricmp( engine->pfnGetGameDirectory(), "cstrike" );
	int wide = GetProportionalScaledValue( counterStrike ? 558 : 522 );
	int screenWidth, screenHeight;
	vgui2::surface()->GetScreenSize( screenWidth, screenHeight );
	wide = (std::min)( wide, screenWidth - 12 );
	SetBounds( 0, 0, wide, tall );
	SetCloseSound( "sound/UI/launch_dnmenu1.wav" );
	g_pTaskbar->AddTask( GetVPanel() );
	SetTitle( "#GameUI_Options", true );

	GetPropertySheet()->SetTabWidth( GetProportionalScaledValue( counterStrike ? 51 : 64 ) );

	if ( ModInfo()->IsMultiplayerOnly() && !ModInfo()->IsSinglePlayerOnly() )
		AddPage( new COptionsSubMultiplayer( this ), "#GameUI_Multiplayer" );

	AddPage( new COptionsSubAudio( this ), "#GameUI_Audio" );
	AddPage( new COptionsSubVideo( this ), "#GameUI_Video" );
	AddPage( new COptionsSubMouse( this ), "#GameUI_Mouse" );
	AddPage( new COptionsSubKeyboard( this ), "#GameUI_Keyboard" );

	if ( !ModInfo()->IsSinglePlayerOnly() || !stricmp( ModInfo()->GetGameDescription(), "Half-Life" ) )
		AddPage( new COptionsSubVoice( this ), "#GameUI_Voice" );

	AddPage( new COptionsSubAdvanced( this ), "#GameUI_Content" );

	if ( ModInfo()->IsSinglePlayerOnly() && stricmp( ModInfo()->GetGameDescription(), "Half-Life" ) )
		AddPage( new CMultiplayerAdvancedPage( this ), "#GameUI_AdvancedNoEllipsis" );

	if ( ( !ModInfo()->IsMultiplayerOnly() && !ModInfo()->IsSinglePlayerOnly() )
			|| !stricmp( ModInfo()->GetGameDescription(), "Half-Life" ) )
		AddPage( new COptionsSubMultiplayer( this ), "#GameUI_Multiplayer" );

	if ( counterStrike )
		AddPage( new CCustomizationOptions( this ), "#CS16_Customization" );

	SetApplyButtonVisible( true );
}

//-----------------------------------------------------------------------------
// Purpose: Destructor
//-----------------------------------------------------------------------------
COptionsDialog::~COptionsDialog()
{
}

void COptionsDialog::OnOK()
{
	vgui2::PropertyDialog::OnOK();
	// The property sheet posts ApplyChanges to its pages before this message.
	PostMessage( this, new KeyValues( "SaveSettings" ), 0.0f );
}

void COptionsDialog::OnSaveSettings()
{
	engine->pfnClientCmd( "saveconfig\n" );
}

void COptionsDialog::SetTitle( const char* title, bool surfaceTitle )
{
	vgui2::Frame::SetTitle( title, surfaceTitle );
	if ( !g_pTaskbar )
		return;

	wchar_t titleBuffer[1024];
	wchar_t* localizedTitle = vgui2::localize()->Find( title );
	if ( !localizedTitle )
	{
		vgui2::localize()->ConvertANSIToUnicode( title, titleBuffer, sizeof( titleBuffer ) );
		localizedTitle = titleBuffer;
	}

	g_pTaskbar->SetTitle( GetVPanel(), localizedTitle );
}

//-----------------------------------------------------------------------------
// Purpose: Brings the dialog to the fore
//-----------------------------------------------------------------------------
void COptionsDialog::Activate()
{
	vgui2::Frame::Activate();
	EnableApplyButton( false );
}

//-----------------------------------------------------------------------------
// Purpose: Opens the dialog
//-----------------------------------------------------------------------------
void COptionsDialog::Run()
{
	SetTitle( "#GameUI_Options", true );
	Activate();
}

//-----------------------------------------------------------------------------
// Purpose: Deletes the dialog on close
//-----------------------------------------------------------------------------
void COptionsDialog::OnClose()
{
	vgui2::Frame::OnClose();
	MarkForDeletion();
}
