varying vec2 vUv;
uniform sampler2D tDiffuse;
uniform highp sampler2D tNormal;
uniform highp sampler2D tDepth;
uniform highp sampler2D tReflectorDepth;
uniform mat4 cameraProjectionMatrix;
uniform mat4 cameraProjectionMatrixInverse;
uniform float cameraNear;
uniform int perspectiveCamera;
uniform int selective;
uniform float opacity;
uniform float maxDistance;
uniform float thickness;

vec3 viewPosition(vec2 uv, float depth)
{
  vec4 position = cameraProjectionMatrixInverse * vec4(vec3(uv, depth) * 2.0 - 1.0, 1.0);
  return position.xyz / position.w;
}

vec3 viewNormal(vec2 uv)
{
  return normalize(textureLod(tNormal, uv, 0.0).rgb * 2.0 - 1.0);
}

void main()
{
  vec4 source = textureLod(tDiffuse, vUv, 0.0);
  gl_FragColor = source;
  if (opacity <= 0.0)
    return;

  float depth = textureLod(tDepth, vUv, 0.0).r;
  if (depth >= 1.0 ||
      (selective == 1 && abs(textureLod(tReflectorDepth, vUv, 0.0).r - depth) > 0.0000001))
    return;

  vec3 position = viewPosition(vUv, depth);
  vec3 normal = viewNormal(vUv);
  vec3 incident = perspectiveCamera == 1 ? normalize(position) : vec3(0.0, 0.0, -1.0);
  vec3 ray = reflect(incident, normal);
  float rayLength = maxDistance;
  if (ray.z > 0.0)
    rayLength = min(rayLength, (-cameraNear - position.z) / ray.z);
  if (rayLength <= 0.0)
    return;

  vec3 end = position + ray * rayLength;
  vec4 startClip = cameraProjectionMatrix * vec4(position, 1.0);
  vec4 endClip = cameraProjectionMatrix * vec4(end, 1.0);
  vec2 uvDelta = endClip.xy / endClip.w * 0.5 + 0.5 - vUv;
  vec2 boundary = mix(vUv, 1.0 - vUv, step(0.0, uvDelta));
  vec2 exitTime = boundary / max(abs(uvDelta), vec2(0.000001));
  float tEnd = min(1.0, min(exitTime.x, exitTime.y));
  vec2 pixelDelta = abs(uvDelta) * vec2(textureSize(tDepth, 0));
  const int maxSteps = 128;
  int steps = int(min(ceil(max(pixelDelta.x, pixelDelta.y) * tEnd), float(maxSteps)));
  if (steps < 2)
    return;

  // Interpolate z/w and 1/w along the projected ray.
  vec2 startDepth = vec2(position.z, 1.0) / startClip.w;
  vec2 endDepth = vec2(end.z, 1.0) / endClip.w;
  float previousZ = position.z;
  for (int i = 1; i <= steps; i++) {
    float t = float(i) / float(steps) * tEnd;
    vec2 uv = clamp(vUv + uvDelta * t, 0.0, 1.0);
    vec2 projectedDepth = mix(startDepth, endDepth, t);
    float rayZ = projectedDepth.x / projectedDepth.y;
    float tolerance = thickness + abs(rayZ - previousZ);
    previousZ = rayZ;
    float sampleDepth = textureLod(tDepth, uv, 0.0).r;
    if (sampleDepth >= 1.0)
      continue;
    vec3 hit = viewPosition(uv, sampleDepth);
    float difference = hit.z - rayZ;
    if (difference < 0.0 || difference > tolerance || dot(viewNormal(uv), ray) >= 0.0)
      continue;

    float distance = dot(hit - position, ray);
    if (distance <= max(0.001, thickness * 0.1) || distance >= rayLength)
      continue;
    vec2 edge = min(uv, 1.0 - uv);
    float fade = smoothstep(0.0, 0.08, min(edge.x, edge.y)) *
                 (1.0 - smoothstep(maxDistance * 0.5, maxDistance, distance));
    vec3 reflected = textureLod(tDiffuse, uv, 0.0).rgb;
    gl_FragColor.rgb = mix(source.rgb, reflected, opacity * fade);
    return;
  }
}
