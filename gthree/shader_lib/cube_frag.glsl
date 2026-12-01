uniform samplerCube tCube;
uniform float opacity;
uniform mat3 backgroundRotation;

varying vec3 vWorldDirection;

void main() {

	vec4 texColor = textureCube( tCube, backgroundRotation * vWorldDirection );

	gl_FragColor = texColor;
	gl_FragColor.a *= opacity;

	#include <tonemapping_fragment>
	#include <colorspace_fragment>

}
