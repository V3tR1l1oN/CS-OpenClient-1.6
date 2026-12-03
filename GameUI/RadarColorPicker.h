#pragma once

#include "Button.h"
#include "Frame.h"
#include "TextEntry.h"
#include "GameUIPalette.h"
#include "vgui/IInput.h"
#include "vgui/ISurface.h"
#include "vgui_controls/Controls.h"
#include "../cstrike/common/SimpleRadar.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <functional>
#include <utility>

class CRadarColorPicker : public vgui2::Frame
{
	DECLARE_CLASS_SIMPLE( CRadarColorPicker, vgui2::Frame );
public:
	using Rgb = SimpleRadar::Rgb;
	using Preview = std::function<void( Rgb, bool )>;

	CRadarColorPicker( vgui2::Panel* parent, const char* title, Rgb original, Rgb defaults, Preview preview )
		: BaseClass( parent, "RadarColorPicker", true, false ), m_original( original ), m_default( defaults ),
		  m_current( original ), m_preview( std::move( preview ) )
	{
		SetHDProportional( true );
		SetTitle( title, true );
		SetSize( Px( 310 ), Px( 191 ) );
		SetSizeable( false );
		SetDeleteSelfOnClose( true );
		m_text = new vgui2::TextEntry( this, "RGB" );
		m_text->SetMaximumCharCount( 11 );
		m_text->SetTabPosition( 1 );
		m_text->SetKeyBoardInputEnabled( true );
		m_text->SelectAllOnFirstFocus( true );
		m_text->AddActionSignalTarget( this );
		m_reset = MakeButton( "#CS16_RadarDefaults", "Default" );
		m_ok = MakeButton( "#PropertyDialog_OK", "Accept" );
		m_cancel = MakeButton( "#PropertyDialog_Cancel", "Close" );
		SetColor( original, true );
	}

	~CRadarColorPicker() override
	{
		if ( m_planeTexture )
			vgui2::surface()->DeleteTextureByID( m_planeTexture );
	}

	void OpenBeside( vgui2::Panel* page, int previewRight )
	{
		DoModal();
		int x = previewRight + Px( 8 ), y = Px( 7 );
		page->LocalToScreen( x, y );
		int screenWidth, screenHeight;
		vgui2::surface()->GetScreenSize( screenWidth, screenHeight );
		x = (std::clamp)( x, 0, (std::max)( 0, screenWidth - GetWide() ) );
		y = (std::clamp)( y, 0, (std::max)( 0, screenHeight - GetTall() ) );
		SetPos( x, y );
		m_text->RequestFocus( 0 );
	}

protected:
	void PerformLayout() override
	{
		BaseClass::PerformLayout();
		const int left = Px( 12 ), right = Px( 299 );
		const int rowY = Px( 164 ), tall = Px( 18 );
		const int actionWidth = Px( 50 ), gap = Px( 6 );
		m_text->SetBounds( left, Px( 143 ), Px( 78 ), tall );
		m_reset->SetBounds( left, rowY, Px( 78 ), tall );
		m_cancel->SetBounds( right - actionWidth, rowY, actionWidth, tall );
		m_ok->SetBounds( right - 2 * actionWidth - gap, rowY, actionWidth, tall );
		m_reset->SetTextInset( 0, 0 );
		m_ok->SetTextInset( 0, 0 );
		m_cancel->SetTextInset( 0, 0 );
	}

	void Paint() override
	{
		BaseClass::Paint();
		const int left = Px( 102 ), top = Px( 30 ), wide = Px( 197 ), tall = Px( 105 );
		const int hueY = Px( 148 ), hueTall = Px( 7 );
		auto* surface = vgui2::surface();
		Fill( Px( 12 ), top, Px( 78 ), tall / 2, m_original );
		Fill( Px( 12 ), top + tall / 2, Px( 78 ), tall - tall / 2, m_current );
		if ( !m_planeTexture )
			m_planeTexture = surface->CreateNewTextureID( true );
		if ( m_uploadedHue != m_hue )
		{
			constexpr int side = PlaneSide;
			for ( int row = 0; row < side; ++row )
				for ( int col = 0; col < side; ++col )
				{
					const auto rgb = ToRgb( m_hue, col / 63.0f, 1.0f - row / 63.0f );
					const int offset = ( row * side + col ) * 4;
					m_pixels[offset] = static_cast<unsigned char>( rgb.r );
					m_pixels[offset + 1] = static_cast<unsigned char>( rgb.g );
					m_pixels[offset + 2] = static_cast<unsigned char>( rgb.b );
					m_pixels[offset + 3] = 255;
				}
			surface->DrawSetTextureRGBA( m_planeTexture, m_pixels.data(), side, side, 1, true );
			m_uploadedHue = m_hue;
		}
		surface->DrawSetColor( 255, 255, 255, 255 );
		surface->DrawSetTexture( m_planeTexture );
		surface->DrawTexturedRect( left, top, left + wide, top + tall );
		for ( int col = 0; col < wide; ++col )
			Fill( left + col, hueY, 1, hueTall, ToRgb( col / static_cast<float>( wide - 1 ), 1.0f, 1.0f ) );
		DrawHandle( left + static_cast<int>( m_sat * ( wide - 1 ) ), top + static_cast<int>( ( 1.0f - m_value ) * ( tall - 1 ) ), m_current );
		DrawHandle( left + static_cast<int>( m_hue * ( wide - 1 ) ), hueY + hueTall / 2, ToRgb( m_hue, 1, 1 ) );
	}

	void OnMousePressed( vgui2::MouseCode code ) override
	{
		if ( code == vgui2::MOUSE_LEFT )
		{
			int x, y;
			vgui2::input()->GetCursorPosition( x, y );
			ScreenToLocal( x, y );
			if ( x >= Px( 102 ) && x <= Px( 299 ) )
			{
				if ( y >= Px( 30 ) && y <= Px( 135 ) ) m_drag = Drag::Plane;
				if ( y >= Px( 143 ) && y <= Px( 160 ) ) m_drag = Drag::Hue;
			}
			if ( m_drag != Drag::None )
			{
				vgui2::input()->SetMouseCapture( GetVPanel() );
				DragTo( x, y );
				return;
			}
		}
		BaseClass::OnMousePressed( code );
	}

	void OnCursorMoved( int x, int y ) override
	{
		if ( m_drag != Drag::None )
		{
			vgui2::input()->GetCursorPosition( x, y );
			ScreenToLocal( x, y );
			DragTo( x, y );
		}
		else
			BaseClass::OnCursorMoved( x, y );
	}

	void OnMouseReleased( vgui2::MouseCode code ) override
	{
		if ( code == vgui2::MOUSE_LEFT && m_drag != Drag::None )
		{
			m_drag = Drag::None;
			vgui2::input()->SetMouseCapture( 0 );
			return;
		}
		BaseClass::OnMouseReleased( code );
	}

	void OnCommand( const char* command ) override
	{
		if ( !std::strcmp( command, "Default" ) )
			SetColor( m_default, true );
		else if ( !std::strcmp( command, "Accept" ) )
		{
			OnTextChanged();
			m_accepted = true;
			Close();
		}
		else
			BaseClass::OnCommand( command );
	}

	void OnClose() override
	{
		m_preview( m_accepted ? m_current : m_original, true );
		BaseClass::OnClose();
	}

private:
	enum class Drag { None, Plane, Hue };
	int Px( int value ) { return GetProportionalScaledValue( value ); }

	vgui2::Button* MakeButton( const char* label, const char* command )
	{
		auto* button = new vgui2::Button( this, nullptr, label );
		button->SetCommand( command );
		button->AddActionSignalTarget( this );
		button->SetContentAlignment( vgui2::Label::a_center );
		return button;
	}

	static Rgb ToRgb( float hue, float saturation, float value )
	{
		const auto channel = [=]( float offset )
		{
			const float k = std::fmod( offset + hue * 6, 6.0f );
			return static_cast<int>( value * ( 1 - saturation * (std::max)( 0.0f, (std::min)( k, (std::min)( 4 - k, 1.0f ) ) ) ) * 255 + 0.5f );
		};
		return { channel( 5 ), channel( 3 ), channel( 1 ) };
	}

	static void Fill( int x, int y, int wide, int tall, Rgb rgb )
	{
		auto* surface = vgui2::surface();
		surface->DrawSetColor( rgb.r, rgb.g, rgb.b, 255 );
		surface->DrawFilledRect( x, y, x + wide, y + tall );
	}

	void DrawHandle( int x, int y, Rgb rgb )
	{
		const auto rect = []( int x, int y, int w, int h, int r, int g, int b, int a )
		{
			vgui2::surface()->DrawSetColor( r, g, b, a );
			vgui2::surface()->DrawFilledRect( x, y, x + w, y + h );
		};
		SimpleRadar::DrawDisc( rect, x, y, Px( 5 ), 12, 16, 14, 255 );
		SimpleRadar::DrawDisc( rect, x, y, Px( 3 ), rgb.r, rgb.g, rgb.b, 255 );
	}

	void DragTo( int x, int y )
	{
		const float horizontal = (std::clamp)( ( x - Px( 102 ) ) / static_cast<float>( Px( 197 ) - 1 ), 0.0f, 1.0f );
		if ( m_drag == Drag::Hue )
			m_hue = horizontal;
		else
		{
			m_sat = horizontal;
			m_value = 1.0f - (std::clamp)( ( y - Px( 30 ) ) / static_cast<float>( Px( 105 ) - 1 ), 0.0f, 1.0f );
		}
		m_current = ToRgb( m_hue, m_sat, m_value );
		UpdateText();
		m_preview( m_current, false );
		Repaint();
	}

	void UpdateText()
	{
		char text[16];
		std::snprintf( text, sizeof( text ), "%d %d %d", m_current.r, m_current.g, m_current.b );
		m_text->SetText( text );
	}

	void SetColor( Rgb color, bool updateText )
	{
		m_current = color;
		const int high = (std::max)( color.r, (std::max)( color.g, color.b ) );
		const int low = (std::min)( color.r, (std::min)( color.g, color.b ) );
		const int delta = high - low;
		m_value = high / 255.0f;
		m_sat = high ? delta / static_cast<float>( high ) : 0;
		if ( delta )
		{
			const float span = static_cast<float>( delta );
			const float hue = high == color.r ? ( color.g - color.b ) / span :
				high == color.g ? 2 + ( color.b - color.r ) / span : 4 + ( color.r - color.g ) / span;
			m_hue = ( hue < 0 ? hue + 6 : hue ) / 6;
		}
		if ( updateText )
			UpdateText();
		m_preview( m_current, false );
		Repaint();
	}

	MESSAGE_FUNC( OnTextChanged, "TextChanged" )
	{
		char text[16], extra;
		m_text->GetText( text, sizeof( text ) );
		Rgb color{};
		if ( std::sscanf( text, "%3d %3d %3d %c", &color.r, &color.g, &color.b, &extra ) == 3 &&
			color.r >= 0 && color.r <= 255 && color.g >= 0 && color.g <= 255 && color.b >= 0 && color.b <= 255 &&
			color.Packed() != m_current.Packed() )
			SetColor( color, false );
	}

	Rgb m_original, m_default, m_current;
	Preview m_preview;
	vgui2::TextEntry* m_text;
	vgui2::Button *m_reset, *m_ok, *m_cancel;
	Drag m_drag = Drag::None;
	float m_hue = 0, m_sat = 0, m_value = 0, m_uploadedHue = -1;
	static constexpr int PlaneSide = 64;
	std::array<unsigned char, PlaneSide * PlaneSide * 4> m_pixels{};
	int m_planeTexture = 0;
	bool m_accepted = false;
};
