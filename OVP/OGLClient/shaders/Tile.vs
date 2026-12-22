#version 330 core
#include LogDepth.inc

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_TexCoord1;
layout(location = 3) in vec2 a_TexCoord2;

uniform mat4 u_ViewProjection;
uniform mat4 u_View;
uniform mat4 u_Model;
uniform vec3 sundir;
out vec2 TexCoord;
out vec3 Normal;
out vec4 eyeSpacePosition;
out vec3 FragPos;
out float flogz;

void main()
{
	vec4 worldPos = u_Model * vec4(a_Position, 1.0);
	vec4 clipPos = u_ViewProjection * worldPos;
	gl_Position = clipPos;
	flogz = max(1e-6, clipPos.w + 1.0);
	TexCoord = a_TexCoord1;
	Normal = mat3(u_Model) * a_Normal;
	FragPos = worldPos.xyz;
	eyeSpacePosition = u_View * worldPos;
}
