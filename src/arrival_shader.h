#pragma once
// A small, independent pipeline for the Windows loading screen. The vertex
// streams, hull plating and camera are the same ones used by the game.
constexpr const char* ARRIVAL_HLSL = R"(
cbuffer Scene {
    float4x4 transform;
    float3 eyeOffset;
    float age;
    float2 screen;
    float progress;
    float unused;
};
Texture2D plates;
SamplerState tile;
struct Surface {
    float4 p : SV_POSITION;
    float3 local : TEXCOORD0;
    float3 n : NORMAL;
    float2 uv : TEXCOORD1;
    float4 look : COLOR;
};
Surface shipVS(float3 p:POSITION, float3 n:NORMAL, float2 uv:TEXCOORD, float4 look:COLOR) {
    Surface o;
    if (look.w > 0.95) p.z -= uv.x * 19.8;
    o.p = mul(transform, float4(p, 1));
    o.p.z = (o.p.z + o.p.w) * 0.5;
    o.local = p; o.n = n; o.uv = uv; o.look = look;
    return o;
}
float3 tone(float3 c) {
    float grey = dot(c, float3(0.25, 0.60, 0.15));
    c = max(lerp(grey.xxx, c, 1.42), 0) * pow(max(grey, 0.0001) / 0.55, 0.42);
    return pow(1 - exp(-1.45*c), 1.0 / 1.45);
}
float4 shipPS(Surface i) : SV_TARGET {
    float3 n = normalize(i.n), v = normalize(-eyeOffset - i.local);
    if (dot(n,v)<0) n = -n;
    float3 sun = normalize(float3(-0.6,0.7,-0.4));
    int m = int(i.look.a*12+0.5);
    float3 teal = float3(0.10,1.35,1.20);
    if (m == 12) {
        float core = 0.22 + 0.78*pow(abs(dot(n,v)),1.5), fade = 1-i.uv.x;
        float flicker = 0.85 + 0.15*sin(age*47+i.uv.x*19)*sin(age*31-i.uv.x*7);
        return float4(tone(lerp(teal,float3(0.8,1.5,1.5),core*fade)*core*fade*fade*flicker*0.85),0);
    }
    float3 plate = plates.Sample(tile,i.uv).rgb;
    float3 metal = float3(0.045,0.046,0.050);
    float3 gold = float3(0.60,0.33,0.035);
    if (m == 0) {
        metal = plate*plate*(0.9+0.68*i.look.g);
        float angle = atan2(i.local.y, abs(i.local.x)-5.3);
        if (i.look.b > 0.25 && i.local.z > -15.6 && i.local.z < -13.9 && frac(angle*0.796+i.local.z*0.42)<0.48)
            metal = gold * (0.5+1.6*plate.g);
    } else if (m == 1) metal = 0.22+0.14*i.look.g;
    else if (m == 3) metal = float3(0.075,0.075,0.08);
    else if (m == 4) metal = float3(0.34,0.105,0.028);
    else if (m == 5) metal = gold;
    else if (m == 10) metal = 0.48;
    float3 glow = 0;
    if (m == 6) glow = teal * 0.3;
    if (m == 7) glow = teal * (0.75+0.18*i.look.b+0.05*sin(age*40+i.local.x));
    if (m == 8) glow = float3(3.2,2.7,1.9);
    if (m == 9) glow = float3(2.8,0.12,0.06)*(0.15+step(0.5,frac(age*0.8)));
    float ao = i.look.r*i.look.r;
    float3 sky = float3(0.17,0.25,0.42);
    float3 light = float3(2.2,2.1,2.0)*saturate(dot(n,sun)) + sky*(0.95+0.45*n.y)*ao + 0.12;
    float spec = pow(saturate(dot(n,normalize(v+sun))),32);
    return float4(tone(metal*light+glow+sky*ao*(0.1+pow(1-saturate(dot(v,n)),5))+0.32*spec),1);
}
struct Sprite { float4 p:SV_POSITION; float4 color:COLOR; float2 uv:TEXCOORD; };
float2 corner(uint id) { return float2(id==1 || id==4 || id==5, id==2 || id==3 || id==5); }
Sprite starVS(float4 star:POSITION, float4 tint:COLOR, uint id:SV_VertexID) {
    Sprite o;
    float phase = frac(star.y+age*star.z), a = star.x+age*0.095;
    float2 p = float2(cos(a),-sin(a))*length(screen)*sqrt(phase);
    float size = max(1.5,screen.y/390*(0.4+star.w*star.w*phase));
    o.uv = corner(id)-0.5;
    o.p = float4((p+o.uv*size*2)/screen,0.9999,1);
    o.color = float4(tint.rgb,min(1.0,phase*24)*(0.22+0.75*star.w));
    return o;
}
float4 starPS(Sprite i):SV_TARGET {
    return float4(i.color.rgb*i.color.a*(1-smoothstep(0.14,0.5,length(i.uv))),0);
}
Sprite barVS(uint id:SV_VertexID) {
    Sprite o;
    float2 extent = float2(min(floor(screen.x/3),max(140,floor(screen.y/4))),max(4,floor(screen.y/160)));
    float inset = max(16,floor(screen.y/25));
    o.uv = corner(id);
    float2 p = float2(screen.x-inset-extent.x,inset)+o.uv*extent;
    o.p = float4(p/screen*2-1,0,1);
    o.color = float4(extent,0,1);
    return o;
}
float4 barPS(Sprite i):SV_TARGET {
    float left = (progress-i.uv.x)*i.color.x;
    return float4(left<0 ? float3(0.12,0.20,0.26) : left<2 ? float3(0.86,1,1) : float3(0.20,0.86,0.83),1);
}
)";
