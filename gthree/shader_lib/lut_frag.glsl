varying vec2 vUv;
uniform sampler2D tDiffuse;
uniform highp sampler2D tLut;
uniform int lutSize;
uniform vec3 domainMin;
uniform vec3 domainMax;
uniform float intensity;

vec3 gradeSlice(ivec2 lo, ivec2 hi, vec2 weight, int blue, int columns)
{
  ivec2 tile = ivec2(blue % columns, blue / columns) * lutSize;
  vec3 a = mix(texelFetch(tLut, tile + lo, 0).rgb,
               texelFetch(tLut, tile + ivec2(hi.x, lo.y), 0).rgb, weight.x);
  vec3 b = mix(texelFetch(tLut, tile + ivec2(lo.x, hi.y), 0).rgb,
               texelFetch(tLut, tile + hi, 0).rgb, weight.x);
  return mix(a, b, weight.y);
}

void main()
{
  vec4 source = textureLod(tDiffuse, vUv, 0.0);
  gl_FragColor = source;
  if (intensity <= 0.0 || lutSize <= 1)
    return;

  vec3 rgb = clamp((source.rgb - domainMin) / (domainMax - domainMin), 0.0, 1.0);
  vec3 index = rgb * float(lutSize - 1);
  ivec3 lo = ivec3(index);
  ivec3 hi = min(lo + 1, lutSize - 1);
  vec3 weight = fract(index);
  int columns = textureSize(tLut, 0).x / lutSize;
  vec3 a = gradeSlice(lo.xy, hi.xy, weight.xy, lo.z, columns);
  vec3 b = gradeSlice(lo.xy, hi.xy, weight.xy, hi.z, columns);
  gl_FragColor.rgb = mix(source.rgb, mix(a, b, weight.z), intensity);
}
