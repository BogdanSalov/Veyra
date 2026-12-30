#version 450
layout(set=0,binding=0) uniform sampler2D sceneColor;
layout(set=0,binding=1) uniform sampler2D bloom;
layout(push_constant) uniform Settings {vec4 params;} settings;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 result;
vec3 tone(vec3 x){
    x=max(x*settings.params.x,0);
    // ACES fitted filmic curve (display-referred SDR, not HDR monitor output).
    return clamp((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14),0,1);
}
float luma(vec3 c){return dot(sqrt(max(c,0)),vec3(.299,.587,.114));}
vec3 sampleTone(vec2 p){return tone(texture(sceneColor,p).rgb);}
vec3 antialias(vec3 center){
    vec2 px=1.0/vec2(textureSize(sceneColor,0));
    float m=luma(center),nw=luma(sampleTone(uv-px)),ne=luma(sampleTone(uv+px*vec2(1,-1)));
    float sw=luma(sampleTone(uv+px*vec2(-1,1))),se=luma(sampleTone(uv+px));
    float lo=min(m,min(min(nw,ne),min(sw,se))),hi=max(m,max(max(nw,ne),max(sw,se)));
    if(hi-lo<max(.035,hi*.125))return center;
    vec2 dir=vec2(-((nw+ne)-(sw+se)),(nw+sw)-(ne+se));
    float reduce=max((nw+ne+sw+se)*.03125,.0078125);
    dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+reduce),vec2(-8),vec2(8))*px;
    vec3 a=.5*(sampleTone(uv+dir*(-1.0/6))+sampleTone(uv+dir*(1.0/6)));
    vec3 b=a*.5+.25*(sampleTone(uv-dir*.5)+sampleTone(uv+dir*.5));
    return luma(b)<lo||luma(b)>hi?a:b;
}
void main(){
    vec3 hdr=texture(sceneColor,uv).rgb;
    vec3 c=tone(hdr);
    if(settings.params.z>.5)c=antialias(c);
    if(settings.params.y>0)c=clamp(c+tone(hdr+texture(bloom,uv).rgb*settings.params.y)-tone(hdr),0,1);
    if(settings.params.w>.5)c=mix(12.92*c,1.055*pow(max(c,0),vec3(1.0/2.4))-.055,step(vec3(.0031308),c));
    result=vec4(c,1);
}
