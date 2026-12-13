#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_fromTexture;
uniform sampler2D u_toTexture;
uniform vec2 u_resolution;
uniform float u_progress;
// The animation below moves only while u_progress is between 0.00 and 0.72; stretch that span
// over the whole transition so it neither holds still at the start nor finishes early.
float dfnProgress() { return mix(0.00, 0.72, clamp(u_progress, 0.0, 1.0)); }
float r2(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
vec2 mir(vec2 p){vec2 x=mod(p,2.0);return 1.0-abs(x-1.0);}
vec4 mixAlpha(vec4 a,vec4 b,float t){t=clamp(t,0.0,1.0);float oa=mix(a.a,b.a,t);vec3 col=(a.rgb*a.a*(1.0-t)+b.rgb*b.a*t)/max(oa,0.00001);return vec4(col,oa);}
uniform float teeth;
uniform float gap;
void main(){
 vec2 uv=v_texCoord;
 vec4 a=texture(u_fromTexture,uv);
 vec4 b=texture(u_toTexture,uv);
 if(dfnProgress()<=0.0){fragColor=a;return;}
 if(dfnProgress()>=0.985){fragColor=b;return;}
 float p=clamp(dfnProgress()/0.985,0.0,1.0);
float row=floor(uv.y*mix(18.,65.,teeth));
 float stepper=mod(row,2.)*.03-.015;
 float split=p*(1.18+.44*gap);
 float xdist=abs(uv.x-.5+stepper*(1.-p));
 float reveal=smoothstep(split*.5-.016,split*.5+.016,xdist);
 // The new frame spreads outward from the center split as the zip separates.
 float fill=1.-reveal;
 fragColor=mixAlpha(a,b,fill);
}
