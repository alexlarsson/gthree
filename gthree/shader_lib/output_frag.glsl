uniform sampler2D tDiffuse;
varying vec2 vUv;

void main() {
	gl_FragColor = texture2D( tDiffuse, vUv );
	#include <tonemapping_fragment>
	gl_FragColor = sRGBTransferOETF( gl_FragColor );
}
