//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#include "OptionsSubAudio.h"
#include "CvarSlider.h"
#include "ComboBox.h"
#include "GameUI_Interface.h"
#include "ModInfo.h"
#include "Button.h"
#include "Frame.h"
#include "Label.h"
#include "../common/SoundMix.h"

#include "vgui/ISurface.h"
#include "vgui/KeyValues.h"
#include "vgui_controls/Controls.h"
#include "wrect.h"
#include "cl_dll.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{
int AudioQuality()
{
	const float setting = engine->pfnGetCvarFloat( "snd_quality" );
	const float quality = setting >= 0.0f ? setting : engine->pfnGetCvarFloat( "hisound" );
	return quality >= 2.0f ? 2 : quality > 0.0f ? 1 : 0;
}

bool AudioUIIsRussian()
{
	return !std::strcmp( vgui2::surface()->GetLanguage(), "russian" );
}

constexpr wchar_t mixerTitleRussian[] = L"\u041c\u0438\u043a\u0448\u0435\u0440 \u0437\u0432\u0443\u043a\u0430";

class CSoundMixerDialog : public vgui2::Frame
{
public:
	explicit CSoundMixerDialog( vgui2::Panel* parent )
		: vgui2::Frame( parent, "SoundMixer", true, false )
	{
		const bool russian = AudioUIIsRussian();
		SetTitle( russian ? mixerTitleRussian : L"Sound mixer", true );
		SetSizeable( false );
		SetDeleteSelfOnClose( true );
		const auto scale = [&]( int value ) { return GetProportionalScaledValue( value ); };
		constexpr int rows = ( SoundMix::Count + 1 ) / 2;
		constexpr int rowHeight = 33;
		constexpr int buttonY = 30 + rows * rowHeight + 8;
		SetSize( scale( 492 ), scale( buttonY + 36 ) );

		const wchar_t* const labels[][2] = {
			{ L"Other players' footsteps", L"\u0427\u0443\u0436\u0438\u0435 \u0448\u0430\u0433\u0438" },
			{ L"Own footsteps", L"\u0421\u0432\u043e\u0438 \u0448\u0430\u0433\u0438" },
			{ L"Automatic weapons", L"\u0410\u0432\u0442\u043e\u043c\u0430\u0442\u044b \u0438 \u043f\u0443\u043b\u0435\u043c\u0451\u0442\u044b" },
			{ L"Pistols", L"\u041f\u0438\u0441\u0442\u043e\u043b\u0435\u0442\u044b" },
			{ L"Sniper rifles", L"\u0421\u043d\u0430\u0439\u043f\u0435\u0440\u0441\u043a\u0438\u0435 \u0432\u0438\u043d\u0442\u043e\u0432\u043a\u0438" },
			{ L"Shotguns", L"\u0414\u0440\u043e\u0431\u043e\u0432\u0438\u043a\u0438" },
			{ L"Grenades", L"\u0413\u0440\u0430\u043d\u0430\u0442\u044b" },
			{ L"C4 and bomb sounds", L"C4 \u0438 \u0437\u0432\u0443\u043a\u0438 \u0431\u043e\u043c\u0431\u044b" },
			{ L"Reloads, knife and gear", L"\u041f\u0435\u0440\u0435\u0437\u0430\u0440\u044f\u0434\u043a\u0430, \u043d\u043e\u0436, \u0441\u043d\u0430\u0440\u044f\u0436\u0435\u043d\u0438\u0435" },
			{ L"Impacts and ricochets", L"\u041f\u043e\u043f\u0430\u0434\u0430\u043d\u0438\u044f \u0438 \u0440\u0438\u043a\u043e\u0448\u0435\u0442\u044b" },
			{ L"Map sounds: wind, water, machinery", L"\u0424\u043e\u043d \u043a\u0430\u0440\u0442\u044b: \u0432\u0435\u0442\u0435\u0440, \u0432\u043e\u0434\u0430, \u043c\u0435\u0445\u0430\u043d\u0438\u0437\u043c\u044b" },
			{ L"Radio and hostages", L"\u0420\u0430\u0434\u0438\u043e \u0438 \u0437\u0430\u043b\u043e\u0436\u043d\u0438\u043a\u0438" },
			{ L"Death sounds, sprays, other effects", L"\u0417\u0432\u0443\u043a\u0438 \u0441\u043c\u0435\u0440\u0442\u0438, \u0441\u043f\u0440\u0435\u0438 \u0438 \u043f\u0440\u043e\u0447\u0435\u0435" },
			{ L"Footstep stereo separation", L"\u0428\u0438\u0440\u0438\u043d\u0430 \u0441\u0442\u0435\u0440\u0435\u043e \u0434\u043b\u044f \u0448\u0430\u0433\u043e\u0432" },
			{ L"Room echo and reverberation", L"\u042d\u0445\u043e \u0438 \u043e\u0442\u0440\u0430\u0436\u0435\u043d\u0438\u044f \u0437\u0432\u0443\u043a\u0430" },
			{ L"Terrorist footsteps", L"\u0428\u0430\u0433\u0438 \u0442\u0435\u0440\u0440\u043e\u0440\u0438\u0441\u0442\u043e\u0432" },
			{ L"Counter-Terrorist footsteps", L"\u0428\u0430\u0433\u0438 \u0441\u043f\u0435\u0446\u043d\u0430\u0437\u0430" },
			{ L"Teammate footsteps", L"\u0428\u0430\u0433\u0438 \u0441\u043e\u044e\u0437\u043d\u0438\u043a\u043e\u0432" },
			{ L"Headphone spatial audio", L"\u041e\u0431\u044a\u0451\u043c \u0432 \u043d\u0430\u0443\u0448\u043d\u0438\u043a\u0430\u0445" },
			{ L"Footsteps behind walls", L"\u041f\u0440\u0438\u0433\u043b\u0443\u0448\u0435\u043d\u0438\u0435 \u0448\u0430\u0433\u043e\u0432 \u0437\u0430 \u0441\u0442\u0435\u043d\u043e\u0439" },
			{ L"Gunfire peak reduction", L"\u0421\u0433\u043b\u0430\u0436\u0438\u0432\u0430\u043d\u0438\u0435 \u043f\u0438\u043a\u043e\u0432 \u0441\u0442\u0440\u0435\u043b\u044c\u0431\u044b" }
		};
		static_assert( sizeof( labels ) / sizeof( labels[0] ) == SoundMix::Count );
		for ( int i = 0; i < SoundMix::Count; ++i )
		{
			const auto& control = SoundMix::Controls[i];
			const int x = 16 + ( i / rows ) * 232;
			const int y = 30 + ( i % rows ) * rowHeight;
			auto* label = new vgui2::Label( this, nullptr, "" );
			label->SetText( labels[i][russian ? 1 : 0] );
			label->SetBounds( scale( x ), scale( y ), scale( 216 ), scale( 16 ) );
			m_sliders[i] = new CCvarSlider( this, control.name, "", 0.0f, control.maximum, control.name, false );
			m_sliders[i]->SetBounds( scale( x ), scale( y + 14 ), scale( 216 ), scale( 19 ) );
			m_sliders[i]->SetTabPosition( i + 1 );
		}

		const auto addButton = [&]( const char* caption, const char* command, int x, int width )
		{
			auto* button = new vgui2::Button( this, command, caption );
			button->SetCommand( command );
			button->AddActionSignalTarget( this );
			button->SetBounds( scale( x ), scale( buttonY ), scale( width ), scale( 24 ) );
			return button;
		};
		addButton( "#GameUI_UseDefaults", "MixerDefaults", 16, 122 );
		auto* competitive = addButton( "Competitive", "MixerCompetitive", 146, 156 );
		if ( russian )
			competitive->SetText( L"\u0422\u043e\u043f \u0438\u0433\u0440\u0430" );
		addButton( "#GameUI_OK", "MixerApply", 312, 76 );
		addButton( "#GameUI_Cancel", "Close", 396, 80 );
	}

	void OnCommand( const char* command ) override
	{
		if ( !std::strcmp( command, "MixerDefaults" ) )
		{
			for ( int i = 0; i < SoundMix::Count; ++i )
				m_sliders[i]->SetSliderValue( std::strtof( SoundMix::Controls[i].initial, nullptr ) );
		}
		else if ( !std::strcmp( command, "MixerCompetitive" ) )
		{
			using namespace SoundMix;
			m_sliders[Footsteps]->SetSliderValue( 1.5f );
			m_sliders[OwnFootsteps]->SetSliderValue( 0.35f );
			m_sliders[TeammateSteps]->SetSliderValue( 0.35f );
			m_sliders[TerroristSteps]->SetSliderValue( 1.0f );
			m_sliders[CounterTerroristSteps]->SetSliderValue( 1.0f );
			m_sliders[FootstepPan]->SetSliderValue( 1.0f );
			m_sliders[Automatic]->SetSliderValue( 0.7f );
			m_sliders[Pistols]->SetSliderValue( 0.75f );
			m_sliders[Snipers]->SetSliderValue( 0.75f );
			m_sliders[Shotguns]->SetSliderValue( 0.7f );
			m_sliders[Grenades]->SetSliderValue( 0.7f );
			m_sliders[Bomb]->SetSliderValue( 1.0f );
			m_sliders[Equipment]->SetSliderValue( 0.75f );
			m_sliders[Impacts]->SetSliderValue( 0.5f );
			m_sliders[Ambience]->SetSliderValue( 0.15f );
			m_sliders[Radio]->SetSliderValue( 0.5f );
			m_sliders[Other]->SetSliderValue( 0.55f );
			m_sliders[RoomEffects]->SetSliderValue( 0.0f );
			m_sliders[HeadphoneSpatial]->SetSliderValue( 1.0f );
			m_sliders[WallOcclusion]->SetSliderValue( 1.0f );
			m_sliders[GunfireCompression]->SetSliderValue( 1.0f );
		}
		else if ( !std::strcmp( command, "MixerApply" ) )
		{
			for ( auto* slider : m_sliders )
			{
				if ( slider->HasBeenModified() )
					slider->ApplyChanges();
			}
			Close();
		}
		else
			vgui2::Frame::OnCommand( command );
	}

private:
	CCvarSlider* m_sliders[SoundMix::Count]{};
};
}

COptionsSubAudio::COptionsSubAudio( vgui2::Panel* parent ) : vgui2::PropertyPage( parent, NULL, true )
{
	m_pSFXSlider = new CCvarSlider( this, "SFX Slider", "#GameUI_SoundEffectVolume", 0.0f, 2.0f, "volume", false );
	m_pHEVSlider = new CCvarSlider( this, "Suit Slider", "#GameUI_HEVSuitVolume", 0.0f, 2.0f, "suitvolume", false );
	m_pMP3Slider = new CCvarSlider( this, "MP3 Volume", "#GameUI_MP3Volume", 0.0f, 1.0f, "mp3volume", false );
	m_pSoundQualityCombo = new vgui2::ComboBox( this, "Sound Quality", 3, false );
	const bool russian = AudioUIIsRussian();
	m_qualityItems[0] = m_pSoundQualityCombo->AddItem(
		russian ? L"\u041a\u043b\u0430\u0441\u0441\u0438\u043a\u0430" : L"Classic", nullptr );
	m_qualityItems[1] = m_pSoundQualityCombo->AddItem(
		russian ? L"\u0421\u0442\u0430\u043d\u0434\u0430\u0440\u0442" : L"Standard", nullptr );
	m_qualityItems[2] = m_pSoundQualityCombo->AddItem(
		russian ? L"\u041f\u043b\u0430\u0432\u043d\u043e\u0435 \u0430\u0443\u0434\u0438\u043e" : L"Smooth audio", nullptr );
	m_pSoundQualityCombo->AddActionSignalTarget( this );
	LoadControlSettings( "Resource\\OptionsSubAudio.res", NULL );

	const auto setVolumeText = [&]( CCvarSlider* slider, const char* labelName, const wchar_t* title, const wchar_t* hint )
	{
		auto* label = static_cast<vgui2::Label*>( FindChildByName( labelName, false ) );
		if ( !label )
			return;

		int x, y, wide, tall, top;
		label->GetPos( x, top );
		slider->GetBounds( x, y, wide, tall );
		const int hintHeight = GetProportionalScaledValue( 14 );
		const int sliderShift = GetProportionalScaledValue( 9 );
		label->SetText( title );
		label->SetBounds( x, top, wide, hintHeight );
		auto* description = new vgui2::Label( this, nullptr, "" );
		description->SetText( hint );
		description->SetBounds( x, top + hintHeight, wide, hintHeight );
		slider->SetBounds( x, y + sliderShift, wide, tall - sliderShift );
	};
	setVolumeText( m_pSFXSlider, "sfx label",
		russian ? L"\u041e\u0431\u0449\u0430\u044f \u0433\u0440\u043e\u043c\u043a\u043e\u0441\u0442\u044c \u044d\u0444\u0444\u0435\u043a\u0442\u043e\u0432"
			: L"Overall sound effects volume",
		russian ? L"\u0412\u0441\u0435 \u044d\u0444\u0444\u0435\u043a\u0442\u044b \u0440\u0430\u0437\u043e\u043c. \u041e\u0442\u0434\u0435\u043b\u044c\u043d\u044b\u0435 \u0437\u0432\u0443\u043a\u0438 \u043d\u0430\u0441\u0442\u0440\u0430\u0438\u0432\u0430\u044e\u0442\u0441\u044f \u0432 \u043c\u0438\u043a\u0448\u0435\u0440\u0435."
			: L"Changes all effects together. Use the mixer to adjust them separately." );
	setVolumeText( m_pMP3Slider, "mp3 label",
		russian ? L"\u0413\u0440\u043e\u043c\u043a\u043e\u0441\u0442\u044c \u0444\u043e\u043d\u043e\u0432\u043e\u0439 \u043c\u0443\u0437\u044b\u043a\u0438" : L"Background music volume",
		russian ? L"\u041c\u0443\u0437\u044b\u043a\u0430 \u0433\u043b\u0430\u0432\u043d\u043e\u0433\u043e \u043c\u0435\u043d\u044e \u0438 MP3-\u0442\u0440\u0435\u043a\u0438, \u043a\u043e\u0442\u043e\u0440\u044b\u0435 \u0437\u0430\u043f\u0443\u0441\u043a\u0430\u0435\u0442 \u0438\u0433\u0440\u0430."
			: L"Main menu music and MP3 tracks played by the game." );

	auto* mixer = new vgui2::Button( this, "SoundMixerButton", "Sound mixer..." );
	mixer->SetCommand( "OpenSoundMixer" );
	mixer->AddActionSignalTarget( this );
	if ( AudioUIIsRussian() )
		mixer->SetText( mixerTitleRussian );
	int x, y, wide, tall;
	m_pSoundQualityCombo->GetBounds( x, y, wide, tall );
	mixer->SetBounds( x + wide + GetProportionalScaledValue( 12 ), y, GetProportionalScaledValue( 170 ), tall );
	mixer->SetTabPosition( 5 );

	// override, hide the HEV suit volume when not in half-life
	if ( ModInfo()->IsMultiplayerOnly() )
	{
		vgui2::Panel* label = FindChildByName( "suit label", false );
		if ( label )
			label->SetVisible( false );
		vgui2::Panel* slider = FindChildByName( "Suit Slider", false );
		if ( slider )
			slider->SetVisible( false );
	}
}

COptionsSubAudio::~COptionsSubAudio()
{
}

void COptionsSubAudio::OnResetData()
{
	m_pSFXSlider->Reset();
	m_pHEVSlider->Reset();
	m_pMP3Slider->Reset();
	m_pSoundQualityCombo->ActivateItem( m_qualityItems[AudioQuality()] );
}

void COptionsSubAudio::OnApplyChanges()
{
	m_pSFXSlider->ApplyChanges();
	m_pHEVSlider->ApplyChanges();
	m_pMP3Slider->ApplyChanges();
	const int selected = m_pSoundQualityCombo->GetActiveItem();
	const int currentQuality = AudioQuality();
	for ( int quality = 0; quality < 3; ++quality )
	{
		if ( selected == m_qualityItems[quality] && quality != currentQuality )
		{
			char command[32];
			std::snprintf( command, sizeof( command ), "snd_set_quality %d", quality );
			engine->pfnClientCmd( command );
			break;
		}
	}
}

void COptionsSubAudio::OnControlModified()
{
	PostActionSignal( new KeyValues( "ApplyButtonEnable" ) );
}

void COptionsSubAudio::OnCommand( const char* command )
{
	if ( !std::strcmp( command, "OpenSoundMixer" ) )
	{
		auto* mixer = new CSoundMixerDialog( GetParent() );
		mixer->MoveToCenterOfScreen();
		mixer->DoModal();
		return;
	}
	BaseClass::OnCommand( command );
}
