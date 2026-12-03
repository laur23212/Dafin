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
uniform float angle;
uniform float speed;
uniform float random;
uniform float pivotY;
uniform float blur;
uniform float edge;
uniform float seed;
float tiltAt(float t){
 float n1=jn(t*speed*.6,0.,1.,seed);
 float n2=jn(t*speed*.5,1.,1.,seed);
 float amp=1.-random*.6*(n2*.5+.5);
 return radians(angle)*amp*sin(2.*PI*t*speed+random*3.*n1);
}
void main(){
 float t0=frameTime();
 float dt=blur/max(1.,u_frameRate);
 float A=aspect();
 float ext=radians(angle)*(A+1.)*.8;
 float sc=1.+edge/100.*ext;
 const int N=8;
 vec4 acc=vec4(0.);
 for(int k=0;k<N;k++){
  float t=t0+((float(k)+.5)/float(N)-.5)*dt;
  float r=tiltAt(t);
  vec2 piv=vec2(.5,pivotY);
  vec2 p=v_texCoord-piv;p.x*=A;p/=sc;
  float c=cos(r);float s=sin(r);
  p=vec2(c*p.x-s*p.y,s*p.x+c*p.y);p.x/=A;
  acc+=safeSample(p+piv);
 }
 fragColor=acc/float(N);
}
