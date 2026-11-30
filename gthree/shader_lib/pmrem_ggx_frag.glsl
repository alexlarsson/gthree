#define GGX_SAMPLES 256u

varying vec3 vOutputDirection;

uniform samplerCube envMap;
uniform float roughness;
uniform float lodBias;

#include <common>

// Van der Corput radical inverse
float radicalInverse_VdC( uint bits ) {

	bits = ( bits << 16u ) | ( bits >> 16u );
	bits = ( ( bits & 0x55555555u ) << 1u ) | ( ( bits & 0xAAAAAAAAu ) >> 1u );
	bits = ( ( bits & 0x33333333u ) << 2u ) | ( ( bits & 0xCCCCCCCCu ) >> 2u );
	bits = ( ( bits & 0x0F0F0F0Fu ) << 4u ) | ( ( bits & 0xF0F0F0F0u ) >> 4u );
	bits = ( ( bits & 0x00FF00FFu ) << 8u ) | ( ( bits & 0xFF00FF00u ) >> 8u );
	return float( bits ) * 2.3283064365386963e-10; // / 0x100000000

}

// Hammersley sequence
vec2 hammersley( uint i, uint N ) {

	return vec2( float( i ) / float( N ), radicalInverse_VdC( i ) );

}

void main() {

	vec3 N = normalize( vOutputDirection );

	// For very low roughness, just sample the environment directly
	if ( roughness < 0.001 ) {

		gl_FragColor = vec4( textureLod( envMap, N, 0.0 ).rgb, 1.0 );
		return;

	}

	float alpha = roughness * roughness;
	float alpha2 = alpha * alpha;

	// Tangent space basis for VNDF sampling
	vec3 up = abs( N.z ) < 0.999 ? vec3( 0.0, 0.0, 1.0 ) : vec3( 1.0, 0.0, 0.0 );
	vec3 tangent = normalize( cross( up, N ) );
	vec3 bitangent = cross( N, tangent );

	vec3 prefilteredColor = vec3( 0.0 );
	float totalWeight = 0.0;

	for ( uint i = 0u; i < GGX_SAMPLES; i ++ ) {

		vec2 Xi = hammersley( i, GGX_SAMPLES );

		// With V = N, sample the reflected direction directly.
		float invQ = 1.0 / ( 1.0 - Xi.x + alpha2 * Xi.x );
		float NdotL = ( 1.0 - Xi.x - alpha2 * Xi.x ) * invQ;

		if ( NdotL > 0.0 ) {

			float phi = 2.0 * PI * Xi.y;
			float sinTheta = 2.0 * alpha * sqrt( Xi.x * ( 1.0 - Xi.x ) ) * invQ;
			vec3 L = N * NdotL + ( tangent * cos( phi ) + bitangent * sin( phi ) ) * sinTheta;

			// Match the source mip to the sample's solid angle. The terms
			// independent of the sample are precomputed in lodBias.
			float d = alpha2 * invQ;
			float lod = max( log2( d ) + lodBias, 0.0 );

			// Weight by NdotL for the split-sum approximation
			prefilteredColor += textureLod( envMap, L, lod ).rgb * NdotL;
			totalWeight += NdotL;

		}

	}

	gl_FragColor = vec4( prefilteredColor / totalWeight, 1.0 );

}
