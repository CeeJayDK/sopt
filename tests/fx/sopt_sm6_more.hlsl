// sopt-fx test: SM 6 constructs seen in DirectX-Graphics-Samples / WickedEngine (2026-12-14)
typedef float4 Mat44[4];
globallycoherent RWTexture2D<uint> maps[4] : register(u0);
Texture2D<float> depth : register(t0);
SamplerState smp : register(s0);
struct T
{
	float4 m0;
	float4x4 m4;
	inline float4 Get()
#ifdef __cplusplus
		const
#endif
	{
		return m0 * 2.0;
	}
};
struct B { uint index : 24; uint flags : 8; };
cbuffer C { int d; float k; T t; B b; };
float4 PSMain(float4 p : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	Mat44 m;
	m[0] = p;
	m[1] = p * k;
	float4 g = depth.Gather(smp, uv);
	float s = WaveActiveSum(uv.x * k);
	unsigned int n = WaveGetLaneIndex();
	float r = s * 2.0 + uv.x * 2.0;
	return m[0] + m[1] * 0.5 + g * 0.5 + r + n + t.Get() + b.index;
}
[numthreads(8, 8, 1)] void CSMain(uint3 id : SV_DispatchThreadID)
{
	RWTexture2D<uint> fm = maps[d];
	InterlockedMin(fm[id.xy], 1u);
	InterlockedMax(maps[d][id.xy], 2u);
}
// More (2026-12-14): operator[], sibling methods called before their definition, sizeof, clip, a struct with a
// variable in a function, a call as a default parameter, matrix truncation, uint max, a float index
struct Emu
{
	float operator[](uint2 p) { return Scale() * p.x; }
	float Scale() { return 2.0; }
};
static const Emu emu;
float GetK() { return k; }
float Def(float x, float s = GetK()) { return x * s; }
float4 PS2(float4 p : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
	struct L { float a; } l;
	l.a = uv.y;
	float arr[3] = { 1, 2, 3 };
	clip(uv.x - 0.5);
	float3x3 m3 = (float3x3)t.m4;
	float3x4 m34 = t.m4;
	uint u = max(1u, (uint)(uv.x * 8.0));
	return float4(emu[uint2(1, 2)] + sizeof(float4) + Def(l.a) + arr[uv.x * 2.0], m3[0].x + m34[1].w, firstbithigh(u), 1);
}
