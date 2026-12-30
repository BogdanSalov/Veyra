#version 450
layout(set=0,binding=0,std140) uniform Camera {mat4 vp;mat4 lightVP;vec4 eye;vec4 sun;vec4 sky;vec4 lightPos[4];vec4 lightColor[4];mat4 invVP;} camera;
layout(location=0) in vec3 position;
layout(location=3) in mat4 model;
void main(){gl_Position=camera.lightVP*model*vec4(position,1);}
