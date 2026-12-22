#version 330 core
#include LogDepth.inc

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec2 a_TexCoord;

uniform mat4 u_ViewProjection;
uniform mat4 u_Model;
out vec2 TexCoord;
out float flogz;

void main()
{
	vec4 clipPos = u_ViewProjection * u_Model * vec4(a_Position, 1.0);
	gl_Position = clipPos;
	flogz = max(1e-6, clipPos.w + 1.0);
	TexCoord = a_TexCoord;
}
