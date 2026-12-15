// half / float overloads, prototypes, RayQuery, partial UAV writes, and / or, constant buffer names (2026-12-15)
struct Constants { float4 tint; };
struct Lod { float4 size; };
ConstantBuffer<Constants> Constants : register(b0);
ConstantBuffer<Lod> Lods[4] : register(b1);
Texture2D<float4> tex : register(t0);
Texture2D<half4> texHalf : register(t1);
RaytracingAccelerationStructure scene : register(t2);
RWTexture2D<float4> outTex : register(u0);
RWTexture2D<float2> outTwo : register(u1); RWStructuredBuffer<uint2> outPairs : register(u2);

half3 curve(half3 x) { return x * x; }
float3 curve(float3 x) { return x * 2.0; }
half4 curve(half4 x) { return half4(curve(x.xyz), x.w); }

float width(Texture2D t) { uint w, h; t.GetDimensions(w, h); return w; }
float width(Texture2D<half4> t) { uint w, h; t.GetDimensions(w, h); return h; }

float3 Later(float3 c);

float3 Middle(float3 c, uint const pass) { return Later(c) * pass; }

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
	RayDesc ray;
	ray.Origin = Middle(Constants.tint.rgb, 2);
	ray.Direction = float3(0, 0, 1);
	ray.TMin = 0.001;
	ray.TMax = 1000.0;
	RayQuery<RAY_FLAG_CULL_NON_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> q;
	q.TraceRayInline(scene, RAY_FLAG_NONE, 0xFF, ray);
	float first = q.CandidateTriangleRayT();
	while (q.Proceed())
		if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
			q.CommitNonOpaqueTriangleHit();
	float last = q.CandidateTriangleRayT();
	float moved = last * 2.0 - first * 2.0;
	float direction = q.WorldRayDirection().x * 2.0 + 1.0;
	if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT && all(and(id.xy >= uint2(1, 1), id.xy < uint2(9, 9))))
		moved += width(tex) + width(texHalf) + Lods[1].size.x;
	float3 c = tex[id.xy].rgb;
	outTex[id.xy].rgb = c * 0.25 + c * 0.75;
	outTex[id.xy].a = moved + direction;
	outTex[id.xy].a += 1.0;
	outTwo[id.xy] = 0;
#pragma warning(disable: 41018)
	[unroll(2)] for (uint i = 0; i < 2; ++i) outPairs[i] = id.xy;
	outTwo[id.xy] = moved;
}

float3 Later(float3 c) { return c * 3.0 - c; }
