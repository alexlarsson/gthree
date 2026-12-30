vec4 packShadowDistribution( vec2 distribution ) {

	// Store each value as two base-255 digits in a filterable RGBA8 target.
	vec2 scaled = floor( clamp( distribution, 0.0, 1.0 ) * 65025.0 + 0.5 );
	vec2 high = floor( scaled / 255.0 );
	return vec4( high, scaled - high * 255.0 ) / 255.0;

}

vec2 unpackShadowDistribution( vec4 packedDistribution ) {

	return packedDistribution.rg + packedDistribution.ba / 255.0;

}
