#pragma once
// Trumbo for a graphics chip: his mesh once, then one matrix per bone each
// frame. The motions are the ones of companion3d.hpp; a renderer adds the bend
// of the ears and the coat (web/public/fur.js).
#include "companion3d.hpp"
namespace companion3d {
class TrumboRig {
public:
 // Haunch, leg, foot and three toes a side: ellipsoids that are not baked.
 static constexpr int ballCount=12,boneCount=trumbo_rig::boneCount+ballCount;
 static constexpr int foldSteps=9;
 struct Affine{V x,y,z,at;}; // columns
 // One vertex: position (bone space, 1/16384 of .1 m; the balls: of their
 // radius), normal and light, then bone, colour, coat length, size of a unit.
 std::vector<int16_t> pos;std::vector<int8_t> nor;std::vector<uint8_t> tag;
 std::vector<uint16_t> solid,coat; // triangles: all of him, and the furry ones
 int foldStart=0,foldCount=0;      // vertices that move() rewrites: the folds of the mouth
 std::array<Affine,boneCount> bones{};
 std::array<float,8> ears{};       // curl, fold, flop, reach; the right ear first
 const Mesh::Posed& posed()const{return mesh.posed;}

 // Which ear a bone belongs to: 1 or -1 as State::touch, 0 for the rest of him.
 static int earOf(int bone){using namespace trumbo_rig;return bone==b_ear_r||bone==b_ear_pad_r?1:bone==b_ear_l||bone==b_ear_pad_l?-1:0;}
 // Where a vertex is now, the bend of the ears included.
 V skin(int i)const{
  V p=V{float(pos[i*4]),float(pos[i*4+1]),float(pos[i*4+2])}*(1/16384.f);const int bone=tag[i*4];
  if(const int side=earOf(bone)){V n{0,0,1};p=p*100;Mesh::bendEar(p,n,mesh.posed.ear[side>0?0:1],side);p=p*.01f;}
  return apply(bones[bone],p);
 }

 void pose(const State& s){
  if(tag.empty())build();
  mesh.pose(s);move();
 }

private:
 Mesh mesh;
 static int16_t whole(float v){return int16_t(std::lround(std::clamp(v,-1.999f,1.999f)*16384));}
 static V apply(const Affine& a,V v){return a.x*v.x+a.y*v.y+a.z*v.z+a.at;}

 void move(){
  using namespace trumbo_rig;
  const auto& p=mesh.posed;
  for(int b=0;b<trumbo_rig::boneCount;++b){
   const auto& f=p.world[b];
   auto turn=[&](V v){return V{v.x*p.wide,v.z*p.tall,-v.y*p.wide};};
   bones[b]={turn({f.r[0],f.r[3],f.r[6]}),turn({f.r[1],f.r[4],f.r[7]}),turn({f.r[2],f.r[5],f.r[8]}),turn(f.at*.01f)+V{0,p.rise-.95f+p.hop,p.shift}};
  }
  // The same haunches and feet as in Mesh::trumbo.
  int k=trumbo_rig::boneCount;
  auto ball=[&](V c,V r){bones[k++]={{r.x,0,0},{0,r.y,0},{0,0,r.z},c};};
  for(int side:{-1,1}){
   const V hip{side*.36f*p.wide,.26f*p.tall+p.rise-.95f+p.hop,-.08f*p.wide+p.shift},foot{side*.45f,-.80f+p.hop,.22f-.12f*p.stand};
   const V haunch=mix(hip,V{side*.40f,-.52f+p.hop,-.02f},p.stand*.6f);
   ball(haunch,{.225f*p.wide,.25f*p.tall+.05f*p.stand,.31f-.07f*p.stand});
   const V a=haunch+V{0,-.10f,.02f},axis=foot-a,d=unit(axis),u=unit(cross(std::abs(d.y)>.9f?V{1,0,0}:V{0,1,0},d)),v=cross(d,u);
   bones[k++]={u*.165f,d*(std::sqrt(dot(axis,axis))*.5f+.0825f),v*.165f,mix(a,foot,.5f)};
   ball(foot,{.165f,.145f,.19f});
   for(int t=-1;t<=1;++t)ball(foot+V{t*.098f,-.055f+(t?0:.008f),.165f+(t?0:.022f)},{.062f,.07f,.078f});
  }
  for(int i=0;i<2;++i){const auto& e=p.ear[i];const float v[]={e.curl,e.fold,e.flop,e.reach};std::copy(v,v+4,ears.begin()+i*4);}
  int at=foldStart;
  for(int side:{-1,1})for(int i=0;i<=foldSteps;++i){
   const auto f=Mesh::foldPoint(p.smile,float(i)/foldSteps,side);const V n=unit(f.out);
   for(int e=0;e<2;++e)place(at++,(f.edge[e]+n*foldLift)*.01f,n);
  }
 }
 // Lifts the folds onto the short hair around the mouth, mm.
 static constexpr float foldLift=1.2f;
 void place(int i,V a,V n){
  const float p[]={a.x,a.y,a.z},q[]={n.x,n.y,n.z};
  for(int c=0;c<3;++c){pos[i*4+c]=whole(p[c]);nor[i*4+c]=int8_t(std::lround(std::clamp(q[c],-1.f,1.f)*127));}
 }
 // Length of the coat on a part, 0..1: shorter on the trunk, paws and ears.
 static float length(int b){
  using namespace trumbo_rig;
  switch(b){
   case b_belly:return .85f;
   case b_head:return .8f;
   case b_ear_r:case b_ear_l:return .62f;
   case b_t1:case b_t2:return .42f;
   case b_t3:case b_t4:return .34f;
   case b_t5:case b_t6:case b_tip:return .26f;
   case b_paw_r:case b_paw_l:return .5f;
   case b_arm_r:case b_arm_l:case b_arm2_r:case b_arm2_l:return .62f;
   case b_tail_1:case b_tail_2:return .4f;
   case b_jaw:return .35f;
   case b_lid_r:case b_lid_l:return .1f;
   default:return 1;
  }
 }
 void add(int bone,int colour,float fur,V a,V n,float open){
  const int i=int(tag.size()/4);
  pos.resize(pos.size()+4);nor.resize(nor.size()+4);place(i,a,n);
  nor[i*4+3]=int8_t(std::lround(std::clamp(open,0.f,1.f)*127));
  for(int v:{bone,colour,int(255*fur),bone<trumbo_rig::boneCount?100:25})tag.push_back(uint8_t(v));
 }
 void ellipsoid(int bone,int colour,float fur,V c,V r,int N,int M,float unitSize){
  const int start=int(tag.size()/4);
  for(int i=0;i<=M;++i)for(int j=0;j<=N;++j){
   const float a=pi*i/M,w=2*pi*j/N;const V n{std::sin(a)*std::cos(w),std::cos(a),std::sin(a)*std::sin(w)};
   add(bone,colour,fur,(c+V{n.x*r.x,n.y*r.y,n.z*r.z})*unitSize,unit({n.x/r.x,n.y/r.y,n.z/r.z}),1);
  }
  for(int i=0;i<M;++i)for(int j=0;j<N;++j){const int a=start+i*(N+1)+j,b=a+N+1;for(int k:{a,b+1,b,a,a+1,b+1})solid.push_back(uint16_t(k));}
 }
 void build(){
  using namespace trumbo_rig;
  for(int b=0;b<trumbo_rig::boneCount;++b){
   const Bone& bone=trumbo_rig::bones[b];
   if(bone.mesh<0)continue;
   // Smooth eyes in place of the baked ones, whose irises show corners up close.
   if(b==b_eye_r||b==b_eye_l){ellipsoid(b,5,0,{},{19.1f,16.2f,19.1f},40,20,.01f);continue;}
   if(b==b_iris_r||b==b_iris_l){ellipsoid(b,6,0,{0,-12,0},{10.9f,5.5f,10.9f},40,20,.01f);continue;}
   if(b==b_pupil_r||b==b_pupil_l){ellipsoid(b,7,0,{0,-14,0},{7.4f,4.4f,7.4f},40,20,.01f);continue;}
   if(b==b_glint_r||b==b_glint_l){ellipsoid(b,5,0,{-2.6f,-17.4f,3},{2.2f,1.2f,2.2f},16,8,.01f);continue;}
   const Part& p=parts[bone.mesh];
   const int used=(bone.mesh+1<int(std::size(parts))?int(parts[bone.mesh+1].vertex):int(std::size(vertices)))-p.vertex,start=int(tag.size()/4);
   const bool fur=(bone.colour<=1||bone.colour==9)&&b!=b_fingers_r&&b!=b_fingers_l;
   for(int i=0;i<used;++i){
    const auto& v=vertices[p.vertex+i];const V a{v[0]*.01f,v[1]*.01f,v[2]*.01f},n{v[3]*.01f,v[4]*.01f,v[5]*.01f};
    const bool bore=b==b_tip&&Mesh::inBore(a,n);
    add(b,bore?10:bone.colour,fur&&!bore?length(b):0,a*.01f,n,v[6]*.01f);
   }
   for(int i=0;i<p.count*3;++i)solid.push_back(uint16_t(start+corners[p.triangle*3+i]));
  }
  for(int k=0;k<ballCount;++k){const bool toe=k%6>2;ellipsoid(trumbo_rig::boneCount+k,toe?1:0,toe?0.f:k%6==2?.6f:.9f,{},{1,1,1},toe?14:24,toe?7:12,1);}
  foldStart=int(tag.size()/4);foldCount=4*(foldSteps+1);
  for(int i=0;i<foldCount;++i)add(b_head,11,0,{},{0,0,1},1);
  for(int s=0;s<2;++s)for(int i=0;i<foldSteps;++i){
   const int a=foldStart+s*2*(foldSteps+1)+i*2,b=a+2,c=a+3,d=a+1;
   if(s)for(int k:{a,b,c,a,c,d})solid.push_back(uint16_t(k));
   else for(int k:{a,c,b,a,d,c})solid.push_back(uint16_t(k));
  }
  thin();
  for(size_t i=0;i<solid.size();i+=3)if(tag[solid[i]*4+2]&&tag[solid[i+1]*4+2]&&tag[solid[i+2]*4+2])coat.insert(coat.end(),{solid[i],solid[i+1],solid[i+2]});
 }
 // The coat gets shorter next to anything bare (eyes, collar, toes), so that no
 // hair grows over his eyes, and around the mouth, so that a smile shows.
 void thin(){
  State s;s.reduced=true;s.rotation=0;mesh.pose(s);move();
  const int count=int(tag.size()/4);std::vector<V> at(count),bare,mouth;
  for(int i=0;i<count;++i){at[i]=apply(bones[tag[i*4]],V{float(pos[i*4]),float(pos[i*4+1]),float(pos[i*4+2])}*(1/16384.f));if(!tag[i*4+2]&&i<foldStart)bare.push_back(at[i]);}
  for(float smile=-1;smile<=1;smile+=.5f)for(int side:{-1,1})for(int i=0;i<=foldSteps;++i)mouth.push_back(apply(bones[trumbo_rig::b_head],Mesh::foldPoint(smile,float(i)/foldSteps,side).edge[0]*.01f));
  auto left=[](V a,V b){return a.x<b.x;};
  std::sort(bare.begin(),bare.end(),left);std::sort(mouth.begin(),mouth.end(),left);
  auto nearest=[&](const std::vector<V>& to,V p,float reach){
   float d=reach*reach;
   for(auto v=std::lower_bound(to.begin(),to.end(),V{p.x-reach,0,0},left);v!=to.end()&&v->x<p.x+reach;++v){const V e=*v-p;d=std::min(d,dot(e,e));}
   return std::sqrt(d)/reach;
  };
  for(int i=0;i<count;++i)if(auto& fur=tag[i*4+2])
   fur=uint8_t(std::max(1.f,fur*(.18f+.82f*ease(nearest(bare,at[i],.13f)))*(tag[i*4]==trumbo_rig::b_head?.3f+.7f*ease(nearest(mouth,at[i],.07f)):1.f)));
 }
};
}
