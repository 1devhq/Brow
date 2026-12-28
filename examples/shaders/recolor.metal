#include <metal_stdlib>
using namespace metal;
fragment float4 main0(texture2d<float> sourceImage [[texture(0)]], sampler sourceSampler [[sampler(0)]]) {
    float r=sourceImage.sample(sourceSampler,float2(0.5,0.5)).r;
    return float4(r*0.125,0.8,0.2,1.0);
}
