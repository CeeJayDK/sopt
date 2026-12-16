// Test effect for test_fx: ReShade FX 6.9 syntax (brace initializers, 'h' literals, isfinite) and pow with a
// constant whole exponent as the multiply chain ReShade 6.9 and fxc write.
struct S { float a; float2 b; };
uniform float Strength = 0.5;
float4 TestPS(float4 vpos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
	static const float3 K = { 0.25, 0.5, 0.75 };
	S s = { uv.x, { 1.0, 2.0 } };
	float a = K.y * uv.x + K.z;
	float b = pow(uv.x, 2.0) + pow(uv.y, -2.0) * Strength;
	float c = s.a * 0.5h + uv.y * 0.5h;
	float d = isfinite(uv.x) ? uv.x * Strength : uv.y;
	return float4(a, b, c, d) * s.b.y;
}
void TestVS(in uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD0)
{
	uv = float2((id == 2) ? 2.0 : 0.0, (id == 1) ? 2.0 : 0.0);
	pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}
technique Test { pass { VertexShader = TestVS; PixelShader = TestPS; } }
// One entry per array element keeps its meaning (a scalar for a whole vector; ZenteonFX, Barbatos: 2026-12-14)
float3 PerElement(float3 c0, float3 c1)
{
	float3 cp[4] = { 0.0, 1.0, c0, c1 };
	const int2 offs[3] = { int2(0, 0), int2(-1, 0), 0 };
	return cp[2] + cp[1] + offs[1].x;
}
