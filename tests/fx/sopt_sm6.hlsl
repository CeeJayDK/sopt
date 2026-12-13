// Plain HLSL for test_fx: syntax of newer HLSL / SM6 code (WickedEngine, DirectX-Graphics-Samples) that parses.
static const float Pi = 3.14159265;
static const float SqrtPi = sqrt(Pi);  // intrinsics with constant arguments outside a function
static const float FltMax = asfloat(0x7F7FFFFF);
Texture2D<float4> gColor : register(t0);
SamplerState gLinear : register(s0);

float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float4 c = gColor.Sample(gLinear, uv);
    float a = min(c.r * SqrtPi + c.g, FltMax);
    return float4(a, c.gba);
}

typedef float3 Color3;  // HLSL typedef
inline float Twice(float x) { return x * 2.0; }
cbuffer Params : register(b0) { row_major float4x4 gMatrix; float gGain; };

[RootSignature("RootFlags(0), CBV(b0)")]
float4 second(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    uint packed = asuint(uv.x);  // a word ReShade FX reserves
    Color3 c = gColor.Sample(gLinear, uv).rgb;
    Color3 d = c * gGain + Twice(asfloat(packed));
    return float4(d, mul(gMatrix, pos).x);
}
