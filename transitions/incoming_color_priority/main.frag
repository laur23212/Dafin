#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_fromTexture;
uniform sampler2D u_toTexture;
uniform vec2 u_resolution;
uniform float u_progress;
// Where the animation starts and ends is worked out from the settings (dfnAnimate), so it moves for
// the whole transition and neither holds still nor jumps at either end.
float dfnTime() { return clamp(u_progress, 0.0, 1.0); }
uniform float softness;
uniform float priority;
uniform vec3 targetColor;

float sat(float a){return clamp(a,0.,1.);}
vec3 clip3(vec3 a){return clamp(a,vec3(0.),vec3(1.));}
float lum(vec3 c){return dot(c,vec3(.2126,.7152,.0722));}
float reveal(float rank,float p,float feather){float f=max(.001,feather);return smoothstep(rank-f,rank+f,p*(1.+2.*f)-f);}
vec4 blend(vec4 a,vec4 b,float t){float alpha=mix(a.a,b.a,t);vec3 rgb=mix(a.rgb*a.a,b.rgb*b.a,t);return vec4(alpha>1e-5?rgb/alpha:vec3(0.),alpha);}
float edgeTo(vec2 uv){vec2 d=1./max(vec2(1.),u_resolution);vec3 r=texture(u_toTexture,clamp(uv+vec2(d.x,0.),vec2(0.),vec2(1.))).rgb;vec3 l=texture(u_toTexture,clamp(uv-vec2(d.x,0.),vec2(0.),vec2(1.))).rgb;vec3 u=texture(u_toTexture,clamp(uv+vec2(0.,d.y),vec2(0.),vec2(1.))).rgb;vec3 dn=texture(u_toTexture,clamp(uv-vec2(0.,d.y),vec2(0.),vec2(1.))).rgb;return length(vec2(lum(r)-lum(l),lum(u)-lum(dn)))*.8;}

void dfnAnimate(){

vec4 a=texture(u_fromTexture,v_texCoord),b=texture(u_toTexture,v_texCoord);float similarity=1.-length(b.rgb-targetColor)/1.732;float rank=mix(.5,1.-sat(similarity),priority);
// From the nearest colours to the target to the farthest a colour can be from it (most pictures stop
// a little short of both).
float f=max(.001,softness);float farthest=length(max(targetColor,1.-targetColor))/1.732;
float start=(mix(.5,.1,priority))/(1.+2.*f);float end=(mix(.5,.85*farthest,priority)+2.*f)/(1.+2.*f);
fragColor=blend(a,b,reveal(rank,mix(start,end,dfnTime()),softness));

}

vec4 dfnMix(vec4 a, vec4 b, float t) {
    float alpha = mix(a.a, b.a, t);
    vec3 premul = mix(a.rgb * a.a, b.rgb * b.a, t);
    return vec4(alpha > 1e-6 ? premul / alpha : vec3(0.0), alpha);
}

// The little that is left at either end fades in and out: the first and last frames are one clip.
void main() {
    dfnAnimate();
    float t = dfnTime();
    vec4 c = dfnMix(texture(u_fromTexture, v_texCoord), fragColor, smoothstep(0.0, 0.05, t));
    fragColor = dfnMix(c, texture(u_toTexture, v_texCoord), smoothstep(0.9, 1.0, t));
}
