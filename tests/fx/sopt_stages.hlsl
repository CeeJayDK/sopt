// The other stages (2026-12-14): geometry, hull, domain, amplification, mesh and ray tracing entry points. Their
// syntax parses; system values and payloads after TraceRay are inputs of unknown range; Append keeps the output.
struct V { float4 pos : SV_Position; float3 col : COLOR; };
struct P { float scale; };
struct HC { float e[3] : SV_TessFactor; float i : SV_InsideTessFactor; };
RWTexture2D<float4> outTex : register(u0);
RaytracingAccelerationStructure scene : register(t0);
struct Payload { float3 color; };

[maxvertexcount(3)]
void GSMain(triangle V input[3], inout TriangleStream<V> stream)
{
	for (int i = 0; i < 3; i++)
	{
		V o = input[i];
		o.col = o.col * 0.5 + 0.5 * o.col.x;
		stream.Append(o);
	}
	stream.RestartStrip();
}

HC PatchConst(InputPatch<V, 3> p)
{
	HC h;
	h.e[0] = h.e[1] = h.e[2] = p[0].col.x * 4.0 + 1.0;
	h.i = h.e[0];
	return h;
}

[domain("tri")]
[partitioning("integer")]
[outputtopology("triangle_cw")]
[outputcontrolpoints(3)]
[patchconstantfunc("PatchConst")]
V HSMain(InputPatch<V, 3> p, uint id : SV_OutputControlPointID)
{
	V o = p[id];
	o.col = o.col * 2.0 - o.col * 1.0;
	return o;
}

[domain("tri")]
V DSMain(HC h, float3 bary : SV_DomainLocation, const OutputPatch<V, 3> p)
{
	V o;
	o.pos = p[0].pos * bary.x + p[1].pos * bary.y + p[2].pos * bary.z;
	o.col = (p[0].col + p[1].col) * 0.5;
	return o;
}

groupshared P shared_p;

[numthreads(1, 1, 1)]
void ASMain(uint gid : SV_GroupID)
{
	P p;
	p.scale = gid * 2.0 + 1.0;
	DispatchMesh(1, 1, 1, p);
}

[outputtopology("triangle")]
[numthreads(3, 1, 1)]
void MSMain(uint tid : SV_GroupThreadID, in payload P pl, out vertices V verts[3], out indices uint3 tris[1])
{
	SetMeshOutputCounts(3, 1);
	float s = pl.scale * 0.5 + 0.5;
	verts[tid].pos = float4(tid * s, s * 2.0 - s, 0, 1);
	verts[tid].col = float3(s, s, s);
	if (tid == 0) tris[0] = uint3(0, 1, 2);
}

[shader("raygeneration")]
void RayGen()
{
	uint2 px = DispatchRaysIndex().xy;
	float2 uv = (px + 0.5) / float2(DispatchRaysDimensions().xy);
	RayDesc ray;
	ray.Origin = float3(uv * 2.0 - 1.0, 0);
	ray.Direction = float3(0, 0, 1);
	ray.TMin = 0.001;
	ray.TMax = 1000.0;
	Payload pay;
	pay.color = 0;
	TraceRay(scene, RAY_FLAG_NONE, 0xFF, 0, 1, 0, ray, pay);
	outTex[px] = float4(pay.color * 0.5 + pay.color * 0.5, 1);
}

[shader("closesthit")]
void Hit(inout Payload pay, in BuiltInTriangleIntersectionAttributes a)
{
	float3 b = float3(1 - a.barycentrics.x - a.barycentrics.y, a.barycentrics.x, a.barycentrics.y);
	pay.color = b * 2.0 - b + RayTCurrent() * 0.1;
}

[shader("miss")]
void Miss(inout Payload pay)
{
	pay.color = WorldRayDirection() * 0.5 + 0.5;
}

float later(in float3 p);
float before(in float3 p, in float s = 2.0f)
{
	return p.x * s + p.x * p.y + later(p);
}
float later(in float3 p)
{
	return dot(p, p);
}

[shader("closesthit")]
void HitMatrix(inout Payload pay, in BuiltInTriangleIntersectionAttributes a)
{
	float3x4 m = ObjectToWorld3x4();
	float k = m[0].x * 2.0 + m[0].x * m[1].y;
	float3 n = normalize(mul((float3x3) ObjectToWorld3x4(), pay.color));
	n += mul(float4(pay.color, 1.0), WorldToObject4x3());
	pay.color = n * k + before(n);
}
