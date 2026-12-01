uniform sampler2D tDiffuse;
uniform sampler2D blurTexture1;
uniform sampler2D blurTexture2;
uniform sampler2D blurTexture3;
uniform sampler2D blurTexture4;
uniform sampler2D blurTexture5;
uniform float strength;
uniform float radius;
varying vec2 vUv;

float bloomFactor( float factor ) {
	return mix( factor, 1.2 - factor, radius );
}

void main() {
	vec3 bloom = 3.0 * strength * (
		bloomFactor( 1.0 ) * texture2D( blurTexture1, vUv ).rgb +
		bloomFactor( 0.8 ) * texture2D( blurTexture2, vUv ).rgb +
		bloomFactor( 0.6 ) * texture2D( blurTexture3, vUv ).rgb +
		bloomFactor( 0.4 ) * texture2D( blurTexture4, vUv ).rgb +
		bloomFactor( 0.2 ) * texture2D( blurTexture5, vUv ).rgb );
	float alpha = max( bloom.r, max( bloom.g, bloom.b ) );
	gl_FragColor = texture2D( tDiffuse, vUv ) + vec4( bloom, alpha );
}
