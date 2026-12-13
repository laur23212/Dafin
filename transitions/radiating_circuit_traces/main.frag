#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_fromTexture;
uniform sampler2D u_toTexture;
uniform vec2 u_resolution;
uniform float u_progress;
// The animation below moves only while u_progress is between 0.00 and 0.83; stretch that span
// over the whole transition so it neither holds still at the start nor finishes early.
float dfnProgress() { return mix(0.00, 0.83, clamp(u_progress, 0.0, 1.0)); }
float hashv(vec2 v){return fract(sin(dot(v,vec2(127.1,311.7)))*43758.5453);}
vec2 mirrorUV(vec2 uv){return 1.0-abs(mod(uv,2.0)-1.0);}
vec4 aAt(vec2 uv){return texture(u_fromTexture,mirrorUV(uv));}
vec4 bAt(vec2 uv){return texture(u_toTexture,mirrorUV(uv));}
vec4 blendAlpha(vec4 a,vec4 b,float t){float aa=mix(a.a,b.a,t);return vec4((a.rgb*a.a*(1.0-t)+b.rgb*b.a*t)/max(aa,0.00001),aa);}
uniform float character;

void main(){
vec2 uv=v_texCoord;
if(dfnProgress()<=0.0){fragColor=texture(u_fromTexture,uv);return;}
if(dfnProgress()>=0.985){fragColor=texture(u_toTexture,uv);return;}
float p=clamp(dfnProgress()/0.985,0.0,1.0);
vec2 d=abs(uv-.5);float path=max(d.x,d.y)+.035*sin(uv.x*66.)*sin(uv.y*48.);float r=1.-smoothstep(p*.65-.035,p*.65+.045,path);fragColor=blendAlpha(aAt(uv),bAt(uv),r);
fragColor=blendAlpha(fragColor,bAt(uv),smoothstep(.78,.94,p));
}
