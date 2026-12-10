#ifdef USE_MORPHNORMALS

	objectNormal *= morphTargetBaseInfluence;

	for ( int i = 0; i < MORPHTARGETS_COUNT; i ++ ) {

		if ( morphTargetInfluences[ i ] != 0.0 ) objectNormal += getMorph( gl_VertexID, i, 1 ).xyz * morphTargetInfluences[ i ];

	}

#endif

#if defined( USE_MORPHTANGENTS ) && defined( USE_TANGENT )

	objectTangent *= morphTargetBaseInfluence;

	for ( int i = 0; i < MORPHTARGETS_COUNT; i ++ ) {

		if ( morphTargetInfluences[ i ] != 0.0 ) objectTangent += getMorph( gl_VertexID, i, 3 ).xyz * morphTargetInfluences[ i ];

	}

#endif
