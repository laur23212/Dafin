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
uniform float speed;
uniform float snap;
uniform float rotation;
uniform float zoom;
uniform float blur;
uniform float split;
uniform float edge;
uniform float seed;
vec2 warp(vec2 uv,float t){
 float w=mix(1.,.08,snap);
 float amt=amount/100.;float rot=radians(rotation);
 vec2 off=vec2(jn(t,0.,w,seed),jn(t,1.,w,seed))*amt;
 float r=jn(t,2.,w,seed)*rot;
 float zm=1.+jn(t,3.,w,seed)*zoom/100.;
 float ext=2.*amt+rot*(aspect()+1.)*.75+2.*zoom/100.;
 return place(uv,off,r,zm*(1.+edge/100.*ext));
}
void main(){
 float sp=max(1.,speed);
 float t0=frameTime()*sp;
 float dt=blur/max(1.,u_frameRate)*sp;
 const int N=8;
 vec4 acc=vec4(0.);
 for(int k=0;k<N;k++){
  float t=t0+((float(k)+.5)/float(N)-.5)*dt;
  vec2 uv=warp(v_texCoord,t);
  if(split>0.){
   vec2 sh=(uv-v_texCoord)*split/100.;
   vec4 g=safeSample(uv);
   acc+=vec4(safeSample(uv+sh).r,g.g,safeSample(uv-sh).b,g.a);
  }else acc+=safeSample(uv);
 }
 fragColor=acc/float(N);
}
