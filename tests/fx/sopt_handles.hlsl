// Plain HLSL for test_fx: textures, buffers and samplers as values (parameters, returns, locals, struct members).
Texture2D<half4> gTextures[] : register(t0, space1);
Texture2D gColor : register(t0);
SamplerState gLinear : register(s0);
SamplerState gSamplers[4] : register(s1);
struct Pointer { RWByteAddressBuffer buffer; uint offset; uint Load() { return buffer.Load(offset); } };
struct Material { int index; Texture2D<half4> GetTexture() { return gTextures[index]; } };
cbuffer Params : register(b0) { Material gMaterial; float gScale; };
static float4 Shade(Texture2D tex, SamplerState s, float2 uv) { return tex.Sample(s, uv) * gScale + tex.Sample(s, uv); }
RWByteAddressBuffer gData : register(u0);
float4 PS(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    Texture2D<half4> t = gMaterial.GetTexture();
    float4 a = t.SampleLevel(gSamplers[1], uv, 0) * gScale + t.SampleLevel(gSamplers[1], uv, 0);
    float4 b = gMaterial.GetTexture().Sample(gLinear, uv) * gScale + a;
    Pointer p;
    p.buffer = gData;
    p.offset = 4;
    return a + b + Shade(gColor, gLinear, uv) + p.Load();
}
