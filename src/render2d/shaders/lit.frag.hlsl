// Voyabon render2d - lit normal-mapped sprite fragment shader (M8.4 paper tier).
//
// Samples the albedo texture and the normal map (same UV layout; a flat-normal
// fallback texture is bound when the sprite has no normal map), then applies
// ambient plus up to 8 forward lights passed in the fragment uniform buffer.
// Normal maps store x right, y down, z out of screen encoded as rgb * 0.5 + 0.5.
// Point lights use squared radius falloff and N dot L; global lights add
// color * intensity uniformly. The CPU clamps active lights by quality tier.

struct PSInput
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : TEXCOORD1;
};

Texture2D<float4> spriteTexture : register(t0, space2);
SamplerState spriteSampler : register(s0, space2);
Texture2D<float4> normalTexture : register(t1, space2);
SamplerState normalSampler : register(s1, space2);

cbuffer LightingUniforms : register(b0, space3)
{
    float4 ambientAndEnabled; // rgb = ambient color (0..1), a = forward lighting enabled
    float4 lightParams;       // x = active light count (0..8)
    float4 lightPosRadius[8]; // xy = screen position, z = point radius, w = 1 global / 0 point
    float4 lightColor[8];     // rgb = light color (0..1), a = intensity
};

float4 main(PSInput input) : SV_Target0
{
    float4 sampled = spriteTexture.Sample(spriteSampler, input.uv) * input.color;
    float3 rawNormal = normalTexture.Sample(normalSampler, input.uv).rgb * 2.0 - 1.0;
    float normalLength = length(rawNormal);
    float3 normal = normalLength > 0.001 ?
        rawNormal / normalLength : float3(0.0, 0.0, 1.0);

    float3 lighting = ambientAndEnabled.rgb;
    if (ambientAndEnabled.a > 0.5)
    {
        uint count = (uint)lightParams.x;
        for (uint index = 0u; index < count && index < 8u; ++index)
        {
            float4 posRadius = lightPosRadius[index];
            float4 colorIntensity = lightColor[index];
            if (posRadius.w > 0.5)
            {
                lighting += colorIntensity.rgb * colorIntensity.a;
            }
            else
            {
                float2 toLight = posRadius.xy - input.position.xy;
                float distance = length(toLight);
                float range = max(posRadius.z, 0.0001);
                float attenuation = saturate(1.0 - distance / range);
                attenuation *= attenuation;
                float2 direction = distance > 0.0001 ? toLight / distance : float2(0.0, 0.0);
                float3 lightDirection = normalize(float3(direction, 1.0));
                float ndotl = saturate(dot(normal, lightDirection));
                lighting += colorIntensity.rgb * colorIntensity.a * attenuation * ndotl;
            }
        }
    }

    return float4(saturate(sampled.rgb * lighting), sampled.a);
}
