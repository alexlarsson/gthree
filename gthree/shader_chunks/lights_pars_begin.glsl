uniform bool receiveShadow;
uniform vec3 ambientLightColor;

#if defined( USE_LIGHT_PROBES )

	uniform vec3 lightProbe[ 9 ];

#endif

// get the irradiance (radiance convolved with cosine lobe) at the point 'normal' on the unit sphere
// source: https://graphics.stanford.edu/papers/envmap/envmap.pdf
vec3 shGetIrradianceAt( in vec3 normal, in vec3 shCoefficients[ 9 ] ) {

	// normal is assumed to have unit length

	float x = normal.x, y = normal.y, z = normal.z;

	// band 0
	vec3 result = shCoefficients[ 0 ] * 0.886227;

	// band 1
	result += shCoefficients[ 1 ] * 2.0 * 0.511664 * y;
	result += shCoefficients[ 2 ] * 2.0 * 0.511664 * z;
	result += shCoefficients[ 3 ] * 2.0 * 0.511664 * x;

	// band 2
	result += shCoefficients[ 4 ] * 2.0 * 0.429043 * x * y;
	result += shCoefficients[ 5 ] * 2.0 * 0.429043 * y * z;
	result += shCoefficients[ 6 ] * ( 0.743125 * z * z - 0.247708 );
	result += shCoefficients[ 7 ] * 2.0 * 0.429043 * x * z;
	result += shCoefficients[ 8 ] * 0.429043 * ( x * x - y * y );

	return result;

}

vec3 getLightProbeIrradiance( const in vec3 lightProbe[ 9 ], const in vec3 normal ) {

	vec3 worldNormal = inverseTransformDirection( normal, viewMatrix );

	vec3 irradiance = shGetIrradianceAt( worldNormal, lightProbe );

	return irradiance;

}

#if NUM_LIGHT_PROBE_GRIDS > 0

	struct LightProbeGrid {
		vec3 boundsMin;
		vec3 boundsMax;
		vec3 resolution;
		float cellCentered;
		float probeNormalBias;
		mat4 viewToGrid;
		float intensity;
		float priority;
	};

	uniform LightProbeGrid lightProbeGrids[ NUM_LIGHT_PROBE_GRIDS ];
	uniform highp sampler2D lightProbeGridMaps[ NUM_LIGHT_PROBE_GRIDS ];

	vec3 readProbeGridCoefficient( sampler2D atlas, ivec3 cell, ivec3 size, int band ) {
		int address = ( ( cell.z * size.y + cell.y ) * size.x + cell.x ) * 9 + band;
		int width = textureSize( atlas, 0 ).x;
		return texelFetch( atlas, ivec2( address % width, address / width ), 0 ).rgb;
	}

	void applyLightProbeGrid( sampler2D atlas, LightProbeGrid grid, vec3 viewPosition, vec3 viewNormal, vec3 worldNormal,
		inout vec3 irradiance, inout float priority, inout bool found ) {
		if ( found && grid.priority < priority ) return;

		vec3 position = ( grid.viewToGrid * vec4( viewPosition, 1.0 ) ).xyz;
		vec3 fraction = ( position - grid.boundsMin ) / ( grid.boundsMax - grid.boundsMin );
		vec3 intervals = grid.resolution - 1.0 + grid.cellCentered;
		vec3 spacing = 1.0 / max( intervals, vec3( 1.0 ) );
		if ( grid.probeNormalBias > 0.0 ) {
			vec3 localNormal = transformDirection( viewNormal, grid.viewToGrid );
			fraction += localNormal * spacing * grid.probeNormalBias;
		}
		vec3 margin = grid.cellCentered * 0.01 * spacing;
		if ( ! all( greaterThanEqual( fraction, - margin ) ) ||
			! all( lessThanEqual( fraction, 1.0 + margin ) ) ) return;

		vec3 coordinate = clamp( fraction * intervals - 0.5 * grid.cellCentered,
			vec3( 0.0 ), grid.resolution - 1.0 );
		ivec3 size = ivec3( grid.resolution );
		ivec3 lo = ivec3( floor( coordinate ) );
		ivec3 hi = min( lo + 1, size - 1 );
		vec3 t = fract( coordinate );
		vec3 sh[ 9 ];

		for ( int i = 0; i < 9; i ++ ) {
			vec3 loYloZ = mix(
				readProbeGridCoefficient( atlas, lo, size, i ),
				readProbeGridCoefficient( atlas, ivec3( hi.x, lo.yz ), size, i ), t.x );
			vec3 hiYloZ = mix(
				readProbeGridCoefficient( atlas, ivec3( lo.x, hi.y, lo.z ), size, i ),
				readProbeGridCoefficient( atlas, ivec3( hi.xy, lo.z ), size, i ), t.x );
			vec3 loYhiZ = mix(
				readProbeGridCoefficient( atlas, ivec3( lo.xy, hi.z ), size, i ),
				readProbeGridCoefficient( atlas, ivec3( hi.x, lo.y, hi.z ), size, i ), t.x );
			vec3 hiYhiZ = mix(
				readProbeGridCoefficient( atlas, ivec3( lo.x, hi.yz ), size, i ),
				readProbeGridCoefficient( atlas, hi, size, i ), t.x );
			sh[ i ] = mix( mix( loYloZ, hiYloZ, t.y ), mix( loYhiZ, hiYhiZ, t.y ), t.z );
		}

		irradiance = max( shGetIrradianceAt( worldNormal, sh ), vec3( 0.0 ) ) * grid.intensity;
		priority = grid.priority;
		found = true;
	}

#endif

vec3 getAmbientLightIrradiance( const in vec3 ambientLightColor ) {

	vec3 irradiance = ambientLightColor;

	return irradiance;

}

float getDistanceAttenuation( const in float lightDistance, const in float cutoffDistance, const in float decayExponent ) {

	// based upon Frostbite 3 Moving to Physically-based Rendering
	// page 32, equation 26: E[window1]
	// https://seblagarde.files.wordpress.com/2015/07/course_notes_moving_frostbite_to_pbr_v32.pdf
	float distanceFalloff = 1.0 / max( pow( lightDistance, decayExponent ), 0.01 );

	if ( cutoffDistance > 0.0 ) {

		distanceFalloff *= pow2( saturate( 1.0 - pow4( lightDistance / cutoffDistance ) ) );

	}

	return distanceFalloff;

}

float getSpotAttenuation( const in float coneCosine, const in float penumbraCosine, const in float angleCosine ) {

	return smoothstep( coneCosine, penumbraCosine, angleCosine );

}

#if NUM_DIR_LIGHTS > 0

	struct DirectionalLight {
		vec3 direction;
		vec3 color;
	};

	uniform DirectionalLight directionalLights[ NUM_DIR_LIGHTS ];

	void getDirectionalLightInfo( const in DirectionalLight directionalLight, out IncidentLight light ) {

		light.color = directionalLight.color;
		light.direction = directionalLight.direction;
		light.visible = true;

	}

#endif


#if NUM_POINT_LIGHTS > 0

	struct PointLight {
		vec3 position;
		vec3 color;
		float distance;
		float decay;
	};

	uniform PointLight pointLights[ NUM_POINT_LIGHTS ];

	// light is an out parameter as having it as a return value caused compiler errors on some devices
	void getPointLightInfo( const in PointLight pointLight, const in vec3 geometryPosition, out IncidentLight light ) {

		vec3 lVector = pointLight.position - geometryPosition;

		light.direction = normalize( lVector );

		float lightDistance = length( lVector );

		light.color = pointLight.color;
		light.color *= getDistanceAttenuation( lightDistance, pointLight.distance, pointLight.decay );
		light.visible = ( light.color != vec3( 0.0 ) );

	}

#endif


#if NUM_SPOT_LIGHTS > 0

	struct SpotLight {
		vec3 position;
		vec3 direction;
		vec3 color;
		float distance;
		float decay;
		float coneCos;
		float penumbraCos;
	};

	uniform SpotLight spotLights[ NUM_SPOT_LIGHTS ];

	// light is an out parameter as having it as a return value caused compiler errors on some devices
	void getSpotLightInfo( const in SpotLight spotLight, const in vec3 geometryPosition, out IncidentLight light ) {

		vec3 lVector = spotLight.position - geometryPosition;

		light.direction = normalize( lVector );

		float angleCos = dot( light.direction, spotLight.direction );

		float spotAttenuation = getSpotAttenuation( spotLight.coneCos, spotLight.penumbraCos, angleCos );

		if ( spotAttenuation > 0.0 ) {

			float lightDistance = length( lVector );

			light.color = spotLight.color * spotAttenuation;
			light.color *= getDistanceAttenuation( lightDistance, spotLight.distance, spotLight.decay );
			light.visible = ( light.color != vec3( 0.0 ) );

		} else {

			light.color = vec3( 0.0 );
			light.visible = false;

		}

	}

#endif


#if NUM_RECT_AREA_LIGHTS > 0

	struct RectAreaLight {
		vec3 color;
		vec3 position;
		vec3 halfWidth;
		vec3 halfHeight;
	};

	// Pre-computed values of LinearTransformedCosine approximation of BRDF
	// BRDF approximation Texture is 64x64
	uniform sampler2D ltc_1; // RGBA Float
	uniform sampler2D ltc_2; // RGBA Float

	uniform RectAreaLight rectAreaLights[ NUM_RECT_AREA_LIGHTS ];

#endif


#if NUM_HEMI_LIGHTS > 0

	struct HemisphereLight {
		vec3 direction;
		vec3 skyColor;
		vec3 groundColor;
	};

	uniform HemisphereLight hemisphereLights[ NUM_HEMI_LIGHTS ];

	vec3 getHemisphereLightIrradiance( const in HemisphereLight hemiLight, const in vec3 normal ) {

		float dotNL = dot( normal, hemiLight.direction );
		float hemiDiffuseWeight = 0.5 * dotNL + 0.5;

		vec3 irradiance = mix( hemiLight.groundColor, hemiLight.skyColor, hemiDiffuseWeight );

		return irradiance;

	}

#endif
