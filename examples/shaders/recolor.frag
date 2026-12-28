#version 450
layout(set=2,binding=0) uniform sampler2D sourceImage;
layout(location=0) out vec4 outputColor;
void main(){
    // Sample the source layer and apply an unmistakable green tint. Use a
    // constant coordinate so this conformance shader is independent of UV varyings.
    float r=texture(sourceImage,vec2(0.5,0.5)).r;
    outputColor=vec4(r*0.125,0.8,0.2,1.0);
}
