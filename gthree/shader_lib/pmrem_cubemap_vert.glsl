uniform int faceIndex;

varying vec3 vOutputDirection;

void main() {
	vec2 p = position.xy;

	if ( faceIndex == 0 ) {
		vOutputDirection = vec3( 1.0, -p.y, -p.x );
	} else if ( faceIndex == 1 ) {
		vOutputDirection = vec3( -1.0, -p.y, p.x );
	} else if ( faceIndex == 2 ) {
		vOutputDirection = vec3( p.x, 1.0, p.y );
	} else if ( faceIndex == 3 ) {
		vOutputDirection = vec3( p.x, -1.0, -p.y );
	} else if ( faceIndex == 4 ) {
		vOutputDirection = vec3( p.x, -p.y, 1.0 );
	} else {
		vOutputDirection = vec3( -p.x, -p.y, -1.0 );
	}

	gl_Position = vec4( position, 1.0 );
}
