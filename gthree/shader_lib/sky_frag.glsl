// Cloud shading adapted from three.js Sky, copyright (c) 2010-2026 three.js authors (MIT, see COPYING).

varying vec3 vWorldPosition;
varying vec3 vSunDirection;
varying vec3 vBetaR;
varying vec3 vBetaM;
varying float vSunE;

uniform float mieDirectionalG;
uniform float showSunDisc;
uniform vec3 up;
uniform float cloudScale;
uniform float cloudSpeed;
uniform float cloudCoverage;
uniform float cloudDensity;
uniform float cloudElevation;
uniform float time;

vec2 gradient( vec2 i ) {
	vec3 p = fract( i.xyx * vec3( 0.1031, 0.1030, 0.0973 ) );
	p += dot( p, p.yzx + 33.33 );
	return fract( ( p.xx + p.yz ) * p.zy ) * 2.0 - 1.0;
}

float cloudNoise( vec2 p ) {
	vec2 i = floor( p );
	vec2 f = fract( p );
	vec2 u = f * f * f * ( f * ( f * 6.0 - 15.0 ) + 10.0 );
	float a = dot( gradient( i ), f );
	float b = dot( gradient( i + vec2( 1.0, 0.0 ) ), f - vec2( 1.0, 0.0 ) );
	float c = dot( gradient( i + vec2( 0.0, 1.0 ) ), f - vec2( 0.0, 1.0 ) );
	float d = dot( gradient( i + vec2( 1.0, 1.0 ) ), f - vec2( 1.0, 1.0 ) );
	return mix( mix( a, b, u.x ), mix( c, d, u.x ), u.y ) * 1.6;
}

float cloudFbm( vec2 p, float drift ) {
	float result = 0.0;
	float amplitude = 1.0;
	for ( int i = 0; i < 4; i ++ ) {
		result += amplitude * cloudNoise( p );
		amplitude *= 0.5;
		p = p * 2.0 + drift;
	}
	return result;
}

const float pi = 3.141592653589793238462643383279502884197169;

const float n = 1.0003;
const float N = 2.545E25;

const float rayleighZenithLength = 8.4E3;
const float mieZenithLength = 1.25E3;
const float sunAngularDiameterCos = 0.999956676946448443553574619906976478926848692873900859324;

const float THREE_OVER_SIXTEENPI = 0.05968310365946075;
const float ONE_OVER_FOURPI = 0.07957747154594767;

float rayleighPhase( float cosTheta ) {
	return THREE_OVER_SIXTEENPI * ( 1.0 + pow( cosTheta, 2.0 ) );
}

float hgPhase( float cosTheta, float g ) {
	float g2 = pow( g, 2.0 );
	float inverse = 1.0 / pow( 1.0 - 2.0 * g * cosTheta + g2, 1.5 );
	return ONE_OVER_FOURPI * ( ( 1.0 - g2 ) * inverse );
}

void main() {

	vec3 direction = normalize( vWorldPosition - cameraPosition );

	float zenithAngle = acos( max( 0.0, dot( up, direction ) ) );
	float inverse = 1.0 / ( cos( zenithAngle ) + 0.15 * pow( 93.885 - ( ( zenithAngle * 180.0 ) / pi ), -1.253 ) );
	float sR = rayleighZenithLength * inverse;
	float sM = mieZenithLength * inverse;

	vec3 Fex = exp( -( vBetaR * sR + vBetaM * sM ) );

	float cosTheta = dot( direction, vSunDirection );

	float rPhase = rayleighPhase( cosTheta * 0.5 + 0.5 );
	vec3 betaRTheta = vBetaR * rPhase;

	float mPhase = hgPhase( cosTheta, mieDirectionalG );
	vec3 betaMTheta = vBetaM * mPhase;

	vec3 Lin = pow( vSunE * ( ( betaRTheta + betaMTheta ) / ( vBetaR + vBetaM ) ) * ( 1.0 - Fex ), vec3( 1.5 ) );
	Lin *= mix( vec3( 1.0 ), pow( vSunE * ( ( betaRTheta + betaMTheta ) / ( vBetaR + vBetaM ) ) * Fex, vec3( 1.0 / 2.0 ) ), clamp( pow( 1.0 - dot( up, vSunDirection ), 5.0 ), 0.0, 1.0 ) );

	float theta = acos( direction.y );
	float phi = atan( direction.z, direction.x );
	vec2 uv = vec2( phi, theta ) / vec2( 2.0 * pi, pi ) + vec2( 0.5, 0.0 );
	vec3 L0 = vec3( 0.1 ) * Fex;

	float sundisk = showSunDisc * smoothstep( sunAngularDiameterCos, sunAngularDiameterCos + 0.00002, cosTheta );
	L0 += ( vSunE * 19000.0 * Fex ) * sundisk;

	vec3 texColor = ( Lin + L0 ) * 0.04 + vec3( 0.0, 0.0003, 0.00075 );

	if ( direction.y > 0.0 && cloudCoverage > 0.0 ) {

		float elevation = mix( 1.0, 0.1, cloudElevation );
		vec2 cloudUV = direction.xz / ( direction.y * elevation );
		cloudUV *= cloudScale;
		cloudUV += time * cloudSpeed;

		float evolve = time * cloudSpeed * 300.0;
		float density = clamp( cloudFbm( cloudUV * 1000.0, evolve ) * 0.7 + 0.5, 0.0, 1.0 );

		float region = cloudNoise( cloudUV * 300.0 ) * 0.37 + 0.5;
		float cov = clamp( cloudCoverage + ( region - 0.5 ) * 0.6, 0.0, 1.0 );

		float threshold = 1.0 - cov;
		float cloudMask = smoothstep( threshold, threshold + 0.3, density );

		float horizonFade = smoothstep( 0.0, 0.03 + 0.06 * cloudElevation, direction.y );
		cloudMask *= horizonFade;

		float dayFactor = smoothstep( -0.08, 0.3, vSunDirection.y );
		vec3 sunColor = vSunE * Fex * 0.22 * 0.04;
		vec3 skyAmbient = Lin * 0.04 + vec3( 0.0, 0.0003, 0.00075 );

		// Beer-powder self-shadow from the sampled density
		float depth = max( 0.0, density - threshold );
		float beer = exp( depth * -4.0 );
		float powder = 1.0 - beer * beer;
		float shade = mix( 0.45, 1.0, clamp( beer * powder * 2.6, 0.0, 1.0 ) );

		// Henyey-Greenstein forward lobe ( g = 0.7 ): silver lining on rims toward the sun
		float silver = clamp( 0.51 / pow( 1.49 - cosTheta * 1.4, 1.5 ), 0.0, 3.0 );
		float edge = cloudMask * ( 1.0 - cloudMask ) * 4.0;

		vec3 cloudColor = skyAmbient + sunColor * shade;
		cloudColor += sunColor * silver * edge * 0.6;
		cloudColor *= max( dayFactor, 0.03 );

		float alpha = ( 1.0 - exp( depth * cloudDensity * -12.0 ) ) * horizonFade;

		texColor -= L0 * 0.04 * alpha;

		vec3 cloudAerial = mix( texColor, cloudColor, Fex );
		texColor = mix( texColor, cloudAerial, alpha );

	}

	gl_FragColor = vec4( texColor, 1.0 );

	#include <tonemapping_fragment>
	#include <colorspace_fragment>

}
