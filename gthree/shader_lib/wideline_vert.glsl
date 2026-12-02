// Based on three.js LineMaterial, MIT licensed; see COPYING.
#include <common>
#include <color_pars_vertex>
#include <fog_pars_vertex>
#include <logdepthbuf_pars_vertex>
#include <clipping_planes_pars_vertex>

uniform float linewidth;
uniform vec2 resolution;

attribute vec3 instanceStart;
attribute vec3 instanceEnd;

attribute vec3 instanceColorStart;
attribute vec3 instanceColorEnd;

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

#ifdef USE_DASH

	uniform float dashScale;
	attribute float instanceDistanceStart;
	attribute float instanceDistanceEnd;
	varying float vLineDistance;

#endif

float trimSegmentAlpha( const in vec4 start, const in vec4 end ) {

	float a = projectionMatrix[ 2 ][ 2 ];
	float b = projectionMatrix[ 3 ][ 2 ];

	float nearEstimate = ( a > 0.0 ) ? ( - b / ( a + 1.0 ) ) : ( - 0.5 * b / a );

	return ( nearEstimate - start.z ) / ( end.z - start.z );

}

void main() {
	if ( linewidth <= 0.0 || distance( instanceStart, instanceEnd ) < 1e-8 ) {
		gl_Position = vec4( 2.0, 2.0, 2.0, 1.0 );
		return;
	}

	#ifdef USE_COLOR

		vColor = vec4( ( position.y < 0.5 ) ? instanceColorStart : instanceColorEnd, 1.0 );

	#endif

	float aspect = resolution.x / resolution.y;

	vec4 start = modelViewMatrix * vec4( instanceStart, 1.0 );
	vec4 end = modelViewMatrix * vec4( instanceEnd, 1.0 );

	#ifdef USE_DASH

		float lineDistanceStart = dashScale * instanceDistanceStart;
		float lineDistanceEnd = dashScale * instanceDistanceEnd;

	#endif

	#ifdef WORLD_UNITS

		worldStart = start.xyz;
		worldEnd = end.xyz;

	#else

		vUv = uv;

	#endif

	bool perspective = ( projectionMatrix[ 2 ][ 3 ] == - 1.0 );

	if ( perspective ) {

		if ( start.z < 0.0 && end.z >= 0.0 ) {

			float alpha = trimSegmentAlpha( start, end );
			end.xyz = mix( start.xyz, end.xyz, alpha );

			#ifdef USE_DASH

				lineDistanceEnd = mix( lineDistanceStart, lineDistanceEnd, alpha );

			#endif

		} else if ( end.z < 0.0 && start.z >= 0.0 ) {

			float alpha = trimSegmentAlpha( end, start );
			start.xyz = mix( end.xyz, start.xyz, alpha );

			#ifdef USE_DASH

				lineDistanceStart = mix( lineDistanceEnd, lineDistanceStart, alpha );

			#endif

		}

	}

	#ifdef USE_DASH

		vLineDistance = ( position.y < 0.5 ) ? lineDistanceStart : lineDistanceEnd;
		vUv = uv;

	#endif

	vec4 clipStart = projectionMatrix * start;
	vec4 clipEnd = projectionMatrix * end;

	vec3 ndcStart = clipStart.xyz / clipStart.w;
	vec3 ndcEnd = clipEnd.xyz / clipEnd.w;

	vec2 dir = ndcEnd.xy - ndcStart.xy;

	dir.x *= aspect;
	dir = normalize( dir );

	#ifdef WORLD_UNITS

		vec3 worldDir = normalize( end.xyz - start.xyz );
		vec3 tmpFwd = perspective ? normalize( mix( start.xyz, end.xyz, 0.5 ) ) : vec3( 0.0, 0.0, - 1.0 );
		vec3 worldUp = normalize( cross( worldDir, tmpFwd ) );
		vec3 worldFwd = cross( worldDir, worldUp );
		worldPos = position.y < 0.5 ? start: end;

		float hw = linewidth * 0.5;
		worldPos.xyz += position.x < 0.0 ? hw * worldUp : - hw * worldUp;

		#ifndef USE_DASH

			worldPos.xyz += position.y < 0.5 ? - hw * worldDir : hw * worldDir;

			worldPos.xyz += worldFwd * hw;

			if ( position.y > 1.0 || position.y < 0.0 ) {

				worldPos.xyz -= worldFwd * 2.0 * hw;

			}

		#endif

		vec4 clip = projectionMatrix * worldPos;

		vec3 clipPose = ( position.y < 0.5 ) ? ndcStart : ndcEnd;

		if ( clip.w > 0.0 ) clip.z = clipPose.z * clip.w;

	#else

		vec2 offset = vec2( dir.y, - dir.x );

		dir.x /= aspect;
		offset.x /= aspect;

		if ( position.x < 0.0 ) offset *= - 1.0;

		if ( position.y < 0.0 ) {

			offset += - dir;

		} else if ( position.y > 1.0 ) {

			offset += dir;

		}

		offset *= linewidth;

		offset /= resolution.y;

		vec4 clip = ( position.y < 0.5 ) ? clipStart : clipEnd;

		offset *= clip.w;

		clip.xy += offset;

	#endif

	gl_Position = clip;

	vec4 mvPosition = ( position.y < 0.5 ) ? start : end;

	#include <logdepthbuf_vertex>
	#include <clipping_planes_vertex>
	#include <fog_vertex>

}
