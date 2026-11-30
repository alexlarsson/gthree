varying vec3 vOutputDirection;

uniform samplerCube envMap;
uniform float roughness;
uniform float sourceLod;
uniform int sourceSize;

void main() {

	vec3 N = normalize( vOutputDirection );

	float alpha = roughness * roughness;
	float alpha2 = alpha * alpha;

	float texelSize = 2.0 / float( sourceSize );

	vec3 prefilteredColor = vec3( 0.0 );
	float totalWeight = 0.0;

	// Pair opposite texels: only the one in N's hemisphere contributes.
	for ( int face = 0; face < 3; face ++ ) {

		for ( int y = 0; y < sourceSize; y ++ ) {

			for ( int x = 0; x < sourceSize; x ++ ) {

				vec2 uv = ( vec2( x, y ) + 0.5 ) * texelSize - 1.0;
				vec3 texelDirection = face == 0 ? vec3( 1.0, uv ) : ( face == 1 ? vec3( uv.x, 1.0, uv.y ) : vec3( uv, 1.0 ) );

				float invDistance = inversesqrt( 1.0 + dot( uv, uv ) );
				float NdotL = dot( N, texelDirection );
				texelDirection *= NdotL < 0.0 ? - 1.0 : 1.0;
				NdotL = abs( NdotL ) * invDistance;

				// With V = N, NdotH squared is ( 1 + NdotL ) / 2. Common factors
				// in the GGX distribution and texel solid angle cancel when normalized.
				float d = 1.0 + alpha2 + ( alpha2 - 1.0 ) * NdotL;
				float weight = NdotL * invDistance * invDistance * invDistance / ( d * d );

				prefilteredColor += textureLod( envMap, texelDirection, sourceLod ).rgb * weight;
				totalWeight += weight;

			}

		}

	}

	gl_FragColor = vec4( prefilteredColor / totalWeight, 1.0 );

}
