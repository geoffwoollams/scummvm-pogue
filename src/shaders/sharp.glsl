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
void main()
{
  gl_FragColor = dot_at(place * TextureSize);
}
#endif
