// Plain HLSL for test_fx: multi-dimensional arrays (flattened) and nested brace initializers.
static const float Bayer[2][2] = { { 0.0, 0.5 }, { 0.75, 0.25 } };
static const float2 Ring[4] = { { 1.0, 0.0 }, { -1.0, 0.0 }, { 0.0, 1.0 }, { 0.0, -1.0 } };
static const float4x4 Quad = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
static const half2x2 Half = 0.5;
groupshared float gsDepth[8][8];
struct Table { float w[2][3]; };
cbuffer Params : register(b0) { Table gTable; float gScale; };
float4 PS(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    uint2 p = uint2(pos.xy);
    float d = Bayer[p.x % 2][p.y % 2];
    float w[2][2] = { { uv.x, uv.y }, { gScale, 1.0 } };
    float s = uv.x * gScale + uv.y * gScale;
    float k = (Bayer[1][0] * uv.x + Ring[2].y * uv.y) * gScale + Quad[1].y * uv.y + Quad[0].y + Half[1].x;
    float t = w[1][0] * d + gTable.w[1][2] + Bayer[1][0];
    return float4(s, t, Ring[p.x % 4]) + mul(Quad, float4(uv, 0, 1));
}
[numthreads(8, 8, 1)]
void CS(uint3 id : SV_DispatchThreadID)
{
    gsDepth[id.y][id.x] = id.x * 0.5;
}
