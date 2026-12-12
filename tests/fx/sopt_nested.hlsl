// Plain HLSL for test_fx: a struct as a member of another (WickedEngine ShaderInterop_Weather.h).
struct Layer { float density; float3 tint; };
struct Weather { Layer first; Layer second; float gain; };
ConstantBuffer<Weather> gWeather : register(b0);  // SM 5.1
Texture2D gColor : register(t0);
SamplerState gLinear : register(s0);

float Mix(Weather w, float x) { return w.first.density * x + w.second.density * (1.0 - x); }

float4 PS(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float4 c = gColor.Sample(gLinear, uv);
    Weather w = gWeather;
    w.second.tint = c.rgb;
    float3 t = w.first.tint * w.first.density + w.second.tint * w.gain;
    Weather z = (Weather)0;
    return float4(t * Mix(w, c.a), z.first.density + c.a);
}
