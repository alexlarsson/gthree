#ifdef USE_ENVMAP

	uniform float envMapIntensity;
	uniform float flipEnvMap;
	uniform mat3 envMapRotation;

	#if defined( ENVMAP_TYPE_CUBE ) || defined( ENVMAP_TYPE_PMREM )
		uniform samplerCube envMap;
	#else
		uniform sampler2D envMap;
	#endif

	#ifdef ENVMAP_TYPE_PMREM

		float roughnessToMip( const in float roughness ) {

			float r = clamp( roughness, 0.0, 1.0 );
			return ENVMAP_MAX_LOD * r * ( 2.0 - r );

		}

	#endif

#endif
