// Plain HLSL for test_fx: HLSL 2021 structs with functions, as WickedEngine's SH_Lite.hlsli writes them.
namespace SH
{
struct L1
{
    static const uint NumCoefficients = 2;
    float C[NumCoefficients];
    static L1 Zero() { return (L1)0; }
    float Sum() { return C[0] + this.C[1]; }
    float Scaled(float k) { return Sum() * k; }
    void Add(float v) { C[0] += v; C[1] += v; }
    struct Packed
    {
        uint C[NumCoefficients];
        L1 Unpack();
    };
};
L1 L1::Packed::Unpack()
{
    L1 r;
    r.C[0] = asfloat(C[0]);
    r.C[1] = asfloat(C[1]);
    return r;
}
}
Texture2D<float4> gColor : register(t0);
SamplerState gLinear : register(s0);

float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float4 c = gColor.Sample(gLinear, uv);
    SH::L1 sh = SH::L1::Zero();
    sh.C[0] = c.r;
    sh.C[1] = c.g;
    sh.Add(c.b);
    SH::L1::Packed p;
    p.C[0] = asuint(c.a);
    p.C[1] = asuint(c.r);
    float u = p.Unpack().Sum();
    float a = sh.Scaled(2.0) * 0.5 + u;
    return float4(a, sh.C[0], sh.C[1], SH::L1::NumCoefficients);
}
