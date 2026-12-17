// Voyabon render2d - composite vertex shader (M8.2 Section C).
//
// Generates a full-screen triangle from SV_VertexID. The backend sets the SDL
// viewport/scissor to CompositeLayout.viewport and clears the letterbox bars,
// so UV 0..1 spans the integer-scaled scene target inside the output target.

struct VSOutput
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

VSOutput main(uint vertexId : SV_VertexID)
{
    VSOutput output;
    float2 uv = float2(
        vertexId == 1u ? 2.0f : 0.0f,
        vertexId == 2u ? 2.0f : 0.0f);
    output.uv = uv;
    output.position = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    return output;
}
