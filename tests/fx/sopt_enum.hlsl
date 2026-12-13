// Plain HLSL for test_fx: enums (WickedEngine ShaderInterop): values are constants, scoped ones read as Name::Value.
enum Channel { Red, Green, Blue = 4, Alpha };
enum class Mode : uint { Off, Soft = 2, Hard };
struct Material { enum FLAGS { NONE = 0, EMISSIVE = 1 << 1, }; uint flags; float gain; };
cbuffer Params : register(b0) { Material gMat; uint gMode; };
Texture2D gColor : register(t0);
SamplerState gLinear : register(s0);

float4 PS(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float4 c = gColor.Sample(gLinear, uv);
    Mode m = (Mode)gMode;
    float k = (gMat.flags & Material::EMISSIVE) ? 2.0 : 1.0;
    float a = c.r * Alpha + c.g * (float)Mode::Hard;  // 5 and 3
    return float4(a * k, c.gb, m == Mode::Soft ? 1.0 : 0.0);
}
