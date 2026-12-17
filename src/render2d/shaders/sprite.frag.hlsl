// Voyabon render2d - sprite fragment shader (M8.2 Section C).
//
// Samples one nearest-filtered atlas/texture page and multiplies by the
// per-vertex RGBA8 tint. Untextured quads bind a 1x1 white fallback texture.

struct PSInput
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : TEXCOORD1;
};

Texture2D<float4> spriteTexture : register(t0, space2);
SamplerState spriteSampler : register(s0, space2);

float4 main(PSInput input) : SV_Target0
{
    return spriteTexture.Sample(spriteSampler, input.uv) * input.color;
}
