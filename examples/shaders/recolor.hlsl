// Compile with dxc -T ps_6_0 -E main recolor.hlsl -Fo recolor.dxil
Texture2D<float4> sourceImage : register(t0, space2);
SamplerState sourceSampler : register(s0, space2);
float4 main() : SV_Target0 {
    float r=sourceImage.Sample(sourceSampler,float2(0.5,0.5)).r;
    return float4(r*0.125,0.8,0.2,1.0);
}
