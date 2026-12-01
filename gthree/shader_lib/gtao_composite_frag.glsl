uniform sampler2D tDiffuse;
uniform sampler2D tAO;
uniform sampler2D tNormal;
uniform sampler2D tDepth;
uniform float intensity;
uniform float cameraNear;
uniform float cameraFar;
uniform int outputMode;
varying vec2 vUv;
#include <packing>

void main() {
	vec4 source = texture2D( tDiffuse, vUv );
	if (outputMode == 3) {
		gl_FragColor = texture2D( tNormal, vUv );
	} else if (outputMode == 4) {
		float depth = texture2D( tDepth, vUv ).r;
		#if PERSPECTIVE_CAMERA == 1
			float viewZ = perspectiveDepthToViewZ(depth, cameraNear, cameraFar);
			depth = viewZToOrthographicDepth(viewZ, cameraNear, cameraFar);
		#endif
		gl_FragColor = vec4(vec3(1.0 - depth), 1.0);
	} else if (outputMode != 0) {
		gl_FragColor = texture2D( tAO, vUv );
	} else if (intensity <= 0.0) {
		gl_FragColor = source;
	} else {
		vec3 ao = texture2D( tAO, vUv ).rgb;
		gl_FragColor = vec4(source.rgb * mix(vec3(1.0), ao, intensity), source.a);
	}
}
