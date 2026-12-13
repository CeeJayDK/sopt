// Plain HLSL for test_fx: SM 6.0 64-bit integers (read as 32 bits, so no region reads them) and Load<T> / Store<T>.
struct Node { float3 center; uint64_t mask; };
ByteAddressBuffer gNodes : register(t0);
RWByteAddressBuffer gOut : register(u0);
cbuffer Params : register(b0) { uint64_t gBits; float gScale; };

float4 PS(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    const uint64_t bit = 1ull << 5;
    const bool on = (gBits & bit) != 0ull;
    Node n = gNodes.Load<Node>(0);
    float f = (float)gBits * uv.x + (float)gBits * uv.y;
    gOut.Store<float>(0, uv.x);
    float a = uv.x * gScale + uv.y * gScale;
    return float4(a, f, on ? 1.0 : 0.0, n.center.x);
}
