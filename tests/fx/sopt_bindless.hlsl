// Plain HLSL for test_fx: bindless resource arrays (WickedEngine globals.hlsli); different elements stay different reads.
Texture2D gBindless[] : register(t0, space1);
SamplerState gSamplers[(4 + 4)] : register(s1);

float4 PS(float4 pos : SV_Position, float2 uv : TEXCOORD0, uint id : TEXCOORD1) : SV_Target
{
    float x = gBindless[NonUniformResourceIndex(id)].Sample(gSamplers[2], uv).r;
    float y = gBindless[id + 1].Sample(gSamplers[2], uv).r;
    return float4(max(gBindless[id].Sample(gSamplers[0], uv).r, gBindless[id + 1].Sample(gSamplers[0], uv).r) + min(gBindless[id].Sample(gSamplers[0], uv).r, gBindless[id + 1].Sample(gSamplers[0], uv).r), x, y, 1.0);
}
TextureCubeArray gCubes[] : register(t0, space2);
RaytracingAccelerationStructure gScenes[] : register(t0, space3);
