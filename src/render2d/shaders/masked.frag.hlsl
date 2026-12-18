// Voyabon render2d - masked/cutout sprite fragment shader (M8.4 paper tier).
//
// Discards texels whose sampled alpha times tint alpha is below the documented
// cutoff (0.5) and otherwise behaves like the unlit sprite path. Intended for
// MaterialId::Masked with BlendMode::Opaque for hard paper cutout edges.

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
    float4 sampled = spriteTexture.Sample(spriteSampler, input.uv) * input.color;
    if (sampled.a < 0.5f)
    {
        discard;
    }
    return sampled;
}
