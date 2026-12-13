// Plain HLSL for test_fx: no main, entry points found by signature (D3D12 samples name them PSMain / CSMain).
Texture2D<float4> gColor : register(t0);
SamplerState gLinear : register(s0);
RWTexture2D<float4> gOut : register(u0);
struct PSOut { float4 color : SV_Target0; };

float4 VSMain(uint id : SV_VertexID) : SV_Position { return float4(id * 0.5 - 1.0, 0.0, 0.0, 1.0); }

float4 PSMain(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float4 c = gColor.Sample(gLinear, uv);
    return c * 0.5 + 0.25;
}

PSOut PSStruct(float4 pos : SV_Position, float2 uv : TEXCOORD0)
{
    PSOut o;
    float4 c = gColor.Sample(gLinear, uv);
    o.color = c * c * 2.0 - c;
    return o;
}

[numthreads(8, 8, 1)]
[RootSignature("CBV(b0)")]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    float4 c = gColor.Load(int3(id.xy, 0));
    gOut[id.xy] = c * 3.0 - c * 2.0;
}
