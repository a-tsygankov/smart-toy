#pragma once
// Simulator-only procedural mesh renderer. Orthographic projection and depth
// sorted triangles, shared by native SDL and WebAssembly Canvas.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace companion3d {
constexpr float pi=3.14159265359f;
struct V { float x,y,z; V operator+(V b)const{return{x+b.x,y+b.y,z+b.z};} V operator-(V b)const{return{x-b.x,y-b.y,z-b.z};} V operator*(float s)const{return{x*s,y*s,z*s};} };
inline V cross(V a,V b){return{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V unit(V a){return a*(1.f/std::max(.00001f,std::sqrt(dot(a,a))));}
inline V yaw(V a,float t){return{a.x*std::cos(t)+a.z*std::sin(t),a.y,a.z*std::cos(t)-a.x*std::sin(t)};}
struct Color{float r,g,b;};
struct Triangle{float x1,y1,x2,y2,x3,y3,depth,r,g,b;};
struct State {int character=0, material=0, quality=0;float time=0,rotation=.3f,mouth=0,mood=0;bool listening=false,thinking=false,speaking=false,resting=false,reduced=false;};
inline const char* characterName(int n){static const char* names[]={"Trumbo","Piko","Momo"};return names[std::clamp(n,0,2)];}
inline const char* materialName(int n){static const char* names[]={"Plush","Fluffy fur","Smooth skin","Ceramic","Velvet","Wood"};return names[std::clamp(n,0,5)];}
class Mesh {
public:
 std::vector<Triangle> faces;
 void build(State s){
  faces.clear();faces.reserve(8000);state=s;state.character=std::clamp(s.character,0,2);state.material=std::clamp(s.material,0,5);
  const float t=s.reduced?0:s.time; const bool bird=state.character==1, momo=state.character==2;
  const float bob=.025f*std::sin(t*2), headY=bird?.68f:.46f;
  Color body=bird?Color{.88f,.79f,.62f}:momo?Color{.48f,.74f,.53f}:Color{.29f,.65f,.66f};
  if(state.material==5)body={.69f,.43f,.23f};
  Color belly{.91f,.83f,.68f}, dark{.13f,.085f,.065f}, white{.98f,.94f,.84f};
  origin={0,bob,0};headAngle=0;
  ball({0,-.33f,0},{bird?.36f:.52f,bird?.55f:.42f,.40f},body);
  ball({0,-.35f,.29f},{.29f,.34f,.16f},belly);
  for(int side:{-1,1}){
   float x=side*(bird?.20f:.36f), swing=.045f*std::sin(t*3+side);
   ball({x,-.73f,.19f+swing},{.19f,.21f,.27f},body);
   for(int toe=0;toe<3;++toe)ball({x+(toe-1)*.085f,-.83f,.40f+swing},{.053f,.065f,.085f},belly);
   if(!bird)ball({side*.40f,-.65f,-.29f},{.23f,.27f,.27f},body);
   ball({side*(bird?.39f:.49f),-.24f,.02f},{.14f,bird?.34f:.26f,.22f},body);
  }
  ball({0,-.39f,-.47f},{.15f,.13f,.37f},body);
  origin={0,headY+bob,0};
  headAngle=(s.reduced?0:.12f*std::sin(t*1.4f))+(s.thinking?-.18f:0);
  ball({0,0,0},{bird?.35f:momo?.57f:.49f,bird?.48f:.40f,.39f},body);
  for(int side:{-1,1}){
   float x=side*(bird?.19f:.26f);
   ball({side*(bird?.31f:.46f),.07f,-.02f},{.12f,.22f,.15f},body);
   float blink=s.resting?.07f:(!s.reduced && std::fmod(t,5.3f)>5.12f?.08f:1.f);
   ball({x,.13f,.30f},{.16f,.18f,.11f},body);
   ball({x,.13f,.365f},{.135f,.145f*blink,.085f},white);
   if(blink>.2f){
    float gaze=s.thinking?-.035f:.025f*std::sin(t*1.3f);
    ball({x+gaze,.13f,.435f},{.065f,.085f*blink,.035f},{.43f,.27f,.12f});
    ball({x+gaze,.13f,.463f},{.043f,.059f*blink,.018f},dark);
    ball({x+gaze-.018f,.16f,.48f},{.014f,.016f,.01f},white);
   }
  }
  float open=std::clamp(s.mouth,0.f,1.f);
  if(s.speaking && open<.03f)open=s.reduced?.3f:.25f+.23f*std::sin(t*18);
  ball({0,-.215f,.345f},{.19f,.035f+.10f*open,.075f},dark);
  if(open>.15f)ball({0,-.24f-.04f*open,.40f},{.085f,.023f+.025f*open,.025f},{.78f,.32f,.34f});
  trunk(body,t,bird,momo);
  std::sort(faces.begin(),faces.end(),[](const Triangle&a,const Triangle&b){return a.depth<b.depth;});
 }
private:
 State state;V origin{};float headAngle=0;
 V transform(V p){p=yaw(p,headAngle)+origin;p=yaw(p,state.rotation);return{p.x,p.y*.98f-p.z*.19f,p.z*.98f+p.y*.19f};}
 void tri(V a,V b,V c,Color col,float grain=0){
  a=transform(a);b=transform(b);c=transform(c);
  V n=unit(cross(b-a,c-a));if(n.z<=0)return;
  float light=.49f+.51f*std::max(0.f,dot(n,unit({-.4f,.65f,1.f})));
  if(state.material==0||state.material==1||state.material==4)light+=grain*(state.material==1?.15f:.06f);
  if(state.material==3)light+=.18f*std::pow(std::max(0.f,n.z),14.f);
  auto clamp=[](float v){return std::clamp(v,0.f,1.f);};
  faces.push_back({a.x,a.y,b.x,b.y,c.x,c.y,(a.z+b.z+c.z)/3,clamp(col.r*light),clamp(col.g*light),clamp(col.b*light)});
 }
 void ball(V p,V r,Color color){
  int N=state.quality?20:12,M=state.quality?12:8;
  auto pt=[&](int i,int j){float a=pi*i/M,b=2*pi*j/N;return p+V{r.x*std::sin(a)*std::cos(b),r.y*std::cos(a),r.z*std::sin(a)*std::sin(b)};};
  for(int i=0;i<M;++i)for(int j=0;j<N;++j){
   V a=pt(i,j),b=pt(i+1,j),c=pt(i+1,j+1),d=pt(i,j+1);
   float g=std::sin(float(i*91+j*47));tri(a,b,c,color,g);tri(a,c,d,color,-g);
  }
 }
 void trunk(Color body,float t,bool bird,bool momo){
  constexpr int rings=9,N=16;std::array<std::array<V,N>,rings> outer{},inner{};
  float length=(bird?.72f:momo?.64f:.85f)*(1.f+.10f*std::sin(t*2.8f));
  float bend=state.resting?-.42f:state.listening?.32f:state.thinking?-.12f:.16f;
  bend+=state.reduced?0:.22f*std::sin(t*2.1f)+.12f*state.mood;
  float side=state.reduced?0:.18f*std::sin(t*1.7f);
  float flare=1.f+.15f*std::sin(t*3)+(state.speaking?.25f:0);
  for(int i=0;i<rings;++i){
   float u=float(i)/(rings-1);
   V center{side*u*u,-.04f+bend*u*u,.30f+length*u};
   V tangent=unit({2*side*u,2*bend*u,length});
   V right=unit(cross({0,1,0},tangent)), up=cross(tangent,right);
   float radius=(momo?.19f:.15f)*(1-.34f*u)* (1+(flare-1)*u*u*u);
   for(int j=0;j<N;++j){float a=2*pi*j/N;V radial=right*std::cos(a)+up*std::sin(a);outer[i][j]=center+radial*radius;inner[i][j]=center+radial*(radius*.70f);}
  }
  Color cavity{.11f,.075f,.06f};
  for(int i=0;i<rings-1;++i)for(int j=0;j<N;++j){int k=(j+1)%N;
   tri(outer[i][j],outer[i][k],outer[i+1][k],body);tri(outer[i][j],outer[i+1][k],outer[i+1][j],body);
   tri(inner[i][j],inner[i+1][k],inner[i][k],cavity);tri(inner[i][j],inner[i+1][j],inner[i+1][k],cavity);
  }
  for(int j=0;j<N;++j){int k=(j+1)%N;auto&a=outer.back();auto&b=inner.back();tri(a[j],a[k],b[k],body);tri(a[j],b[k],b[j],body);}
 }
};
}
