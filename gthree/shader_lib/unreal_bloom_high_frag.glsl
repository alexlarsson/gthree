uniform sampler2D tDiffuse;
uniform float threshold;
varying vec2 vUv;

void main() {
	vec4 texel = texture2D( tDiffuse, vUv );
	float weight = smoothstep( threshold, threshold + 0.01, luminance( texel.rgb ) );
	gl_FragColor = texel * weight;
}
