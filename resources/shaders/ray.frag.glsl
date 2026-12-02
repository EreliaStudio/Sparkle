#version 460 core

uniform vec3 uColor;
layout(location = 0) out vec4 outColor;

void main()
{
	outColor = vec4(uColor, 1.0);
}
