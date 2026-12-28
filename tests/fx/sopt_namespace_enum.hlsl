// Plain HLSL for test_fx: enums and typedefs in namespaces used as types, and 1.#INF (DirectX ray tracing samples).
namespace Shape { enum Enum { Box = 0, Ball, Count }; typedef float3 Extent; }
namespace Outer { namespace Inner { enum Enum { A = 3 }; } float pick(Inner::Enum e) { return e == Inner::A ? 1.0 : 0.0; } }
cbuffer Params : register(b0) { uint gShape; float4 gTint; float3 gPosition; }; static float gBase = 3.0; static float gScale = gBase * 2.0;

float radius(in Shape::Enum shape, in Shape::Extent e)
{
    return shape == Shape::Ball ? e.x * 0.5 + e.x * 0.25 : e.y;
}

float4 PS(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    const float FAR = 1.#INF;
    float t = uv.x > 0.5 ? FAR : uv.y;
    float r = radius((Shape::Enum)gShape, gTint.xyz) + Outer::pick((Outer::Inner::Enum)gShape);
    float a = gPosition.x * 2.0 + gPosition.x * uv.y;
    return float4(a * gScale + a, r, t > 1.0 ? 1.0 : t, Shape::Count);
}
