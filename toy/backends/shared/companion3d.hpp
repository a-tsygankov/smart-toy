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
struct Triangle{float x1,y1,x2,y2,x3,y3,depth,r,g,b,z1,z2,z3,r2,g2,b2,r3,g3,b3,texture;};
struct Fiber{V root,mid,tip;Color color;};
struct State {int character=0, material=0, quality=0, emotion=0, action=0;float time=0,rotation=.3f,mouth=0,mood=0;bool listening=false,thinking=false,speaking=false,resting=false,reduced=false;};
inline const char* characterName(int n){static const char* names[]={"Trumbo","Piko","Momo"};return names[std::clamp(n,0,2)];}
inline constexpr std::array<int,5> materialIds{{0,1,2,4,6}};
inline int validMaterial(int n){return std::find(materialIds.begin(),materialIds.end(),n)!=materialIds.end()?n:6;}
inline int nextMaterial(int n){auto i=std::find(materialIds.begin(),materialIds.end(),validMaterial(n));return materialIds[(size_t(i-materialIds.begin())+1)%materialIds.size()];}
inline const char* materialName(int n){static const char* names[]={"Plush fabric","Long fur","Smooth skin","Short fur","Velvet","Short fur","Short fur"};return names[validMaterial(n)];}
inline float ease(float x){x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);}
struct JumpPose{float height=0,squash=0,stretch=0;};
inline JumpPose jumpPose(float phase,float peak=.23f){
 if(phase<0||phase>=1.12f)return{};
 if(phase<.23f)return{0,.16f*ease(phase/.23f),0};
 if(phase<.34f){float u=ease((phase-.23f)/.11f);return{0,.16f*(1-u),.095f*u};}
 if(phase<.80f){float u=(phase-.34f)/.46f;return{4*peak*u*(1-u),0,.075f*std::abs(2*u-1)};}
 if(phase<.91f){float u=ease((phase-.80f)/.11f);return{0,.18f*u,.075f*(1-u)};}
 return{0,.18f*(1-ease((phase-.91f)/.21f)),0};
}
inline float sleepyLid(float t,bool reduced){if(reduced)return .48f;float p=std::fmod(std::max(0.f,t),5.4f);if(p<1.5f)return .48f;if(p<2.75f)return .48f-.425f*ease((p-1.5f)/1.25f);if(p<3.6f)return .055f;if(p<4.8f)return .055f+.425f*ease((p-3.6f)/1.2f);return .48f;}
inline V mix(V a,V b,float t){return a*(1-t)+b*t;}
class Mesh {
public:
 std::vector<Triangle> faces;
 std::vector<Fiber> fibers;
 void build(State s){
  faces.clear();faces.reserve(8000);fibers.clear();fibers.reserve(14000);state=s;state.character=std::clamp(s.character,0,2);state.material=validMaterial(s.material);
  const float t=s.reduced?0:s.time; const bool bird=state.character==1, momo=state.character==2;
  const float bob=.025f*std::sin(t*2), headY=bird?.68f:.46f;
  Color body=bird?Color{.88f,.79f,.62f}:momo?Color{.48f,.74f,.53f}:Color{.29f,.65f,.66f};

  Color belly{.91f,.83f,.68f}, dark{.13f,.085f,.065f}, white{.98f,.94f,.84f};
  if(state.character==0){trumbo(body,t,bob);std::sort(faces.begin(),faces.end(),[](const Triangle&a,const Triangle&b){return a.depth<b.depth;});return;}
  origin={0,bob,0};headAngle=headTilt=headPitch=0;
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
 State state;V origin{};float headAngle=0,headTilt=0,headPitch=0;
 V orient(V p){p={p.x,p.y*std::cos(headPitch)-p.z*std::sin(headPitch),p.z*std::cos(headPitch)+p.y*std::sin(headPitch)};p={p.x*std::cos(headTilt)-p.y*std::sin(headTilt),p.y*std::cos(headTilt)+p.x*std::sin(headTilt),p.z};return yaw(p,headAngle);}
 V transform(V p){p=orient(p)+origin;p=yaw(p,state.rotation);return{p.x,p.y*.98f-p.z*.19f,p.z*.98f+p.y*.19f};}
 V normal(V n){n=yaw(orient(n),state.rotation);return unit({n.x,n.y*.98f-n.z*.19f,n.z*.98f+n.y*.19f});}
 Color shade(Color col,V n,V p,bool textured){
  const V light=unit({-.48f,.72f,1.f});
  float diffuse=.42f+.58f*std::max(0.f,dot(n,light));
  float spec=std::pow(std::max(0.f,dot(n,unit(light+V{0,0,1}))),state.material==2?24.f:12.f);
  float sheen=!textured?.16f:state.material==2?.24f:state.material==4?.09f:.018f;

  if(textured && state.material==2)diffuse*=.94f+.06f*std::sin(18*p.x)*std::cos(22*p.y);
  if(textured && (state.material==0||state.material==1||state.material==4||state.material==6)){
   // Low-amplitude spatial variation rather than random triangle colors.
   diffuse*=.97f+.03f*std::sin(37*p.x+19*p.y)*std::sin(31*p.z-21*p.y);
   sheen+=(state.material==1?.27f:state.material==6?.19f:state.material==4?.22f:.11f)*std::pow(1.f-std::max(0.f,n.z),3.f);
  }
  auto c=[](float v){return std::clamp(v,0.f,1.f);};
  return{c(col.r*diffuse+sheen*spec),c(col.g*diffuse+sheen*spec),c(col.b*diffuse+sheen*spec)};
 }
 void smooth(V a,V b,V c,V na,V nb,V nc,Color col,bool textured=true){
  V A=transform(a),B=transform(b),C=transform(c);
  V n=cross(B-A,C-A);if(n.z<=.00000001f)return;
  Color ca=shade(col,normal(na),a,textured),cb=shade(col,normal(nb),b,textured),cc=shade(col,normal(nc),c,textured);
  faces.push_back({A.x,A.y,B.x,B.y,C.x,C.y,(A.z+B.z+C.z)/3,ca.r,ca.g,ca.b,A.z,B.z,C.z,cb.r,cb.g,cb.b,cc.r,cc.g,cc.b,textured?float(state.material+1):0.f});
 }
 void tri(V a,V b,V c,Color col,float=0){V n=unit(cross(b-a,c-a));smooth(a,b,c,n,n,n,col,false);}
 // Deterministic surface-attached guides, sampled independently of mesh LOD.
 // Curved, tapered fibers stay attached during rotation and articulation.
 void groom(V p,V n,Color col,uint32_t seed){
  if(state.character!=0||(state.material!=1&&state.material!=6))return;
  seed^=seed>>13;seed*=1274126177u;seed^=seed>>16;
  float random=float(seed&65535u)/65535.f;
  float len=(state.material==1?.065f:.024f)*(.65f+.7f*random);
  V down={0,-1,0};V tangent=down-n*dot(down,n);
  tangent=unit(tangent+V{(random-.5f)*.35f,0,.05f});
  V mid=p+n*(len*.52f)+tangent*(len*.24f);
  V tip=p+n*(len*.67f)+tangent*(len*.76f);
  Color c=shade(col,normal(n),p,true);
  float variation=.77f+.46f*random;
  c={std::min(1.f,c.r*variation+.045f),std::min(1.f,c.g*variation+.045f),std::min(1.f,c.b*variation+.045f)};
  fibers.push_back({transform(p),transform(mid),transform(tip),c});
 }
 void ball(V p,V r,Color color,bool textured=true,int detail=0){
  int N=detail?detail:(state.quality?28:20),M=N/2;
  auto pt=[&](int i,int j){float a=pi*i/M,b=2*pi*(j%N)/N;return p+V{r.x*std::sin(a)*std::cos(b),r.y*std::cos(a),r.z*std::sin(a)*std::sin(b)};};
  auto n=[&](V v){v=v-p;return unit({v.x/(r.x*r.x),v.y/(r.y*r.y),v.z/(r.z*r.z)});};
  for(int i=0;i<M;++i)for(int j=0;j<N;++j){
   V a=pt(i,j),b=pt(i+1,j),c=pt(i+1,j+1),d=pt(i,j+1);
   smooth(a,c,b,n(a),n(c),n(b),color,textured);smooth(a,d,c,n(a),n(d),n(c),color,textured);
  }
  if(textured&&state.character==0&&(state.material==1||state.material==6)){
   float area=12.56f*(r.x*r.y+r.y*r.z+r.x*r.z)/3.f;
   int count=std::clamp(int(area*(state.quality?1700:1050)),12,2400);
   for(int k=0;k<count;++k){float yy=1.f-2.f*(k+.5f)/count,phi=k*2.39996323f;float q=std::sqrt(std::max(0.f,1-yy*yy));V v=p+V{r.x*q*std::cos(phi),r.y*yy,r.z*q*std::sin(phi)};groom(v,n(v),color,uint32_t(k+1)*2654435761u);}
  }
 }
 // Rounded swept bead/cord, with a continuous normal field. Used for collar,
 // ornamental edging, brows, smile creases and a curled tail.
 void cord(const std::vector<V>& path,float radius,Color col,int sides=8){
  if(path.size()<2)return;
  std::vector<V> rings(path.size()*sides),normals(rings.size());
  for(size_t i=0;i<path.size();++i){
   V t=unit(path[std::min(i+1,path.size()-1)]-path[i?i-1:0]);
   V ref=std::abs(t.y)>.9f?V{1,0,0}:V{0,1,0};
   V u=unit(cross(ref,t)),v=cross(t,u);
   for(int j=0;j<sides;++j){float a=2*pi*j/sides;V n=u*std::cos(a)+v*std::sin(a);normals[i*sides+j]=n;rings[i*sides+j]=path[i]+n*radius;}
  }
  for(size_t i=0;i+1<path.size();++i)for(int j=0;j<sides;++j){
   size_t a=i*sides+j,b=i*sides+(j+1)%sides,c=(i+1)*sides+(j+1)%sides,d=(i+1)*sides+j;
   smooth(rings[a],rings[b],rings[c],normals[a],normals[b],normals[c],col,false);
   smooth(rings[a],rings[c],rings[d],normals[a],normals[c],normals[d],col,false);
  }
 }
 void limb(V a,V b,float radius,Color color){
  V axis=b-a;float len=std::sqrt(dot(axis,axis));if(len<.001f)return;
  V d=unit(axis),u=unit(cross(std::abs(d.y)>.9f?V{1,0,0}:V{0,1,0},d)),v=cross(d,u);
  constexpr int N=14,M=8;
  auto point=[&](int i,int j){float theta=pi*i/M,phi=2*pi*j/N;V radial=u*std::cos(phi)+v*std::sin(phi);return mix(a,b,.5f)+d*(std::cos(theta)*(len*.5f+radius*.50f))+radial*(std::sin(theta)*radius);};
  auto norm=[&](V p){V q=p-mix(a,b,.5f);float along=dot(q,d);V radial=q-d*along;float h=len*.5f+radius*.50f;return unit(d*(along/(h*h))+radial*(1/(radius*radius)));};
  for(int i=0;i<M;++i)for(int j=0;j<N;++j){V A=point(i,j),B=point(i+1,j),C=point(i+1,j+1),D=point(i,j+1);smooth(A,B,C,norm(A),norm(B),norm(C),color);smooth(A,C,D,norm(A),norm(C),norm(D),color);if(state.character==0)groom(A,norm(A),color,uint32_t(i*N+j+1)*2654435761u);}
 }
 void trumbo(Color body,float t,float bob){
  const bool happy=(state.emotion==1||state.emotion==2)&&state.mood>.15f;
  const bool excited=state.emotion==2&&happy;
  const bool sad=state.emotion==3&&state.mood>.15f;
  const bool surprise=state.emotion==4&&state.mood>.15f;
  const bool sleepy=state.resting||(state.emotion==6&&state.mood>.15f);
  const bool curious=state.emotion==5&&state.mood>.15f;
  const bool caring=state.emotion==7&&state.mood>.15f;
  const bool attentive=state.listening;
  const bool thinking=state.thinking;
  const bool still=state.reduced;
  const bool active=!attentive&&!thinking&&!sleepy&&!sad;
  float cycle=std::fmod(t,6.f);
  float stand=0.f;
  if(state.action==1||state.action==2||state.action==3)stand=still?1.f:ease(cycle/.85f)*(1-ease((cycle-4.9f)/.85f));
  else if(active&&state.action==0&&(state.speaking||excited)&&!still)stand=ease((cycle-1.5f)/.65f)*(1-ease((cycle-3.9f)/.7f));
  JumpPose jump;
  if(!still&&(state.action==4||(happy&&active&&state.action==0)))jump=jumpPose(std::fmod(t,state.action==4?2.8f:excited?4.f:6.f),excited?.28f:.23f);
  stand*=1-ease(jump.squash*6+jump.height*4);
  const float hop=jump.height, compression=jump.squash-jump.stretch;
  bob=sleepy?-.035f+.008f*std::sin(t*.9f):bob*.35f;
  switch(state.material){
   case 0:body={.34f,.65f,.62f};break;
   case 1:body={.34f,.57f,.52f};break;
   case 2:body={.26f,.63f,.48f};break;
   case 4:body={.39f,.44f,.63f};break;
   case 6:body={.39f,.73f,.68f};break;
  }
  const Color cream=state.material==4?Color{.74f,.69f,.84f}:Color{.89f,.80f,.64f},gold{.73f,.43f,.18f},bronze{.39f,.22f,.10f},deep{.16f,.28f,.26f},white{.99f,.94f,.79f},black{.055f,.035f,.025f};
  const bool ornate=false;
  Color trim=ornate?gold:Color{.76f,.56f,.32f};
  origin={0,hop,0};headAngle=headTilt=headPitch=0;
  // Rear feet stay on the ground during a rise, crouch and landing.
  // Upper body rises above these anchors; joint endpoints are explicitly
  // connected instead of moving disconnected ellipsoids.
  V torso{0,-.37f+.23f*stand-compression*.45f,-.08f-.13f*stand};
  ball(torso,{.53f*(1+compression*.33f),.49f*(1-compression*.4f)+.065f*stand,.47f*(1+compression*.2f)},body);
  ball(torso+V{0,-.02f,.38f},{.32f,.36f*(1-compression*.35f),.18f},cream);
  for(int side:{-1,1}){
   float x=side*.43f;
   V rearFoot{side*.45f,-.80f,-.02f};
   V hip=torso+V{side*.39f,-.15f,-.15f};
   V knee=mix({side*.44f,-.61f,-.25f},{side*.40f,-.47f,-.12f},stand);
   limb(hip,knee,.235f,body);limb(knee,rearFoot,.18f,body);
   ball(rearFoot,{.24f,.15f,.28f},body);
   for(int k=-1;k<=1;++k)ball(rearFoot+V{k*.11f,-.035f,.23f},{.066f,.07f,.085f},cream,false,12);
   // Front shoulder, elbow and wrist have a continuous silhouette.
   V shoulder=torso+V{side*.43f,.11f,.30f};
   float wave=0;
   if(state.action==2&&side==1)wave=1;
   if(state.action==3)wave=1;
   if(state.action==0&&stand>.01f){wave=(excited||side==1)?1.f:.35f;}
   float gesture=stand*wave;
   float rhythm=still?0.f:std::sin(t*5.4f+side*.75f);
   V elbow=mix({x,-.61f,.43f},{side*(.55f+.16f*gesture),torso.y-.20f+.19f*gesture,torso.z+.35f},stand);
   V wrist=mix({x,-.79f,.49f},{side*(.55f+.22f*gesture),torso.y-.32f+gesture*(.48f+.11f*rhythm),torso.z+.53f+.07f*gesture},stand);
   if(hop>0){wrist.y+=.12f*ease(hop/.16f);elbow.y+=.055f;}
   limb(shoulder,elbow,.16f,body);limb(elbow,wrist,.145f,body);
   ball(wrist,{.21f,.145f,.23f},body);
   for(int k=-1;k<=1;++k)ball(wrist+V{k*.115f,-.035f+.06f*gesture,.18f},{.072f,.08f,.09f},cream,false,12);
   std::vector<V> band;for(int k=0;k<=24;++k){float a=2*pi*k/24;band.push_back(wrist+V{.16f*std::cos(a),.09f,.18f*std::sin(a)});}cord(band,.023f,trim);
  }
  std::vector<V> tail;for(int k=0;k<=24;++k){float a=k*.095f;float wag=still?0.f:(happy?.40f*std::sin(t*(excited?15.f:10.f)):(sad||sleepy)?.01f*std::sin(t):.065f*std::sin(t*2));tail.push_back({(-.18f+wag)*std::sin(a),-.50f+(sad||sleepy?.25f:.43f)*(1-std::cos(a)),-.39f-.36f*std::sin(a)});}cord(tail,.10f,body,12);ball(tail.back(),{.095f,.095f,.095f},body);
  origin=torso+V{0,.37f+hop,.06f};
  // Scarf follows the upper chest, with a triangular pendant and raised scrolls.
  std::vector<V> collar;for(int k=0;k<=48;++k){float a=2*pi*k/48;collar.push_back({.43f*std::sin(a),.005f-.12f*std::max(0.f,std::cos(a)),.40f*std::cos(a)-.02f});}cord(collar,.075f,bronze,12);cord(collar,.045f,trim,10);
  ball({0,-.16f,.405f},{.16f,.15f,.065f},bronze,false,16);ball({0,-.16f,.468f},{.085f,.085f,.035f},trim,false,16);ball({0,-.16f,.501f},{.038f,.038f,.015f},cream,false,12);
  for(int side:{-1,1})for(int k=0;k<4;++k){float a=side*(.28f+k*.24f);V p{.43f*std::sin(a),-.025f-.12f*std::cos(a),.40f*std::cos(a)+.035f};std::vector<V> spiral;for(int z=0;z<=16;++z){float q=z*.43f,rad=.008f+.0025f*z;spiral.push_back(p+V{rad*std::cos(q),rad*std::sin(q),.012f});}cord(spiral,.009f,trim,6);}
  origin={0,.40f+bob+hop+.23f*stand-compression*.75f-(sleepy?.09f:sad?.045f:0.f),(attentive?.10f:surprise?-.065f:.02f)-.13f*stand};
  headTilt=thinking?.16f:curious?-.18f:sad?.08f:still?0.f:happy?.055f*std::sin(t*6):0.f;
  headPitch=sleepy?.20f:sad?.12f:attentive?.06f:thinking?-.10f:state.speaking&&!still?.055f*std::sin(t*5):0.f;
  headAngle=attentive?0.f:(still?0:.08f*std::sin(t*1.4f))+(thinking?-.19f:curious?.12f:0);
  // Camera-facing gaze uses the actual view yaw instead of idle eye drift.
  float lookYaw=std::remainder(state.rotation+headAngle,2*pi);
  float gazeX=attentive?std::clamp(-std::sin(lookYaw)*.075f,-.065f,.065f):thinking?.018f:still?0:.020f*std::sin(t*1.3f);
  float gazeY=thinking?.070f:sad?-.065f:sleepy?-.035f:surprise?.018f:0.f;
  // Broad frog-elephant head, cheek pads and an integrated muzzle.
  ball({0,0,0},{.62f,.48f,.46f},body);
  ball({0,-.19f,.24f},{.51f,.26f,.31f},body);
  for(int side:{-1,1}){
   // Per-ear articulated base and outer lobe. The inner pad moves with it.
   float ear=attentive?.12f:happy?.07f:sad||sleepy?-.13f:surprise?.15f:.015f;
   if(!still)ear+=(attentive?.055f:happy?.075f:.014f)*std::sin(t*(attentive?5.f:happy?8.f:2.f)+side*.9f);
   float spread=attentive?.08f:happy?.04f:sad||sleepy?-.045f:0.f;
   ball({side*(.55f+spread*.4f),.035f+ear*.3f,-.04f},{.14f,.15f,.12f},body);
   ball({side*(.62f+spread),.035f+ear,.005f},{.14f,.20f+(attentive?.04f:0),.13f},body);
   ball({side*(.65f+spread),.035f+ear,.105f},{.078f,.125f,.042f},Color{.64f,.43f,.39f},false,14);
   float x=side*.285f,blink=sleepy?sleepyLid(t,still):happy&&!excited?.50f:sad?.65f:attentive||surprise?1.15f:1.f;
   if(!still&&!sleepy&&!surprise&&std::fmod(t,attentive?6.5f:5.3f)>(attentive?6.32f:5.12f))blink=.055f;
   ball({x,.16f,.31f},{.225f,.24f,.15f},deep);
   ball({x,.16f,.40f},{.188f,.203f,.10f},trim,false);
   ball({x,.16f,.45f},{.169f,.181f*blink,.105f},white,false);
   if(blink>.2f){float gy=std::clamp(gazeY,-.09f*blink,.09f*blink),gx=gazeX;
    float pupil=surprise?.80f:attentive?1.12f:1.f;
    ball({x+gx,.155f+gy,.542f},{.082f,.095f*std::min(1.f,blink),.036f},{.48f,.26f,.10f},false);
    ball({x+gx,.155f+gy,.570f},{.049f*pupil,.066f*std::min(1.f,blink)*pupil,.023f},black,false);
    ball({x+gx-.021f,.18f+gy,.591f},{.019f,.020f,.011f},white,false,12);
   }else{std::vector<V> line;for(int k=0;k<=12;++k){float u=(k-6)/6.f;line.push_back({x+u*.14f,.16f-.025f*(1-u*u),.556f});}cord(line,.015f,deep);}
   std::vector<V> brow;for(int k=0;k<=16;++k){float u=(k-8)/8.f;float raise=thinking?.10f+(side==1?.055f:0.f):surprise?.13f:attentive?.055f:happy?.025f:sleepy?-.065f:0.f;float slant=sad?-.075f*u*side:thinking?.022f*u*side:0; brow.push_back({x+u*.21f,.29f+raise+slant+.095f*(1-u*u),.36f+.035f*(1-u*u)});}cord(brow,.046f,body,10);
  }
  if(ornate){ball({0,.43f,.27f},{.13f,.075f,.075f},bronze,false);ball({0,.43f,.33f},{.077f,.052f,.025f},gold,false);}
  float open=state.speaking?std::clamp(state.mouth,0.f,1.f):surprise?.95f:happy?.54f:attentive?.07f:0.f;if(state.speaking&&open<.03f)open=state.reduced?.3f:.25f+.23f*std::sin(t*18);
  // Recessed expression with curved smile corners and a lower lip.
  float smileWidth=surprise?.095f:happy?.29f:sad?.15f:thinking?.13f:.22f;
  ball({0,-.247f,.489f},{smileWidth,.022f+.085f*open,.037f},black,false);
  if(open>.13f&&!surprise)ball({0,-.27f-.035f*open,.518f},{.105f,.026f+.017f*open,.019f},{.76f,.32f,.32f},false,16);
  if(!surprise){std::vector<V> smile;for(int k=0;k<=24;++k){float u=(k-12)/12.f;float curvature=happy?.16f:sad?-.065f:thinking?.015f:caring?.12f:.06f;smile.push_back({u*(happy?.34f:sad?.21f:thinking?.19f:.29f),-.27f+curvature*u*u-.045f*open*(1-u*u),.477f+.065f*(1-u*u)});}cord(smile,.019f,deep,8);}
  if(happy||caring)for(int side:{-1,1})ball({side*.40f,-.12f,.42f},{.115f,.07f,.045f},{.72f,.38f,.33f},false,14);
  // Large trumpet-shaped nose is the dominant silhouette.
  trunk(body,t,false,false);
 }
 void trunk(Color body,float t,bool bird,bool momo){
  constexpr int rings=13,N=24;std::array<std::array<V,N>,rings> outer{},inner{},radials{};
  const bool tr=state.character==0;
  float length=(tr?.89f:bird?.72f:momo?.64f:.85f)*(1.f+(state.listening?.015f:.10f)*std::sin(t*2.8f)+(state.emotion==4&&state.mood>.15f?.13f:0.f));
  float bend=state.resting||(state.emotion==6&&state.mood>.15f)?-.44f:state.listening?.06f:state.thinking?.35f:state.emotion==3&&state.mood>.15f?-.32f:(state.emotion==1||state.emotion==2)&&state.mood>.15f?.42f:.10f;
  bend+=state.reduced?0:(state.listening?.015f:state.speaking?.12f:.10f)*std::sin(t*2.1f);
  float side=state.reduced?0:(state.listening?.018f:state.thinking?.24f:.15f)*std::sin(t*1.7f);
  float flare=1.f+(state.listening?.01f:.12f)*std::sin(t*3)+(state.speaking?.22f:0);
  for(int i=0;i<rings;++i){
   float u=float(i)/(rings-1);
   V center{side*u*u,-.02f+bend*u*u,(tr?.37f:.30f)+length*u};
   V tangent=unit({2*side*u,2*bend*u,length});
   V right=unit(cross({0,1,0},tangent)), up=cross(tangent,right);
   float radius=(tr?.205f:momo?.19f:.15f)*(1-.24f*std::sin(pi*u*.8f))*(1+(flare-1)*u*u*u);
   if(tr)radius+=.025f*std::pow(u,6.f);
   for(int j=0;j<N;++j){float a=2*pi*j/N;V radial=right*std::cos(a)+up*std::sin(a);radials[i][j]=radial;outer[i][j]=center+radial*radius;inner[i][j]=center+radial*(radius*.73f);}
  }
  Color cavity{.075f,.05f,.038f},rim=tr?Color{.79f,.60f,.36f}:body;
  for(int i=0;i<rings-1;++i)for(int j=0;j<N;++j){int k=(j+1)%N;
   // Outer winding must point away from axis; inner winding toward axis.
   smooth(outer[i][j],outer[i][k],outer[i+1][k],radials[i][j],radials[i][k],radials[i+1][k],body);
   smooth(outer[i][j],outer[i+1][k],outer[i+1][j],radials[i][j],radials[i+1][k],radials[i+1][j],body);
   // Only a shallow inner bore, closed behind it; never show a black inner
   // wall extending through the full length of the visible trunk.
   if(i>=rings-4){
    smooth(inner[i][j],inner[i+1][k],inner[i][k],radials[i][j]*-1,radials[i+1][k]*-1,radials[i][k]*-1,cavity,false);
    smooth(inner[i][j],inner[i+1][j],inner[i+1][k],radials[i][j]*-1,radials[i+1][j]*-1,radials[i+1][k]*-1,cavity,false);
   }
  }
  V center{};for(V v:inner[rings-4])center=center+v*(1.f/N);
  for(int j=0;j<N;++j){int k=(j+1)%N;auto&a=outer.back();auto&b=inner.back();
   tri(a[j],a[k],b[k],rim);tri(a[j],b[k],b[j],rim);
   tri(center,inner[rings-4][j],inner[rings-4][k],cavity);
  }
  if(tr&&(state.material==1||state.material==6))for(int i=0;i<rings-1;++i)for(int j=0;j<N;++j)groom(outer[i][j],radials[i][j],body,uint32_t(i*N+j+1)*2654435761u);
  if(tr){std::vector<V> lip;for(int j=0;j<=N;++j)lip.push_back(outer.back()[j%N]);cord(lip,.025f,rim,10);}
 }
};


// Shared z-buffer rasterizer. Interpolated vertex lighting removes flat
// facets and depth testing prevents the inner trunk from leaking through.
class Raster {
public:
 std::vector<uint8_t> pixels;
 std::vector<float> depth;
 std::vector<float> surface;
 std::vector<uint8_t> basePixels;
 std::vector<float> furDepth;
 std::vector<uint8_t> background;
 int cachedSize=0;
 void draw(const Mesh& mesh,int size){
  size=std::clamp(size,160,640);
  const int n=size*size;
  pixels.resize(n*4);depth.assign(n,-1e9f);surface.assign(n,0.f);
  if(cachedSize!=size){cachedSize=size;background.resize(n*4);
  for(int y=0;y<size;++y)for(int x=0;x<size;++x){
   float dx=(x-size*.5f)/(size*.5f),dy=(y-size*.45f)/(size*.55f);
   float vignette=std::min(1.f,dx*dx+dy*dy);
   float sx=(x-size*.5f)/(size*.33f),sy=(y-size*.86f)/(size*.045f);
   float shadow=std::exp(-2*(sx*sx+sy*sy))*.23f;
   auto k=4*(y*size+x);float a=1-.085f*vignette-shadow;
   background[k]=uint8_t(245*a);background[k+1]=uint8_t(232*a);background[k+2]=uint8_t(213*a);background[k+3]=255;
  }}
  pixels=background;
  float scale=size*.35f,cy=size*.53f,cx=size*.5f;
  for(const auto& t:mesh.faces){
   float ax=cx+t.x1*scale,ay=cy-t.y1*scale,bx=cx+t.x2*scale,by=cy-t.y2*scale,cx2=cx+t.x3*scale,cy2=cy-t.y3*scale;
   float den=(by-cy2)*(ax-cx2)+(cx2-bx)*(ay-cy2);
   if(std::abs(den)<.00001f)continue;
   int l=std::max(0,int(std::floor(std::min({ax,bx,cx2})))),r=std::min(size-1,int(std::ceil(std::max({ax,bx,cx2}))));
   int top=std::max(0,int(std::floor(std::min({ay,by,cy2})))),bottom=std::min(size-1,int(std::ceil(std::max({ay,by,cy2}))));
   float inv=1/den;
   for(int y=top;y<=bottom;++y)for(int x=l;x<=r;++x){
    float u=((by-cy2)*(x+.5f-cx2)+(cx2-bx)*(y+.5f-cy2))*inv;
    float v=((cy2-ay)*(x+.5f-cx2)+(ax-cx2)*(y+.5f-cy2))*inv,w=1-u-v;
    if(u<-.00001f||v<-.00001f||w<-.00001f)continue;
    float z=u*t.z1+v*t.z2+w*t.z3;int k=y*size+x;if(z<=depth[k])continue;depth[k]=z;surface[k]=t.texture;
    auto byte=[](float f){return uint8_t(std::clamp(f,0.f,1.f)*255+.5f);};
    pixels[k*4]=byte(u*t.r+v*t.r2+w*t.r3);
    pixels[k*4+1]=byte(u*t.g+v*t.g2+w*t.g3);
    pixels[k*4+2]=byte(u*t.b+v*t.b2+w*t.b3);
   }
  }
  // Bounded screen-space pile approximation: visible fibers with different
  // lengths and density. Depth-tested silhouette strands and no physics.
  // The seed is tied to the local pixel grid, not wall time, so idle fur
  // does not flicker. This is not object-space groomed fur.
  basePixels=pixels;furDepth=depth;
  for(int y=1;y<size-1;++y)for(int x=1;x<size-1;++x){
   int k=y*size+x,mat=int(surface[k])-1;
   if(mat<0)continue;
   uint32_t seed=uint32_t(x)*73856093u^uint32_t(y)*19349663u;
   seed^=seed>>13;seed*=1274126177u;seed^=seed>>16;
   int noise=int(seed&255u)-128;
   int delta=0;
   if(mat==0){ // visible woven plush, not the same as animal fur
    delta=noise/12+((x+y)%3==0?8:-3);
   }else if(mat==4){ // fine directional velvet nap
    delta=noise/24+((x+2*y)%5==0?5:-1);
   }else if(mat==5){ // flowing wood grain, strongly contrasted
    delta=int(17*std::sin(y*.37f+5*std::sin(x*.045f)+depth[k]*8));
   }else if(mat==3){ // mottled ceramic glaze, fine crackle
    float a=std::sin(x*.15f+y*.06f+3*std::sin(y*.09f)),b=std::sin(y*.19f-x*.08f);
    delta=(std::abs(a)<.075f&&b>.1f)?-23:noise/22;
   }else if(mat==2){ // tiny smooth-skin pores
    delta=noise/30;
   }else if(mat==1||mat==6){
    delta=noise/(mat==1?6:9);
    bool edge=surface[k-1]!=surface[k]||surface[k+1]!=surface[k]||surface[k-size]!=surface[k]||surface[k+size]!=surface[k];
    if(mesh.fibers.empty()&&((seed%unsigned(mat==1?5:4))==0||edge)){
     int length=(mat==1?5:2)+int((seed>>8)%unsigned(mat==1?6:2));
     length=std::max(1,length*size/360);
     // At a visible boundary grow away from the body, elsewhere along the nap.
     int dx=0,dy=1;
     if(edge){dx=(surface[k+1]!=surface[k])-(surface[k-1]!=surface[k]);dy=(surface[k+size]!=surface[k])-(surface[k-size]!=surface[k]);}
     if(!dx&&!dy)dy=1;
     if(!edge)dx=int((seed>>16)%3)-1;
     for(int n=1;n<=length;++n){
      int xx=x+dx*n/2,yy=y+dy*n;
      if(xx<0||xx>=size||yy<0||yy>=size)break;
      int q=yy*size+xx;
      float z=depth[k]-.0004f*n;
      if(z<furDepth[q]-.015f)continue;
      // Do not draw over eyes, nostril or accessories at similar depth.
      if(surface[q]==0&&depth[q]>-1e8f)continue;
      furDepth[q]=std::max(z,furDepth[q]);
      int alpha=mat==1?std::max(32,155-10*n):std::max(45,115-12*n);
      for(int c=0;c<3;++c){int tint=std::clamp(int(basePixels[4*k+c])+noise/4+8,0,255);pixels[4*q+c]=uint8_t((pixels[4*q+c]*(255-alpha)+tint*alpha)/255);}
     }
    }
   }
   for(int c=0;c<3;++c)pixels[4*k+c]=uint8_t(std::clamp(int(pixels[4*k+c])+delta,0,255));
  }
  // Draw the surface-attached groom after opaque geometry. Each guide is
  // two short depth-tested tapered segments; no simulated strand physics.
  for(const auto& hair:mesh.fibers){
   auto segment=[&](V a,V b,float start,float finish){
    float ax=size*.5f+a.x*scale,ay=cy-a.y*scale,bx=size*.5f+b.x*scale,by=cy-b.y*scale;
    int steps=std::max(1,int(std::ceil(std::max(std::abs(bx-ax),std::abs(by-ay)))));
    for(int i=0;i<=steps;++i){float u=float(i)/steps,x=ax+(bx-ax)*u,y=ay+(by-ay)*u,z=a.z+(b.z-a.z)*u;
     int ix=int(std::floor(x)),iy=int(std::floor(y));
     for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx){int xx=ix+dx,yy=iy+dy;if(xx<0||yy<0||xx>=size||yy>=size)continue;int k=yy*size+xx;
      if(z<depth[k]-.003f||z<furDepth[k]-.012f)continue;
      if(surface[k]==0&&depth[k]>-1e8f)continue;
      float coverage=(1-std::abs(x-xx))*(1-std::abs(y-yy));float alpha=std::clamp(coverage*(start+(finish-start)*u),0.f,1.f);
      if(alpha<.025f)continue;
      const float rgb[]={hair.color.r,hair.color.g,hair.color.b};
      for(int c=0;c<3;++c)pixels[4*k+c]=uint8_t(pixels[4*k+c]*(1-alpha)+255*rgb[c]*alpha);
      furDepth[k]=std::max(furDepth[k],z);
     }
    }
   };
   segment(hair.root,hair.mid,.72f,.64f);segment(hair.mid,hair.tip,.64f,.13f);
  }
 }
};
}
