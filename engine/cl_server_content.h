#pragma once

#include <cstddef>

void CL_SetServerContent( const char* hostname, const char* map );
void CL_ClearServerContent();
bool CL_ValidateServerResource( const char* filename );
bool CL_ServerResourcePath( const char* filename, char* path, std::size_t capacity );
bool CL_IsServerStoredPathSafe( const char* path );
bool CL_PublishServerDownload( const char* partial, const char* destination );
bool CL_IsRequestedServerFile( const char* filename, int size );
const char* CL_ServerCustomPack();
bool CL_ServerDemoPath( const char* filename, char* path, std::size_t capacity );
void CL_MountServerDemoAssets( const char* demoPath );
