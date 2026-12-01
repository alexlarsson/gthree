#include <common>

varying vec2 vUv;

uniform sampler2D colorTexture;
uniform vec2 invSize;
uniform vec2 direction;
uniform float centerWeight;
uniform float gaussianOffsets[KERNEL_PAIRS];
uniform float gaussianWeights[KERNEL_PAIRS];

void main() {

	vec3 diffuseSum = texture2D( colorTexture, vUv ).rgb * centerWeight;

	for ( int i = 0; i < KERNEL_PAIRS; i ++ ) {

		vec2 uvOffset = direction * invSize * gaussianOffsets[ i ];
		vec3 sample1 = texture2D( colorTexture, vUv + uvOffset ).rgb;
		vec3 sample2 = texture2D( colorTexture, vUv - uvOffset ).rgb;
		diffuseSum += ( sample1 + sample2 ) * gaussianWeights[ i ];

	}

	gl_FragColor = vec4( diffuseSum, 1.0 );

}
