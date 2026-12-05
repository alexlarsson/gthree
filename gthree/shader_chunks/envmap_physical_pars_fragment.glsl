#ifdef USE_ENVMAP

	vec3 getIBLIrradiance( const in vec3 normal ) {

		#if defined( ENVMAP_TYPE_PMREM ) || defined( ENVMAP_TYPE_CUBE_UV )

			vec3 worldNormal = inverseTransformDirection( normal, viewMatrix );

			#ifdef ENVMAP_TYPE_PMREM
				vec4 envMapColor = textureLod( envMap, envMapRotation * worldNormal, ENVMAP_MAX_LOD );
			#else
				vec4 envMapColor = textureCubeUV( envMap, envMapRotation * worldNormal, 1.0 );
			#endif

			return PI * envMapColor.rgb * envMapIntensity;

		#else

			return vec3( 0.0 );

		#endif

	}

	vec3 sampleIBLRadiance( vec3 reflectVec, const in vec3 normal, const in float roughness ) {

		#if defined( ENVMAP_TYPE_PMREM ) || defined( ENVMAP_TYPE_CUBE_UV )

			// Mixing the reflection with the normal is more accurate and keeps rough objects from gathering light from behind their tangent plane.
			reflectVec = normalize( mix( reflectVec, normal, pow4( roughness ) ) );

			reflectVec = inverseTransformDirection( reflectVec, viewMatrix );

			#ifdef ENVMAP_TYPE_PMREM
				vec4 envMapColor = textureLod( envMap, envMapRotation * reflectVec, roughnessToMip( roughness ) );
			#else
				vec4 envMapColor = textureCubeUV( envMap, envMapRotation * reflectVec, roughness );
			#endif

			return envMapColor.rgb * envMapIntensity;

		#else

			return vec3( 0.0 );

		#endif

	}

	vec3 getIBLRadiance( const in vec3 viewDir, const in vec3 normal, const in float roughness ) {
		return sampleIBLRadiance( reflect( -viewDir, normal ), normal, roughness );
	}
	#ifdef USE_RETROREFLECTION
		vec3 getIBLRetroRadiance( const in vec3 viewDir, const in vec3 normal, const in float roughness ) {
			return sampleIBLRadiance( viewDir, normal, roughness );
		}
	#endif

	#ifdef USE_ANISOTROPY

		vec3 getAnisotropyBentNormal( const in vec3 viewDir, const in vec3 normal, const in float roughness, const in vec3 bitangent, const in float anisotropy ) {
			vec3 bentNormal = cross( bitangent, viewDir );
			bentNormal = normalize( cross( bentNormal, bitangent ) );
			bentNormal = normalize( mix( bentNormal, normal, pow2( pow2( 1.0 - anisotropy * ( 1.0 - roughness ) ) ) ) );
			return bentNormal;
		}

		vec3 getIBLAnisotropyRadiance( const in vec3 viewDir, const in vec3 normal, const in float roughness, const in vec3 bitangent, const in float anisotropy ) {

			#if defined( ENVMAP_TYPE_PMREM ) || defined( ENVMAP_TYPE_CUBE_UV )

			  // https://google.github.io/filament/Filament.md.html#lighting/imagebasedlights/anisotropy
				vec3 bentNormal = getAnisotropyBentNormal( viewDir, normal, roughness, bitangent, anisotropy );

				return getIBLRadiance( viewDir, bentNormal, roughness );

			#else

				return vec3( 0.0 );

			#endif

		}

		#ifdef USE_RETROREFLECTION
			vec3 getIBLAnisotropyRetroRadiance( const in vec3 viewDir, const in vec3 normal, const in float roughness, const in vec3 bitangent, const in float anisotropy ) {
				vec3 bentNormal = getAnisotropyBentNormal( viewDir, normal, roughness, bitangent, anisotropy );
				return getIBLRetroRadiance( viewDir, bentNormal, roughness );
			}
		#endif

	#endif

#endif
