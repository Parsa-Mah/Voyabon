// Voyabon render2d - composite fragment shader (M8.2 Section C).
//
// Nearest-samples the low-resolution RGBA8 scene target into the scaled
// viewport so pixel-art edges stay crisp.

struct PSInput
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

Texture2D<float4> sceneTexture : register(t0, space2);
SamplerState sceneSampler : register(s0, space2);

float4 main(PSInput input) : SV_Target0
{
    return sceneTexture.Sample(sceneSampler, input.uv);
}
