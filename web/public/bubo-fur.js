// Bubo: independent procedural geometry for the shared WebGL2 shell renderer.
((root)=>{
const TAU=2*Math.PI, clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
const colors=[[.33,.18,.48],[.39,.23,.55],[.92,.84,.67],[.16,.055,.24],[.35,.14,.53],[.98,.95,.86],[.44,.22,.68],[.025,.012,.045],[.23,.08,.33],[.36,.21,.51],[.12,.025,.13],[.62,.31,.83]];
const tips=colors.map((c,i)=>i===0||i===1||i===9?c.map((v,j)=>Math.min(1,v*1.22+[.12,.085,.13][j])):c);
function geometry(){
 const p=[],n=[],tag=[],solid=[],coat=[];
 function surface(b,c,f,fn,rows=20,cols=40,reverse=false){
  const start=p.length/4;
  for(let i=0;i<=rows;i++)for(let j=0;j<=cols;j++){
   const [v,nm]=fn(i/rows,j/cols);
   p.push(...v.map(x=>Math.round(x*16384)),0);n.push(...nm.map(x=>Math.round(x*127)),110);tag.push(b,typeof c==='function'?c(i/rows,j/cols):c,Math.round((typeof f==='function'?f(v):f)*255),100);
  }
  for(let i=0;i<rows;i++)for(let j=0;j<cols;j++){
   const a=start+i*(cols+1)+j,d=a+cols+1;
   const tri=reverse?[a,a+1,d,a+1,d+1,d]:[a,d,a+1,a+1,d,d+1];solid.push(...tri);if(f)coat.push(...tri);
  }
 }
 function egg(b,c,f,x,y,z,rx,ry,rz,pear=0){
  surface(b,c,f,(u,v)=>{
   const t=u*Math.PI,q=v*TAU,st=Math.sin(t),ct=Math.cos(t),s=1-pear*ct;
   const a=[st*Math.cos(q),ct,st*Math.sin(q)];
   const normal=[a[0]/rx,a[1]/ry,a[2]/rz],l=Math.hypot(...normal)||1;
   return [[x+a[0]*rx*s,y+a[1]*ry,z+a[2]*rz*s],normal.map(k=>k/l)];
  },24,48,true);
 }
 // Local origins for limbs; body, eye and horns are one upper-body assembly.
 egg(0,0,v=>v[2]<.16?1:Math.max(.065,Math.min(1,.10+(Math.hypot(v[0]/.37,(v[1]-.30)/.34)-.70)*2.6,.20+(Math.abs(v[1]-(-.075+.12*(v[0]/.24)**2))/.15)*.65)),0,.04,0,.57,.79,.43,.12);
 egg(1,0,.78,0,-.15,0,.17,.30,.19);
 egg(2,0,.78,0,-.15,0,.17,.30,.19);
 egg(3,9,.30,0,0,.055,.17,.115,.18);
 egg(4,9,.30,0,0,.055,.17,.115,.18);
 egg(0,1,.22,0,.32,.337,.323,.300,.096);
 egg(5,5,0,0,0,0,.284,.266,.112);
 // Shallow iris dome with deterministic radial pigment and a dark limbal ring.
 surface(6,(u,v)=>u>.94?8:u<.72?6:(Math.sin(v*TAU*47+u*9)+.55*Math.sin(v*TAU*83-u*17)>.25?11:6),0,(u,v)=>{
  const q=v*TAU,r=.203*u,z=.041*Math.sqrt(Math.max(0,1-u*u));
  return [[r*Math.cos(q),r*.985*Math.sin(q),z],[.20*u*Math.cos(q),.20*u*Math.sin(q),Math.sqrt(1-.04*u*u)]];
 },22,192,false);
 // Two deformable eyelid caps share the spherical contour of the fixed eye.
 // Their vertices are updated from the aperture each frame, not scaled with the iris.
 const lidStart=p.length/4;
 for(const side of [1,-1])surface(5,1,.065,(u,v)=>{
  const a=(v-.5)*Math.PI, x=.286*Math.sin(a), ry=.268*Math.cos(a);
  const y=side*ry*(.98+.02*u),z=.116*Math.sqrt(Math.max(0,1-(x/.286)**2-(y/.268)**2))+.007;
  return [[x,y,z],[x/.286,y/.268,.4]];
 },12,48,side>0);
 const lidCount=p.length/4-lidStart;
 egg(6,7,0,0,0,.029,.139,.140,.018);
 egg(6,5,0,-.05,.062,.043,.026,.026,.007);
 // upper and lower eyelids close by scaling the visible eye and iris.
 // Curved smile, a tubular arc conforming to the face.
 surface(0,3,0,(u,v)=>{const x=(u-.5)*.48,y=-.075+.12*(2*u-1)**2,q=v*TAU,r=.009+.006*Math.sin(Math.PI*u);return [[x,y+r*Math.cos(q),.467-.30*x*x+r*Math.sin(q)],[0,Math.cos(q),Math.sin(q)]];},32,12,true);
 egg(7,10,0,0,0,0,.115,.056,.013);
 // Smooth tapered curved horns, no fur.
 for(const side of [-1,1])surface(0,2,0,(u,v)=>{
  const q=v*TAU,r=.116*(1-u)*Math.sqrt(Math.min(1,(1-u)*12))+.021*Math.sin(Math.PI*u);
  const x=side*(.35+.16*Math.sin(u*Math.PI*.77)),y=.59+.32*u,z=-.025;
  return [[x+r*Math.cos(q),y,z+r*Math.sin(q)],[Math.cos(q),.17,Math.sin(q)].map(k=>k/Math.sqrt(1.0289))];
 },20,24);
 return {name:"Bubo",lidStart,lidCount,bones:8,earBones:[-1,-1,-1,-1],centre:.06,floor:-.85,pos:Int16Array.from(p),nor:Int8Array.from(n),tag:Uint8Array.from(tag),solid:Uint16Array.from(solid),coat:Uint16Array.from(coat),palette:()=>colors.flat(),tips:()=>tips.flat()};
}
function pose(view,state={}){
 const t=view.reduced?0:view.time||0,p=Number(view.preview)||0,m=Number(view.movement)||0;
 const mode=String(state.mode||"").toLowerCase(),mood=String(state.mood||"").toLowerCase();
 const kind=p?["","listening","thinking","speaking","sleepy","happy","excited","surprised","sad","curious","caring","singing"][p]:Number(state.songBeat)>=0?"singing":state.speaking?"speaking":state.listening?"listening":/listen|capture/.test(mode)?"listening":/think|wait/.test(mode)?"thinking":/speak|talk/.test(mode)?"speaking":/sleep|rest/.test(mode)?"sleepy":mood;
 const sin=(f)=>view.reduced?0:Math.sin(t*f), pulse=(f)=>view.reduced?0:(1-Math.cos(t*f))/2;
 let lift=0,stretch=1,tilt=.025*sin(2),lean=0,left=-.18,right=.18,gx=0,gy=0,eye=1,mouth=.045,step=0,armsUp=0;
 if(kind==="listening"){lean=.035;eye=1.06;tilt=.10;}
 if(kind==="thinking"){gx=.045;gy=.035;tilt=-.12;left=-1.9;armsUp=.13;}
 if(kind==="speaking"){mouth=!p&&Number.isFinite(state.mouthOpen)?Math.max(.045,clamp(state.mouthOpen,0,1)): .55+.45*pulse(20);left=-.65-.32*sin(5);right=.6-.28*sin(4);}
 if(kind==="sleepy"||kind==="sleep"){eye=.18+.12*pulse(1);tilt=.10;stretch=.95;gy=-.025;}
 if(kind==="happy"){left=-.65;right=.65;tilt=.10*sin(4);}
 if(kind==="excited"){lift=.23*pulse(8);left=-2.1;right=2.1;eye=1.07;}
 if(kind==="surprised"){eye=1.14;mouth=1.2;left=-1.2;right=1.2;lean=-.06;}
 if(kind==="sad"){eye=.72;gy=-.035;stretch=.94;left=0;right=0;}
 if(kind==="curious"){tilt=.19;gx=.045*sin(2);lean=.04;}
 if(kind==="caring"){left=-.9;right=.9;lean=.05;eye=.83;}
 if(kind==="singing"){mouth=.5+.6*pulse(12);tilt=.13*sin(4);left=-1.1-.5*sin(4);right=1.1-.5*sin(4);}
 if(m===1){stretch=1.08;lift=.045;}
 if(m===2){left=-2.2-.45*sin(9);}
 if(m===3){left=-1.4-.5*sin(5);right=1.4-.5*sin(5);}
 if(m===4){const j=pulse(5);lift=.37*Math.max(0,(j-.35)/.65);stretch=1-.13*(1-j)+.05*j;left=-.6-1.3*j;right=.6+1.3*j;}
 if(m===5){mouth=1.35;stretch=1.06;left=-1.25;right=1.25;}
 if(m===6){step=.09*sin(6);tilt=.15*sin(6);left=-.8-.6*sin(6);right=.8-.6*sin(6);}
 if(m===7){tilt=.23*sin(4);gx=.035*sin(4);}
 if(m===8){left=-2.05;right=2.05;armsUp=.23;eye=.3+.7*pulse(3);}
 if(!view.reduced&&!p&&!m){
 const bit=String(state.bit||"").toLowerCase(),phase=clamp(Number(state.bitPhase)||0,0,1),e=Math.sin(Math.PI*phase),wave=Math.sin(TAU*phase*3);
 if(bit==="giggle"){mouth=.65*e;tilt+=.10*e*wave;eye*=1-.4*e;}
 if(bit==="yawn"){mouth=1.4*e;eye*=1-.9*e;stretch+=.07*e;}
 if(bit==="look_around"){gx+=.08*e*wave;tilt+=.15*e*wave;}
 if(bit==="wiggle"){left-=e;right+=e;tilt+=.16*e*wave;}
 if(bit==="sigh"){stretch-=.09*e;eye*=1-.45*e;mouth=.5*e;}
 if(bit==="startle"){lift+=.12*e;mouth=.9*e;left-=e;right+=e;}
 if(bit==="dizzy"){tilt+=.2*e*wave;gx+=.06*e*wave;gy+=.04*e*Math.cos(TAU*phase*3);}
 if(bit==="double_blink")eye*=1-.95*Math.abs(Math.sin(TAU*phase));
 }
 if(!view.reduced&&kind!=="sleepy"){const b=Math.abs((t%5.4)-5.15);if(b<.12)eye*=.06+.94*b/.12;}
 return {lift,stretch,tilt,lean,left,right,gx,gy,eye:clamp(eye,.03,1.15),mouth,step,armsUp,peek:m===8?(view.reduced?1:.5+.5*Math.sin(t*3)):0,kind,breath:1+.012*sin(2.1)};
}
function matrices(m,v){
 const {lift,stretch,tilt,lean,left,right,gx,gy,eye,mouth,step,armsUp,breath,peek}=v;
 const c=Math.cos(tilt),s=Math.sin(tilt);
 function mat(b,x,y,z,a=0,sx=1,sy=1,sz=1,parent=true){
  const q=a+(parent?tilt:0),C=Math.cos(q),S=Math.sin(q);
  const X=parent?x*breath*c-y*stretch*s:x,Y=parent?x*breath*s+y*stretch*c:y;
  m.set([C*sx,S*sx,0,-S*sy,C*sy,0,0,0,sz,X,Y+lift,z+lean],b*12);
 }
 mat(0,0,0,0,0,breath,stretch,breath);
 const mix=(a,b,w)=>a+(b-a)*w;
 mat(1,mix(-.44,-.28,peek),mix(.08+armsUp,.19,peek),mix(.025,.52,peek),mix(left,2.55,peek));mat(2,mix(.44,.28,peek),mix(.08+armsUp,.19,peek),mix(.025,.52,peek),mix(right,-2.55,peek));
 mat(3,-.205,-.735+Math.max(0,step),0,-step,1,1,1,false);
 mat(4,.205,-.735+Math.max(0,-step),0,step,1,1,1,false);
 mat(5,0,.32,.41);
 mat(6,gx,.32+gy,.509);
 mat(7,0,-.075,.464,0,1,mouth,1);
}
function eyelids(m,eye){
 const open=clamp(eye,0,1), shut=1-open;
 let at=m.lidStart;
 for(const side of [1,-1])for(let i=0;i<=12;i++)for(let j=0;j<=48;j++,at++){
  const a=(j/48-.5)*Math.PI,x=.286*Math.sin(a),ry=.268*Math.cos(a);
  // Upper lid travels 75% of the aperture; lower lid rises the other 25%.
  const edge=side===1?1-1.5*shut:-1+.5*shut;
  const y=ry*(edge+(side-edge)*i/12);
  const z=.158*Math.sqrt(Math.max(0,1-(x/.286)**2-(y/.268)**2))+.012;
  const k=at*4,n=[x/.286,y/.268,(z-.012)/.158],len=Math.hypot(...n)||1;
  m.pos[k]=Math.round(x*16384);m.pos[k+1]=Math.round(y*16384);m.pos[k+2]=Math.round(z*16384);
  for(let q=0;q<3;q++)m.nor[k+q]=Math.round(n[q]/len*127);
 }
}
class BuboFur{
 constructor(canvas=document.createElement("canvas")){this.canvas=canvas;this.renderer=new root.FurRenderer(canvas);this.renderer.zoom=.39;this.model=this.renderer.load(geometry());this.pace=new root.TrumboFur.Pace();this.state={rotation:0,tilt:.07,time:0,dt:.033,puff:0,droop:0,ripple:0,tremble:0,ground:[.82,.77,.80]};this.last=0;this.petted=-10000;canvas.addEventListener("webglcontextlost",()=>{this.broken=true;});}
 draw(view,now,live={}){
  if(this.broken)throw Error("Bubo GPU context lost");
  this.pace.tick(now);const [detail,pixels]=root.TrumboFur.STEPS[this.pace.step],size=Math.round((view.quality?1080:720)*pixels);
  if(this.canvas.width!==size)this.canvas.width=this.canvas.height=size;
  const s=this.state,v=pose(view,live);const dt=this.last?Math.min(.1,(now-this.last)/1000):.033;
  const target=new Float32Array(this.model.bones*12);matrices(target,v);const blend=!this.last||view.reduced?1:1-Math.exp(-dt*14);for(let i=0;i<target.length;i++)this.model.matrices[i]+=(target[i]-this.model.matrices[i])*blend;
  this.aperture=this.aperture===undefined||view.reduced?v.eye:this.aperture+(v.eye-this.aperture)*(1-Math.exp(-dt*30));
  eyelids(this.model,this.aperture);this.renderer.reshape(this.model,this.model.lidStart,this.model.lidCount);
  s.dt=dt;this.last=now;s.rotation=view.rotation||0;s.time=view.reduced?0:view.time;s.puff=v.kind==="surprised"?.55:0;s.droop=v.kind==="sad"?.55:0;s.ripple=view.reduced?0:Math.max(0,1-(now-this.petted)/800)*.35;
  const base=root.TrumboFur.COATS[view.material]||root.TrumboFur.COATS[1];
  const coat=view.material===1?{...base,length:.225,curl:.30,clump:.43,lean:1.16,thickness:.64,density:90,layers:52,soft:.37,wave:.80,shine:.10,glow:.22}:base;
  this.renderer.relax(this.model,s.dt,7);this.renderer.draw(this.model,{...coat,layers:view.material===2?0:Math.max(6,Math.round(coat.layers*detail))},s);return this.canvas;
 }
 pick(x,y){return this.renderer.pick(this.model,x,y,this.state);}
 stroke(from,to,now){const d=to.at.map((x,i)=>x-from.at[i]),n=Math.hypot(...d);if(n<.012)return false;this.renderer.stroke(this.model,to.at,d.map(x=>x/n),.24);this.petted=now;return true;}
}
// The fallback deliberately remains Bubo, even without WebGL.
function fallback(ctx,w,h,view,live){
 const v=pose(view,live);ctx.save();ctx.setTransform(w/240,0,0,h/240,0,0);ctx.fillStyle="#d5cbd5";ctx.fillRect(0,0,240,240);ctx.translate(120,126-v.lift*65);ctx.rotate(-v.tilt);
 const egg=(x,y,rx,ry,color)=>{ctx.beginPath();ctx.ellipse(x,y,rx,ry,0,0,TAU);ctx.fillStyle=color;ctx.fill();};
 for(const side of [-1,1]){ctx.save();ctx.translate(side*45,3);ctx.rotate(side<0?-v.left:-v.right);egg(0,20,17,29,"#7540a7");ctx.restore();egg(side*24,70,21,13,"#694096");egg(side*35,-72,12,24,"#eee0bd");}
 const g=ctx.createRadialGradient(-23,-35,5,0,0,85);g.addColorStop(0,"#ac77dc");g.addColorStop(1,"#542880");egg(0,0,57,80,g);
 egg(0,-29,32,29,"#623690");egg(0,-29,28,25*v.eye,"#fff4df");egg(v.gx*80,-29-v.gy*80,19,19*v.eye,"#9148d2");egg(v.gx*80,-29-v.gy*80,12,13*v.eye,"#170d23");egg(-5+v.gx*80,-35-v.gy*80,3,3*v.eye,"white");
 ctx.beginPath();ctx.moveTo(-22,0);ctx.quadraticCurveTo(0,22,22,0);ctx.lineWidth=3;ctx.lineCap="round";ctx.strokeStyle="#39164d";ctx.stroke();if(v.mouth>.2)egg(0,10,13,7*v.mouth,"#39164d");ctx.restore();
}
Object.assign(BuboFur,{geometry,pose,matrices,eyelids,fallback});root.BuboFur=BuboFur;
})(globalThis);
