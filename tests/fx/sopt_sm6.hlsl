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
