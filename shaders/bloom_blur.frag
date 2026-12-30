#version 450
layout(set=0,binding=0) uniform sampler2D source;
layout(push_constant) uniform Settings {vec4 params;} settings;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 result;
void main(){
    vec2 d=settings.params.xy/vec2(textureSize(source,0));
    // 9-tap Gaussian reconstructed with five bilinear reads.
    vec3 c=texture(source,uv).rgb*.227027;
    c+=(texture(source,uv+d*1.384615).rgb+texture(source,uv-d*1.384615).rgb)*.316216;
    c+=(texture(source,uv+d*3.230769).rgb+texture(source,uv-d*3.230769).rgb)*.070270;
    result=vec4(c,1);
}
