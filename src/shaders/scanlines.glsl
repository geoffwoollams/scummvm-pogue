#if defined(VERTEX)
attribute vec4 VertexCoord;
attribute vec4 TexCoord;
varying vec2 place;
uniform mat4 MVPMatrix;
void main()
{
  gl_Position = MVPMatrix * VertexCoord;
  place = TexCoord.xy;
}
#elif defined(FRAGMENT)
varying vec2 place;
uniform sampler2D Texture;
uniform vec2 TextureSize;
uniform vec2 InputSize;
uniform vec2 OutputSize;
// Each dot has its own colour up to its edge, and there the two are mixed over one dot of the screen: all of them look as
// large as each other, whatever the size of the window
vec4 dot_at(vec2 at)
{
  vec2 scale = max(floor(OutputSize / InputSize), 1.0);
  vec2 inside = fract(at) - 0.5;
  vec2 flat_part = 0.5 - 0.5 / scale;
  vec2 mixed = (inside - clamp(inside, -flat_part, flat_part)) * scale + 0.5;
  return texture2D(Texture, (floor(at) + mixed) / TextureSize);
}
// A line of an old monitor is brightest in its middle, and wider where it is bright
void main()
{
  vec2 at = place * TextureSize;
  vec3 colour = pow(dot_at(at).rgb, vec3(2.2));
  float lines = OutputSize.y / InputSize.y;
  float away = abs(fract(at.y) - 0.5) * 2.0;
  vec3 width = mix(vec3(0.55), vec3(0.95), colour);
  vec3 lit = exp(-away * away / (2.0 * width * width)) * 1.18;
  // With less than three dots of the screen to a line there is no room for it
  lit = mix(vec3(1.0), lit, clamp(lines - 2.0, 0.0, 1.0));
  gl_FragColor = vec4(pow(colour * lit, vec3(1.0 / 2.2)), 1.0);
}
#endif
