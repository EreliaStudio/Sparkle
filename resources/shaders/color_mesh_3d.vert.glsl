#version 460 core

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
uniform mat4 uModel;
uniform mat4 uViewProjection;
layout(location = 2) out vec3 worldNormal;
layout(location = 3) out vec3 worldPosition;

void main()
{
	vec4 position = uModel * vec4(inPosition, 1.0);
	gl_Position = uViewProjection * position;
	worldPosition = position.xyz;
	mat3 linear = mat3(uModel);
	// Inverse transpose for nonuniform scale and shear. A collapsed
	// transform has no uniquely defined normal, so use a finite fallback.
	worldNormal = abs(determinant(linear)) > 1e-20
		? transpose(inverse(linear)) * inNormal
		: inNormal;
}
