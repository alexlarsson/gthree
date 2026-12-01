uniform sampler2D tDiffuse;
varying vec2 vUv;
#include <tonemapping_pars_fragment>

void main() {
	gl_FragColor = texture2D( tDiffuse, vUv );
	#ifdef OUTPUT_TONE_MAPPING
		gl_FragColor.rgb = OUTPUT_TONE_MAPPING( gl_FragColor.rgb );
	#endif
	gl_FragColor = sRGBTransferOETF( gl_FragColor );
}
