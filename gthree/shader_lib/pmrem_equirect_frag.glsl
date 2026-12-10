varying vec3 vOutputDirection;

uniform sampler2D envMap;

#include <common>

void main() {
	gl_FragColor = texture2D( envMap, equirectUv( normalize( vOutputDirection ) ) );
}
