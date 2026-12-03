//========= Copyright © 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#pragma once

#include "PropertyPage.h"
#include "PHandle.h"

class CBitmapImagePanel;
class CCvarSlider;
class CCvarTextEntry;
class CCvarToggleCheckButton;
class CLabeledCommandComboBox;
class CMultiplayerAdvancedDialog;
class CrosshairImagePanel;

namespace vgui2
{
class Button;
class ComboBox;
class Label;
class ImagePanel;
}

//-----------------------------------------------------------------------------
// Purpose: multiplayer options property page
//-----------------------------------------------------------------------------
class COptionsSubMultiplayer : public vgui2::PropertyPage
{
	DECLARE_CLASS_SIMPLE_NAMED( COptionsSubMultiplayer, vgui2::PropertyPage, "vgui::PropertyPage" );

public:
	COptionsSubMultiplayer( vgui2::Panel* parent );
	~COptionsSubMultiplayer() override;

protected:
	void OnCommand( const char* command ) override;
	void PerformLayout() override;
	void OnResetData() override;
	void OnApplyChanges() override;
	void RedrawCrosshairImage();

private:
	void InitModelList( CLabeledCommandComboBox* combo );
	void InitLogoList( CLabeledCommandComboBox* combo );
	void RemapModel();
	void RemapLogo();

	MESSAGE_FUNC_PTR( OnTextChanged, "TextChanged", panel );
	MESSAGE_FUNC_PARAMS( OnSliderMoved, "SliderMoved", data );
	MESSAGE_FUNC( OnApplyButtonEnable, "ControlModified" );

	void RemapPalette( char* filename, int topColor, int bottomColor );
	void RemapLogoPalette( char* filename, int r, int g, int b );
	void ColorForName( const char* name, int& r, int& g, int& b );
	void InitCrosshairSizeList( CLabeledCommandComboBox* combo );
	void InitCrosshairColorEntries();
	void ApplyCrosshairColorChanges();
	void UpdateAvatarPreview();
	void DrawCrosshairForBlockAt( int x, int y, int wide, int tall );

	CBitmapImagePanel*				m_pModelImage;
	CLabeledCommandComboBox*			m_pModelList;
	CBitmapImagePanel*				m_pLogoImage;
	CLabeledCommandComboBox*			m_pLogoList;
	char							m_LogoName[32];
	CLabeledCommandComboBox*			m_pCrosshairSize;
	CCvarToggleCheckButton*			m_pCrosshairTranslucencyCheckbox;
	vgui2::ComboBox*					m_pCrosshairColorComboBox;
	int								m_displayedCrosshairColorRed;
	int								m_displayedCrosshairColorGreen;
	int								m_displayedCrosshairColorBlue;
	CLabeledCommandComboBox*			m_pColorList;
	CCvarTextEntry*					m_pNameTextEntry;
	CCvarTextEntry*					m_pPasswordTextEntry;
	vgui2::Button*					m_pPasswordEye;
	bool						m_bPasswordHidden;
	CCvarSlider*					m_pPrimaryColorSlider;
	CCvarSlider*					m_pSecondaryColorSlider;
	CCvarToggleCheckButton*			m_pHighQualityModelCheckBox;
	CCvarToggleCheckButton* m_serverFilters[4]{};
	vgui2::Panel* m_sections[3]{};
	vgui2::Label* m_filterHint = nullptr;
	vgui2::Label* m_avatarLabel = nullptr;
	vgui2::ComboBox* m_avatarList = nullptr;
	vgui2::ImagePanel* m_avatarPreview = nullptr;
	CrosshairImagePanel*				m_pCrosshairImage;
	int								m_nTopColor;
	int								m_nBottomColor;
	int								m_nLogoR;
	int								m_nLogoG;
	int								m_nLogoB;
	vgui2::DHANDLE<CMultiplayerAdvancedDialog> m_hMultiplayerAdvancedDialog;
};
