// Based on three.js LineMaterial, MIT licensed; see COPYING.
uniform vec3 diffuse;
uniform float opacity;
uniform float linewidth;

#ifdef USE_DASH

	uniform float dashOffset;
	uniform float dashSize;
	uniform float gapSize;

#endif

varying float vLineDistance;

#ifdef WORLD_UNITS

	varying vec4 worldPos;
	varying vec3 worldStart;
	varying vec3 worldEnd;

	#ifdef USE_DASH

		varying vec2 vUv;

	#endif

#else

	varying vec2 vUv;

#endif

#include <common>
#include <color_pars_fragment>
#include <fog_pars_fragment>
#include <logdepthbuf_pars_fragment>
#include <clipping_planes_pars_fragment>

vec2 closestLineToLine(vec3 p1, vec3 p2, vec3 p3, vec3 p4) {

	float mua;
	float mub;

	vec3 p13 = p1 - p3;
	vec3 p43 = p4 - p3;

	vec3 p21 = p2 - p1;

	float d1343 = dot( p13, p43 );
	float d4321 = dot( p43, p21 );
	float d1321 = dot( p13, p21 );
	float d4343 = dot( p43, p43 );
	float d2121 = dot( p21, p21 );

	float denom = d2121 * d4343 - d4321 * d4321;

	float numer = d1343 * d4321 - d1321 * d4343;

	mua = numer / denom;
	mua = clamp( mua, 0.0, 1.0 );
	mub = ( d1343 + d4321 * ( mua ) ) / d4343;
	mub = clamp( mub, 0.0, 1.0 );

	return vec2( mua, mub );

}

void main() {

	float alpha = opacity;
	vec4 diffuseColor = vec4( diffuse, alpha );

	#include <clipping_planes_fragment>

	#ifdef USE_DASH

		if ( vUv.y < - 1.0 || vUv.y > 1.0 ) discard;

		if ( mod( vLineDistance + dashOffset, dashSize + gapSize ) > dashSize ) discard;

	#endif

	#ifdef WORLD_UNITS

		float len;

		if ( isOrthographic ) {

			vec2 lineDir = worldEnd.xy - worldStart.xy;
			float t = clamp( dot( worldPos.xy - worldStart.xy, lineDir ) / dot( lineDir, lineDir ), 0.0, 1.0 );
			len = length( worldStart.xy + lineDir * t - worldPos.xy );

		} else {

			vec3 rayEnd = normalize( worldPos.xyz ) * 1e5;
			vec3 lineDir = worldEnd - worldStart;
			vec2 params = closestLineToLine( worldStart, worldEnd, vec3( 0.0, 0.0, 0.0 ), rayEnd );

			vec3 p1 = worldStart + lineDir * params.x;
			vec3 p2 = rayEnd * params.y;
			vec3 delta = p1 - p2;
			len = length( delta );

		}

		float norm = len / linewidth;

		#ifndef USE_DASH

			#ifdef ALPHA_TO_COVERAGE

				float dnorm = fwidth( norm );
				alpha = 1.0 - smoothstep( 0.5 - dnorm, 0.5 + dnorm, norm );

			#else

				if ( norm > 0.5 ) {

					discard;

				}

			#endif

		#endif

	#else

		#ifdef ALPHA_TO_COVERAGE

			float a = vUv.x;
			float b = ( vUv.y > 0.0 ) ? vUv.y - 1.0 : vUv.y + 1.0;
			float len2 = a * a + b * b;
			float dlen = fwidth( len2 );

			if ( abs( vUv.y ) > 1.0 ) {

				alpha = 1.0 - smoothstep( 1.0 - dlen, 1.0 + dlen, len2 );

			}

		#else

			if ( abs( vUv.y ) > 1.0 ) {

				float a = vUv.x;
				float b = ( vUv.y > 0.0 ) ? vUv.y - 1.0 : vUv.y + 1.0;
				float len2 = a * a + b * b;

				if ( len2 > 1.0 ) discard;

			}

		#endif

	#endif

	#include <logdepthbuf_fragment>
	#include <color_fragment>

	gl_FragColor = vec4( diffuseColor.rgb, alpha );

	#include <tonemapping_fragment>
	#include <colorspace_fragment>
	#include <fog_fragment>
	#include <premultiplied_alpha_fragment>

}
