// SPDX-License-Identifier: GPL-3.0-only
struct PS_INPUT {
 float4 pos : SV_POSITION0;
 float2 tex0 : TEXCOORD0;
 float4 tex1 : TEXCOORD1;
 float4 tex2 : TEXCOORD2;
 float4 tex3 : TEXCOORD3;
 float4 tex4 : TEXCOORD4;
};
// Full-screen triangle. Reuses original Blur.PS_BlurV input layout with a one-tap convolution.
PS_INPUT VSMain(uint v : SV_VertexID) {
 PS_INPUT o;
 float2 uv=float2((v<<1)&2,v&2);
 o.pos=float4(uv*float2(2,-2)+float2(-1,1),0,1);
 o.tex0=uv;
 o.tex1=o.tex2=o.tex3=o.tex4=float4(uv,uv);
 return o;
}
Texture2D<float4> ownScene : register(t0);
SamplerState localSampler : register(s0);
float4 CopyPS(PS_INPUT i):SV_Target{return ownScene.SampleLevel(localSampler,i.tex0,0);}
