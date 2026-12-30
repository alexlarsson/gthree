varying vec2 vUv;
uniform sampler2D tDiffuse;
uniform highp sampler2D tDepth;
uniform float cameraNear;
uniform float cameraFar;
uniform int perspectiveCamera;
uniform float focus;
uniform float aperture;
uniform float maxBlur;

#include <packing>

float blurRadius(vec2 uv)
{
  float depth = textureLod(tDepth, uv, 0.0).r;
  float viewZ = perspectiveCamera == 1
      ? perspectiveDepthToViewZ(depth, cameraNear, cameraFar)
      : orthographicDepthToViewZ(depth, cameraNear, cameraFar);
  return min(abs(focus + viewZ) * aperture, maxBlur);
}

void main()
{
  vec4 center = textureLod(tDiffuse, vUv, 0.0);
  gl_FragColor = center;
  if (aperture <= 0.0 || maxBlur <= 0.0)
    return;

  float radius = blurRadius(vUv);
  if (radius < 0.5)
    return;

  vec2 pixel = 1.0 / vec2(textureSize(tDiffuse, 0));
  vec4 sum = center;
  float weightSum = 1.0;
  const int samples = 24;
  for (int i = 0; i < samples; i++) {
    float angle = 2.39996323 * float(i);
    float distance = radius * sqrt((float(i) + 0.5) / float(samples));
    vec2 uv = clamp(vUv + vec2(cos(angle), sin(angle)) * pixel * distance, 0.0, 1.0);
    float weight = clamp(blurRadius(uv) - distance + 1.0, 0.0, 1.0);
    sum += textureLod(tDiffuse, uv, 0.0) * weight;
    weightSum += weight;
  }
  gl_FragColor = sum / weightSum;
}
