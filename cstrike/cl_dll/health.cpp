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
// Health.cpp
//
// implementation of CHudHealth class
//

#include "../common/SimpleRadar.h"
#include <initializer_list>

#include "stdio.h"
#include "stdlib.h"
#include "math.h"

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include <string.h>
#include "../public/game_controls/iviewport.h"
#include "ev_hldm.h"
#include "controls.h"
#include "vgui/ILocalize.h"
#include "pm_shared.h"
#include "pmtrace.h"
#include "pm_defs.h"
#include "event_api.h"
#include "triangleapi.h"
#include "cl_entity.h"
#include "../common/GameUI/ICareerUI.h"


DECLARE_MESSAGE(m_Health, Health )
DECLARE_MESSAGE(m_Health, Damage )
DECLARE_MESSAGE(m_Health, Radar)
DECLARE_MESSAGE(m_Health, Account)
DECLARE_MESSAGE(m_Health, HealthInfo)
DECLARE_MESSAGE(m_Health, ScoreAttrib)
DECLARE_MESSAGE(m_Health, ClCorpse)
DECLARE_MESSAGE(m_Health, ReceiveW)
DECLARE_MESSAGE(m_roundTimer, RoundTime)
DECLARE_MESSAGE(m_progressBar, BarTime)
DECLARE_MESSAGE(m_progressBar, BarTime2)
DECLARE_MESSAGE(m_careerTaskTimer, TaskTime)
DECLARE_COMMAND(m_Health, TrackPlayer)
DECLARE_COMMAND(m_Health, ClearPlayers)
DECLARE_COMMAND(m_Health, DrawRadar)
DECLARE_COMMAND(m_Health, HideRadar)

#define FADE_TIME 100

static cvar_t *cl_radar_size, *cl_radar_opacity, *cl_radar_range;
static cvar_t *cl_radar_background, *cl_radar_outline, *cl_radar_cone_color, *cl_radar_cone, *cl_radar_cone_alpha;
static cvar_t *cl_radar_marker_scale, *cl_radar_arrow_scale, *cl_radar_edge_scale;
static cvar_t *cl_radar_team_t, *cl_radar_team_ct, *cl_radar_enemy, *cl_radar_self;
extern vec3_t v_origin;
extern cvar_t *cl_minmodels;
extern cvar_t *cl_min_t;
extern cvar_t *cl_min_ct;
extern char *sPlayerModelFiles[];
extern ICareerUI *g_pCareerUI;
bool IsBombPlanted();
bool BIsValidTModelIndex(int index);
bool BIsValidCTModelIndex(int index);

#define PAIN_NAME "sprites/%d_pain.spr"
#define DAMAGE_NAME "sprites/%d_dmg.spr"

int giDmgHeight, giDmgWidth;

int giDmgFlags[NUM_DMG_TYPES] =
{
	DMG_POISON,
	DMG_ACID,
	DMG_FREEZE|DMG_SLOWFREEZE,
	DMG_DROWN,
	DMG_BURN|DMG_SLOWBURN,
	DMG_NERVEGAS,
	DMG_RADIATION,
	DMG_SHOCK,
	DMG_CALTROP,
	DMG_TRANQ,
	DMG_CONCUSS,
	DMG_HALLUC
};

int CHudHealth::Init(void)
{
	HOOK_MESSAGE(Health);
	HOOK_MESSAGE(Damage);
	HOOK_MESSAGE(Radar);
	HOOK_MESSAGE(Account);
	HOOK_MESSAGE(HealthInfo);
	HOOK_MESSAGE(ScoreAttrib);
	HOOK_MESSAGE(ClCorpse);
	HOOK_COMMAND("trackplayer", TrackPlayer);
	HOOK_COMMAND("clearplayers", ClearPlayers);
	HOOK_COMMAND("drawradar", DrawRadar);
	HOOK_COMMAND("hideradar", HideRadar);
	HOOK_MESSAGE(ReceiveW);
	m_iHealth = 100;
	m_fFade = 0;
	m_iFlags = 0;
	m_bitsDamage = 0;
	m_fAttackFront = m_fAttackRear = m_fAttackRight = m_fAttackLeft = 0;
	giDmgHeight = 0;
	giDmgWidth = 0;

	memset(m_dmg, 0, sizeof(DAMAGE_IMAGE) * NUM_DMG_TYPES);
	memset(m_bTrackArray, 0, sizeof(m_bTrackArray));
	m_iPlayerLastPointedAt = 0;
	m_iPlayerNum = 0;
	m_bDrawRadar = true;
	cl_radar_size = CVAR_CREATE("cl_radar_size", "140", FCVAR_ARCHIVE);
	cl_radar_opacity = CVAR_CREATE("cl_radar_opacity", "175", FCVAR_ARCHIVE);
	cl_radar_range = CVAR_CREATE("cl_radar_range", "2048", FCVAR_ARCHIVE);
	cl_radar_background = CVAR_CREATE("cl_radar_background", "1186333", FCVAR_ARCHIVE);
	cl_radar_outline = CVAR_CREATE("cl_radar_outline", "7439998", FCVAR_ARCHIVE);
	cl_radar_cone_color = CVAR_CREATE("cl_radar_cone_color", "8568544", FCVAR_ARCHIVE);
	cl_radar_cone = CVAR_CREATE("cl_radar_cone", "0", FCVAR_ARCHIVE);
	cl_radar_cone_alpha = CVAR_CREATE("cl_radar_cone_alpha", "48", FCVAR_ARCHIVE);
	cl_radar_marker_scale = CVAR_CREATE("cl_radar_marker_scale", "100", FCVAR_ARCHIVE);
	cl_radar_arrow_scale = CVAR_CREATE("cl_radar_arrow_scale", "100", FCVAR_ARCHIVE);
	cl_radar_edge_scale = CVAR_CREATE("cl_radar_edge_scale", "100", FCVAR_ARCHIVE);
	cl_radar_team_t = CVAR_CREATE("cl_radar_team_t", "16227406", FCVAR_ARCHIVE);
	cl_radar_team_ct = CVAR_CREATE("cl_radar_team_ct", "6605047", FCVAR_ARCHIVE);
	cl_radar_enemy = CVAR_CREATE("cl_radar_enemy", "16734300", FCVAR_ARCHIVE);
	cl_radar_self = CVAR_CREATE("cl_radar_self", "16251118", FCVAR_ARCHIVE);

	gHUD.AddHudElem(this);
	return 1;
}

void CHudHealth::Reset( void )
{
	for (auto& track : m_radarTracks)
		track = {};
	std::memset(m_radarPositionKnown, 0, sizeof(m_radarPositionKnown));
	// make sure the pain compass is cleared when the player respawns
	m_fAttackFront = m_fAttackRear = m_fAttackRight = m_fAttackLeft = 0;


	// force all the flashing damage icons to expire
	m_bitsDamage = 0;
	for ( int i = 0; i < NUM_DMG_TYPES; i++ )
	{
		m_dmg[i].fExpire = 0;
	}
}

int CHudHealth::VidInit(void)
{
	m_hSprite = 0;

	m_HUD_dmg_bio = gHUD.GetSpriteIndex( "dmg_bio" ) + 1;
	m_HUD_cross = gHUD.GetSpriteIndex( "cross" );

	giDmgHeight = gHUD.GetSpriteRect(m_HUD_dmg_bio).right - gHUD.GetSpriteRect(m_HUD_dmg_bio).left;
	giDmgWidth = gHUD.GetSpriteRect(m_HUD_dmg_bio).bottom - gHUD.GetSpriteRect(m_HUD_dmg_bio).top;
	return 1;
}

int CHudHealth:: MsgFunc_Health(const char *,  int iSize, void *pbuf )
{
	// TODO: update local health data
	BEGIN_READ( pbuf, iSize );
	int x = READ_BYTE();

	m_iFlags |= HUD_ACTIVE;

	// Only update the fade if we've changed health
	if (x != m_iHealth)
	{
		m_fFade = FADE_TIME;
		m_iHealth = x;
	}

	return 1;
}


int CHudHealth:: MsgFunc_Damage(const char *,  int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );

	int armor = READ_BYTE();	// armor
	int damageTaken = READ_BYTE();	// health
	long bitsDamage = READ_LONG(); // damage bits

	vec3_t vecFrom;

	for ( int i = 0 ; i < 3 ; i++)
		vecFrom[i] = READ_COORD();

	UpdateTiles(gHUD.m_flTime, bitsDamage);

	// Actually took damage?
	if ( damageTaken > 0 || armor > 0 )
		CalcDamageDirection(vecFrom);

	return 1;
}


// Returns back a color from the
// Green <-> Yellow <-> Red ramp
void CHudHealth::GetPainColor( int &r, int &g, int &b )
{
	if (m_iHealth > 25)
	{
		UnpackRGB(r,g,b, RGB_YELLOWISH);
	}
	else
	{
		r = 250;
		g = 0;
		b = 0;
	}
}

int CHudHealth::Draw(float flTime)
{
	GetAllPlayersInfo();
	int r, g, b;
	int a = 0, x, y;
	int HealthWidth;

	if ( (gHUD.m_iHideHUDDisplay & HIDEHUD_HEALTH) || g_iUser1 )
		return 1;
	if (!gHUD.m_fPlayerDead && m_bDrawRadar)
		DrawRadar(flTime);

	if ( !m_hSprite )
		m_hSprite = LoadSprite(PAIN_NAME);

	// Has health changed? Flash the health #
	if (m_fFade)
	{
		m_fFade -= (gHUD.m_flTimeDelta * 20);
		if (m_fFade <= 0)
		{
			a = MIN_ALPHA;
			m_fFade = 0;
		}

		// Fade the health number back to dim

		a = MIN_ALPHA +  (m_fFade/FADE_TIME) * 128;

	}
	else
		a = MIN_ALPHA;

	// If health is getting low, make it bright red
	if (m_iHealth <= 15)
		a = 255;

	GetPainColor( r, g, b );
	ScaleColors(r, g, b, a );

	// Only draw health if we have the suit.
	if (gHUD.m_iWeaponBits & (1<<(WEAPON_SUIT)))
	{
		HealthWidth = gHUD.GetSpriteRect(gHUD.m_HUD_number_0).right - gHUD.GetSpriteRect(gHUD.m_HUD_number_0).left;
		int CrossWidth = gHUD.GetSpriteRect(m_HUD_cross).right - gHUD.GetSpriteRect(m_HUD_cross).left;

		y = ScreenHeight - gHUD.m_iFontHeight - gHUD.m_iFontHeight / 2;
		x = CrossWidth /2;

		SPR_Set(gHUD.GetSprite(m_HUD_cross), r, g, b);
		SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(m_HUD_cross));

		x = CrossWidth + HealthWidth / 2;

		x = gHUD.DrawHudNumber(x, y, DHN_3DIGITS | DHN_DRAWZERO, m_iHealth, r, g, b);

	}

	DrawDamage(flTime);
	return DrawPain(flTime);
}

void CHudHealth::CalcDamageDirection(vec3_t vecFrom)
{
	vec3_t	forward, right, up;
	float	side, front;
	vec3_t vecOrigin, vecAngles;

	if (!vecFrom[0] && !vecFrom[1] && !vecFrom[2])
	{
		m_fAttackFront = m_fAttackRear = m_fAttackRight = m_fAttackLeft = 0;
		return;
	}


	memcpy(vecOrigin, gHUD.m_vecOrigin, sizeof(vec3_t));
	memcpy(vecAngles, gHUD.m_vecAngles, sizeof(vec3_t));


	VectorSubtract (vecFrom, vecOrigin, vecFrom);

	float flDistToTarget = vecFrom.Length();

	vecFrom = vecFrom.Normalize();
	AngleVectors (vecAngles, forward, right, up);

	front = DotProduct (vecFrom, right);
	side = DotProduct (vecFrom, forward);

	if (flDistToTarget <= 50)
	{
		m_fAttackFront = m_fAttackRear = m_fAttackRight = m_fAttackLeft = 1;
	}
	else
	{
		if (side > 0)
		{
			if (side > 0.3)
				m_fAttackFront = max(m_fAttackFront, side);
		}
		else
		{
			float f = fabs(side);
			if (f > 0.3)
				m_fAttackRear = max(m_fAttackRear, f);
		}

		if (front > 0)
		{
			if (front > 0.3)
				m_fAttackRight = max(m_fAttackRight, front);
		}
		else
		{
			float f = fabs(front);
			if (f > 0.3)
				m_fAttackLeft = max(m_fAttackLeft, f);
		}
	}
}

int CHudHealth::DrawPain(float)
{
	if (!(m_fAttackFront || m_fAttackRear || m_fAttackLeft || m_fAttackRight))
		return 1;

	int r, g, b;
	int x, y, a, shade;

	// TODO:  get the shift value of the health
	a = 255;	// max brightness until then

	float fFade = gHUD.m_flTimeDelta * 2;

	// SPR_Draw top
	if (m_fAttackFront > 0.4)
	{
		GetPainColor(r,g,b);
		shade = a * max( m_fAttackFront, 0.5f );
		ScaleColors(r, g, b, shade);
		SPR_Set(m_hSprite, r, g, b );

		x = ScreenWidth/2 - SPR_Width(m_hSprite, 0)/2;
		y = ScreenHeight/2 - SPR_Height(m_hSprite,0) * 3;
		SPR_DrawAdditive(0, x, y, NULL);
		m_fAttackFront = max( 0.0f, m_fAttackFront - fFade );
	} else
		m_fAttackFront = 0;

	if (!(m_fAttackRight <= 0.4))
	{
		GetPainColor(r,g,b);
		shade = a * max( m_fAttackRight, 0.5f );
		ScaleColors(r, g, b, shade);
		SPR_Set(m_hSprite, r, g, b );

		x = ScreenWidth/2 + SPR_Width(m_hSprite, 1) * 2;
		y = ScreenHeight/2 - SPR_Height(m_hSprite,1)/2;
		SPR_DrawAdditive(1, x, y, NULL);
		m_fAttackRight = max( 0.0f, m_fAttackRight - fFade );
	} else
		m_fAttackRight = 0;

	if (!(m_fAttackRear <= 0.4))
	{
		GetPainColor(r,g,b);
		shade = a * max( m_fAttackRear, 0.5f );
		ScaleColors(r, g, b, shade);
		SPR_Set(m_hSprite, r, g, b );

		x = ScreenWidth/2 - SPR_Width(m_hSprite, 2)/2;
		y = ScreenHeight/2 + SPR_Height(m_hSprite,2) * 2;
		SPR_DrawAdditive(2, x, y, NULL);
		m_fAttackRear = max( 0.0f, m_fAttackRear - fFade );
	} else
		m_fAttackRear = 0;

	if (m_fAttackLeft > 0.4)
	{
		GetPainColor(r,g,b);
		shade = a * max( m_fAttackLeft, 0.5f );
		ScaleColors(r, g, b, shade);
		SPR_Set(m_hSprite, r, g, b );

		x = ScreenWidth/2 - SPR_Width(m_hSprite, 3) * 3;
		y = ScreenHeight/2 - SPR_Height(m_hSprite,3)/2;
		SPR_DrawAdditive(3, x, y, NULL);

		m_fAttackLeft = max( 0.0f, m_fAttackLeft - fFade );
	} else
		m_fAttackLeft = 0;

	return 1;
}

int CHudHealth::DrawDamage(float flTime)
{
	int r, g, b, a;
	DAMAGE_IMAGE *pdmg;

	if (!m_bitsDamage)
		return 1;

	UnpackRGB(r,g,b, RGB_YELLOWISH);

	a = (int)( fabs(sin(flTime*2)) * 256.0);

	ScaleColors(r, g, b, a);

	// Draw all the items
	int i;
	for ( i = 0; i < NUM_DMG_TYPES; i++)
	{
		if (m_bitsDamage & giDmgFlags[i])
		{
			pdmg = &m_dmg[i];
			SPR_Set(gHUD.GetSprite(m_HUD_dmg_bio + i), r, g, b );
			SPR_DrawAdditive(0, pdmg->x, pdmg->y, &gHUD.GetSpriteRect(m_HUD_dmg_bio + i));
		}
	}


	// check for bits that should be expired
	for ( i = 0; i < NUM_DMG_TYPES; i++ )
	{
		pdmg = &m_dmg[i];

		if ( m_bitsDamage & giDmgFlags[i] )
		{
			pdmg->fExpire = flTime + DMG_IMAGE_LIFE > pdmg->fExpire ?
				pdmg->fExpire : flTime + DMG_IMAGE_LIFE;

			if ( !(flTime < pdmg->fExpire)		// when the time has expired
				&& a < 40 )						// and the flash is at the low point of the cycle
			{
				pdmg->fExpire = 0;

				int y = pdmg->y;
				pdmg->x = pdmg->y = 0;

				// move everyone above down
				for (int j = 0; j < NUM_DMG_TYPES; j++)
				{
					pdmg = &m_dmg[j];
					if ((pdmg->y) && (pdmg->y < y))
						pdmg->y += giDmgHeight;

				}

				m_bitsDamage &= ~giDmgFlags[i];  // clear the bits
			}
		}
	}

	return 1;
}


void CHudHealth::UpdateTiles(float flTime, long bitsDamage)
{
	DAMAGE_IMAGE *pdmg;

	// Which types are new?
	long bitsOn = ~m_bitsDamage & bitsDamage;

	for (int i = 0; i < NUM_DMG_TYPES; i++)
	{
		pdmg = &m_dmg[i];

		// Is this one already on?
		if (m_bitsDamage & giDmgFlags[i])
		{
			pdmg->fExpire = flTime + DMG_IMAGE_LIFE; // extend the duration
			if (!pdmg->fBaseline)
				pdmg->fBaseline = flTime;
		}

		// Are we just turning it on?
		if (bitsOn & giDmgFlags[i])
		{
			// put this one at the bottom
			pdmg->x = giDmgWidth/8;
			pdmg->y = ScreenHeight - giDmgHeight * 2;
			pdmg->fExpire=flTime + DMG_IMAGE_LIFE;

			// move everyone else up
			for (int j = 0; j < NUM_DMG_TYPES; j++)
			{
				if (j == i)
					continue;

				pdmg = &m_dmg[j];
				if (pdmg->y)
					pdmg->y -= giDmgHeight;

			}
			pdmg = &m_dmg[i];
		}
	}

	// damage bits are only turned on here;  they are turned off when the draw time has expired (in DrawDamage())
	m_bitsDamage |= bitsDamage;
}

int CHudHealth::MsgFunc_Radar(const char *, int size, void *buffer)
{
	BEGIN_READ(buffer, size);
	int player = READ_BYTE();
	float x = READ_COORD();
	float y = READ_COORD();
	float z = READ_COORD();
	if ((unsigned int)(player - 1) <= 63)
	{
		g_PlayerExtraInfo[player].origin.x = x;
		g_PlayerExtraInfo[player].origin.y = y;
		g_PlayerExtraInfo[player].origin.z = z;
		if (player <= 32)
			m_radarPositionKnown[player] = true;
	}
	return 1;
}

int CHudHealth::MsgFunc_Account(const char *, int size, void *buffer)
{
	BEGIN_READ(buffer, size);
	int player = READ_BYTE();
	int account = READ_LONG();
	if ((unsigned int)(player - 1) <= 63)
		g_PlayerExtraInfo[player].sb_account = account;
	return 1;
}

int CHudHealth::MsgFunc_HealthInfo(const char *, int size, void *buffer)
{
	BEGIN_READ(buffer, size);
	int player = READ_BYTE();
	int health = READ_LONG();
	if ((unsigned int)(player - 1) <= 63)
		g_PlayerExtraInfo[player].sb_health = health;
	return 1;
}

int CHudHealth::MsgFunc_ScoreAttrib(const char *, int size, void *buffer)
{
	BEGIN_READ(buffer, size);
	short player = (short)READ_BYTE();
	int attributes = READ_BYTE();
	if ((unsigned int)(player - 1) <= 63)
	{
		g_PlayerExtraInfo[player].dead = (attributes & 1) != 0;
		g_PlayerExtraInfo[player].has_c4 = (attributes & 2) != 0;
		g_PlayerExtraInfo[player].vip = (attributes & 4) != 0;
		g_PlayerExtraInfo[player].has_defuse_kit = (attributes & 8) != 0;
	}
	return 1;
}

int CHudHealth::MsgFunc_ClCorpse(const char *, int size, void *buffer)
{
	BEGIN_READ(buffer, size);
	const char *modelName = READ_STRING();
	Vector origin, angles;
	for (int i = 0; i < 3; i++)
		origin[i] = (float)(READ_LONG() * 0.0078125);
	for (int i = 0; i < 3; i++)
		angles[i] = READ_COORD();
	int animationOffset = READ_LONG();
	float animationTime = (float)(gEngfuncs.GetClientTime() + animationOffset / 100.0);
	int sequence = READ_BYTE();
	int body = READ_BYTE();
	int team = READ_BYTE();
	int player = READ_BYTE();
	if ((unsigned int)(player - 1) > 63)
		return 1;
	char model[64];
	if (!cl_minmodels || cl_minmodels->value == 0)
	{
		if (strstr(modelName, "models/"))
			_snprintf(model, sizeof(model), "%s", modelName);
		else
			_snprintf(model, sizeof(model), "models/player/%s/%s.mdl", modelName, modelName);
	}
	else if (team == 1)
	{
		if (cl_min_t && BIsValidTModelIndex((int)cl_min_t->value))
			_snprintf(model, sizeof(model), "%s", sPlayerModelFiles[(int)cl_min_t->value]);
		else
			strcpy(model, "models/player/leet/leet.mdl");
	}
	else if (team == 2)
	{
		if (g_PlayerExtraInfo[player].vip)
			strcpy(model, "models/player/vip/vip.mdl");
		else if (cl_min_ct && BIsValidCTModelIndex((int)cl_min_ct->value))
			_snprintf(model, sizeof(model), "%s", sPlayerModelFiles[(int)cl_min_ct->value]);
		else
			strcpy(model, "models/player/gign/gign.mdl");
	}
	else
		strcpy(model, "models/player/player.mdl");
	model[sizeof(model) - 1] = 0;
	CreateCorpse(origin, angles, model, animationTime, sequence, body);
	return 1;
}

void CHudHealth::GetAllPlayersInfo()
{
	for (int i = 1; i < 64; i++)
	{
		gEngfuncs.pfnGetPlayerInfo(i, &g_PlayerInfoList[i]);
		if (g_PlayerInfoList[i].thisplayer)
			m_iPlayerNum = i;
	}
}

void CHudHealth::UserCmd_DrawRadar()
{
	m_bDrawRadar = true;
}

void CHudHealth::UserCmd_HideRadar()
{
	m_bDrawRadar = false;
}

void CHudHealth::UserCmd_TrackPlayer()
{
	if ((unsigned int)(m_iPlayerLastPointedAt - 1) <= 31)
		m_bTrackArray[m_iPlayerLastPointedAt] = true;
}

void CHudHealth::UserCmd_ClearPlayers()
{
	memset(m_bTrackArray, 0, sizeof(m_bTrackArray));
}

int CHudRoundTimer::Init()
{
	HOOK_MESSAGE(RoundTime);
	gHUD.AddHudElem(this);
	Reset();
	return 1;
}

void CHudRoundTimer::Reset()
{
	m_iFlags |= HUD_ACTIVE;
	m_fFade = m_flTimeEnd = m_flNewPeriod = m_flNextToggle = 0;
	m_bPanicColor = 0;
	m_closestRight = ScreenWidth;
}

int CHudRoundTimer::VidInit()
{
	m_HUD_stopwatch = gHUD.GetSpriteIndex("stopwatch");
	return 1;
}

int CHudRoundTimer::MsgFunc_RoundTime(const char *, int size, void *buffer)
{
	BEGIN_READ(buffer, size);
	m_flNewPeriod = (float)READ_SHORT();
	m_bPanicColor = 0;
	m_flNextToggle = 0;
	return 1;
}

int CHudRoundTimer::Draw(float time)
{
	if (m_flNewPeriod != 0)
	{
		m_flTimeEnd = m_flNewPeriod + time;
		m_flNewPeriod = 0;
	}
	if ((gHUD.m_iHideHUDDisplay & HIDEHUD_TIMER) ||
		(gViewPortInterface && gViewPortInterface->IsSpectatorGUIVisible()) || IsBombPlanted())
		return 1;
	int seconds = (int)(float)(m_flTimeEnd - time);
	if (seconds <= 0)
	{
		seconds = 0;
		m_bPanicColor = 1;
	}
	else if (seconds <= 30 && time > m_flNextToggle)
	{
		double interval = seconds <= 2 ? 0.05 : seconds <= 5 ? 0.1 :
			seconds <= 10 ? 0.2 : seconds <= 20 ? 0.4 : 0.8;
		m_flNextToggle = (float)(time + interval);
		m_bPanicColor = 1 - m_bPanicColor;
	}
	int r = 255, g = 16, b = 16;
	if (!m_bPanicColor)
	{
		g = 160;
		b = 0;
		ScaleColors(r, g, b, 100);
	}
	int digitWidth = gHUD.GetSpriteRect(gHUD.m_HUD_number_0).right -
		gHUD.GetSpriteRect(gHUD.m_HUD_number_0).left;
	int x = (ScreenWidth - digitWidth * ((ScreenWidth <= 639) + 4)) / 2;
	int y = (gHUD.m_iWeaponBits & (1 << WEAPON_SUIT)) ?
		ScreenHeight - gHUD.m_iFontHeight - gHUD.m_iFontHeight / 2 : 42;
	if (ScreenWidth > 399)
	{
		wrect_t &rect = gHUD.GetSpriteRect(m_HUD_stopwatch);
		SPR_Set(gHUD.GetSprite(m_HUD_stopwatch), r, g, b);
		SPR_DrawAdditive(0, x + rect.left - rect.right, y, &rect);
	}
	int textY = y - (gHUD.m_iFontEngineHeight - gHUD.m_iFontHeight) / 2 - 1;
	x = gHUD.DrawHudNumber(x, y, DHN_DRAWZERO | DHN_2DIGITS, seconds / 60, r, g, b);
	x = gHUD.DrawHudString(x, textY, ScreenWidth - 1, ":", r, g, b);
	x = gHUD.DrawHudNumber(x, y, DHN_DRAWZERO | DHN_2DIGITS | DHN_FILLZERO, seconds % 60, r, g, b);
	m_closestRight = (int)(digitWidth * 1.5 + x);
	return 1;
}

int CHudProgressBar::Init()
{
	HOOK_MESSAGE(BarTime);
	HOOK_MESSAGE(BarTime2);
	gHUD.AddHudElem(this);
	Reset();
	return 1;
}

void CHudProgressBar::Reset()
{
	m_iFlags |= HUD_ACTIVE;
	m_tmEnd = m_tmNewPeriod = 0;
	m_height = 10;
	m_width = (int)(float)(ScreenWidth * 0.5);
	m_x0 = m_width / 2;
	m_x1 = m_width + m_x0 - 1;
	m_y0 = (int)(float)(ScreenHeight * 0.5 + 64);
	m_y1 = m_y0 + 9;
}

int CHudProgressBar::VidInit()
{
	return 1;
}

int CHudProgressBar::MsgFunc_BarTime(const char *, int size, void *buffer)
{
	BEGIN_READ(buffer, size);
	int period = READ_SHORT();
	m_tmNewPeriod = period ? (float)period : -1;
	m_tmNewElapsed = 0;
	return 1;
}

int CHudProgressBar::MsgFunc_BarTime2(const char *, int size, void *buffer)
{
	BEGIN_READ(buffer, size);
	int period = READ_SHORT();
	int elapsedPercent = READ_SHORT();
	m_tmNewPeriod = period ? (float)period : -1;
	m_tmNewElapsed = (float)(period * (double)0.01f * elapsedPercent);
	return 1;
}

int CHudProgressBar::Draw(float time)
{
	if (m_tmNewPeriod != 0)
	{
		m_tmEnd = m_tmNewPeriod + time - m_tmNewElapsed;
		m_tmNewPeriod = 0;
		m_tmStart = time - m_tmNewElapsed;
		m_tmNewElapsed = 0;
	}
	if (time > m_tmEnd || m_tmStart > time)
		return 1;
	FillRGBA(m_x0, m_y0, 1, m_height, 255, 160, 0, 80);
	FillRGBA(m_x1, m_y0, 1, m_height, 255, 160, 0, 80);
	FillRGBA(m_x0 + 1, m_y0, m_width - 2, 1, 255, 160, 0, 80);
	FillRGBA(m_x0 + 1, m_y1, m_width - 2, 1, 255, 160, 0, 80);
	float progress = (float)((m_width - 4) * (double)(time - m_tmStart) / (m_tmEnd - m_tmStart));
	int filled = (int)progress;
	if (filled >= m_width - 3)
		filled = m_width - 4;
	FillRGBA(m_x0 + 2, m_y0 + 2, filled, m_height - 4, 255, 160, 0, 160);
	return 1;
}

void CHudHealth::DrawRadar(float time)
{
	if (m_iPlayerNum <= 0 || g_PlayerExtraInfo[m_iPlayerNum].dead)
		return;
	const auto& local = g_PlayerExtraInfo[m_iPlayerNum];
	if (!local.teamname[0])
		return;

	const int radius = SimpleRadar::Radius(ScreenHeight, static_cast<int>(cl_radar_size->value));
	const int center = radius + (std::max)(8, ScreenHeight / 80);
	const int opacity = static_cast<int>((std::clamp)(cl_radar_opacity->value, 60.0f, 255.0f));
	const float range = (std::clamp)(cl_radar_range->value, 768.0f, 4096.0f);
	const float yaw = gHUD.m_vecAngles.y * (3.14159265f / 180.0f);
	const float sine = std::sin(yaw), cosine = std::cos(yaw);
	const Vector origin = gHUD.m_vecOrigin;
	const auto rect = [](int x, int y, int w, int h, int r, int g, int b, int a)
	{
		gEngfuncs.pfnFillRGBABlend(x, y, w, h, r, g, b, a);
	};
	const auto background = SimpleRadar::ColorFromValue(cl_radar_background->value);
	const auto outline = SimpleRadar::ColorFromValue(cl_radar_outline->value);
	const auto cone = SimpleRadar::ColorFromValue(cl_radar_cone_color->value);
	const int coneAlpha = cl_radar_cone->value != 0 ? static_cast<int>((std::clamp)(cl_radar_cone_alpha->value, 0.0f, 160.0f)) : 0;
	const float fov = gHUD.m_iFOV > 0 ? static_cast<float>(gHUD.m_iFOV) : 90.0f;
	SimpleRadar::DrawBackground(rect, center, center, radius, opacity, background, outline, cone, coneAlpha, fov);

	struct MarkerSlot { int x, y, size; };
	const int ownSize = SimpleRadar::ScaleMarker((std::max)(4, radius / 11), static_cast<int>(cl_radar_arrow_scale->value));
	const int edgeSize = SimpleRadar::ScaleMarker((std::max)(4, radius / 20 + 1), static_cast<int>(cl_radar_edge_scale->value));
	MarkerSlot occupied[64] = {{center, center, ownSize}};
	int count = 1;
	const auto room = [&](int x, int y, int size)
	{
		for (int i = 0; i < count; ++i)
		{
			const int dx = x - occupied[i].x, dy = y - occupied[i].y;
			const int separation = size + occupied[i].size + 2;
			if (dx * dx + dy * dy < separation * separation)
				return false;
		}
		return count < 64;
	};
	const auto marker = [&](const Vector& position, int size, SimpleRadar::Rgb color, bool edgeAllowed = true, RadarTrack* track = nullptr)
	{
		const float dx = position.x - origin.x, dy = position.y - origin.y;
		const float right = dx * sine - dy * cosine, up = dx * cosine + dy * sine;
		const float distance = std::sqrt(dx * dx + dy * dy);
		const float threshold = track && track->outside ? range * 0.97f : range;
		const bool outside = distance > threshold;
		if (track && track->outside != outside)
		{
			track->outside = outside;
			track->slot = 0;
		}
		const int usableRadius = radius - (outside ? edgeSize : size) - 4;
		if (outside)
		{
			if (!edgeAllowed)
				return;
			const float bearing = std::atan2(right, up);
			const int arrow = edgeSize;
			const float spacing = static_cast<float>(2 * arrow + 3) / usableRadius;
			const int offsets[] = {0, 1, -1, 2, -2, 3, -3};
			const int preferred = track ? track->slot : 0;
			for (int candidate = 0; candidate < 7; ++candidate)
			{
				const int slot = (preferred + candidate) % 7;
				const float angle = bearing + offsets[slot] * spacing;
				const float nx = std::sin(angle), ny = -std::cos(angle);
				const int x = center + static_cast<int>(nx * usableRadius);
				const int y = center + static_cast<int>(ny * usableRadius);
				if (!room(x, y, arrow))
					continue;
				occupied[count++] = {x, y, arrow};
				if (track)
					track->slot = slot;
				SimpleRadar::DrawEdgeArrow(rect, x, y, arrow, nx, ny, color);
				return;
			}
			return;
		}
		const float scale = usableRadius / range;
		const int x = center + static_cast<int>(right * scale);
		const int y = center - static_cast<int>(up * scale);
		const int step = size * 2 + 3;
		const int offsets[][2] = {{0, 0}, {step, 0}, {-step, 0}, {0, step}, {0, -step},
			{step, step}, {-step, step}, {step, -step}, {-step, -step}};
		const int preferred = track ? track->slot : 0;
		for (int candidate = 0; candidate < 9; ++candidate)
		{
			const int slot = (preferred + candidate) % 9;
			const int px = x + offsets[slot][0], py = y + offsets[slot][1];
			const int rx = px - center, ry = py - center;
			if (rx * rx + ry * ry > usableRadius * usableRadius || !room(px, py, size))
				continue;
			occupied[count++] = {px, py, size};
			if (track)
				track->slot = slot;
			SimpleRadar::DrawMarker(rect, px, py, size, color.r, color.g, color.b);
			return;
		}
	};
	const auto visibleEnemy = [&](cl_entity_t* target)
	{
		const cl_entity_t* self = gEngfuncs.GetLocalPlayer();
		if (!self || !target || !target->player || !target->model ||
			target->curstate.messagenum < self->curstate.messagenum || (target->curstate.effects & EF_NODRAW))
			return false;
		auto* event = gEngfuncs.pEventAPI;
		event->EV_SetUpPlayerPrediction(false, true);
		event->EV_PushPMStates();
		event->EV_SetSolidPlayers(m_iPlayerNum - 1);
		event->EV_SetTraceHull(2);
		bool visible = false;
		for (float height : {0.0f, 15.0f, -14.0f})
		{
			Vector point = target->origin + Vector(0.0f, 0.0f, height);
			float screen[3];
			if (gEngfuncs.pTriAPI->WorldToScreen(point, screen) || (std::fabs)(screen[0]) > 1.0f || (std::fabs)(screen[1]) > 1.0f)
				continue;
			pmtrace_t trace;
			event->EV_PlayerTrace(v_origin, point, PM_STUDIO_BOX, -1, &trace);
			visible = !trace.startsolid && (trace.fraction >= 0.99f || event->EV_IndexFromTrace(&trace) == target->index);
			if (visible)
				break;
		}
		event->EV_PopPMStates();
		return visible;
	};
	const auto flashing = [time](auto& target, float interval)
	{
		if (target.radarflash == -1 || target.radarflashes <= 0)
			return false;
		if (time > target.radarflash)
		{
			target.radarflash = time + interval;
			target.radarflashon = 1 - target.radarflashon;
			--target.radarflashes;
		}
		return target.radarflashon == 1 && target.radarflashes > 0;
	};

	const auto smooth = [time](RadarTrack& track, const Vector& position)
	{
		const float dt = time - track.lastFrame;
		if (!track.active || dt < 0 || dt > 0.5f)
		{
			track = {position.x, position.y, time, true, false, 0};
			return position;
		}
		const float blend = 1.0f - std::exp(-dt * 12.0f);
		track.x += (position.x - track.x) * blend;
		track.y += (position.y - track.y) * blend;
		track.lastFrame = time;
		return Vector(track.x, track.y, position.z);
	};
	const int dot = SimpleRadar::ScaleMarker((std::max)(3, radius / 20), static_cast<int>(cl_radar_marker_scale->value));
	const auto team = SimpleRadar::ColorFromValue((g_iTeamNumber == 1 ? cl_radar_team_t : cl_radar_team_ct)->value);
	const auto enemy = SimpleRadar::ColorFromValue(cl_radar_enemy->value);
	const auto* self = gEngfuncs.GetLocalPlayer();
	for (int i = 1; i <= (std::min)(32, gEngfuncs.GetMaxClients()); ++i)
	{
		auto& player = g_PlayerExtraInfo[i];
		auto& track = m_radarTracks[i];
		if (i == m_iPlayerNum || player.dead || !player.teamname[0])
		{
			track.active = false;
			m_radarPositionKnown[i] = false;
			continue;
		}
		cl_entity_t* target = gEngfuncs.GetEntityByIndex(i);
		if (std::strcmp(local.teamname, player.teamname))
		{
			if (visibleEnemy(target))
				marker(smooth(track, target->origin), dot, enemy, false, &track);
			else
				track.active = false;
			continue;
		}
		const bool hasEntity = self && target && target->player && target->model &&
			target->curstate.messagenum >= self->curstate.messagenum;
		if (hasEntity || m_radarPositionKnown[i])
			marker(smooth(track, hasEntity ? target->origin : player.origin),
				dot + (player.has_c4 || player.vip || m_bTrackArray[i] ? 1 : 0), team, true, &track);
		else
			track.active = false;
	}
	auto& bomb = g_PlayerExtraInfo[33];
	if (g_iTeamNumber == 1 && flashing(bomb, bomb.playerclass == 1 ? 0.15f : 0.35f))
		marker(bomb.origin, dot + 2, SimpleRadar::Enemy);

	SimpleRadar::DrawLocalPlayer(rect, center, center, ownSize, SimpleRadar::ColorFromValue(cl_radar_self->value));
}

int CHudCareerTaskTimer::Init()
{
	HOOK_MESSAGE(TaskTime);
	gHUD.AddHudElem(this);
	Reset();
	return 1;
}

void CHudCareerTaskTimer::Reset()
{
	m_iFlags |= HUD_ACTIVE;
	m_fFade = m_flTimeEnd = m_flNextToggle = m_flFadeDelay = m_flFadeStart = 0;
	m_flNewPeriod = -1;
	m_bPanicColor = 0;
	m_bTaskComplete = m_bCountdown = false;
	m_flAlpha = 1;
}

int CHudCareerTaskTimer::VidInit()
{
	m_HUD_stopwatch = gHUD.GetSpriteIndex("stopwatch");
	return 1;
}

int CHudCareerTaskTimer::MsgFunc_TaskTime(const char *, int size, void *buffer)
{
	BEGIN_READ(buffer, size);
	m_flNewPeriod = (float)READ_SHORT();
	m_bCountdown = READ_BYTE() != 0;
	int fadeDelay = READ_BYTE();
	m_bPanicColor = 0;
	m_flAlpha = 1;
	m_flFadeStart = 0;
	m_bTaskComplete = m_flNewPeriod < -1;
	m_flFadeDelay = (float)fadeDelay;
	m_flNextToggle = 0;
	return 1;
}

int CHudCareerTaskTimer::Draw(float time)
{
	if (!g_pCareerUI || !g_pCareerUI->IsPlayingMatch() || !g_pCareerUI->GetWinfastLength() ||
		m_flNewPeriod == -1)
		return 1;
	if (m_bCountdown)
	{
		if (m_flNewPeriod > 0)
		{
			m_flTimeEnd = m_flNewPeriod + time;
			m_flNewPeriod = 0;
		}
	}
	else
		m_flTimeEnd = time - m_flNewPeriod;
	if ((gHUD.m_iHideHUDDisplay & HIDEHUD_TIMER) ||
		(gViewPortInterface && gViewPortInterface->IsSpectatorGUIVisible()))
		return 1;
	int seconds = m_bCountdown ? (int)(float)(m_flTimeEnd - time) : -(int)m_flNewPeriod;
	if (seconds <= 0)
	{
		seconds = 0;
		m_bPanicColor = 1;
	}
	else if (seconds <= 30 && time > m_flNextToggle)
	{
		double interval = seconds <= 2 ? 0.05 : seconds <= 5 ? 0.1 :
			seconds <= 10 ? 0.2 : seconds <= 20 ? 0.4 : 0.8;
		m_flNextToggle = (float)(time + interval);
		m_bPanicColor = 1 - m_bPanicColor;
	}
	int r, g, b;
	if (m_bTaskComplete || !m_bPanicColor)
	{
		r = m_bTaskComplete ? 0 : 255;
		g = 160;
		b = 0;
		ScaleColors(r, g, b, 100);
	}
	else
	{
		r = 255;
		g = b = 16;
	}
	if (m_flFadeDelay != 0)
	{
		m_flFadeStart = m_flFadeDelay + time;
		m_flFadeDelay = 0;
	}
	if (m_flFadeStart != 0 && time > m_flFadeStart)
	{
		double alpha = 1.0 - (time - (double)m_flFadeStart) / 3.0;
		int shade;
		if (alpha < 0)
		{
			m_flAlpha = 0;
			shade = 0;
		}
		else
		{
			m_flAlpha = (float)alpha;
			shade = (int)(float)(alpha * 255.0);
		}
		ScaleColors(r, g, b, shade);
	}
	int digitWidth = gHUD.GetSpriteRect(gHUD.m_HUD_number_0).right -
		gHUD.GetSpriteRect(gHUD.m_HUD_number_0).left;
	int x = (ScreenWidth - digitWidth * ((ScreenWidth <= 639) + 4)) / 2;
	int y = (gHUD.m_iWeaponBits & (1 << WEAPON_SUIT)) ?
		ScreenHeight - gHUD.m_iFontHeight - gHUD.m_iFontHeight / 2 : 42;
	y -= gHUD.m_iFontHeight + gHUD.m_iFontHeight / 2;
	if (ScreenWidth > 399)
	{
		wrect_t &rect = gHUD.GetSpriteRect(m_HUD_stopwatch);
		SPR_Set(gHUD.GetSprite(m_HUD_stopwatch), r, g, b);
		SPR_DrawAdditive(0, x + rect.left - rect.right, y, &rect);
	}
	int textY = y - (gHUD.m_iFontEngineHeight - gHUD.m_iFontHeight) / 2 - 1;
	x = gHUD.DrawHudNumber(x, y, DHN_DRAWZERO | DHN_2DIGITS, seconds / 60, r, g, b);
	x = gHUD.DrawHudString(x, textY, ScreenWidth - 1, ":", r, g, b);
	gHUD.DrawHudNumber(x, y, DHN_DRAWZERO | DHN_2DIGITS | DHN_FILLZERO, seconds % 60, r, g, b);
	return 1;
}
