uniform sampler2D tEquirect;
uniform mat3 backgroundRotation;

varying vec3 vWorldDirection;

#include <common>

void main() {

	vec3 direction = normalize( backgroundRotation * vWorldDirection );

	vec2 sampleUV = equirectUv( direction );

	gl_FragColor = texture2D( tEquirect, sampleUV );

	#include <tonemapping_fragment>
	#include <colorspace_fragment>

}
