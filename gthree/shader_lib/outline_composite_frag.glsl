uniform sampler2D tDiffuse;
uniform sampler2D maskTexture;
uniform sampler2D edgeTexture1;
uniform sampler2D edgeTexture2;
uniform float edgeStrength;
uniform float edgeGlow;
varying vec2 vUv;

void main() {
	vec4 source = texture2D(tDiffuse, vUv);
	if (edgeStrength <= 0.0) {
		gl_FragColor = source;
		return;
	}
	vec3 edge = texture2D(edgeTexture1, vUv).rgb + edgeGlow * texture2D(edgeTexture2, vUv).rgb;
	float mask = texture2D(maskTexture, vUv).r;
	gl_FragColor = vec4(source.rgb + edgeStrength * mask * edge, source.a);
}
