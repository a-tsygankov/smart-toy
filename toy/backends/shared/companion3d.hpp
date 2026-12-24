#pragma once
// Simulator-only procedural mesh renderer. Orthographic projection and depth
// sorted triangles, shared by native SDL and WebAssembly Canvas.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "trumbo_mesh.hpp"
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
// bit: the character's bit (core::Bit), bitPhase how far through it, 0..1.
// hearing: how loud the child is now, 0..1; beat: beats into the song being sung, -1 without one.
// petted: a hand strokes his fur, 0..1.
// touch: the ear just touched (1 is at +x, -1 at -x), touchAge seconds ago.
struct State {int character=0, material=0, quality=0, emotion=0, action=0;float time=0,rotation=.3f,mouth=0,mood=0;bool listening=false,thinking=false,speaking=false,resting=false,reduced=false,awaiting=false;int bit=0,touch=0;float bitPhase=0,touchAge=0,hearing=0,petted=0;float beat=-1;};
// Shows a state or a mood without waiting for it. what: 0 leaves the live toy;
// 1 listening, 2 thinking, 3 speaking, 4 sleepy, 5 happy, 6 excited, 7 surprised,
// 8 sad, 9 curious, 10 caring, 11 singing (the order of LOOKS.preview in web/public/toy-ui.js).
inline void showAs(State& s,int what,float time){
 if(what<=0)return;
 constexpr int emotions[]={0,0,0,0,0,1,2,4,3,5,7,0};
 const bool singing=what==11,mood=what>=5&&what<=10;
 s.bit=0;s.awaiting=false;s.beat=singing?time*1.6f:-1.f;
 s.hearing=std::max(0.f,std::sin(time*2.2f))*(.6f+.4f*std::sin(time*17));
 s.listening=what==1;s.thinking=what==2;s.speaking=what==3||singing;s.resting=what==4;
 s.mouth=singing?.2f+.5f*std::abs(std::sin(time*5.f)):s.speaking?.7f:0.f;
 s.mood=mood?1.f:0.f;s.emotion=what<12?emotions[what]:0;
}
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
  viewCos=std::cos(s.rotation);viewSin=std::sin(s.rotation);
  const float t=s.reduced?0:s.time; const bool bird=state.character==1, momo=state.character==2;
  const float bob=.025f*std::sin(t*2), headY=bird?.68f:.46f;
  Color body=bird?Color{.88f,.79f,.62f}:momo?Color{.48f,.74f,.53f}:Color{.29f,.65f,.66f};

  Color belly{.91f,.83f,.68f}, dark{.13f,.085f,.065f}, white{.98f,.94f,.84f};
  fit=state.character==0?.91f:1.f; // his trunk stays in the picture when he turns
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
 // How open the child's voice holds his ears (0..1), and when he last nodded to it.
 float hearingNow()const{return heard;}
 float noddedAt()const{return nodAt;}
 // Moves Trumbo without drawing him, for a renderer that keeps his mesh on a
 // graphics chip (trumbo_rig.hpp).
 void pose(State s){faces.clear();fibers.clear();state=s;state.character=0;state.material=validMaterial(s.material);posing=true;trumbo({},s.reduced?0:s.time,0);posing=false;}
private:
 friend class TrumboRig;
 State state;V origin{};float headAngle=0,headTilt=0,headPitch=0,fit=1,viewCos=1,viewSin=0;
 V view(V a)const{return{a.x*viewCos+a.z*viewSin,a.y,a.z*viewCos-a.x*viewSin};}
 V orient(V p){if(headAngle==0&&headTilt==0&&headPitch==0)return p;p={p.x,p.y*std::cos(headPitch)-p.z*std::sin(headPitch),p.z*std::cos(headPitch)+p.y*std::sin(headPitch)};p={p.x*std::cos(headTilt)-p.y*std::sin(headTilt),p.y*std::cos(headTilt)+p.x*std::sin(headTilt),p.z};return yaw(p,headAngle);}
 V transform(V p){p=orient(p)+origin;p={p.x*fit,(p.y+.95f)*fit-.95f,p.z*fit};p=view(p);return{p.x,p.y*.98f-p.z*.19f,p.z*.98f+p.y*.19f};}
 V normal(V n){n=view(orient(n));return unit({n.x,n.y*.98f-n.z*.19f,n.z*.98f+n.y*.19f});}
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
 void limb(V a,V b,float radius,Color color){
  V axis=b-a;float len=std::sqrt(dot(axis,axis));if(len<.001f)return;
  V d=unit(axis),u=unit(cross(std::abs(d.y)>.9f?V{1,0,0}:V{0,1,0},d)),v=cross(d,u);
  constexpr int N=14,M=8;
  auto point=[&](int i,int j){float theta=pi*i/M,phi=2*pi*j/N;V radial=u*std::cos(phi)+v*std::sin(phi);return mix(a,b,.5f)+d*(std::cos(theta)*(len*.5f+radius*.50f))+radial*(std::sin(theta)*radius);};
  auto norm=[&](V p){V q=p-mix(a,b,.5f);float along=dot(q,d);V radial=q-d*along;float h=len*.5f+radius*.50f;return unit(d*(along/(h*h))+radial*(1/(radius*radius)));};
  for(int i=0;i<M;++i)for(int j=0;j<N;++j){V A=point(i,j),B=point(i+1,j),C=point(i+1,j+1),D=point(i,j+1);smooth(A,B,C,norm(A),norm(B),norm(C),color);smooth(A,C,D,norm(A),norm(C),norm(D),color);if(state.character==0)groom(A,norm(A),color,uint32_t(i*N+j+1)*2654435761u);}
 }
 // Trumbo: a jointed mesh (trumbo_mesh.hpp) moved by a blend of motions.
 // Every motion is a set of joint offsets in degrees from the rest pose, so
 // any mix of them stays inside the joint limits after clamping.
 enum Motion{mIdle,mWave,mTrumpet,mListen,mThink,mSad,mSleep,mDance,mHappy,mSurprise,mCurious,mCaring,mSpeak,mStand,mBothPaws,mEarWave,mPeek,mSong,motionCount};
 using Pose=std::array<float,trumbo_rig::jointCount>;
 std::array<float,motionCount> weights{};float lastTime=0;bool settled=false;
 // Moods fade into each other during normal play. Tests, scrubbing and
 // reduced motion jump straight to the pose.
 void blend(const std::array<float,motionCount>& target){
  float dt=state.time-lastTime;
  bool glide=settled&&!state.reduced&&dt>=0&&dt<.25f;
  float k=glide?1-std::exp(-std::max(dt,.008f)*7.f):1.f;
  for(int i=0;i<motionCount;++i)weights[i]+=(target[i]-weights[i])*k;
  lastTime=state.time;settled=!state.reduced;
 }
 // The child's voice opens his ears; when a phrase ends he nods: "go on".
 float heard=0,phrase=0,nodAt=-9;
 void hear(){
  const float dt=state.time-lastTime,level=state.listening&&!state.reduced?std::clamp(state.hearing,0.f,1.f):0.f;
  if(!settled||dt<0||dt>=.25f){heard=phrase=level;nodAt=-9;return;}
  heard+=(level-heard)*(1-std::exp(-dt*(level>heard?16.f:5.f)));
  phrase=std::max(heard,phrase-.12f*dt);
  if(!state.listening)phrase=0;
  else if(phrase>.32f&&heard<.12f){nodAt=state.time;phrase=0;}
 }
 // The song's beat, eased where one line hands over to the next (period: 4 beats).
 float songBeat=0;
 void keepTime(){
  if(state.beat<0||state.reduced)return;
  const float dt=state.time-lastTime,off=std::remainder(state.beat-songBeat,4.f);
  songBeat+=settled&&weights[mSong]>.05f&&dt>=0&&dt<.25f?off*(1-std::exp(-dt*14.f)):off;
 }
 // Down and softly up again, 0..1, over .8 s.
 float nod(float t)const{const float a=(t-nodAt)/.8f;return a>0&&a<1?(a<.35f?ease(a/.35f):1-ease((a-.35f)/.65f)):0;}
 static float window(float x,float from,float to,float edge){return ease((x-from)/edge)*(1-ease((x-to+edge)/edge));}
 void trumbo(Color body,float t,float){
  using namespace trumbo_rig;
  const bool still=state.reduced;
  const float mood=ease((state.mood-.05f)/.45f);
  std::array<float,motionCount> want{};
  if(state.resting)want[mSleep]=1;
  else if(state.listening)want[mListen]=1;
  else if(state.thinking)want[mThink]=1;
  else switch(state.emotion){
   case 1:want[mHappy]=mood;break;
   case 2:want[mDance]=mood;want[mHappy]=mood*.35f;break;
   case 3:want[mSad]=mood;break;
   case 4:want[mSurprise]=mood;break;
   case 5:want[mCurious]=mood;break;
   case 6:want[mSleep]=mood;break;
   case 7:want[mCaring]=mood;break;
  }
  if(!state.resting&&!state.listening&&!state.thinking)want[mCaring]=std::max(want[mCaring],.75f*std::clamp(state.petted,0.f,1.f));
  if(state.speaking)want[mSpeak]=1;
  else if(state.awaiting&&!state.listening&&!state.resting)want[mListen]=std::max(want[mListen],.55f); // your turn: an ear is already out
  // A picked movement repeats every six seconds with a rest in between.
  const float cycle=std::fmod(t,6.f);
  float shown=still?1.f:window(cycle,0,5.75f,.85f);
  if(state.action>=1&&state.action<=3)want[mStand]=1;
  if(state.action==2)want[mWave]=1;
  if(state.action==3)want[mBothPaws]=1;
  if(state.action==5)want[mTrumpet]=1;
  if(state.action==6)want[mDance]=1;
  if(state.action==7)want[mEarWave]=1;
  if(state.action==8)want[mPeek]=1;
  if(state.beat>=0&&!still)want[mSong]=1;
  hear();keepTime();
  blend(want);
  const auto& w=weights;
  auto wave=[&](float hz,float phase=0){return still?0.f:std::sin(2*pi*(hz*t+phase));};
  const float calm=1-std::min(1.f,w[mSleep]+w[mSad]*.7f+w[mListen]*.7f+w[mThink]*.4f);
  float stand=w[mStand]*shown;
  JumpPose jump;
  const float bounce=std::max(w[mHappy],w[mDance]);
  if(!still&&state.action==4)jump=jumpPose(std::fmod(t,2.8f));
  else if(!still&&state.action==0&&bounce>.05f&&!state.speaking){
   jump=jumpPose(std::fmod(t,state.emotion==2?4.f:6.f),state.emotion==2?.26f:.23f);
   jump.height*=bounce;jump.squash*=bounce;jump.stretch*=bounce;
  }
  const float hop=jump.height,compression=jump.squash-jump.stretch,air=ease(hop/.16f);

  Pose p;for(int j=0;j<jointCount;++j)p[j]=limits[j][2];
  auto both=[&](Joint r,Joint l,float v){p[r]+=v;p[l]+=v;};
  auto mirror=[&](Joint r,Joint l,float v){p[r]+=v;p[l]-=v;};
  { // Breathing underneath everything else.
   float a=.25f+.75f*calm;
   p[head_nod]+=1.5f*a*wave(.42f);p[head_lean]+=2*a*wave(.19f);p[head_turn]+=8*a*wave(.13f,.9f);
   p[trunk_sway]+=8*a*wave(.21f);p[trunk_lift]+=a*(-3+3*wave(.42f,.11f));p[trunk_curl]+=2*a*wave(.38f,.25f);
   p[tail_wag]+=7*a*wave(.44f);
   both(look_r,look_l,8*a*wave(.17f));both(shoulder_r,shoulder_l,1.5f*wave(.42f));
  }
  if(float e=w[mWave]*shown;e>0){
   p[shoulder_r]-=(74+8*wave(1.1f))*e;p[elbow_r]+=(6+7*wave(1.1f,.17f))*e;p[head_lean]-=8*e;p[head_turn]+=8*e;
   p[mouth]+=7*e;p[trunk_lift]-=7*e;mirror(frown_r,frown_l,-7*e);p[tail_wag]+=13*e*wave(1.3f);
  }
  if(float e=w[mBothPaws]*shown;e>0){
   p[shoulder_r]-=(66+14*wave(.9f))*e;p[shoulder_l]-=(66-14*wave(.9f))*e;mirror(elbow_r,elbow_l,6*e*wave(.9f,.2f));
   p[mouth]+=8*e;p[trunk_lift]-=12*e;p[tail_wag]+=12*e*wave(1.3f);
  }
  if(float e=w[mTrumpet]*(still?1.f:window(cycle,.2f,5.2f,.7f));e>0){
   float h=still?1.f:window(cycle,1.3f,4.7f,.4f),breath=e*(1-h);
   p[trunk_lift]-=25*e-1.5f*h*wave(2.7f);p[mouth]+=11*h;p[head_nod]+=6*breath-11*h;
   both(shoulder_r,shoulder_l,-70*h);both(blink_r,blink_l,20*breath-6*h);mirror(frown_r,frown_l,-7*h);p[tail_wag]+=10*h*wave(1.1f);
  }
  if(float e=w[mListen];e>0){ // one ear cupped towards the child, eyes on them
   p[head_lean]+=8*e;
   p[trunk_sway]+=9*e;p[trunk_lift]+=1*e;both(blink_r,blink_l,-7*e);p[frown_r]-=9*e;p[frown_l]+=4*e;p[tail_wag]+=4*e*wave(.44f);
   p[head_nod]+=(9*nod(t)-3*heard)*e;p[trunk_curl]+=6*nod(t)*e;mirror(frown_r,frown_l,-6*heard*e);
   p[head_lean]-=8*e*w[mSong];
  }
  if(float e=w[mThink];e>0){ // paw to the chin, trunk curled, looking away
   p[head_turn]+=20*e;p[head_nod]-=9*e;p[head_lean]-=5*e;both(look_r,look_l,-14*e);p[trunk_sway]+=(-8+5*wave(.44f))*e;
   p[trunk_lift]-=19*e;p[trunk_curl]+=(20+5*wave(.67f))*e;p[shoulder_r]-=62*e;p[elbow_r]+=(-2+4*wave(.67f))*e;
   p[frown_r]+=7*e;p[frown_l]+=10*e;p[blink_r]+=10*e;p[blink_l]-=4*e;
  }
  if(float e=w[mSad];e>0){
   p[head_nod]+=7.5f*e;p[head_turn]+=6*e*wave(.22f);p[trunk_lift]+=1*e;p[trunk_curl]+=(24+2*wave(.44f))*e;
   both(blink_r,blink_l,(20+3*wave(.44f))*e);mirror(frown_r,frown_l,-18*e);both(shoulder_r,shoulder_l,e);
  }
  if(float e=w[mSleep];e>0){
   p[head_nod]+=6.5f*e;p[head_lean]+=7*e;p[trunk_curl]+=(20+5*wave(.2f))*e;
   p[mouth]+=(2+2*wave(.2f))*e;p[tail_wag]*=1-.8f*e;
  }
  if(float e=w[mDance]*(state.action==6?shown:1.f);e>0){
   p[head_lean]+=11*e*wave(.9f);p[head_nod]-=3*e;p[trunk_sway]*=1-.8f*e;p[trunk_sway]-=5*e*wave(.9f);p[trunk_lift]+=(-22+4*wave(1.8f))*e;
   p[shoulder_r]+=(-50+32*wave(.9f))*e;p[shoulder_l]+=(-50-32*wave(.9f))*e;both(elbow_r,elbow_l,6*e*wave(.9f));
   p[mouth]+=8*e;p[tail_wag]+=13*e*wave(1.8f);both(blink_r,blink_l,-5*e);mirror(frown_r,frown_l,-7*e);
  }
  if(float e=w[mHappy];e>0){
   p[head_lean]+=4*e*wave(.95f);p[head_nod]-=4*e;p[trunk_lift]-=(2.5f-3*wave(1.3f))*e;p[trunk_curl]-=e;
   p[mouth]+=7*e;both(shoulder_r,shoulder_l,-24*e);p[tail_wag]+=13*e*wave(1.6f);both(blink_r,blink_l,-9*e);mirror(frown_r,frown_l,-6*e);
  }
  if(float e=w[mSurprise];e>0){
   p[head_nod]-=9*e;p[mouth]+=11*e;p[trunk_lift]-=22*e;p[trunk_curl]-=2*e;both(blink_r,blink_l,-8*e);
   both(shoulder_r,shoulder_l,-46*e);mirror(frown_r,frown_l,-8*e);
  }
  if(float e=w[mCurious];e>0){
   p[head_lean]-=11*e;p[head_turn]-=(12-5*wave(.22f))*e;
   p[trunk_sway]-=12*e;p[trunk_lift]-=8*e;p[trunk_curl]-=2*e;p[frown_l]+=15*e;both(look_r,look_l,-5*e);
  }
  if(float e=w[mCaring];e>0){ // arms opened for a hug, soft eyes
   p[head_lean]+=8*e;p[head_nod]+=3*e;both(shoulder_r,shoulder_l,(-44+4*wave(.3f))*e);both(blink_r,blink_l,8*e);
   mirror(frown_r,frown_l,-12*e);p[mouth]+=5*e;p[trunk_curl]+=14*e;
  }
  if(float e=w[mSpeak];e>0){
   const float talk=e*(1-w[mSong]);p[head_nod]+=2.5f*talk*wave(.8f);p[shoulder_r]-=(22+14*wave(.45f))*talk;p[shoulder_l]-=(12-10*wave(.37f))*talk;
   p[trunk_lift]-=(4-3*wave(.6f))*e;p[tail_wag]+=4*e*wave(.7f);
   float open=std::clamp(state.mouth,0.f,1.f);if(state.speaking&&open<.03f)open=still?.3f:.25f+.23f*std::sin(t*18);
   p[mouth]=p[mouth]*(1-e)+12*open*e;
  }
  if(float e=w[mSong];e>0){ // sways over two beats each way, a small nod on every beat
   const float sway=std::sin(pi*.5f*songBeat),tick=.5f+.5f*std::cos(2*pi*songBeat);
   p[head_lean]+=10*e*sway;p[head_nod]+=(3*tick-2)*e;p[trunk_sway]+=9*e*std::sin(pi*.5f*(songBeat-.35f));p[trunk_lift]+=2*e;
   p[shoulder_r]-=(16+16*sway)*e;p[shoulder_l]-=(16-16*sway)*e;p[tail_wag]+=13*e*std::sin(pi*songBeat);
  }
  if(float e=w[mEarWave]*shown;e>0){p[head_lean]-=9*e;p[head_turn]+=6*e;p[mouth]+=7*e;p[trunk_lift]-=6*e;p[tail_wag]+=12*e*wave(1.3f);mirror(frown_r,frown_l,-6*e);}
  if(float e=w[mPeek]*shown;e>0){ // hidden, then "here I am"
   float open=peekOpen(cycle,still)*e;p[head_nod]+=5*(e-open)-6*open;p[mouth]+=11*open;p[trunk_lift]+=1*(e-open)-20*open;p[trunk_curl]+=20*(e-open);
   p[tail_wag]+=13*open*wave(1.8f);both(shoulder_r,shoulder_l,-40*open);mirror(frown_r,frown_l,-7*open);both(blink_r,blink_l,80*(e-open)-7*open);
  }
  // The corners of the mouth: up in a smile, down when sad.
  float smile=.3f+.7f*std::min(1.f,w[mHappy]+w[mDance]+w[mSong]*.6f+(w[mEarWave]+w[mWave]+w[mBothPaws])*shown)+.35f*w[mCaring]-1.15f*w[mSad]-.35f*w[mSurprise]-.2f*w[mThink]-.15f*w[mSleep];
  if(w[mPeek]>0)smile+=.6f*w[mPeek]*shown*peekOpen(cycle,still);
  const Bit bit=still?Bit{}:Bit{state.bit,state.bitPhase};
  if(bit.kind==Bit::giggle||bit.kind==Bit::wiggle)smile+=.7f*bit.shape();
  if(bit.kind==Bit::sigh||bit.kind==Bit::startle)smile-=.6f*bit.shape();
  smile=std::clamp(smile,-1.f,1.f);
  if(bit.kind){
   const float e=bit.shape(),b=bit.phase;
   auto turnBy=[&](float cycles,float phase=0){return std::sin(2*pi*(cycles*b+phase));};
   switch(bit.kind){
    case Bit::giggle:p[head_lean]+=5*e*turnBy(3.5f);p[head_nod]-=3*e+2*e*turnBy(7);both(shoulder_r,shoulder_l,-10*e+7*e*turnBy(7));p[mouth]+=6*e;both(blink_r,blink_l,26*e);p[trunk_sway]+=7*e*turnBy(3.5f,.2f);break;
    case Bit::yawn:p[mouth]+=12*e;p[head_nod]-=10*e;both(blink_r,blink_l,72*e);p[trunk_lift]-=18*e;p[trunk_curl]-=2*e;both(shoulder_r,shoulder_l,-46*e);break;
    case Bit::look:p[head_turn]+=30*bit.glance(b-.09f);p[trunk_sway]+=10*bit.glance(b-.14f);both(look_r,look_l,16*bit.glance(b-.03f));break;
    case Bit::wiggle:p[head_lean]+=10*e*turnBy(4);both(shoulder_r,shoulder_l,-34*e);p[shoulder_r]-=22*e*turnBy(4);p[shoulder_l]+=22*e*turnBy(4);p[tail_wag]+=13*e*turnBy(5);p[trunk_lift]-=14*e;p[mouth]+=7*e;break;
    case Bit::sigh:p[head_nod]+=7*e;both(shoulder_r,shoulder_l,2*e);p[trunk_curl]+=16*e;both(blink_r,blink_l,22*e);break;
    case Bit::startle:p[head_nod]-=9*e;both(shoulder_r,shoulder_l,-52*e);p[mouth]+=8*e;both(blink_r,blink_l,-8*e);p[trunk_lift]-=20*e;break;
    case Bit::dizzy:p[head_lean]+=11*e*turnBy(3);p[head_nod]+=6*e*turnBy(3,.25f);p[trunk_sway]-=12*e*turnBy(3,-.1f);both(shoulder_r,shoulder_l,-20*e);both(blink_r,blink_l,14*e);break;
    case Bit::blink:both(blink_r,blink_l,86*std::max(window(b,0,.3f,.12f),window(b,.45f,.75f,.12f)));break;
   }
  }
  both(shoulder_r,shoulder_l,-55*air);both(shoulder_r,shoulder_l,-6*stand);
  if(w[mListen]>.01f){ // the gaze follows the viewer, not the idle drift
   float away=std::remainder(state.rotation+p[head_turn]*pi/180,2*pi),look=std::clamp(-away*180/pi,-16.f,16.f);
   p[look_r]+=(look-p[look_r])*w[mListen];p[look_l]+=(look-p[look_l])*w[mListen];
  }
  if(w[mSleep]>.01f){float lid=68-86*sleepyLid(t,still);p[blink_r]+=(lid-p[blink_r])*w[mSleep];p[blink_l]+=(lid-p[blink_l])*w[mSleep];}
  if(!still&&w[mSleep]<.5f){float b=std::fmod(t,state.listening?6.5f:5.3f)-(state.listening?6.26f:5.06f);float shut=b>0?1-std::abs(b-.12f)/.12f:0;shut=ease(shut*1.6f);p[blink_r]+=(66-p[blink_r])*shut;p[blink_l]+=(66-p[blink_l])*shut;}
  { // A raised trunk leans back over his nose for whoever sees him from the
   // side; upright it would hide the far eye.
   const float seen=state.rotation+p[head_turn]*pi/180,raised=ease((-1-p[trunk_lift])/9.f);
   p[trunk_sway]-=std::clamp(48*std::sin(seen),-16.f,16.f)*std::max(0.f,std::cos(seen))*raised;
  }
  for(int j=0;j<jointCount;++j)p[j]=std::clamp(p[j],limits[j][0],limits[j][1]);
  p[mouth]*=1.7f; // a drawn jaw may open wider than the built one, to read at 360 px

  // Ears: posed by themselves, and the tips trail behind the roots.
  EarPose ear[2];
  headSwing(p[head_turn],p[head_lean]);
  for(int k=0;k<2;++k){
   const int side=k?-1:1;EarPose now=earPose(side,t),late=still?now:earPose(side,t-.085f);
   if(hop>0||jump.squash>0){float before=jumpPose(std::fmod(t,state.action==4?2.8f:state.emotion==2?4.f:6.f)-.07f).height;now.lift-=170*(hop-before)*(state.action==4?1:bounce);}
   now.curl+=std::clamp((late.fwd-now.fwd)*1.5f,-55.f,55.f)-side*swing[0]*1.6f;
   now.flop+=std::clamp((late.lift-now.lift)*.7f,-25.f,25.f);now.lift+=side*swing[1]*.6f;
   now.lift=std::clamp(now.lift,-50.f,48.f);now.fwd=std::clamp(now.fwd,-38.f,78.f);now.curl=std::clamp(now.curl,-60.f,170.f);now.fold=std::clamp(now.fold,-20.f,110.f);now.flop=std::clamp(now.flop,-40.f,120.f);
   p[k?ear_droop_l:ear_droop_r]=-now.lift;p[k?ear_flap_l:ear_flap_r]=-side*now.fwd;ear[k]=now;
  }

  switch(state.material){
   case 0:body={.34f,.65f,.62f};break;
   case 1:body={.34f,.57f,.52f};break;
   case 2:body={.26f,.63f,.48f};break;
   case 4:body={.39f,.44f,.63f};break;
   case 6:body={.39f,.73f,.68f};break;
  }
  const Color cream=state.material==4?Color{.74f,.69f,.84f}:Color{.91f,.82f,.66f};
  auto shadeOf=[](Color c,float k){return Color{c.r*k,c.g*k,c.b*k};};
  // Same order as COLOUR in bake-trumbo.py.
  const Color palette[]={body,cream,{.79f,.60f,.34f},{.50f,.31f,.18f},{.86f,.56f,.52f},{.99f,.96f,.86f},{.60f,.35f,.13f},{.07f,.05f,.045f},shadeOf(body,.86f),shadeOf(body,.68f)};
  const bool cloth[]={true,true,false,false,false,false,false,false,true,true};

  origin={0,0,0};headAngle=headTilt=headPitch=0;
  // Standing lifts the trunk of the body off his feet; crouching and landing
  // press everything above the floor together.
  const float rise=.23f*stand,wide=1+compression*.3f,tall=1-compression*.55f,shift=-.10f*stand;
  auto place=[&](V m){return V{m.x*.01f*wide,(m.z*.01f*tall+rise)-.95f+hop,-m.y*.01f*wide+shift};};
  auto turn=[](V m){return V{m.x,m.z,-m.y};};
  auto& world=posed.world;
  // His pupils: wide for what he likes and hears, small with a fright.
  const float fright=bit.kind==Bit::startle?bit.shape():0;
  const float pupil=std::clamp(1+.24f*w[mDance]+.12f*w[mHappy]+.2f*w[mCaring]+(.12f+.12f*heard)*w[mListen]-.36f*std::max(w[mSurprise],fright),.62f,1.3f);
  for(int i=0;i<boneCount;++i){
   const Bone& b=bones[i];Frame local;
   for(int k=0;k<9;++k)local.r[k]=b.r[k];
   if(b.joint>=0)local=spin({b.axis[0],b.axis[1],b.axis[2]},p[b.joint]*pi/180,local);
   local.at={b.at[0],b.at[1],b.at[2]};
   world[i]=b.parent<0?local:world[b.parent]*local;
   if(i==b_pupil_r||i==b_pupil_l)for(int row:{0,3,6}){world[i].r[row]*=pupil;world[i].r[row+2]*=pupil;}
   if(b.mesh>=0&&!posing)part(i,world[i],palette[b.colour],cloth[b.colour]&&i!=b_fingers_r&&i!=b_fingers_l,place,turn,[&](V& a,V& n){
    if(i==b_ear_r||i==b_ear_pad_r)bendEar(a,n,ear[0],1);else if(i==b_ear_l||i==b_ear_pad_l)bendEar(a,n,ear[1],-1);});
  }
  posed.pupil=pupil;posed.ear={ear[0],ear[1]};posed.wide=wide;posed.tall=tall;posed.rise=rise;posed.shift=shift;posed.hop=hop;posed.stand=stand;posed.smile=smile;
  std::copy(std::begin(palette),std::end(palette),posed.palette.begin());
  { // The coat shows the mood too (docs/research/fur.md).
   const float joy=std::max(w[mHappy],w[mDance]),e=bit.kind?bit.shape():0,glad=bit.kind==Bit::giggle||bit.kind==Bit::wiggle?e:0,fright=bit.kind==Bit::startle?e:0;
   posed.puff=std::clamp(w[mSurprise]+.15f*joy+fright,0.f,1.f);
   posed.droop=1.3f*w[mSad]+.35f*w[mSleep]+(bit.kind==Bit::sigh?.7f*e:0);
   posed.ripple=still?0:std::min(1.f,.8f*std::max(joy,glad)+.15f*w[mSleep]+.25f*w[mCaring]+.5f*w[mSong]);
   posed.tremble=still?0:.8f*std::max(w[mSurprise],fright);
  }
  if(posing)return;
  // A soft fold from each corner of the mouth over the cheek.
  for(int side:{-1,1}){
   constexpr int N=9;V edge[2][N+1],out[N+1];
   for(int i=0;i<=N;++i){
    const FoldPoint f=foldPoint(smile,float(i)/N,side);
    for(int k=0;k<2;++k)edge[k][i]=place(world[b_head](f.edge[k]));
    out[i]=unit(turn(world[b_head].turn(f.out)));
   }
   const Color fold=shadeOf(body,.52f);
   for(int i=0;i<N;++i){V a=edge[0][i],b=edge[0][i+1],c=edge[1][i+1],d=edge[1][i];
    if(side>0){smooth(a,b,c,out[i],out[i+1],out[i+1],fold);smooth(a,c,d,out[i],out[i+1],out[i],fold);}
    else{smooth(a,c,b,out[i],out[i+1],out[i+1],fold);smooth(a,d,c,out[i],out[i],out[i+1],fold);}}
  }
  // Haunches and feet belong to the simulator: the feet stay on the ground
  // while he rises, crouches and lands.
  for(int side:{-1,1}){
   V hip=place({side*36.f,8,26}),foot{side*.45f,-.80f+hop,.22f-.12f*stand};
   V haunch=mix(hip,V{side*.40f,-.52f+hop,-.02f},stand*.6f);
   ball(haunch,{.225f*wide,.25f*tall+.05f*stand,.31f-.07f*stand},body);
   limb(haunch+V{0,-.10f,.02f},foot,.165f,body);
   ball(foot,{.165f,.145f,.19f},body);
   for(int k=-1;k<=1;++k)ball(foot+V{k*.098f,-.055f+(k?0:.008f),.165f+(k?0:.022f)},{.062f,.07f,.078f},cream,false,14);
  }
 }
 // One point along the fold of the mouth, u from the corner (0) to the cheek
 // (1), in the head's own axes: both edges and the way out of the skin.
 struct FoldPoint{V edge[2],out;};
 static FoldPoint foldPoint(float smile,float u,int side){
  const float x=25+21*u,from=17.5f-4.5f*smile,lift=1.5f+13.5f*smile,z=from+lift*u*u;
  const float wide=(.75f+.5f*std::abs(smile))*std::pow(std::sin(pi*(.12f+.86f*u)),.7f);
  const float slope=std::atan2(2*lift*u,21.f),cx=-std::sin(slope)*wide,cz=std::cos(slope)*wide,d=1.5f;
  FoldPoint f;
  for(int k=0;k<2;++k){const float px=x+(k?cx:-cx),pz=z+(k?cz:-cz);f.edge[k]={side*px,cheek(px,pz)-.9f,pz};}
  f.out={side*(cheek(x+d,z)-cheek(x-d,z))/(2*d),-1.f,(cheek(x,z+d)-cheek(x,z-d))/(2*d)};
  return f;
 }
 // The character's bits (toy/core character.hpp), acted out by the whole body.
 struct Bit{
  enum Kind{none,giggle,yawn,look,wiggle,sigh,startle,dizzy,blink};
  int kind=0;float phase=0;
  static float seconds(int kind){static const float s[]={1,1.1f,2.4f,2.6f,1.4f,1.8f,.9f,2.2f,.6f};return s[std::clamp(kind,0,8)];}
  float shape()const{return kind==startle?window(phase,0,1,.09f)*(phase<.4f?1.f:1-ease((phase-.4f)/.6f)):window(phase,0,1,kind==yawn||kind==sigh?.4f:.2f);}
  // Left, right and back again; the ears are first to go, the head follows.
  static float glance(float b){return -.8f*window(b,0,.36f,.14f)+.8f*window(b,.28f,.8f,.14f);}
 };
 // Trumbo talks with his ears the way real elephants and Dumbo do:
 // spread and stiff to listen, a rapid flap with raised ears to greet, lifted
 // above the head for someone small, hanging when resting; and like hands when
 // he speaks. Sources: docs/research/elephant-ears.md. Degrees throughout.
 struct EarPose{
  float lift=0; // whole ear up
  float fwd=0;  // whole ear forward, towards the face
  float curl=0; // bend along its length, the tip forward
  float fold=0; // lower half under and back
  float flop=0; // top edge over to the front
  float reach=0; // stretched, as a share of its length
  void add(float e,EarPose o){lift+=e*o.lift;fwd+=e*o.fwd;curl+=e*o.curl;fold+=e*o.fold;flop+=e*o.flop;reach+=e*o.reach;}
 };
 float peekOpen(float cycle,bool still)const{return still?0.f:std::max(window(cycle,2.0f,3.1f,.24f),window(cycle,4.0f,5.75f,.24f));}
 // Pose of one ear at a moment. A function of time only, so that the same call
 // a little earlier tells where the tip of the ear still is.
 EarPose earPose(int side,float t)const{
  const bool still=state.reduced;const auto& w=weights;const float s=float(side);
  auto wave=[&](float hz,float phase=0){return still?0.f:std::sin(2*pi*(hz*t+phase));};
  // One beat: quick forward, slower back.
  auto beat=[&](float hz,float phase=0){float x=hz*t+phase;x-=std::floor(x);return still?0.f:x<.4f?ease(x/.4f):1-ease((x-.4f)/.6f);};
  const float cycle=t<0?0:std::fmod(t,6.f),shown=still?1.f:window(cycle,0,5.75f,.85f);
  const float busy=std::min(1.f,w[mSong]+w[mListen]+w[mSad]+w[mSleep]+w[mSurprise]+w[mPeek]+w[mTrumpet]+w[mCaring]*.6f+w[mThink]*.6f+w[mSpeak]*.6f);
  EarPose p{3,-6,14,0,0};
  if(!still){ // cooling flap about eight times a minute, and a flick of one ear
   float c=std::fmod(std::max(0.f,t)+.12f*side,7.4f),fan=c>2.f&&c<4.4f?window(c,2.f,4.4f,.5f)*std::sin((c-2.f)*2*pi/1.2f):0;
   float f=std::fmod(std::max(0.f,t)+(side>0?0.f:5.1f),11.3f)-6.f,flick=f>0&&f<.5f?std::sin(f*40)*(1-f*2):0;
   p.add(1-busy,{2*wave(.21f,.1f*s)+5*fan,16*fan+12*flick,0,4*flick,0});
  }
  if(float e=w[mListen];e>0){ // wide, lifted and stiff; the near ear cupped like a hand behind it
   float turn=wave(.31f,side>0?0.f:.4f);p.add(e,side>0?EarPose{17,24+5*turn,30,0,0}:EarPose{11,6+7*turn,10,0,0});
   p.add(e,{13*heard-9*nod(t),12*heard+10*nod(t),8*heard,0,0});
  }
  if(float e=w[mHappy];e>0){ // greeting: raised, bursts of rapid flapping
   float burst=still?.5f:.35f+.65f*window(std::fmod(t,2.6f),0,1.8f,.3f);
   p.add(e,{19,-10+34*burst*beat(2.3f,.04f*s),8,0,0});
  }
  if(float e=w[mDance]*(state.action==6?shown:1.f);e>0) // like arms in the air, one after the other
   p.add(e,{10+30*wave(.9f,side>0?0.f:.5f),8+20*beat(1.8f),22*wave(.9f,side>0?.2f:.7f),0,0});
  if(float e=w[mSurprise];e>0)p.add(e,{30+1.5f*wave(5),-14,-24,0,0});
  if(float e=w[mSad];e>0)p.add(e,{-46+2*wave(.22f),24,30,34,24+3*wave(.22f)});
  if(float e=w[mSleep];e>0)p.add(e,{-33+3*wave(.17f),30+3*wave(.17f),34,8,42});
  if(float e=w[mCurious];e>0)p.add(e,side<0?EarPose{30,16+8*wave(.45f),8,0,0}:EarPose{-14,8,10,0,64+5*wave(.45f)});
  if(float e=w[mThink];e>0) // one ear folds over and taps, the other turns slowly like an antenna
   p.add(e,side>0?EarPose{-8,34+7*beat(1.1f),62+16*beat(1.1f),0,20}:EarPose{22+6*wave(.23f),10+16*wave(.23f,.25f),0,0,0});
  if(float e=w[mCaring];e>0){float hug=.5f+.5f*wave(.28f);p.add(e,{27-9*hug,18+24*hug,24+44*hug,0,0});}
  if(float e=w[mTrumpet]*(still?1.f:window(cycle,.2f,5.2f,.7f));e>0){
   float h=still?1.f:window(cycle,1.3f,4.7f,.4f);p.add(e*(1-h),{-8,-22,0,0,0});p.add(h,{27+2*wave(6.5f),-4+5*wave(6.5f,.2f),-14,0,0});
  }
  if(float e=w[mWave]*shown;e>0)p.add(e,side>0?EarPose{10,0,0,0,0}:EarPose{24+13*wave(1.1f),14,20*wave(1.1f,-.2f),0,0});
  if(float e=w[mBothPaws]*shown;e>0)p.add(e,{18+12*wave(.9f),6,10,0,0});
  if(float e=w[mStand]*shown;e>0)p.add(e*(1-std::min(1.f,w[mWave]+w[mBothPaws])),{12,14*beat(.8f),0,0,0});
  if(float e=w[mEarWave]*shown;e>0) // bye-bye: the ear up, its tip bending down and up
   p.add(e,side>0?EarPose{40+8*wave(1.5f),14,30,0,34-44*wave(1.5f,-.12f),.18f}:EarPose{6,10*beat(.75f),0,0,0});
  if(float e=w[mPeek]*shown;e>0){float open=peekOpen(cycle,still);p.add(e*(1-open),{-7+1.5f*wave(.5f),78,112,0,0,.5f});p.add(e*open,{26,-12+22*beat(2.3f),0,0,0});}
  if(float e=w[mSong];e>0){ // conducts: one ear up, then the other, both clap forward on the beat
   const float up=std::sin(pi*.5f*(songBeat-.12f)),clap=std::pow(.5f+.5f*std::cos(2*pi*(songBeat-.06f)),3.f);
   p.add(e,{12-17*s*up,2+20*clap,10+10*clap,0,0});
  }
  if(float e=w[mSpeak];e>0){
   // Hands of a storyteller: every phrase picks a gesture, the voice marks the beat.
   static const EarPose said[6][2]={ // near ear, far ear
    {{16,30,34,0,0},{16,30,34,0,0}},     // to you
    {{36,8,0,0,0},{-6,0,10,0,0}},        // on the one side
    {{-6,0,10,0,0},{36,8,0,0,0}},        // on the other
    {{26,-24,-26,0,0},{26,-24,-26,0,0}}, // who knows: a shrug
    {{22,50,78,0,0},{4,6,10,0,0}},       // a secret behind the ear
    {{30,10,10,0,60},{30,10,10,0,60}}};  // small bow with both tips
   const float slot=1.7f;int n=still?0:std::max(0,int(t/slot));float u=still?1.f:std::max(0.f,t)/slot-float(n);
   auto pick=[](int i){uint32_t h=uint32_t(i+7)*2654435761u;h^=h>>15;return int(h%6u);};
   int a=pick(n-1),b=pick(n);if(b==a)b=(b+1)%6;if(n>0){int before=pick(n-2);if(a==before)a=(a+1)%6;}
   float k=ease(u/.32f);const int far=side>0?0:1;
   const float talk=e*(1-.9f*w[mSong]);p.add(talk*(1-k),said[a][far]);p.add(talk*k,said[b][far]);
   float voice=still?.3f:std::clamp(state.mouth,0.f,1.f);p.add(e,{7*voice+3*wave(1.2f),5*wave(1.2f,.2f),10*voice,0,0});
  }
  if(state.bit&&!still){
   const Bit bit{state.bit,std::clamp(state.bitPhase-(state.time-t)/Bit::seconds(state.bit),0.f,1.f)};
   const float e=bit.shape(),b=bit.phase;auto turnBy=[&](float cycles,float phase=0){return std::sin(2*pi*(cycles*b+phase));};
   switch(bit.kind){
    case Bit::giggle:p.add(e,{12+3*turnBy(7),4+20*turnBy(7,.04f*s),10,0,0});break; // both ears shake with laughter
    case Bit::yawn:p.add(e,{16,-24,-12,0,0,.1f});break; // stretched out and back
    case Bit::look:{float g=bit.glance(b);p.add(std::max(0.f,g*s),{24,26,24,0,0});p.add(std::max(0.f,-g*s),{-8,-10,0,0,16});break;}
    case Bit::wiggle:p.add(e,{8+24*s*turnBy(4),12*turnBy(8),16*s*turnBy(4,-.12f),0,0});break; // play with me
    case Bit::sigh:p.add(e,{-34,18,22,16,24});break;
    case Bit::startle:p.add(e,{34+3*turnBy(9),-20,-26,0,0});break;
    case Bit::dizzy:p.add(e,{20*turnBy(3,.25f*s),24*turnBy(3),18*turnBy(3,-.12f),0,0});break; // round and round
    case Bit::blink:p.add(side>0?window(b,.1f,.9f,.2f):0.f,{3,18*turnBy(3),0,0,20*turnBy(3,-.1f)});break; // one ear flicks
   }
  }
  if(state.touch==side&&!still){ // a touched ear ducks away, then shakes itself
   const float a=std::max(0.f,state.touchAge-(state.time-t)),duck=window(a,0,.5f,.12f),shake=window(a,.4f,1.15f,.2f);
   p.add(duck,{-16,-10,20,0,62});p.add(shake,{8,22*std::sin(a*42),0,0,16*std::sin(a*42-.8f)});
  }
  return p;
 }
 // Head turns drag the ears: a damped spring, only while the clock runs smoothly.
 float swing[2]{0,0},swingSpeed[2]{0,0},headWas[2]{0,0},swingTime=0;
 void headSwing(float turn,float lean){
  float dt=state.time-swingTime;const float now[]={turn,lean};swingTime=state.time;
  if(state.reduced||dt<=0||dt>.12f){for(int i=0;i<2;++i)swing[i]=swingSpeed[i]=0,headWas[i]=now[i];return;}
  for(int i=0;i<2;++i){
   float push=(now[i]-headWas[i])/dt;headWas[i]=now[i];
   for(int n=0;n<4;++n){swingSpeed[i]+=((push*.10f-swing[i])*90-swingSpeed[i]*9)*dt/4;swing[i]+=swingSpeed[i]*dt/4;}
   swing[i]=std::clamp(swing[i],-22.f,22.f);
  }
 }
 // Bends the flat ear like cloth on a wire. c runs along the bend, d is the
 // depth towards the front; past `from` the sheet follows a circle.
 static void arc(float& c,float& d,float& nc,float& nd,float from,float length,float degrees){
  if(c<=from||std::abs(degrees)<.05f)return;
  const float k=degrees*pi/180/length,u=std::min(c-from,length*1.15f),rest=c-from-u,a=k*u,sn=std::sin(a),cs=std::cos(a);
  const float depth=d,n1=nc,n2=nd;
  c=from+sn/k+rest*cs-depth*sn;d=(1-cs)/k+rest*sn+depth*cs;nc=n1*cs-n2*sn;nd=n1*sn+n2*cs;
 }
 static void bendEar(V& a,V& n,const EarPose& e,int side){
  constexpr float big=1.26f; // his ears are his hands: larger than on the built model
  float out=-a.y*big*(1+e.reach),up=a.z*big,front=-side*a.x*big,no=-n.y,nu=n.z,nf=-side*n.x;
  arc(up,front,nu,nf,4,46,e.flop);
  float down=-up,nd=-nu;arc(down,front,nd,nf,2,44,-e.fold);up=-down;nu=-nd;
  arc(out,front,no,nf,8+52*e.reach,68-40*e.reach,e.curl); // a stretched ear reaches past the eyes first
  a={-side*front,-out,up};n={-side*nf,-no,nu};
 }
 struct Frame{
  float r[9]{1,0,0,0,1,0,0,0,1};V at{0,0,0};
  V turn(V v)const{return{r[0]*v.x+r[1]*v.y+r[2]*v.z,r[3]*v.x+r[4]*v.y+r[5]*v.z,r[6]*v.x+r[7]*v.y+r[8]*v.z};}
  V operator()(V v)const{return turn(v)+at;}
  Frame operator*(const Frame& b)const{Frame o;for(int i=0;i<3;++i)for(int j=0;j<3;++j)o.r[i*3+j]=r[i*3]*b.r[j]+r[i*3+1]*b.r[3+j]+r[i*3+2]*b.r[6+j];o.at=(*this)(b.at);return o;}
 };
 // How he stands now: everything a renderer needs besides his mesh.
 struct Posed{
  std::array<Frame,trumbo_rig::boneCount> world;std::array<EarPose,2> ear;std::array<Color,10> palette;
  float wide=1,tall=1,rise=0,shift=0,hop=0,stand=0,smile=0; // body, feet and mouth
  float pupil=1;                                            // size of his pupils
  float puff=0,droop=0,ripple=0,tremble=0;                  // coat: stands up, hangs, waves, shivers
 } posed;
 bool posing=false;
 static Frame spin(V a,float angle,const Frame& rest){
  float c=std::cos(angle),s=std::sin(angle),d=1-c;Frame f;
  const float m[]={c+a.x*a.x*d,a.x*a.y*d-a.z*s,a.x*a.z*d+a.y*s,a.y*a.x*d+a.z*s,c+a.y*a.y*d,a.y*a.z*d-a.x*s,a.z*a.x*d-a.y*s,a.z*a.y*d+a.x*s,c+a.z*a.z*d};
  std::copy(m,m+9,f.r);return f*rest;
 }
 // Fur roots of one part: spread evenly by area, the same on every frame.
 struct Root{V at,n;float open;};
 static const std::vector<Root>& roots(int mesh){
  using namespace trumbo_rig;
  static std::array<std::vector<Root>,std::size(parts)> cache;
  auto& out=cache[mesh];if(!out.empty())return out;
  const Part& part=parts[mesh];std::vector<float> sum;float total=0;
  auto at=[&](int c){auto v=vertices[part.vertex+corners[(part.triangle)*3+c]];return V{v[0]*.01f,v[1]*.01f,v[2]*.01f};};
  auto nn=[&](int c){auto v=vertices[part.vertex+corners[(part.triangle)*3+c]];return V{v[3]*.01f,v[4]*.01f,v[5]*.01f};};
  auto open=[&](int c){return vertices[part.vertex+corners[(part.triangle)*3+c]][6]*.01f;};
  for(int i=0;i<part.count;++i){V n=cross(at(i*3+1)-at(i*3),at(i*3+2)-at(i*3));total+=.5f*std::sqrt(dot(n,n));sum.push_back(total);}
  int count=std::max(8,int(total*.24f));
  for(int k=0;k<count;++k){
   auto part1=[](double x){return float(x-std::floor(x));};
   float where=part1(.5+k*.6180339887)*total,u=part1(.5+k*.7548776662),v=part1(.5+k*.5698402910);
   int i=int(std::lower_bound(sum.begin(),sum.end(),where)-sum.begin());i=std::min(i,part.count-1);
   if(u+v>1){u=1-u;v=1-v;}
   out.push_back({at(i*3)*(1-u-v)+at(i*3+1)*u+at(i*3+2)*v,unit(nn(i*3)*(1-u-v)+nn(i*3+1)*u+nn(i*3+2)*v),open(i*3)*(1-u-v)+open(i*3+1)*u+open(i*3+2)*v});
  }
  return out;
 }
 // The bore of the trunk stays dark: its walls face the axis, its floor the front.
 static bool inBore(V a,V n){return(a.y<-8&&a.x*n.x+a.z*n.z<-1.f)||(n.y<-.5f&&a.x*a.x+a.z*a.z<64.f);}
 std::vector<V> partAt;std::vector<Color> partColour;
 // How far forward (-y, mm) the cheek is at x, z in the head's own axes.
 static float cheek(float x,float z){
  static const auto grid=[]{
   using namespace trumbo_rig;std::array<std::array<float,34>,34> g;const Part& q=parts[bones[b_head].mesh];
   auto at=[&](int c){const auto& v=vertices[q.vertex+corners[q.triangle*3+c]];return V{v[0]*.01f,v[1]*.01f,v[2]*.01f};};
   for(int i=0;i<34;++i)for(int j=0;j<34;++j){
    const float px=24.f+i,pz=5.f+j;float front=-38;
    for(int t=0;t<q.count;++t){
     const V a=at(t*3),b=at(t*3+1),c=at(t*3+2);const float d=(b.x-a.x)*(c.z-a.z)-(c.x-a.x)*(b.z-a.z);if(std::abs(d)<1e-4f)continue;
     const float u=((px-a.x)*(c.z-a.z)-(c.x-a.x)*(pz-a.z))/d,v=((b.x-a.x)*(pz-a.z)-(px-a.x)*(b.z-a.z))/d;
     if(u>=0&&v>=0&&u+v<=1)front=std::min(front,a.y+(b.y-a.y)*u+(c.y-a.y)*v);
    }
    g[i][j]=front;
   }
   return g;}();
  const float u=std::clamp(x-24,0.f,32.9f),v=std::clamp(z-5,0.f,32.9f);const int i=int(u),j=int(v);const float a=u-i,b=v-j;
  return (grid[i][j]*(1-a)+grid[i+1][j]*a)*(1-b)+(grid[i][j+1]*(1-a)+grid[i+1][j+1]*a)*b;
 }
 template<class P,class T,class W> void part(int bone,const Frame& f,Color col,bool cloth,P place,T turn,W bend){
  using namespace trumbo_rig;
  const int mesh=bones[bone].mesh;const Part& q=parts[mesh];
  int used=(mesh+1<int(std::size(parts))?int(parts[mesh+1].vertex):int(std::size(vertices)))-q.vertex;
  partAt.resize(used);partColour.resize(used);
  for(int i=0;i<used;++i){
   auto v=vertices[q.vertex+i];V a{v[0]*.01f,v[1]*.01f,v[2]*.01f},n{v[3]*.01f,v[4]*.01f,v[5]*.01f};
   Color c=col;
   if(bone==b_tip&&inBore(a,n))c={.12f,.08f,.07f};
   const V grain=a*.01f;bend(a,n);
   partAt[i]=transform(place(f(a)));
   partColour[i]=shade(c,normal(turn(f.turn(n))),grain,cloth);
   // Creases and the undersides are darker, and a little warmer, than open skin.
   const bool eye=bones[bone].colour>=5&&bones[bone].colour<=7;
   const float open=eye?.6f+.004f*v[6]:v[6]*.01f,dim=std::min(1.f,.46f+.64f*open);Color& k=partColour[i];if(bone==b_glint_r||bone==b_glint_l)k={1,1,.98f};else k={k.r*dim,k.g*dim*(.96f+.04f*open),k.b*dim*(.94f+.06f*open)};
  }
  const float texture=cloth?float(state.material+1):0.f;
  for(int i=0;i<q.count;++i){
   auto c=corners+(q.triangle+i)*3;const V &A=partAt[c[0]],&B=partAt[c[1]],&C=partAt[c[2]];
   if(cross(B-A,C-A).z<=.00000001f)continue;
   const Color &a=partColour[c[0]],&b=partColour[c[1]],&d=partColour[c[2]];
   faces.push_back({A.x,A.y,B.x,B.y,C.x,C.y,(A.z+B.z+C.z)/3,a.r,a.g,a.b,A.z,B.z,C.z,b.r,b.g,b.b,d.r,d.g,d.b,texture});
  }
  if(!cloth||(state.material!=1&&state.material!=6)||bones[bone].colour==8)return;
  const auto& all=roots(mesh);size_t count=state.quality?all.size():all.size()*2/5;
  for(size_t k=0;k<count;++k){
   V a=all[k].at,n=all[k].n;if(bone==b_tip&&inBore(a,n))continue;
   bend(a,n);n=turn(f.turn(n));if(normal(n).z<-.35f)continue; // hidden behind him
   const float dim=std::min(1.f,.5f+.6f*all[k].open);groom(place(f(a)),n,{col.r*dim,col.g*dim,col.b*dim},uint32_t(k+1)*2654435761u);
  }
 }
 void trunk(Color body,float t,bool bird,bool momo){
  constexpr int rings=13,N=24;std::array<std::array<V,N>,rings> outer{},inner{},radials{};
  float length=(bird?.72f:momo?.64f:.85f)*(1.f+(state.listening?.015f:.10f)*std::sin(t*2.8f)+(state.emotion==4&&state.mood>.15f?.13f:0.f));
  float bend=state.resting||(state.emotion==6&&state.mood>.15f)?-.44f:state.listening?.06f:state.thinking?.35f:state.emotion==3&&state.mood>.15f?-.32f:(state.emotion==1||state.emotion==2)&&state.mood>.15f?.42f:.10f;
  bend+=state.reduced?0:(state.listening?.015f:state.speaking?.12f:.10f)*std::sin(t*2.1f);
  float side=state.reduced?0:(state.listening?.018f:state.thinking?.24f:.15f)*std::sin(t*1.7f);
  float flare=1.f+(state.listening?.01f:.12f)*std::sin(t*3)+(state.speaking?.22f:0);
  for(int i=0;i<rings;++i){
   float u=float(i)/(rings-1);
   V center{side*u*u,-.02f+bend*u*u,.30f+length*u};
   V tangent=unit({2*side*u,2*bend*u,length});
   V right=unit(cross({0,1,0},tangent)), up=cross(tangent,right);
   float radius=(momo?.19f:.15f)*(1-.24f*std::sin(pi*u*.8f))*(1+(flare-1)*u*u*u);
   for(int j=0;j<N;++j){float a=2*pi*j/N;V radial=right*std::cos(a)+up*std::sin(a);radials[i][j]=radial;outer[i][j]=center+radial*radius;inner[i][j]=center+radial*(radius*.73f);}
  }
  Color cavity{.075f,.05f,.038f},rim=body;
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
 }
};


// Shared z-buffer rasterizer. Interpolated vertex lighting removes flat
// facets and depth testing prevents the inner trunk from leaking through.
class Raster {
public:
 std::vector<uint8_t> pixels;
 std::vector<float> depth;
 std::vector<float> surface;
 std::vector<uint8_t> basePixels;std::vector<int16_t> luma;
 std::vector<float> furDepth;
 std::vector<uint8_t> background;
 int cachedSize=0;
 // Softens the stairs along edges (after FXAA): a pixel next to an edge takes
 // some of the colour across it, more the closer it is to a step's end.
 // Reads basePixels, before the grain is added, so textures stay sharp.
 void smoothEdges(int size){
  luma.resize(size*size);
  for(int k=0;k<size*size;++k)luma[k]=int16_t((basePixels[4*k]*77+basePixels[4*k+1]*150+basePixels[4*k+2]*29)>>8);
  constexpr int reach=8;
  for(int y=reach+1;y<size-reach-1;++y)for(int x=reach+1;x<size-reach-1;++x){
   const int k=y*size+x,m=luma[k],n=luma[k-size],s=luma[k+size],w=luma[k-1],e=luma[k+1];
   const int range=std::max({m,n,s,w,e})-std::min({m,n,s,w,e});
   if(range<20)continue;
   const int nw=luma[k-size-1],ne=luma[k-size+1],sw=luma[k+size-1],se=luma[k+size+1];
   const bool flat=std::abs(nw+sw-2*w)+2*std::abs(n+s-2*m)+std::abs(ne+se-2*e)>=std::abs(nw+ne-2*n)+2*std::abs(w+e-2*m)+std::abs(sw+se-2*s);
   const int up=flat?-size:-1,along=flat?1:size,before=luma[k+up],after=luma[k-up];
   const int across=std::abs(before-m)>=std::abs(after-m)?up:-up,step=std::abs(luma[k+across]-m);
   if(step<12)continue;
   const int middle=m+luma[k+across]; // twice the brightness of the edge itself
   int a=1,b=1;
   auto end=[&](int q){return std::abs(luma[q]+luma[q+across]-middle)*2>=step;};
   while(a<reach&&!end(k-a*along))++a;
   while(b<reach&&!end(k+b*along))++b;
   const int close=a<=b?k-a*along:k+b*along;
   float mixed=0;
   // Only the side of the edge that the step bites into changes.
   if((luma[close]+luma[close+across]<middle)!=(2*m<middle))mixed=.5f-float(std::min(a,b))/float(a+b);
   const float around=float(2*(n+s+w+e)+nw+ne+sw+se)/12.f,lone=std::min(1.f,std::abs(around-m)/range);
   mixed=std::max(mixed,ease(lone)*ease(lone)*.6f);
   for(int c=0;c<3;++c)pixels[4*k+c]=uint8_t(basePixels[4*k+c]*(1-mixed)+basePixels[4*(k+across)+c]*mixed+.5f);
  }
 }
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
  // Nearest first: hidden pixels then stop at the depth test.
  for(auto face=mesh.faces.rbegin();face!=mesh.faces.rend();++face){
   const auto& t=*face;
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
  smoothEdges(size);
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
