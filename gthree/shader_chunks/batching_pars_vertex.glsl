#ifdef USE_BATCHING
	uniform mat4 batchingTransform;
	uniform vec4 batchingColor;

	#ifdef USE_BATCHING_MULTI_DRAW
		uniform sampler2D batchingDrawData;
		uniform int batchingDrawOffset;

		ivec2 batchingDataAddress() {
			int width = textureSize( batchingDrawData, 0 ).x;
			int index = ( gl_DrawIDARB + batchingDrawOffset ) * 5;
			return ivec2( index % width, index / width );
		}
	#endif

	mat4 getBatchingMatrix() {
		#ifdef USE_BATCHING_MULTI_DRAW
			if ( batchingDrawOffset >= 0 ) {
				ivec2 p = batchingDataAddress();
				return mat4(
					texelFetch( batchingDrawData, p, 0 ),
					texelFetch( batchingDrawData, p + ivec2( 1, 0 ), 0 ),
					texelFetch( batchingDrawData, p + ivec2( 2, 0 ), 0 ),
					texelFetch( batchingDrawData, p + ivec2( 3, 0 ), 0 )
				);
			}
		#endif
		return batchingTransform;
	}

	vec4 getBatchingColor() {
		#ifdef USE_BATCHING_MULTI_DRAW
			if ( batchingDrawOffset >= 0 ) {
				return texelFetch( batchingDrawData, batchingDataAddress() + ivec2( 4, 0 ), 0 );
			}
		#endif
		return batchingColor;
	}
#endif
