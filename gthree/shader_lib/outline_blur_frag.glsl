#include <common>
varying vec2 vUv;
uniform sampler2D colorTexture;
uniform vec2 texSize;
uniform vec2 direction;
uniform float kernelRadius;

float gaussianPdf(in float x, in float sigma) {
	return 0.39894 * exp( -0.5 * x * x/( sigma * sigma))/sigma;
}

void main() {
	if (kernelRadius <= 0.0) { gl_FragColor = texture2D(colorTexture, vUv); return; }
	vec2 invSize = 1.0 / texSize;
	float sigma = kernelRadius/2.0;
	float weightSum = gaussianPdf(0.0, sigma);
	vec4 diffuseSum = texture2D( colorTexture, vUv) * weightSum;
	vec2 delta = direction * invSize * kernelRadius/float(MAX_RADIUS);
	vec2 uvOffset = delta;
	for( int i = 1; i <= MAX_RADIUS; i ++ ) {
		float x = kernelRadius * float(i) / float(MAX_RADIUS);
		float w = gaussianPdf(x, sigma);
		vec4 sample1 = texture2D( colorTexture, vUv + uvOffset);
		vec4 sample2 = texture2D( colorTexture, vUv - uvOffset);
		diffuseSum += ((sample1 + sample2) * w);
		weightSum += (2.0 * w);
		uvOffset += delta;
	}
	gl_FragColor = diffuseSum/weightSum;
}
