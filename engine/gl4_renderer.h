#pragma once

#include <Windows.h>
#include <GL/gl.h>

namespace GL4
{
	struct Vertex
	{
		float position[3];
		float color[4];
		float texcoord[4][2];
		float normal[3];
	};

	void Shutdown();
	bool Begin( GLenum mode );
	bool End();
	bool IsCapturing();
	bool BeginStudioMesh();
	void EndStudioMesh();

	void Color3f( float red, float green, float blue );
	void Color4f( float red, float green, float blue, float alpha );
	void Color4ub( GLubyte red, GLubyte green, GLubyte blue, GLubyte alpha );
	void Color4ubv( const GLubyte* color );
	void TexCoord2f( float s, float t );
	void TexCoord2fv( const float* coord );
	void MTexCoord2f( GLenum target, float s, float t );
	void SetActiveTexture( GLenum texture );
	void InvalidateStateCache();
	void InvalidateTextureUnit();
	void InvalidateMatrixCache();

	bool Vertex2f( float x, float y );
	bool Vertex3f( float x, float y, float z );
	bool Vertex3fv( const float* vertex );

	void SetExplicitProgram( GLuint program );
	bool DrawTextBatch( const float* vertices, int vertexCount, int stride, int positionOffset, int texcoordOffset,
		float red, float green, float blue, float alpha );
}
