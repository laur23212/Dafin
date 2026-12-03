#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
const float PI = 3.141592653589793;
vec4 safeSample(vec2 uv){return texture(u_currentTexture,clamp(uv,vec2(0.001),vec2(0.999)));}
float aspect(){return u_resolution.x/max(1.,u_resolution.y);}
// Random value 0..1 for step n. mod keeps the sine argument small so long clips stay stable.
float h11(float n,float seed){return fract(sin(mod(n,4096.)*12.9898+seed*78.233)*43758.5453);}
// Eases from the previous random value to the next one. w = share of each step the move takes
// (1 = flowing noise, small = hard jolts). Returns -1..1. lane picks an independent stream.
float jn(float x,float lane,float w,float seed){
 float i=floor(x);float f=x-i;
 float a=h11(i-1.+lane*37.,seed);float b=h11(i+lane*37.,seed);
 return mix(a,b,smoothstep(0.,max(w,.02),f))*2.-1.;
}
// Zoom, rotate (aspect correct) and shift the picture: uv in, source uv out.
vec2 place(vec2 uv,vec2 off,float rot,float scale){
 float A=aspect();
 vec2 p=uv-.5;p.x*=A;p/=scale;
 float c=cos(rot);float s=sin(rot);
 p=vec2(c*p.x-s*p.y,s*p.x+c*p.y);
 p.x/=A;
 return p+.5+off;
}
float frameTime(){return float(u_frameIndex)/max(1.,u_frameRate);}
uniform float amount;
uniform float waves;
uniform float speed;
uniform float squash;
uniform float edge;
uniform float seed;
void main(){
 float t=frameTime();
 float A=aspect();
 float ph=2.*PI*t*speed;
 float sd=seed*.37;
 vec2 p=v_texCoord-.5;
 float amt=amount/100.;
 float sq=squash/100.*sin(ph+sd);
 vec2 q=p;q.x*=1./(1.+sq);q.y*=1./(1.-sq);
 q.x+=amt*sin(p.y*waves*2.*PI+ph*1.0+sd);
 q.y+=amt*sin(p.x*waves*2.*PI*A+ph*1.3+sd*2.);
 float ext=2.*amt*1.5+2.*squash/100.;
 q/=1.+edge/100.*ext;
 fragColor=safeSample(q+.5);
}
