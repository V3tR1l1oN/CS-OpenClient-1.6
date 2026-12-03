#include "gl4_renderer.h"

#include <algorithm>

#include "conprint.h"
#include "glquake.h"
#include "../external/SDL2/SDL_video.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
	using GLsizeiptr = std::ptrdiff_t;
	using GLintptr = std::intptr_t;
}

#define GL4_VERTEX_SHADER 0x8B31
#define GL4_FRAGMENT_SHADER 0x8B30
#define GL4_COMPILE_STATUS 0x8B81
#define GL4_LINK_STATUS 0x8B82
#define GL4_CURRENT_PROGRAM 0x8B8D
#define GL4_TEXTURE0 0x84C0
#define GL4_TEXTURE0_SGIS 0x835E
#define GL4_ACTIVE_TEXTURE 0x84E0
#define GL4_ARRAY_BUFFER 0x8892
#define GL4_ARRAY_BUFFER_BINDING 0x8894
#define GL4_STREAM_DRAW 0x88E0
#define GL4_MAP_WRITE_BIT 0x0002
#define GL4_MAP_INVALIDATE_RANGE_BIT 0x0004
#define GL4_MAP_UNSYNCHRONIZED_BIT 0x0020
#define GL4_MAP_PERSISTENT_BIT 0x0040
#define GL4_MAP_COHERENT_BIT 0x0080
#define GL4_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#define GL4_ALREADY_SIGNALED 0x911A
#define GL4_CONDITION_SATISFIED 0x911C
#define GL4_LIST_MODE 0x0B30
#define GL4_VERTEX_ARRAY_BINDING 0x85B5
#define GL4_TEXTURE_RECTANGLE 0x84F5
#define GL4_TEXTURE_1D 0x0DE0
#define GL4_TEXTURE_3D 0x806F
#define GL4_TEXTURE_CUBE_MAP 0x8513

namespace
{
	using GenVertexArraysProc = void( APIENTRY* )( GLsizei, GLuint* );
	using DeleteVertexArraysProc = void( APIENTRY* )( GLsizei, const GLuint* );
	using BindVertexArrayProc = void( APIENTRY* )( GLuint );
	using GenBuffersProc = void( APIENTRY* )( GLsizei, GLuint* );
	using DeleteBuffersProc = void( APIENTRY* )( GLsizei, const GLuint* );
	using BindBufferProc = void( APIENTRY* )( GLenum, GLuint );
	using BufferDataProc = void( APIENTRY* )( GLenum, GLsizeiptr, const void*, GLenum );
	using BufferSubDataProc = void( APIENTRY* )( GLenum, GLintptr, GLsizeiptr, const void* );
	using MapBufferRangeProc = void*( APIENTRY* )( GLenum, GLintptr, GLsizeiptr, GLbitfield );
	using UnmapBufferProc = GLboolean( APIENTRY* )( GLenum );
	using Sync = struct __GLsync*;
	using BufferStorageProc = void( APIENTRY* )( GLenum, GLsizeiptr, const void*, GLbitfield );
	using FenceSyncProc = Sync( APIENTRY* )( GLenum, GLbitfield );
	using ClientWaitSyncProc = GLenum( APIENTRY* )( Sync, GLbitfield, std::uint64_t );
	using DeleteSyncProc = void( APIENTRY* )( Sync );
	using VertexAttribPointerProc = void( APIENTRY* )( GLuint, GLint, GLenum, GLboolean, GLsizei, const void* );
	using EnableVertexAttribArrayProc = void( APIENTRY* )( GLuint );
	using ActiveTextureProc = void( APIENTRY* )( GLenum );
	using UniformMatrix4fvProc = void( APIENTRY* )( GLint, GLsizei, GLboolean, const GLfloat* );
	using Uniform1ivProc = void( APIENTRY* )( GLint, GLsizei, const GLint* );
	using Uniform1fProc = void( APIENTRY* )( GLint, GLfloat );

	GenVertexArraysProc g_genVertexArrays = nullptr;
	DeleteVertexArraysProc g_deleteVertexArrays = nullptr;
	BindVertexArrayProc g_bindVertexArray = nullptr;
	GenBuffersProc g_genBuffers = nullptr;
	DeleteBuffersProc g_deleteBuffers = nullptr;
	BindBufferProc g_bindBuffer = nullptr;
	BufferDataProc g_bufferData = nullptr;
	BufferSubDataProc g_bufferSubData = nullptr;
	MapBufferRangeProc g_mapBufferRange = nullptr;
	UnmapBufferProc g_unmapBuffer = nullptr;
	BufferStorageProc g_bufferStorage = nullptr;
	FenceSyncProc g_fenceSync = nullptr;
	ClientWaitSyncProc g_clientWaitSync = nullptr;
	DeleteSyncProc g_deleteSync = nullptr;
	VertexAttribPointerProc g_vertexAttribPointer = nullptr;
	EnableVertexAttribArrayProc g_enableVertexAttribArray = nullptr;
	ActiveTextureProc g_activeTexture = nullptr;
	GLenum g_activeTextureMirror = GL4_TEXTURE0;
	UniformMatrix4fvProc g_uniformMatrix4fv = nullptr;
	Uniform1ivProc g_uniform1iv = nullptr;
	Uniform1fProc g_uniform1f = nullptr;

	bool g_initialized = false;
	bool g_initFailed = false;
	bool g_capturing = false;
	bool g_studioMesh = false;
	GLuint g_explicitProgram = 0;
	GLenum g_primitiveMode = 0;
	GLuint g_program = 0;
	GLuint g_vao = 0;
	GLuint g_vbo = 0;
	GLsizeiptr g_vboCapacity = 0;
	GLsizeiptr g_vboOffset = 0;
	constexpr GLsizeiptr kStreamCapacity = 16 * 1024 * 1024;
	constexpr GLint kStreamSegmentVertices = ( 4 * 1024 * 1024 ) / sizeof( GL4::Vertex );
	GLuint g_mappedVao = 0;
	GLuint g_mappedVbo = 0;
	unsigned char* g_mappedVertices = nullptr;
	std::array<Sync, 3> g_segmentFences{};
	std::size_t g_streamSegment = 0;
	GLint g_segmentUsed = 0;

	struct TextureState
	{
		std::array<GLint, 4> enabled{};
		std::array<GLint, 4> modes{};
		GLfloat matrices[4][16]{};
	};
	TextureState g_cachedState;
	enum class TextureUnitState { Dirty, Supported, Unsupported };
	std::array<TextureUnitState, 4> g_textureUnitStates{};
	bool g_stateCacheValid = false;
	bool g_cachedStateSupported = false;
	bool g_matrixCacheValid = false;
	GLfloat g_cachedProjection[16]{};
	GLfloat g_cachedModelView[16]{};
	GLfloat g_uploadedProjection[16]{};
	GLfloat g_uploadedModelView[16]{};
	TextureState g_uploadedTextures;
	bool g_uniformsValid = false;

	GLint g_projectionLocation = -1;
	GLint g_modelViewLocation = -1;
	GLint g_textureLocation[4] = { -1, -1, -1, -1 };
	GLint g_textureMatrixLocation = -1;
	GLint g_textureEnabledLocation[4] = { -1, -1, -1, -1 };
	GLint g_textureModeLocation[4] = { -1, -1, -1, -1 };
	GLint g_pointSizeLocation = -1;

	GL4::Vertex g_currentVertex{ { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, {}, { 0.0f, 0.0f, 0.0f } };
	std::vector<GL4::Vertex> g_vertices;
	std::vector<GL4::Vertex> g_triangles;
	std::vector<GL4::Vertex> g_textBatch;

	const char* const g_vertexShader = R"GLSL(
#version 460 compatibility
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec4 aTexCoord0;
layout(location = 3) in vec4 aTexCoord1;
layout(location = 4) in vec4 aTexCoord2;
layout(location = 5) in vec4 aTexCoord3;
layout(location = 6) in vec3 aNormal;

uniform mat4 uProjection;
uniform mat4 uModelView;
uniform mat4 uTextureMatrix[4];
uniform float uPointSize;

out vec4 vColor;
out vec4 vTexCoord[4];

void main()
{
	gl_Position = uProjection * uModelView * vec4(aPosition, 1.0);
	gl_PointSize = uPointSize;
	vColor = aColor;
	vTexCoord[0] = uTextureMatrix[0] * vec4(aTexCoord0.xy, 0.0, 1.0);
	vTexCoord[1] = uTextureMatrix[1] * vec4(aTexCoord1.xy, 0.0, 1.0);
	vTexCoord[2] = uTextureMatrix[2] * vec4(aTexCoord2.xy, 0.0, 1.0);
	vTexCoord[3] = uTextureMatrix[3] * vec4(aTexCoord3.xy, 0.0, 1.0);
}
)GLSL";

	const char* const g_fragmentShader = R"GLSL(
#version 460 compatibility
uniform sampler2D uTexture[4];
uniform int uTextureEnabled[4];
uniform int uTextureMode[4];

in vec4 vColor;
in vec4 vTexCoord[4];
out vec4 fragColor;

void main()
{
	vec4 color = vColor;
	for (int i = 0; i < 4; ++i)
	{
		if (uTextureEnabled[i] == 0)
			continue;

		vec4 texel = texture(uTexture[i], vTexCoord[i].xy);
		if (uTextureMode[i] == 0x1E01)
			color = texel;
		else if (uTextureMode[i] == 0x2100)
			color *= texel;
		else if (uTextureMode[i] == 0x2101)
			color.rgb = mix(color.rgb, texel.rgb, texel.a);
		else if (uTextureMode[i] == 0x0BE2)
		{
			color.rgb = mix(color.rgb, texel.rgb, texel.a);
			color.a *= texel.a;
		}
		else if (uTextureMode[i] == 0x0104)
			color += texel;
	}
	fragColor = color;
}
)GLSL";

	bool LoadFunctions()
	{
		g_genVertexArrays = reinterpret_cast<GenVertexArraysProc>( GL_GetProcAddress( "glGenVertexArrays" ) );
		g_deleteVertexArrays = reinterpret_cast<DeleteVertexArraysProc>( GL_GetProcAddress( "glDeleteVertexArrays" ) );
		g_bindVertexArray = reinterpret_cast<BindVertexArrayProc>( GL_GetProcAddress( "glBindVertexArray" ) );
		g_genBuffers = reinterpret_cast<GenBuffersProc>( GL_GetProcAddress( "glGenBuffers" ) );
		g_deleteBuffers = reinterpret_cast<DeleteBuffersProc>( GL_GetProcAddress( "glDeleteBuffers" ) );
		g_bindBuffer = reinterpret_cast<BindBufferProc>( GL_GetProcAddress( "glBindBuffer" ) );
		g_bufferData = reinterpret_cast<BufferDataProc>( GL_GetProcAddress( "glBufferData" ) );
		g_bufferSubData = reinterpret_cast<BufferSubDataProc>( GL_GetProcAddress( "glBufferSubData" ) );
		g_mapBufferRange = reinterpret_cast<MapBufferRangeProc>( GL_GetProcAddress( "glMapBufferRange" ) );
		g_unmapBuffer = reinterpret_cast<UnmapBufferProc>( GL_GetProcAddress( "glUnmapBuffer" ) );
		g_bufferStorage = reinterpret_cast<BufferStorageProc>( GL_GetProcAddress( "glBufferStorage" ) );
		g_fenceSync = reinterpret_cast<FenceSyncProc>( GL_GetProcAddress( "glFenceSync" ) );
		g_clientWaitSync = reinterpret_cast<ClientWaitSyncProc>( GL_GetProcAddress( "glClientWaitSync" ) );
		g_deleteSync = reinterpret_cast<DeleteSyncProc>( GL_GetProcAddress( "glDeleteSync" ) );
		g_vertexAttribPointer = reinterpret_cast<VertexAttribPointerProc>( GL_GetProcAddress( "glVertexAttribPointer" ) );
		g_enableVertexAttribArray =
			reinterpret_cast<EnableVertexAttribArrayProc>( GL_GetProcAddress( "glEnableVertexAttribArray" ) );
		g_activeTexture = reinterpret_cast<ActiveTextureProc>( GL_GetProcAddress( "glActiveTexture" ) );
		g_uniformMatrix4fv = reinterpret_cast<UniformMatrix4fvProc>( GL_GetProcAddress( "glUniformMatrix4fv" ) );
		g_uniform1iv = reinterpret_cast<Uniform1ivProc>( GL_GetProcAddress( "glUniform1iv" ) );
		g_uniform1f = reinterpret_cast<Uniform1fProc>( GL_GetProcAddress( "glUniform1f" ) );

		return g_genVertexArrays && g_deleteVertexArrays && g_bindVertexArray && g_genBuffers && g_deleteBuffers
			&& g_bindBuffer && g_bufferData && g_bufferSubData && g_vertexAttribPointer && g_enableVertexAttribArray
			&& g_activeTexture && g_uniformMatrix4fv && g_uniform1iv && g_uniform1f && qglDrawArrays && qglUseProgram;
	}

	GLuint CompileShader( GLenum type, const char* source, const char* name )
	{
		GLuint shader = qglCreateShader( type );
		GLint status = GL_FALSE;
		char log[4096];

		qglShaderSource( shader, 1, &source, nullptr );
		qglCompileShader( shader );
		qglGetShaderiv( shader, GL4_COMPILE_STATUS, &status );
		if ( status == GL_TRUE )
			return shader;

		log[0] = '\0';
		qglGetShaderInfoLog( shader, sizeof( log ), nullptr, log );
		Con_Printf( "OpenGL 4.6 shader %s failed: %s\n", name, log );
		qglDeleteShader( shader );
		return 0;
	}

	GLuint CreateProgram()
	{
		GLuint vertexShader = CompileShader( GL4_VERTEX_SHADER, g_vertexShader, "batch vertex" );
		GLuint fragmentShader = CompileShader( GL4_FRAGMENT_SHADER, g_fragmentShader, "batch fragment" );
		GLuint program = 0;
		GLint status = GL_FALSE;
		char log[4096];

		if ( !vertexShader || !fragmentShader )
		{
			if ( vertexShader )
				qglDeleteShader( vertexShader );
			if ( fragmentShader )
				qglDeleteShader( fragmentShader );
			return 0;
		}

		program = qglCreateProgram();
		qglAttachShader( program, vertexShader );
		qglAttachShader( program, fragmentShader );
		qglLinkProgram( program );
		qglGetProgramiv( program, GL4_LINK_STATUS, &status );
		if ( status != GL_TRUE )
		{
			log[0] = '\0';
			qglGetProgramInfoLog( program, sizeof( log ), nullptr, log );
			Con_Printf( "OpenGL 4.6 batch program failed: %s\n", log );
			qglDeleteProgram( program );
			program = 0;
		}

		qglDeleteShader( vertexShader );
		qglDeleteShader( fragmentShader );
		return program;
	}

	void ConfigureVertexArray( GLuint vao, GLuint vbo )
	{
		const GLsizei stride = sizeof( GL4::Vertex );
		g_bindVertexArray( vao );
		g_bindBuffer( GL4_ARRAY_BUFFER, vbo );
		g_vertexAttribPointer( 0, 3, GL_FLOAT, GL_FALSE, stride,
			reinterpret_cast<const void*>( offsetof( GL4::Vertex, position ) ) );
		g_vertexAttribPointer( 1, 4, GL_FLOAT, GL_FALSE, stride,
			reinterpret_cast<const void*>( offsetof( GL4::Vertex, color ) ) );
		for ( GLuint unit = 0; unit < 4; ++unit )
		{
			g_vertexAttribPointer( 2 + unit, 2, GL_FLOAT, GL_FALSE, stride,
				reinterpret_cast<const void*>( offsetof( GL4::Vertex, texcoord ) + unit * sizeof( float[2] ) ) );
		}
		g_vertexAttribPointer( 6, 3, GL_FLOAT, GL_FALSE, stride,
			reinterpret_cast<const void*>( offsetof( GL4::Vertex, normal ) ) );
		for ( GLuint attribute = 0; attribute < 7; ++attribute )
			g_enableVertexAttribArray( attribute );
	}

	void InitializeMappedStream()
	{
		if ( !g_bufferStorage || !g_mapBufferRange || !g_fenceSync || !g_clientWaitSync || !g_deleteSync )
			return;

		constexpr GLbitfield flags = GL4_MAP_WRITE_BIT | GL4_MAP_PERSISTENT_BIT | GL4_MAP_COHERENT_BIT;
		const auto size = static_cast<GLsizeiptr>( g_segmentFences.size() * kStreamSegmentVertices * sizeof( GL4::Vertex ) );
		g_genBuffers( 1, &g_mappedVbo );
		g_bindBuffer( GL4_ARRAY_BUFFER, g_mappedVbo );
		g_bufferStorage( GL4_ARRAY_BUFFER, size, nullptr, flags );
		g_mappedVertices = static_cast<unsigned char*>( g_mapBufferRange( GL4_ARRAY_BUFFER, 0, size, flags ) );
		if ( !g_mappedVertices )
		{
			g_deleteBuffers( 1, &g_mappedVbo );
			g_mappedVbo = 0;
			return;
		}

		g_genVertexArrays( 1, &g_mappedVao );
		ConfigureVertexArray( g_mappedVao, g_mappedVbo );
	}

	bool Initialize()
	{
		if ( g_initialized )
			return true;
		if ( g_initFailed )
			return false;
		if ( R_UseLegacyRender() || !qglCreateShader || !qglCreateProgram || !qglGetUniformLocation )
		{
			g_initFailed = true;
			return false;
		}
		if ( !LoadFunctions() )
		{
			Con_Printf( "OpenGL 4.6 renderer unavailable: required buffer functions were not found.\n" );
			g_initFailed = true;
			return false;
		}
		GLint activeTexture = GL4_TEXTURE0;
		glGetIntegerv( GL4_ACTIVE_TEXTURE, &activeTexture );
		g_activeTextureMirror = static_cast<GLenum>( activeTexture );

		g_program = CreateProgram();
		if ( !g_program )
		{
			g_initFailed = true;
			return false;
		}

		GLint previousProgram = 0;
		GLint previousVao = 0;
		GLint previousBuffer = 0;
		qglGetIntegerv( GL4_CURRENT_PROGRAM, &previousProgram );
		glGetIntegerv( GL4_VERTEX_ARRAY_BINDING, &previousVao );
		glGetIntegerv( GL4_ARRAY_BUFFER_BINDING, &previousBuffer );

		g_genVertexArrays( 1, &g_vao );
		g_genBuffers( 1, &g_vbo );
		g_bindBuffer( GL4_ARRAY_BUFFER, g_vbo );
		g_vboCapacity = kStreamCapacity;
		g_bufferData( GL4_ARRAY_BUFFER, g_vboCapacity, nullptr, GL4_STREAM_DRAW );
		g_vertices.reserve( 32768 );
		g_triangles.reserve( 32768 );
		g_textBatch.reserve( 8192 );
		ConfigureVertexArray( g_vao, g_vbo );
		InitializeMappedStream();
		g_bindVertexArray( static_cast<GLuint>( previousVao ) );
		g_bindBuffer( GL4_ARRAY_BUFFER, static_cast<GLuint>( previousBuffer ) );

		g_projectionLocation = qglGetUniformLocation( g_program, "uProjection" );
		g_modelViewLocation = qglGetUniformLocation( g_program, "uModelView" );
		g_textureMatrixLocation = qglGetUniformLocation( g_program, "uTextureMatrix[0]" );
		g_pointSizeLocation = qglGetUniformLocation( g_program, "uPointSize" );
		for ( GLint unit = 0; unit < 4; ++unit )
		{
			char name[32];
			snprintf( name, sizeof( name ), "uTexture[%d]", unit );
			g_textureLocation[unit] = qglGetUniformLocation( g_program, name );
			snprintf( name, sizeof( name ), "uTextureEnabled[%d]", unit );
			g_textureEnabledLocation[unit] = qglGetUniformLocation( g_program, name );
			snprintf( name, sizeof( name ), "uTextureMode[%d]", unit );
			g_textureModeLocation[unit] = qglGetUniformLocation( g_program, name );
		}

		const GLint samplers[4] = { 0, 1, 2, 3 };
		qglUseProgram( g_program );
		for ( GLint unit = 0; unit < 4; ++unit )
			g_uniform1iv( g_textureLocation[unit], 1, &samplers[unit] );
		qglUseProgram( static_cast<GLuint>( previousProgram ) );

		g_initialized = true;
		Con_Printf( "OpenGL 4.6 shader batch renderer initialized (VAO/VBO).\n" );
		if ( g_mappedVertices )
			Con_Printf( "OpenGL 4.6 persistent vertex streaming enabled.\n" );
		return true;
	}

	bool SupportedPrimitive( GLenum mode )
	{
		switch ( mode )
		{
		case GL_POINTS:
		case GL_LINES:
		case GL_LINE_LOOP:
		case GL_LINE_STRIP:
		case GL_TRIANGLES:
		case GL_TRIANGLE_STRIP:
		case GL_TRIANGLE_FAN:
		case GL_QUADS:
		case GL_QUAD_STRIP:
		case GL_POLYGON:
			return true;
		default:
			return false;
		}
	}

	GLint TextureUnit( GLenum target );

	GLenum NormalizeTextureUnit( GLenum texture )
	{
		const GLint unit = TextureUnit( texture );
		return unit >= 0 ? static_cast<GLenum>( GL4_TEXTURE0 + unit ) : texture;
	}

	void SelectTexture( GLenum texture )
	{
		texture = NormalizeTextureUnit( texture );
		if ( texture == g_activeTextureMirror )
			return;
		g_activeTexture( texture );
		g_activeTextureMirror = texture;
	}

	bool UpdateTextureState()
	{
		if ( g_stateCacheValid )
			return g_cachedStateSupported;

		auto& state = g_cachedState;
		const GLenum previousTexture = g_activeTextureMirror;
		bool supported = true;
		for ( GLint unit = 0; unit < 4 && supported; ++unit )
		{
			auto& unitState = g_textureUnitStates[unit];
			if ( unitState == TextureUnitState::Dirty )
			{
				SelectTexture( GL4_TEXTURE0 + unit );
				state.enabled[unit] = glIsEnabled( GL_TEXTURE_2D ) != GL_FALSE;
				if ( state.enabled[unit] )
				{
					glGetTexEnviv( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &state.modes[unit] );
					const GLint mode = state.modes[unit];
					supported = mode == GL_REPLACE || mode == GL_MODULATE || mode == GL_DECAL ||
						mode == GL_BLEND || mode == GL_ADD;
					glGetFloatv( GL_TEXTURE_MATRIX, state.matrices[unit] );
				}
				else
				{
					state.modes[unit] = 0;
					std::fill_n( state.matrices[unit], 16, 0.0f );
				}
				if ( glIsEnabled( GL4_TEXTURE_RECTANGLE ) || glIsEnabled( GL4_TEXTURE_1D )
					|| glIsEnabled( GL4_TEXTURE_3D ) || glIsEnabled( GL4_TEXTURE_CUBE_MAP ) )
					supported = false;
				unitState = supported ? TextureUnitState::Supported : TextureUnitState::Unsupported;
			}
			supported = unitState == TextureUnitState::Supported;
		}
		SelectTexture( previousTexture );
		g_cachedStateSupported = supported;
		g_stateCacheValid = true;
		return supported;
	}

	bool CanBatch()
	{
		if ( glIsEnabled( GL_FOG ) )
			return false;
		GLint listMode = 0;
		glGetIntegerv( GL4_LIST_MODE, &listMode );
		return listMode == 0 && UpdateTextureState();
	}

	bool BuildTriangles()
	{
		g_triangles.clear();
		const size_t count = g_vertices.size();
		if ( g_primitiveMode == GL_QUADS )
		{
			g_triangles.reserve( count / 4 * 6 );
			for ( size_t i = 0; i + 3 < count; i += 4 )
			{
				g_triangles.push_back( g_vertices[i] );
				g_triangles.push_back( g_vertices[i + 1] );
				g_triangles.push_back( g_vertices[i + 2] );
				g_triangles.push_back( g_vertices[i] );
				g_triangles.push_back( g_vertices[i + 2] );
				g_triangles.push_back( g_vertices[i + 3] );
			}
			return true;
		}
		if ( g_primitiveMode == GL_QUAD_STRIP )
		{
			if ( count >= 4 )
				g_triangles.reserve( ( count / 2 - 1 ) * 6 );
			for ( size_t i = 0; i + 3 < count; i += 2 )
			{
				g_triangles.push_back( g_vertices[i] );
				g_triangles.push_back( g_vertices[i + 1] );
				g_triangles.push_back( g_vertices[i + 2] );
				g_triangles.push_back( g_vertices[i + 2] );
				g_triangles.push_back( g_vertices[i + 1] );
				g_triangles.push_back( g_vertices[i + 3] );
			}
			return true;
		}
		return false;
	}

	void AppendStudioTriangles()
	{
		// Keep triangle order and the last (provoking) vertex of each primitive.
		const bool fan = g_primitiveMode == GL_TRIANGLE_FAN;
		for ( std::size_t i = 2; i < g_vertices.size(); ++i )
		{
			const bool reverse = !fan && ( i & 1 );
			g_triangles.push_back( g_vertices[fan ? 0 : i - ( reverse ? 1 : 2 )] );
			g_triangles.push_back( g_vertices[i - ( reverse ? 2 : 1 )] );
			g_triangles.push_back( g_vertices[i] );
		}
	}

	void UploadState( const TextureState& texture, GLenum mode )
	{
		if ( !g_matrixCacheValid )
		{
			glGetFloatv( GL_PROJECTION_MATRIX, g_cachedProjection );
			glGetFloatv( GL_MODELVIEW_MATRIX, g_cachedModelView );
			g_matrixCacheValid = true;
		}

		// Uniforms are stored in the batch program and survive switching to another program.
		if ( !g_uniformsValid || std::memcmp( g_uploadedProjection, g_cachedProjection, sizeof( g_cachedProjection ) ) )
		{
			g_uniformMatrix4fv( g_projectionLocation, 1, GL_FALSE, g_cachedProjection );
			std::memcpy( g_uploadedProjection, g_cachedProjection, sizeof( g_cachedProjection ) );
		}
		if ( !g_uniformsValid || std::memcmp( g_uploadedModelView, g_cachedModelView, sizeof( g_cachedModelView ) ) )
		{
			g_uniformMatrix4fv( g_modelViewLocation, 1, GL_FALSE, g_cachedModelView );
			std::memcpy( g_uploadedModelView, g_cachedModelView, sizeof( g_cachedModelView ) );
		}
		if ( !g_uniformsValid || std::memcmp( g_uploadedTextures.matrices, texture.matrices, sizeof( texture.matrices ) ) )
			g_uniformMatrix4fv( g_textureMatrixLocation, 4, GL_FALSE, &texture.matrices[0][0] );
		if ( !g_uniformsValid || g_uploadedTextures.enabled != texture.enabled )
			g_uniform1iv( g_textureEnabledLocation[0], 4, texture.enabled.data() );
		if ( !g_uniformsValid || g_uploadedTextures.modes != texture.modes )
			g_uniform1iv( g_textureModeLocation[0], 4, texture.modes.data() );
		g_uploadedTextures = texture;
		g_uniformsValid = true;
		if ( mode == GL_POINTS )
		{
			GLfloat pointSize = 1.0f;
			glGetFloatv( GL_POINT_SIZE, &pointSize );
			g_uniform1f( g_pointSizeLocation, pointSize );
		}
	}

	bool TryStreamMapped( const std::vector<GL4::Vertex>& vertices, GLint& first )
	{
		if ( !g_mappedVertices || vertices.size() > static_cast<std::size_t>( kStreamSegmentVertices ) )
			return false;

		const auto count = static_cast<GLint>( vertices.size() );
		if ( count > kStreamSegmentVertices - g_segmentUsed )
		{
			const auto next = ( g_streamSegment + 1 ) % g_segmentFences.size();
			Sync& fence = g_segmentFences[next];
			if ( fence )
			{
				const GLenum result = g_clientWaitSync( fence, 0, 0 );
				if ( result != GL4_ALREADY_SIGNALED && result != GL4_CONDITION_SATISFIED )
					return false; // Use the mutable stream rather than waiting for the GPU.
				g_deleteSync( fence );
				fence = nullptr;
			}

			g_segmentFences[g_streamSegment] = g_fenceSync( GL4_SYNC_GPU_COMMANDS_COMPLETE, 0 );
			if ( !g_segmentFences[g_streamSegment] )
			{
				g_mappedVertices = nullptr;
				return false;
			}
			g_streamSegment = next;
			g_segmentUsed = 0;
		}

		first = static_cast<GLint>( g_streamSegment ) * kStreamSegmentVertices + g_segmentUsed;
		std::memcpy( g_mappedVertices + first * sizeof( GL4::Vertex ), vertices.data(), vertices.size() * sizeof( GL4::Vertex ) );
		g_segmentUsed += count;
		return true;
	}

	GLint StreamVertices( const std::vector<GL4::Vertex>& vertices )
	{
		const GLsizeiptr size = static_cast<GLsizeiptr>( vertices.size() * sizeof( GL4::Vertex ) );
		if ( size > g_vboCapacity - g_vboOffset )
		{
			// Orphan on wrap; outstanding draws may still be using the previous store.
			g_vboCapacity = (std::max)( (std::max)( g_vboCapacity, kStreamCapacity ), size );
			g_bufferData( GL4_ARRAY_BUFFER, g_vboCapacity, nullptr, GL4_STREAM_DRAW );
			g_vboOffset = 0;
		}
		bool uploaded = false;
		if ( g_mapBufferRange && g_unmapBuffer )
		{
			const GLbitfield flags = GL4_MAP_WRITE_BIT | GL4_MAP_INVALIDATE_RANGE_BIT | GL4_MAP_UNSYNCHRONIZED_BIT;
			if ( void* destination = g_mapBufferRange( GL4_ARRAY_BUFFER, g_vboOffset, size, flags ) )
			{
				std::memcpy( destination, vertices.data(), size );
				uploaded = g_unmapBuffer( GL4_ARRAY_BUFFER ) == GL_TRUE;
				if ( !uploaded )
				{
					g_bufferData( GL4_ARRAY_BUFFER, g_vboCapacity, nullptr, GL4_STREAM_DRAW );
					g_vboOffset = 0;
				}
			}
		}
		if ( !uploaded )
			g_bufferSubData( GL4_ARRAY_BUFFER, g_vboOffset, size, vertices.data() );
		const GLint first = static_cast<GLint>( g_vboOffset / sizeof( GL4::Vertex ) );
		g_vboOffset += size;
		return first;
	}

	void DrawVertices( GLenum mode, const std::vector<GL4::Vertex>& vertices, const TextureState& texture )
	{
		if ( vertices.empty() )
			return;

		GLint first;
		if ( TryStreamMapped( vertices, first ) )
			g_bindVertexArray( g_mappedVao );
		else
		{
			g_bindVertexArray( g_vao );
			g_bindBuffer( GL4_ARRAY_BUFFER, g_vbo );
			first = StreamVertices( vertices );
			g_bindBuffer( GL4_ARRAY_BUFFER, 0 );
		}

		qglUseProgram( g_program );
		UploadState( texture, mode );
		qglDrawArrays( mode, first, static_cast<GLsizei>( vertices.size() ) );
		// R_UseProgram tracks the engine's explicit shader; the batch binding is temporary.
		qglUseProgram( g_explicitProgram );
		g_bindVertexArray( 0 );
	}

	GLint TextureUnit( GLenum target )
	{
		if ( target >= GL4_TEXTURE0 && target < GL4_TEXTURE0 + 4 )
			return static_cast<GLint>( target - GL4_TEXTURE0 );
		if ( target >= GL4_TEXTURE0_SGIS && target < GL4_TEXTURE0_SGIS + 4 )
			return static_cast<GLint>( target - GL4_TEXTURE0_SGIS );
		return -1;
	}
}

namespace GL4
{
	void InvalidateMatrixCache()
	{
		g_matrixCacheValid = false;
	}

	void InvalidateStateCache()
	{
		g_textureUnitStates.fill( TextureUnitState::Dirty );
		g_stateCacheValid = false;
	}

	void InvalidateTextureUnit()
	{
		const GLint unit = TextureUnit( g_activeTextureMirror );
		if ( unit >= 0 )
		{
			g_textureUnitStates[unit] = TextureUnitState::Dirty;
			g_stateCacheValid = false;
		}
	}

	void Shutdown()
	{
		if ( g_program )
			qglDeleteProgram( g_program );
		if ( g_vao )
			g_deleteVertexArrays( 1, &g_vao );
		if ( g_vbo )
			g_deleteBuffers( 1, &g_vbo );
		for ( Sync& fence : g_segmentFences )
		{
			if ( fence )
				g_deleteSync( fence );
			fence = nullptr;
		}
		if ( g_mappedVao )
			g_deleteVertexArrays( 1, &g_mappedVao );
		if ( g_mappedVbo )
			g_deleteBuffers( 1, &g_mappedVbo );
		g_mappedVao = 0;
		g_mappedVbo = 0;
		g_mappedVertices = nullptr;
		g_streamSegment = 0;
		g_segmentUsed = 0;
		g_program = 0;
		g_vao = 0;
		g_vbo = 0;
		g_vboCapacity = 0;
		g_vboOffset = 0;
		g_initialized = false;
		g_initFailed = false;
		g_capturing = false;
		g_studioMesh = false;
		InvalidateStateCache();
		g_matrixCacheValid = false;
		g_uniformsValid = false;
		g_explicitProgram = 0;
		g_vertices.clear();
		g_triangles.clear();
		g_textBatch.clear();
		g_activeTextureMirror = GL4_TEXTURE0;
	}

	bool Begin( GLenum mode )
	{
		if ( !g_studioMesh )
		{
			if ( R_UseLegacyRender() || !SupportedPrimitive( mode ) || g_explicitProgram )
				return false;
			if ( !Initialize() || !CanBatch() )
				return false;
		}
		g_primitiveMode = mode;
		g_vertices.clear();
		g_capturing = true;
		return true;
	}

	bool End()
	{
		if ( !g_capturing )
			return false;
		g_capturing = false;
		if ( g_studioMesh )
		{
			AppendStudioTriangles();
			return true;
		}
		const bool expanded = BuildTriangles();
		GLenum mode = g_primitiveMode;
		if ( expanded )
			mode = GL_TRIANGLES;
		else if ( mode == GL_POLYGON )
			mode = GL_TRIANGLE_FAN;
		DrawVertices( mode, expanded ? g_triangles : g_vertices, g_cachedState );
		g_vertices.clear();
		return true;
	}

	bool IsCapturing()
	{
		return g_capturing;
	}

	bool BeginStudioMesh()
	{
		if ( R_UseLegacyRender() || g_capturing || g_studioMesh || g_explicitProgram || !Initialize() || !CanBatch() )
			return false;
		g_triangles.clear();
		g_studioMesh = true;
		return true;
	}

	void EndStudioMesh()
	{
		g_studioMesh = false;
		DrawVertices( GL_TRIANGLES, g_triangles, g_cachedState );
	}

	void SetActiveTexture( GLenum texture )
	{
		g_activeTextureMirror = NormalizeTextureUnit( texture );
	}

	void Color3f( float red, float green, float blue )
	{
		g_currentVertex.color[0] = red;
		g_currentVertex.color[1] = green;
		g_currentVertex.color[2] = blue;
		g_currentVertex.color[3] = 1.0f;
	}

	void Color4f( float red, float green, float blue, float alpha )
	{
		g_currentVertex.color[0] = red;
		g_currentVertex.color[1] = green;
		g_currentVertex.color[2] = blue;
		g_currentVertex.color[3] = alpha;
	}

	void Color4ub( GLubyte red, GLubyte green, GLubyte blue, GLubyte alpha )
	{
		Color4f( red / 255.0f, green / 255.0f, blue / 255.0f, alpha / 255.0f );
	}

	void Color4ubv( const GLubyte* color )
	{
		Color4ub( color[0], color[1], color[2], color[3] );
	}

	void TexCoord2f( float s, float t )
	{
		const GLint unit = TextureUnit( g_activeTextureMirror );
		if ( unit >= 0 && unit < 4 )
		{
			g_currentVertex.texcoord[unit][0] = s;
			g_currentVertex.texcoord[unit][1] = t;
		}
	}

	void TexCoord2fv( const float* coord )
	{
		TexCoord2f( coord[0], coord[1] );
	}

	void MTexCoord2f( GLenum target, float s, float t )
	{
		const GLint unit = TextureUnit( target );
		if ( unit >= 0 && unit < 4 )
		{
			g_currentVertex.texcoord[unit][0] = s;
			g_currentVertex.texcoord[unit][1] = t;
		}
	}

	bool Vertex2f( float x, float y )
	{
		return Vertex3f( x, y, 0.0f );
	}

	bool Vertex3f( float x, float y, float z )
	{
		if ( !g_capturing )
			return false;
		g_currentVertex.position[0] = x;
		g_currentVertex.position[1] = y;
		g_currentVertex.position[2] = z;
		g_vertices.push_back( g_currentVertex );
		return true;
	}

	bool Vertex3fv( const float* vertex )
	{
		return Vertex3f( vertex[0], vertex[1], vertex[2] );
	}

	void SetExplicitProgram( GLuint program )
	{
		g_explicitProgram = program;
	}

	bool DrawTextBatch( const float* vertices, int vertexCount, int stride, int positionOffset, int texcoordOffset,
		float red, float green, float blue, float alpha )
	{
		if ( R_UseLegacyRender() || g_capturing || !Initialize() )
			return false;
		if ( !UpdateTextureState() )
		{
			// The legacy text path supplies CPU pointers, rather than offsets into the batch VBO.
			g_bindVertexArray( 0 );
			g_bindBuffer( GL4_ARRAY_BUFFER, 0 );
			return false;
		}

		g_textBatch.clear();
		g_textBatch.reserve( vertexCount );
		for ( int i = 0; i < vertexCount; ++i )
		{
			const float* source = vertices + i * stride;
			Vertex vertex{};
			vertex.position[0] = source[positionOffset];
			vertex.position[1] = source[positionOffset + 1];
			vertex.color[0] = red;
			vertex.color[1] = green;
			vertex.color[2] = blue;
			vertex.color[3] = alpha;
			vertex.texcoord[0][0] = source[texcoordOffset];
			vertex.texcoord[0][1] = source[texcoordOffset + 1];
			g_textBatch.push_back( vertex );
		}
		DrawVertices( GL_TRIANGLES, g_textBatch, g_cachedState );
		return true;
	}
}
