#version 450
layout(set=0,binding=0) uniform sampler2D source;
layout(push_constant) uniform Settings {vec4 params;} settings;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 result;
void main(){
    vec2 halfPixel=1.0/vec2(textureSize(source,0));
    vec3 c=vec3(0);
    for(int x=-1;x<=1;x+=2)for(int y=-1;y<=1;y+=2)c+=texture(source,uv+vec2(x,y)*halfPixel).rgb*.25;
    float lum=max(max(c.r,c.g),c.b);
    float knee=max(settings.params.y,.001);
    float soft=clamp(lum-settings.params.x+knee,0,2*knee);
    soft=soft*soft/(4*knee);
    float weight=max(lum-settings.params.x,soft)/max(lum,.001);
    result=vec4(c*weight,1);
}
