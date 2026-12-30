#version 450
layout(set=0,binding=0,std140) uniform Camera {mat4 vp;mat4 lightVP;vec4 eye;vec4 sun;vec4 sky;vec4 lightPos[4];vec4 lightColor[4];mat4 invVP;} camera;
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in mat4 model;
layout(location=0) out vec3 worldPosition;
layout(location=1) out vec3 worldNormal;
layout(location=2) out vec2 texcoord;
void main(){
    vec4 p=model*vec4(position,1);
    worldPosition=p.xyz;
    worldNormal=normalize(transpose(inverse(mat3(model)))*normal);
    texcoord=uv;
    gl_Position=camera.vp*p;
}
