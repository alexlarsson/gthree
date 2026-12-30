#include <vsm_packing>

uniform sampler2D shadowPass;
uniform float blurRadius;
uniform int blurSamples;
uniform int horizontalPass;

void main() {

	vec2 texel = 1.0 / vec2( textureSize( shadowPass, 0 ) );
	vec2 direction = horizontalPass == 0 ? vec2( 0.0, 1.0 ) : vec2( 1.0, 0.0 );
	vec2 moments = vec2( 0.0 );

	for ( int i = 0; i < blurSamples; i ++ ) {

		float offset = blurSamples == 1 ? 0.0 : 2.0 * float( i ) / float( blurSamples - 1 ) - 1.0;
		vec2 uv = ( gl_FragCoord.xy + direction * offset * blurRadius ) * texel;
		vec4 sampleValue = texture2D( shadowPass, uv );
		vec2 distribution = horizontalPass == 0 ? vec2( sampleValue.r, 0.0 )
		                                        : unpackShadowDistribution( sampleValue );
		moments += vec2( distribution.x, dot( distribution, distribution ) );

	}

	moments /= float( blurSamples );
	float deviation = sqrt( max( 0.0, moments.y - moments.x * moments.x ) );
	gl_FragColor = packShadowDistribution( vec2( moments.x, deviation ) );

}
