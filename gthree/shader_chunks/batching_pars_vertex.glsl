#ifdef USE_BATCHING
	uniform mat4 batchingTransform;
	uniform vec4 batchingColor;

	mat4 getBatchingMatrix() {
		return batchingTransform;
	}

	vec4 getBatchingColor() {
		return batchingColor;
	}
#endif
