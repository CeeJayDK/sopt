// Plain HLSL for test_fx: HLSL 2021 template functions (WickedEngine's globals.hlsli), instances by argument type.
template<typename T>
T sqr(T a) { return a * a; }
template<typename T>
inline T inverse_lerp(T value1, T value2, T pos) { return (pos - value1) / (value2 - value1); }
template<typename T>
struct Holder { T v; };
template<typename T>
float max3(T v) { return max(max(v.x, v.y), v.z); }
Texture2D<float4> gColor : register(t0);
SamplerState gLinear : register(s0); SamplerComparisonState gShadow : register(s1);

float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float4 c = gColor.Sample(gLinear, uv);
    float a = sqr(c.r) + max3(c.rgb);
    float3 b = sqr(c.rgb) * 0.5;
    float t = inverse_lerp(0.25, 0.75, c.a);
    return float4(b, a + t);
}
