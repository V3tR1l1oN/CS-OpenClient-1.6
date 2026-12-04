#pragma once

namespace SoundMix
{
	// Local event API only; this flag is not encoded in network sound messages.
	inline constexpr int LocalImpactFlag = 1 << 16;

	enum Group
	{
		Unchanged = -1,
		Footsteps,
		OwnFootsteps,
		Automatic,
		Pistols,
		Snipers,
		Shotguns,
		Grenades,
		Bomb,
		Equipment,
		Impacts,
		Ambience,
		Radio,
		Other,
		FootstepPan,
		RoomEffects,
		TerroristSteps,
		CounterTerroristSteps,
		TeammateSteps,
		HeadphoneSpatial,
		WallOcclusion,
		GunfireCompression,
		Count
	};

	inline constexpr bool IsGunfire( Group group )
	{
		return group >= Automatic && group <= Shotguns;
	}

	struct Control
	{
		const char* name;
		const char* initial;
		float maximum;
	};

	inline constexpr Control Controls[Count] = {
		{ "snd_mix_steps", "1.2", 1.5f },
		{ "snd_mix_ownsteps", "1", 1.5f },
		{ "snd_mix_automatic", "1", 1.0f },
		{ "snd_mix_pistols", "1", 1.0f },
		{ "snd_mix_snipers", "1", 1.0f },
		{ "snd_mix_shotguns", "1", 1.0f },
		{ "snd_mix_grenades", "1", 1.0f },
		{ "snd_mix_bomb", "1", 1.0f },
		{ "snd_mix_equipment", "1", 1.0f },
		{ "snd_mix_impacts", "1", 1.0f },
		{ "snd_mix_ambience", "1", 1.0f },
		{ "snd_mix_radio", "1", 1.0f },
		{ "snd_mix_other", "1", 1.0f },
		{ "snd_steps_stereo", "1.25", 1.5f },
		{ "snd_room_mix", "1", 1.0f },
		{ "snd_mix_steps_t", "1", 1.5f },
		{ "snd_mix_steps_ct", "1", 1.5f },
		{ "snd_mix_steps_teammates", "1", 1.0f },
		{ "snd_headphone_spatial", "1", 1.0f },
		{ "snd_wall_occlusion", "1", 1.0f },
		{ "snd_gunfire_compression", "0.75", 1.0f }
	};
}
