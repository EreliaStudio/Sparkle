#version 460 core

layout(location = 0) in vec3 inPosition;
uniform mat4 uViewProjection;
uniform vec3 uStart;
uniform vec3 uEnd;

void main()
{
	gl_Position = uViewProjection * vec4(mix(uStart, uEnd, inPosition.x), 1.0);
}
