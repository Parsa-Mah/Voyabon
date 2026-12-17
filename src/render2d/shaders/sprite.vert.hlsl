// Voyabon render2d - sprite vertex shader (M8.2 Section C).
//
// Vertex layout matches voyabon::render2d::Vertex (20 bytes):
//   location 0: position in virtual-screen pixels (top-left origin)
//   location 1: normalized atlas UV
//   location 2: packed RGBA8 tint (R low byte)
// Uniform buffer 0 (vertex set/space 1) carries the scene target size.

cbuffer SpriteUniforms : register(b0, space1)
{
    float4 viewportSize; // xy = virtual target width/height in pixels
};

struct VSInput
{
    float2 position : TEXCOORD0;
    float2 uv : TEXCOORD1;
    uint tint : TEXCOORD2;
};

struct VSOutput
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : TEXCOORD1;
};

float4 unpackTint(uint packed)
{
    return float4(
        float(packed & 0xFFu),
        float((packed >> 8u) & 0xFFu),
        float((packed >> 16u) & 0xFFu),
        float((packed >> 24u) & 0xFFu)) / 255.0f;
}

VSOutput main(VSInput input)
{
    VSOutput output;
    float width = max(viewportSize.x, 1.0f);
    float height = max(viewportSize.y, 1.0f);
    float2 ndc = float2(
        (input.position.x / width) * 2.0f - 1.0f,
        1.0f - (input.position.y / height) * 2.0f);
    output.position = float4(ndc, 0.0f, 1.0f);
    output.uv = input.uv;
    output.color = unpackTint(input.tint);
    return output;
}
