#version 450
layout(set=0,binding=0,std140) uniform Camera {mat4 vp;mat4 lightVP;vec4 eye;vec4 sun;vec4 sky;vec4 lightPos[4];vec4 lightColor[4];mat4 invVP;} camera;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 result;
void main(){
    vec4 p=camera.invVP*vec4(uv*2-1,1,1);
    vec3 ray=normalize(p.xyz/p.w-camera.eye.xyz);
    float h=clamp(ray.y,0,1),day=camera.sun.w;
    vec3 horizon=mix(vec3(.022,.034,.07),vec3(.65,.79,.94),day);
    vec3 zenith=mix(vec3(.004,.009,.028),vec3(.095,.29,.68),day);
    vec3 c=mix(horizon,zenith,pow(h,.45));
    float sun=max(dot(ray,normalize(camera.sun.xyz)),0);
    c+=vec3(1,.67,.35)*day*(pow(sun,90)*.9+smoothstep(.9996,.99985,sun)*12);
    result=vec4(c,1);
}
