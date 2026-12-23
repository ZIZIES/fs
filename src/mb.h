// mb: tiny mesh builder. triangle soup in, smooth-shaded raylib Mesh out.
// winding: counter-clockwise seen from outside.
#pragma once
#include "raylib.h"
#include "raymath.h"
#include <vector>
#include <unordered_map>
#include <cmath>
#include <cstring>
typedef std::vector<Vector3> Ring;
struct MB {
  std::vector<Vector3> p; std::vector<Color> c; Color cur = WHITE;
  size_t mark() const { return p.size(); }
  void tri(Vector3 a, Vector3 b, Vector3 d){ p.push_back(a);p.push_back(b);p.push_back(d); for(int i=0;i<3;i++)c.push_back(cur); }
  void quad(Vector3 a, Vector3 b, Vector3 d, Vector3 e){ tri(a,b,d); tri(a,d,e); }
  // skin between consecutive closed rings (all same point count). caps fan around the centroid.
  void loft(const std::vector<Ring> &r, bool cap0=true, bool cap1=true){
    for(size_t i=0;i+1<r.size();i++){ size_t n=r[i].size(); for(size_t j=0;j<n;j++){ size_t k=(j+1)%n; quad(r[i][j],r[i+1][j],r[i+1][k],r[i][k]); } }
    if(cap0) fan(r.front(),true);
    if(cap1) fan(r.back(),false);
  }
  void fan(const Ring &r,bool flip){ Vector3 m={0,0,0}; for(auto&v:r)m=Vector3Add(m,v); m=Vector3Scale(m,1.0f/r.size());
    for(size_t j=0;j<r.size();j++){ size_t k=(j+1)%r.size(); if(flip)tri(m,r[j],r[k]); else tri(m,r[k],r[j]); } }
  // lifting surface with a diamond-ish airfoil. up = thickness direction. t0/t1 = full thickness at root/tip in meters.
  void foil(Vector3 rLE,Vector3 rTE,Vector3 tLE,Vector3 tTE,float t0,float t1,Vector3 up,bool caps=true){
    auto sec=[&](Vector3 le,Vector3 te,float t){ Ring r; const float x[]={0,0.05f,0.2f,0.45f,0.75f,1}; const float h[]={0,0.45f,0.85f,1,0.6f,0.04f};
      for(int i=0;i<6;i++) r.push_back(Vector3Add(Vector3Lerp(le,te,x[i]),Vector3Scale(up,h[i]*t*0.5f)));
      for(int i=5;i>=1;i--) r.push_back(Vector3Add(Vector3Lerp(le,te,x[i]),Vector3Scale(up,-h[i]*t*0.5f))); return r; };
    loft({sec(rLE,rTE,t0),sec(tLE,tTE,t1)},caps,caps);
  }
  // flat convex-or-simple outline extruded +-t/2 along up (fan triangulated from the first point)
  void plate(const std::vector<Vector3>&o,float t,Vector3 up){ Vector3 h=Vector3Scale(up,t*0.5f); size_t n=o.size();
    for(size_t i=1;i+1<n;i++){ tri(Vector3Add(o[0],h),Vector3Add(o[i],h),Vector3Add(o[i+1],h)); tri(Vector3Subtract(o[0],h),Vector3Subtract(o[i+1],h),Vector3Subtract(o[i],h)); }
    for(size_t i=0;i<n;i++){ size_t k=(i+1)%n; quad(Vector3Add(o[i],h),Vector3Subtract(o[i],h),Vector3Subtract(o[k],h),Vector3Add(o[k],h)); } }
  void cyl(Vector3 a,Vector3 b,float ra,float rb,int n=16,bool cap=true){ Vector3 d=Vector3Normalize(Vector3Subtract(b,a));
    Vector3 u=fabsf(d.y)<0.9f?Vector3{0,1,0}:Vector3{1,0,0}; Vector3 s=Vector3Normalize(Vector3CrossProduct(d,u)); u=Vector3CrossProduct(s,d);
    Ring r0,r1; for(int i=0;i<n;i++){ float t=2*PI*i/n; Vector3 o=Vector3Add(Vector3Scale(s,cosf(t)),Vector3Scale(u,sinf(t))); r0.push_back(Vector3Add(a,Vector3Scale(o,ra))); r1.push_back(Vector3Add(b,Vector3Scale(o,rb))); }
    loft({r0,r1},cap,cap); }
  // duplicate everything added since `from`, mirrored across x=0
  void mirror(size_t from){ size_t e=p.size(); for(size_t i=from;i+2<e;i+=3) for(int k=2;k>=0;k--){ Vector3 v=p[i+k]; v.x=-v.x; p.push_back(v); Color q=c[i+k]; c.push_back(q); } }
  // corners sharing a position get averaged normals when their faces are within crease_deg
  Mesh build(float crease_deg=40){
    size_t n=p.size(); std::vector<Vector3> fn(n/3); for(size_t i=0;i<n/3;i++) fn[i]=Vector3CrossProduct(Vector3Subtract(p[i*3+1],p[i*3]),Vector3Subtract(p[i*3+2],p[i*3]));
    auto key=[](Vector3 v){ long long x=llroundf(v.x*500)+(1<<20),y=llroundf(v.y*500)+(1<<20),z=llroundf(v.z*500)+(1<<20); return (x<<42)^(y<<21)^z; };
    std::unordered_map<long long,std::vector<int>> m; for(size_t i=0;i<n;i++) m[key(p[i])].push_back(i/3);
    Mesh o={}; o.vertexCount=n; o.triangleCount=n/3;
    o.vertices=(float*)MemAlloc(n*12); o.normals=(float*)MemAlloc(n*12); o.colors=(unsigned char*)MemAlloc(n*4); o.texcoords=(float*)MemAlloc(n*8);
    float ct=cosf(crease_deg*DEG2RAD);
    for(size_t i=0;i<n;i++){ Vector3 a=fn[i/3],s={0,0,0}; float la=Vector3Length(a);
      for(int f:m[key(p[i])]){ float l=Vector3Length(fn[f]); if(l<1e-9f)continue; if(Vector3DotProduct(a,fn[f])>=ct*la*l) s=Vector3Add(s,fn[f]); }
      s=Vector3Normalize(Vector3Length(s)>1e-9f?s:a); memcpy(o.vertices+i*3,&p[i],12); memcpy(o.normals+i*3,&s,12); memcpy(o.colors+i*4,&c[i],4); }
    UploadMesh(&o,false); return o; }
};
// superellipse cross-section in the xy plane at z. e=2 ellipse, e=4 boxy, e=1 diamond. ht/hb = half-height above/below cy
static inline Ring ring(float z,float cx,float cy,float hw,float ht,float hb,float e=2,int n=24){
  Ring r; for(int i=0;i<n;i++){ float t=2*PI*i/n,ct=cosf(t),st=sinf(t); float x=copysignf(powf(fabsf(ct),2/e),ct),y=copysignf(powf(fabsf(st),2/e),st);
    r.push_back({cx+x*hw,cy+(y>0?y*ht:y*hb),z}); } return r; }
