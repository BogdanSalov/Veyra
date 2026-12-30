#version 450
layout(set=0,binding=0,std140) uniform Camera {mat4 vp;mat4 lightVP;vec4 eye;vec4 sun;vec4 sky;vec4 lightPos[4];vec4 lightColor[4];} camera;
layout(set=0,binding=1) uniform sampler2D shadowMap;
layout(set=1,binding=0) uniform sampler2D albedo;
layout(set=1,binding=1) uniform sampler2D normalMap;
layout(set=1,binding=2) uniform sampler2D metalRoughMap;
layout(set=1,binding=3) uniform sampler2D occlusionMap;
layout(push_constant) uniform Object {vec4 color;vec4 params;} obj;
layout(location=0) in vec3 worldPosition;
layout(location=1) in vec3 worldNormal;
layout(location=2) in vec2 texcoord;
layout(location=0) out vec4 result;
const float PI=3.14159265;
vec3 mappedNormal(vec3 N,vec2 uv){
    // Derivative tangent frame supports meshes without baked tangents.
    vec3 px=dFdx(worldPosition),py=dFdy(worldPosition);
    vec2 ux=dFdx(uv),uy=dFdy(uv);
    float det=ux.x*uy.y-ux.y*uy.x;
    if(abs(det)<1e-9||obj.params.z<=0)return N;
    vec3 T=(px*uy.y-py*ux.y)/det;
    T=T-N*dot(N,T);
    if(dot(T,T)<1e-10)return N;
    T=normalize(T);
    vec3 approximateB=(py*ux.x-px*uy.x)/det;
    vec3 B=normalize(cross(N,T))*sign(dot(cross(N,T),approximateB));
    vec3 sampled=texture(normalMap,uv).xyz*2-1;
    sampled.xy*=obj.params.z;
    return normalize(mat3(T,B,N)*sampled);
}
float shadowVisibility(vec3 N,vec3 L){
    vec4 clip=camera.lightVP*vec4(worldPosition,1);
    vec3 p=clip.xyz/clip.w;vec2 uv=p.xy*.5+.5;
    if(any(lessThan(uv,vec2(0)))||any(greaterThan(uv,vec2(1)))||p.z<0||p.z>1)return 1;
    vec2 texel=1.0/vec2(textureSize(shadowMap,0));float bias=max(.00015,.0007*(1-max(dot(N,L),0)));
    float sum=0;
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x)
        sum+=p.z-bias<=texture(shadowMap,uv+vec2(x,y)*texel).r?1:0;
    return sum/9;
}
void main(){
    vec2 uv=texcoord*obj.params.w;
    vec3 base=texture(albedo,uv).rgb*obj.color.rgb;
    vec3 mr=texture(metalRoughMap,uv).rgb;
    float rough=clamp(obj.params.y*mr.g,.08,1);
    float metal=clamp(obj.params.x*mr.b,0,1);
    float ao=texture(occlusionMap,uv).r;
    vec3 N=mappedNormal(normalize(worldNormal),uv);
    vec3 L=normalize(camera.sun.xyz);
    vec3 V=normalize(camera.eye.xyz-worldPosition);
    vec3 H=normalize(V+L);
    float nl=max(dot(N,L),0),nv=max(dot(N,V),.001),nh=max(dot(N,H),0);
    float vh=max(dot(V,H),0);
    float a=rough*rough,a2=a*a;
    float d=nh*nh*(a2-1)+1;
    float D=a2/max(PI*d*d,1e-5);
    float k=pow(rough+1,2)/8;
    float G=nv/(nv*(1-k)+k)*nl/(nl*(1-k)+k);
    vec3 F0=mix(vec3(.04),base,metal);
    vec3 F=F0+(1-F0)*pow(1-vh,5);
    vec3 spec=D*G*F/max(4*nv*nl,.001);
    vec3 diffuse=(1-F)*(1-metal)*base/PI;
    float day=camera.sun.w;
    float visibility=shadowVisibility(N,L);
    vec3 ambient=mix(vec3(.055,.075,.12),vec3(.31,.36,.43),day);
    vec3 sunlight=mix(vec3(1,.58,.31),vec3(1,.95,.83),day);
    vec3 lit=(diffuse+spec)*nl*3.1*day*visibility*sunlight+base*ambient*ao;
    for(int i=0;i<4;++i){
        vec3 delta=camera.lightPos[i].xyz-worldPosition;float distance=length(delta);
        float radius=camera.lightPos[i].w;
        if(radius<=0||distance>=radius)continue;
        float a=max(1-distance/radius,0);float att=a*a*camera.lightColor[i].w;
        lit+=base*max(dot(N,delta/max(distance,.001)),0)*camera.lightColor[i].rgb*att;
    }
    vec3 c=lit/(lit+vec3(.65)); // simple filmic-like tone compression
    float fog=1-exp(-length(camera.eye.xyz-worldPosition)*.018);
    c=mix(c,camera.sky.rgb,fog*.56);
    if(camera.eye.w>.5)c=pow(max(c,0),vec3(1.0/2.2));
    result=vec4(clamp(c,0,1),1);
}
