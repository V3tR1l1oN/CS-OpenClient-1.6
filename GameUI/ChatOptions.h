#pragma once
#include "../cstrike/common/ChatAppearance.h"
#include <cwchar>

class CChatOptions : public vgui2::PropertyPage
{
	DECLARE_CLASS_SIMPLE( CChatOptions, vgui2::PropertyPage );
public:
	CChatOptions( vgui2::Panel* parent ) : BaseClass( parent, "ChatOptions", true )
	{
		m_controls = new vgui2::Panel( this, "ChatControls" );
		m_controls->SetPaintBackgroundEnabled( false );
		m_scroll = new vgui2::ScrollBar( this, "ChatScroll", true );
		m_scroll->AddActionSignalTarget( this );
		const char* headings[] = { "#CS16_ChatLayout", "#CS16_ChatAppearance", "#CS16_ConsoleColors", "#CS16_ConsoleBehavior" };
		m_category = new vgui2::ComboBox( this, "ChatSettingsCategory", 4, false );
		for ( const char* label : headings ) m_category->AddItem( label, nullptr );
		m_category->ActivateItemByRow( 0 );
		m_category->AddActionSignalTarget( this );
		for ( int i = 0; i < ChatAppearance::Count; ++i )
		{
			auto& row = m_rows[i];
			const auto& option = ChatAppearance::Options[i];
			if ( i == ChatAppearance::FontFamily )
			{
				row.label = new vgui2::Label( m_controls, nullptr, option.label );
				row.combo = new vgui2::ComboBox( m_controls, "ChatFontFamily", 3, false );
				for ( const char* name : { "Tahoma", "Consolas", "Verdana" } ) row.combo->AddItem( name, nullptr );
				row.combo->AddActionSignalTarget( this );
			}
			else if ( option.maximum == 1 )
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
		for ( int i = 0; i < ChatAppearance::ColorCount; ++i )
		{
			m_labels[i] = new vgui2::Label( m_controls, nullptr, ChatAppearance::Colors[i].label );
			m_colors[i] = new vgui2::Button( m_controls, nullptr, "#CS16_RadarChooseColor" );
			m_colors[i]->SetCommand( ChatAppearance::Colors[i].cvar );
			m_colors[i]->SetContentAlignment( vgui2::Label::a_center );
			m_colors[i]->AddActionSignalTarget( this );
			m_swatches[i] = new CConsoleColorSwatch( m_controls );
		}
		m_caption = new vgui2::Label( this, nullptr, "#CS16_RadarPreview" );
		m_caption->SetContentAlignment( vgui2::Label::a_center );
		m_caption->SetPaintBackgroundEnabled( false );
		m_presets = new vgui2::ComboBox( this, "ChatPresets", 5, false );
		for ( const char* label : { "#CS16_ChatPreset", "#CS16_ChatPresetCompact",
			"#CS16_ChatPresetReadable", "#CS16_ChatPresetCompetitive", "#CS16_ChatPresetTerminal" } )
			m_presets->AddItem( label, nullptr );
		m_presets->ActivateItemByRow( 0 );
		m_presets->AddActionSignalTarget( this );
		m_random = Button( "#CS16_RandomizeAppearance", "ChatRandom" );
		m_defaults = Button( "#CS16_RadarDefaults", "ChatDefaults" );
		m_restore = Button( "#CS16_ChatRestore", "ChatRestore" );
		OnResetData();
	}

	void OnResetData() override
	{
		m_saved = ChatAppearance::Read( []( const char* name, float initial )
		{
			return engine->pfnGetCvarPointer( name ) ? engine->pfnGetCvarFloat( const_cast<char*>( name ) ) : initial;
		} );
		SetDraft( m_saved );
	}

	void OnApplyChanges() override
	{
		for ( int i = 0; i < ChatAppearance::Count; ++i )
			if ( m_draft.options[i] != m_saved.options[i] )
				engine->Cvar_SetValue( const_cast<char*>( ChatAppearance::Options[i].cvar ), float( m_draft.options[i] ) );
		for ( int i = 0; i < ChatAppearance::ColorCount; ++i )
			if ( m_draft.colors[i] != m_saved.colors[i] )
				engine->Cvar_SetValue( const_cast<char*>( ChatAppearance::Colors[i].cvar ), float( m_draft.colors[i] ) );
		// The same cvar is also editable on the network page.
		const auto option = ChatAppearance::ServerMessages;
		const char* name = ChatAppearance::Options[option].cvar;
		if ( engine->pfnGetCvarPointer( name ) )
		{
			m_draft.options[option] = engine->pfnGetCvarFloat( const_cast<char*>( name ) ) > 0.0f;
			m_rows[option].check->SetSelected( m_draft.options[option] != 0 );
		}
		m_saved = m_draft;
		Repaint();
	}

	void PerformLayout() override
	{
		BaseClass::PerformLayout();
		const int margin = Px( 16 ), rowHeight = Px( 23 ), gap = Px( 8 ), left = Left();
		const int start = margin + left + Px( 12 ), tall = GetTall() - 2 * margin - Px( 32 );
		const int wide = GetWide() - start - margin - Px( 16 ) - gap;
		m_category->SetBounds( start, margin, GetWide() - start - margin, Px( 24 ) );
		const int category = (std::max)( 0, m_category->GetActiveItem() );
		int rows = 0;
		if ( category == 2 ) rows += ChatAppearance::ColorCount;
		else for ( int i = 0; i < ChatAppearance::Count; ++i ) if ( Category( i ) == category ) ++rows;
		const int content = rows * rowHeight;
		m_controls->SetBounds( start, margin + Px( 32 ), wide, tall );
		m_scroll->SetBounds( GetWide() - margin - Px( 16 ), margin + Px( 32 ), Px( 16 ), tall );
		m_scroll->SetRange( 0, content );
		m_scroll->SetRangeWindow( tall );
		m_scroll->SetVisible( content > tall );
		m_scroll->SetButtonPressedScrollValue( rowHeight );
		const int labelWidth = wide * 54 / 100, valueWidth = Px( 36 );
		int y = content > tall ? -(std::clamp)( m_scroll->GetValue(), 0, content - tall ) : 0;
		for ( int i = 0; i < ChatAppearance::Count; ++i )
		{
			auto& row = m_rows[i];
			const bool visible = Category( i ) == category;
			if ( row.label ) row.label->SetVisible( visible );
			if ( row.value ) row.value->SetVisible( visible );
			if ( row.combo ) row.combo->SetVisible( visible );
			if ( row.check ) row.check->SetVisible( visible );
			if ( row.slider ) row.slider->SetVisible( visible );
			if ( !visible ) continue;
			if ( row.combo )
			{
				row.label->SetBounds( 0, y, labelWidth, rowHeight );
				row.combo->SetBounds( labelWidth, y + 1, wide - labelWidth, rowHeight - 2 );
			}
			else if ( row.check ) row.check->SetBounds( 0, y, wide, rowHeight );
			else
			{
				row.label->SetBounds( 0, y, labelWidth, rowHeight );
				row.slider->SetBounds( labelWidth, y, wide - labelWidth - valueWidth - gap, rowHeight );
				row.value->SetBounds( wide - valueWidth, y, valueWidth, rowHeight );
			}
			y += rowHeight;
		}
		for ( int i = 0; i < ChatAppearance::ColorCount; ++i )
		{
			m_labels[i]->SetVisible( category == 2 );
			m_colors[i]->SetVisible( category == 2 );
			m_swatches[i]->SetVisible( category == 2 );
			m_labels[i]->SetBounds( 0, y, labelWidth, rowHeight );
			m_colors[i]->SetBounds( labelWidth, y + 2, wide - labelWidth - Px( 32 ), rowHeight - 4 );
			m_swatches[i]->SetBounds( wide - Px( 26 ), y + 3, Px( 26 ), rowHeight - 6 );
			y += rowHeight;
		}
		m_caption->SetBounds( margin, margin + PreviewHeight(), left, rowHeight );
		const int actionsY = margin + PreviewHeight() + rowHeight + gap;
		m_presets->SetBounds( margin, actionsY, left, Px( 24 ) );
		const int half = ( left - gap ) / 2;
		m_random->SetBounds( margin, actionsY + Px( 28 ), half, Px( 24 ) );
		m_defaults->SetBounds( margin + half + gap, actionsY + Px( 28 ), left - half - gap, Px( 24 ) );
		m_restore->SetBounds( margin, actionsY + Px( 56 ), left, Px( 24 ) );
	}

	void PaintBackground() override
	{
		BaseClass::PaintBackground();
		auto* surface = vgui2::surface();
		auto* scheme = vgui2::scheme()->GetIScheme( GetScheme() );
		if ( auto* border = scheme->GetBorder( "ButtonDepressedBorder" ) )
			border->Paint( Px( 8 ), Px( 8 ), GetWide() - Px( 8 ), GetTall() - Px( 8 ) );
		const int margin = Px( 16 ), left = Left(), height = PreviewHeight();
		if ( auto* image = vgui2::scheme()->GetImage( "gfx/vgui/radar_preview", true ) )
		{
			image->SetColor( Color( 255, 255, 255, 255 ) );
			image->SetPos( margin, margin ); image->SetSize( left, height ); image->Paint();
		}
		surface->DrawSetColor( 109, 121, 100, 255 );
		surface->DrawOutlinedRect( margin, margin, margin + left, margin + height );
		if ( !m_draft.options[ChatAppearance::Enabled] ) return;
		int screenWide, screenTall;
		surface->GetScreenSize( screenWide, screenTall );
		const auto font = ChatAppearance::Font( m_draft, screenTall * 2 / 3 );
		const int line = (std::max)( 1, surface->GetFontTall( font ) + m_draft.options[ChatAppearance::Spacing] );
		const int padding = m_draft.options[ChatAppearance::Padding];
		int samples[4] = { 0 };
		int sampleCount = 1; // The preview shows the CT player's view.
		if ( !m_draft.options[ChatAppearance::AlliesOnly] )
		{
			samples[sampleCount++] = 1;
			if ( !m_draft.options[ChatAppearance::HideSpectators] ) samples[sampleCount++] = 2;
		}
		if ( m_draft.options[ChatAppearance::ServerMessages] ) samples[sampleCount++] = 3;
		const int count = (std::min)( { sampleCount, m_draft.options[ChatAppearance::Lines],
			( height - 2 * padding - Px( 8 ) ) / line } );
		if ( count <= 0 ) return;
		const int x = margin + padding + Px( 4 ) + left * m_draft.options[ChatAppearance::OffsetX] / 200;
		const int y = (std::max)( margin + padding + Px( 4 ), margin + height - padding - Px( 4 ) -
			count * line - height * m_draft.options[ChatAppearance::OffsetY] / 150 );
		int width = (std::min)( left - ( x - margin ) - padding - Px( 4 ), left * m_draft.options[ChatAppearance::Width] / 100 );
		if ( width <= 0 ) return;
		const char* tokens[] = { "#CS16_ChatSample1", "#CS16_ChatSample2", "#CS16_ChatSample3", "#CS16_ChatSample4" };
		const ChatAppearance::Role roles[] = { ChatAppearance::CounterTerrorist, ChatAppearance::Terrorist, ChatAppearance::Spectator, ChatAppearance::Text };
		surface->DrawSetTextFont( font );
		const auto measure = [&]( const wchar_t* text )
		{
			int wide = 0, tall = 0;
			surface->GetTextSize( font, text, wide, tall );
			return wide;
		};
		const int timestampWidth = m_draft.options[ChatAppearance::Timestamps] ? measure( L"[02:36] " ) : 0;
		if ( m_draft.options[ChatAppearance::CompactBackground] )
		{
			int maximum = 0;
			for ( int i = 0; i < count; ++i )
				if ( const auto* text = vgui2::localize()->Find( tokens[samples[sampleCount - count + i]] ) )
					maximum = (std::max)( maximum, measure( text ) );
			width = (std::min)( width, maximum + timestampWidth );
		}
		ChatAppearance::Backdrop( m_draft, x, y, width, count * line,
			[surface]( int px, int py, int w, int h, Color color )
			{
				surface->DrawSetColor( color ); surface->DrawFilledRect( px, py, px + w, py + h );
			} );
		for ( int i = 0; i < count; ++i )
		{
			const int index = m_draft.options[ChatAppearance::NewestFirst] ? sampleCount - 1 - i : sampleCount - count + i;
			const int sample = samples[index];
			const wchar_t* text = vgui2::localize()->Find( tokens[sample] );
			if ( !text ) continue;
			const auto draw = [&]( const wchar_t* part, int length, int px, Color color )
			{
				ChatAppearance::DecoratedText( m_draft, px, y + i * line, color,
					[&]( int tx, int ty, Color tint )
					{
						surface->DrawSetTextColor( tint ); surface->DrawSetTextPos( tx, ty ); surface->DrawPrintText( part, length );
					} );
			};
			if ( timestampWidth ) draw( L"[02:36] ", 8, x, ChatAppearance::ColorFor( m_draft, ChatAppearance::TimestampColor ) );
			const int textX = x + timestampWidth;
			int length = 0, measured = 0;
			while ( text[length] && measured + surface->GetCharacterWidth( font, text[length] ) < width - timestampWidth )
				measured += surface->GetCharacterWidth( font, text[length++] );
			const wchar_t* separator = std::wcschr( text, L':' );
			const int prefix = separator ? (std::min)( length, int( separator - text ) + 1 ) : length;
			draw( text, prefix, textX, ChatAppearance::ColorFor( m_draft, m_draft.options[ChatAppearance::TeamColors] ? roles[sample] : ChatAppearance::Text ) );
			int prefixWidth = 0;
			for ( int j = 0; j < prefix; ++j ) prefixWidth += surface->GetCharacterWidth( font, text[j] );
			draw( text + prefix, length - prefix, textX + prefixWidth, ChatAppearance::ColorFor( m_draft, ChatAppearance::Text ) );
		}
	}

	void OnCommand( const char* command ) override
	{
		if ( !strcmp( command, "ChatDefaults" ) ) { SetDraft( ChatAppearance::Settings{} ); return; }
		if ( !strcmp( command, "ChatRestore" ) ) { SetDraft( m_saved ); return; }
		if ( !strcmp( command, "ChatRandom" ) )
		{
			auto draft = m_draft;
			for ( int i = 0; i < ChatAppearance::ColorCount; ++i )
				draft.colors[i] = SimpleRadar::Rgb{ RandomCustomizationValue( 140, 255 ), RandomCustomizationValue( 140, 255 ), RandomCustomizationValue( 140, 255 ) }.Packed();
			draft.colors[ChatAppearance::Background] = SimpleRadar::Rgb{ RandomCustomizationValue( 5, 30 ), RandomCustomizationValue( 5, 30 ), RandomCustomizationValue( 5, 30 ) }.Packed();
			draft.options[ChatAppearance::Size] = RandomCustomizationValue( 16, 22 );
			draft.options[ChatAppearance::BackgroundOpacity] = RandomCustomizationValue( 40, 160 );
			draft.options[ChatAppearance::Spacing] = RandomCustomizationValue( 1, 5 );
			draft.options[ChatAppearance::FontFamily] = RandomCustomizationValue( 0, 2 );
			draft.options[ChatAppearance::BorderWidth] = RandomCustomizationValue( 0, 2 );
			draft.options[ChatAppearance::Padding] = RandomCustomizationValue( 4, 10 );
			draft.options[ChatAppearance::OutlineWidth] = RandomCustomizationValue( 0, 1 );
			draft.colors[ChatAppearance::ShadowColor] = 0;
			draft.colors[ChatAppearance::OutlineColor] = 0;
			SetDraft( draft ); return;
		}
		for ( int i = 0; i < ChatAppearance::ColorCount; ++i )
		{
			if ( strcmp( command, ChatAppearance::Colors[i].cvar ) ) continue;
			const auto original = SimpleRadar::ColorFromValue( float( m_draft.colors[i] ) );
			auto* picker = new CRadarColorPicker( this, ChatAppearance::Colors[i].label, original,
				SimpleRadar::ColorFromValue( float( ChatAppearance::Colors[i].initial ) ),
				[this, i]( SimpleRadar::Rgb color, bool ) { m_draft.colors[i] = color.Packed(); Changed(); } );
			picker->OpenBeside( this, Left() ); return;
		}
		BaseClass::OnCommand( command );
	}
	void OnMouseWheeled( int delta ) override { m_scroll->SetValue( m_scroll->GetValue() - delta * Px( 46 ) ); }
private:
	static int Category( int option )
	{
		using namespace ChatAppearance;
		switch ( option )
		{
		case Size: case Width: case Lines: case OffsetX: case OffsetY: case Spacing: return 0;
		case Enabled: case Lifetime: case Timestamps: case ServerMessages:
		case ExpireIndividually: case HideOnScoreboard: case NewestFirst:
		case AlliesOnly: case HideSpectators: case MessageSound: return 3;
		default: return 1;
		}
	}
	int Px( int n ) { return GetProportionalScaledValue( n ); }
	int Left() { return GetWide() * 43 / 100; }
	int PreviewHeight() { return (std::clamp)( GetTall() - Px( 155 ), Px( 1 ), Px( 180 ) ); }
	vgui2::Button* Button( const char* text, const char* command )
	{
		auto* result = new vgui2::Button( this, nullptr, text );
		result->SetContentAlignment( vgui2::Label::a_center );
		result->SetCommand( command ); result->AddActionSignalTarget( this ); return result;
	}
	void SetDraft( const ChatAppearance::Settings& draft )
	{
		m_draft = draft;
		for ( int i = 0; i < ChatAppearance::Count; ++i )
			if ( m_rows[i].combo ) m_rows[i].combo->ActivateItemByRow( draft.options[i] );
			else if ( m_rows[i].check ) m_rows[i].check->SetSelected( draft.options[i] != 0 );
			else m_rows[i].slider->SetValue( draft.options[i], false );
		Changed();
	}
	void Changed()
	{
		for ( int i = 0; i < ChatAppearance::Count; ++i ) if ( m_rows[i].value )
		{
			char text[16]; std::snprintf( text, sizeof( text ), "%d", m_draft.options[i] ); m_rows[i].value->SetText( text );
		}
		for ( int i = 0; i < ChatAppearance::ColorCount; ++i )
			m_swatches[i]->SetColor( ChatAppearance::ColorFor( m_draft, static_cast<ChatAppearance::Role>( i ) ) );
		if ( !( m_draft == m_saved ) ) PostActionSignal( new KeyValues( "ApplyButtonEnable" ) );
		Repaint();
	}
	void ReadControls()
	{
		for ( int i = 0; i < ChatAppearance::Count; ++i )
			m_draft.options[i] = m_rows[i].combo ? (std::max)( 0, m_rows[i].combo->GetActiveItem() ) :
				m_rows[i].check ? m_rows[i].check->IsSelected() : m_rows[i].slider->GetValue();
		Changed();
	}
	void ApplyPreset( int preset )
	{
		using namespace ChatAppearance;
		Settings draft;
		for ( int i = 0; i < Count; ++i )
			if ( Category( i ) == 3 ) draft.options[i] = m_draft.options[i];
		switch ( preset )
		{
		case 1:
			draft.options[Size] = 16;
			draft.options[Lines] = 4;
			draft.options[Spacing] = 1;
			draft.options[Padding] = 3;
			draft.options[BackgroundOpacity] = 95;
			draft.options[CompactBackground] = 1;
			break;
		case 2:
			draft.options[Size] = 24;
			draft.options[Width] = 65;
			draft.options[Bold] = 1;
			draft.options[BackgroundOpacity] = 170;
			draft.options[OutlineWidth] = 1;
			break;
		case 3:
			draft.options[Lines] = 4;
			draft.options[Lifetime] = 6;
			draft.options[TeamColors] = 1;
			draft.options[Timestamps] = 1;
			draft.options[ServerMessages] = 0;
			break;
		case 4:
			draft.options[FontFamily] = 1;
			draft.options[Timestamps] = 1;
			draft.options[TeamColors] = 0;
			draft.options[BackgroundOpacity] = 180;
			draft.colors[Text] = SimpleRadar::Rgb{ 170, 245, 190 }.Packed();
			draft.colors[Background] = SimpleRadar::Rgb{ 10, 23, 16 }.Packed();
			draft.colors[TimestampColor] = SimpleRadar::Rgb{ 116, 158, 133 }.Packed();
			break;
		default:
			return;
		}
		SetDraft( draft );
	}
	MESSAGE_FUNC( OnSliderMoved, "SliderMoved" ) { ReadControls(); }
	MESSAGE_FUNC( OnCheckChanged, "CheckButtonChecked" ) { ReadControls(); }
	MESSAGE_FUNC_PTR( OnFontChanged, "TextChanged", panel )
	{
		if ( panel == m_presets )
		{
			ApplyPreset( m_presets->GetActiveItem() );
			m_presets->ActivateItemByRow( 0 );
			m_presets->SelectNoText();
		}
		else if ( panel == m_category )
		{
			m_category->SelectNone();
			m_scroll->SetValue( 0 );
			InvalidateLayout( true, false );
		}
		else ReadControls();
	}
	MESSAGE_FUNC( OnScrollMoved, "ScrollBarSliderMoved" ) { InvalidateLayout( true, false ); }
	struct Row { vgui2::Label *label, *value; vgui2::Slider* slider; vgui2::CheckButton* check; vgui2::ComboBox* combo; };
	Row m_rows[ChatAppearance::Count]{};
	vgui2::Label* m_labels[ChatAppearance::ColorCount]{};
	vgui2::Button* m_colors[ChatAppearance::ColorCount]{};
	CConsoleColorSwatch* m_swatches[ChatAppearance::ColorCount]{};
	vgui2::ComboBox *m_category, *m_presets;
	vgui2::Panel* m_controls;
	vgui2::ScrollBar* m_scroll;
	vgui2::Label* m_caption;
	vgui2::Button *m_random, *m_defaults, *m_restore;
	ChatAppearance::Settings m_saved, m_draft;
};
