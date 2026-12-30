varying vec2 vUv;
uniform sampler2D tDiffuse;

vec4 sampleColor(vec2 uv)
{
  return textureLod(tDiffuse, clamp(uv, 0.0, 1.0), 0.0);
}

float luminance(vec4 color)
{
  return dot(color.rgb, vec3(0.299, 0.587, 0.114));
}

void main()
{
  vec2 pixel = 1.0 / vec2(textureSize(tDiffuse, 0));
  vec2 dx = vec2(pixel.x, 0.0);
  vec2 dy = vec2(0.0, pixel.y);
  vec4 center = sampleColor(vUv);
  float m = luminance(center);
  float n = luminance(sampleColor(vUv + dy));
  float s = luminance(sampleColor(vUv - dy));
  float e = luminance(sampleColor(vUv + dx));
  float w = luminance(sampleColor(vUv - dx));
  float high = max(m, max(max(n, s), max(e, w)));
  float low = min(m, min(min(n, s), min(e, w)));
  float contrast = high - low;
  if (contrast < max(0.0312, high * 0.063)) {
    gl_FragColor = center;
    return;
  }

  float nw = luminance(sampleColor(vUv + dy - dx));
  float ne = luminance(sampleColor(vUv + dy + dx));
  float sw = luminance(sampleColor(vUv - dy - dx));
  float se = luminance(sampleColor(vUv - dy + dx));
  float horizontal = 2.0 * abs(n + s - 2.0 * m) +
                     abs(nw + sw - 2.0 * w) + abs(ne + se - 2.0 * e);
  float vertical = 2.0 * abs(e + w - 2.0 * m) +
                   abs(nw + ne - 2.0 * n) + abs(sw + se - 2.0 * s);
  bool horizontalEdge = horizontal >= vertical;
  vec2 along = horizontalEdge ? dx : dy;
  vec2 across = horizontalEdge ? dy : dx;
  float a = horizontalEdge ? n : e;
  float b = horizontalEdge ? s : w;
  if (abs(b - m) > abs(a - m)) {
    a = b;
    across = -across;
  }
  float edgeLuma = (m + a) * 0.5;
  float threshold = abs(m - a) * 0.25;
  vec2 edge = vUv + 0.5 * across;
  float distanceToEnd[2];
  float endDelta[2];
  const float steps[6] = float[6](1.0, 1.5, 2.0, 2.0, 2.0, 4.0);
  for (int side = 0; side < 2; side++) {
    vec2 direction = side == 0 ? along : -along;
    float distance = 0.0;
    float delta = 0.0;
    for (int i = 0; i < 6; i++) {
      distance += steps[i];
      delta = luminance(sampleColor(edge + distance * direction)) - edgeLuma;
      if (abs(delta) >= threshold)
        break;
    }
    distanceToEnd[side] = abs(delta) >= threshold ? distance : distance + 8.0;
    endDelta[side] = delta;
  }
  int closest = distanceToEnd[0] <= distanceToEnd[1] ? 0 : 1;
  float edgeBlend = 0.0;
  if ((endDelta[closest] >= 0.0) != (m >= edgeLuma))
    edgeBlend = 0.5 - distanceToEnd[closest] / (distanceToEnd[0] + distanceToEnd[1]);
  float average = (2.0 * (n + s + e + w) + nw + ne + sw + se) / 12.0;
  float subpixel = smoothstep(0.0, 1.0, abs(average - m) / contrast);
  gl_FragColor = sampleColor(vUv + across * max(edgeBlend, subpixel * subpixel));
}
