#pragma once

#include <cstdint>

// Returns zero when capture is off. Span arguments are in microseconds.
std::int64_t PerfTrace_Mark();
void PerfTrace_Span( const char* event, std::int64_t start );
void PerfTrace_Event( const char* event, int a = 0, int b = 0, int c = 0, int d = 0 );
void PerfTrace_ServerMessage( std::int64_t start, int opcode, int bytes, int sequence );
void PerfTrace_StudioModel( std::int64_t start, int batchedMeshes, int totalMeshes );
