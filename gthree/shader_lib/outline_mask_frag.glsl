uniform highp sampler2D selectedDepth;
uniform highp sampler2D sceneDepth;
uniform float cameraNear;
uniform float cameraFar;
varying vec2 vUv;
#include <packing>

float viewZ(float depth) {
#if PERSPECTIVE_CAMERA == 1
	return perspectiveDepthToViewZ(depth, cameraNear, cameraFar);
#else
	return orthographicDepthToViewZ(depth, cameraNear, cameraFar);
#endif
}

void main() {
	float selected = texture2D(selectedDepth, vUv).r;
	float other = texture2D(sceneDepth, vUv).r;
	if (selected >= 1.0) {
		gl_FragColor = vec4(1.0);
	} else {
		float hidden = viewZ(selected) < viewZ(other) - 0.0001 ? 1.0 : 0.0;
		gl_FragColor = vec4(0.0, hidden, 1.0, 1.0);
	}
}
