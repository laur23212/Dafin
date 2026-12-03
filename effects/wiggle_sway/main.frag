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
uniform float sway;
uniform float bob;
uniform float roll;
uniform float speed;
uniform float loose;
uniform float blur;
uniform float edge;
uniform float seed;
vec2 warp(vec2 uv,float t){
 float ph=2.*PI*t*speed;
 float lx=jn(t*speed*.7,0.,1.,seed)*loose;
 float ly=jn(t*speed*.7,1.,1.,seed)*loose;
 float lr=jn(t*speed*.7,2.,1.,seed)*loose;
 float sx=sway/100.*sin(ph+lx*2.)*(1.+lx*.5);
 float by=bob/100.*cos(2.*ph+ly*2.)*(1.+ly*.5);
 float r=radians(roll)*sin(ph+PI*.5+lr*2.)*(1.+lr*.5);
 float ext=2.*(sway+bob)/100.*1.5+radians(roll)*(aspect()+1.)*.75;
 return place(uv,vec2(sx,by),r,1.+edge/100.*ext);
}
void main(){
 float t0=frameTime();
 float dt=blur/max(1.,u_frameRate);
 const int N=6;
 vec4 acc=vec4(0.);
 for(int k=0;k<N;k++){
  float t=t0+((float(k)+.5)/float(N)-.5)*dt;
  acc+=safeSample(warp(v_texCoord,t));
 }
 fragColor=acc/float(N);
}
