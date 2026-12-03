#pragma once

extern "C" void		Snd_AcquireBuffer();
extern "C" void		Snd_ReleaseBuffer();

#if defined( _WIN32 )
#include <windows.h>

HRESULT S_LockDirectSoundBuffer( void*& data, DWORD& size );
void S_ClearQueuedAudio();
#endif
