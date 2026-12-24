// Bubo: independent procedural geometry for the shared WebGL2 shell renderer.
((root)=>{
const TAU=2*Math.PI, clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
const colors=[[.29,.105,.48],[.43,.19,.65],[.92,.84,.67],[.16,.055,.24],[.35,.14,.53],[.98,.95,.86],[.48,.14,.74],[.025,.012,.045],[.23,.08,.33],[.35,.13,.55],[.12,.025,.13],[.62,.31,.83]];
const tips=colors.map((c,i)=>i===0||i===1||i===9?c.map((v,j)=>Math.min(1,v*1.35+[.13,.07,.18][j])):c);
function geometry(){
 const p=[],n=[],tag=[],solid=[],coat=[];
 function surface(b,c,f,fn,rows=20,cols=40){
  const start=p.length/4;
  for(let i=0;i<=rows;i++)for(let j=0;j<=cols;j++){
   const [v,nm]=fn(i/rows,j/cols);
   p.push(...v.map(x=>Math.round(x*16384)),0);n.push(...nm.map(x=>Math.round(x*127)),110);tag.push(b,c,Math.round(f*255),100);
  }
  for(let i=0;i<rows;i++)for(let j=0;j<cols;j++){
   const a=start+i*(cols+1)+j,d=a+cols+1;
   const tri=[a,d,a+1,a+1,d,d+1];solid.push(...tri);if(f)coat.push(...tri);
  }
 }
 function egg(b,c,f,x,y,z,rx,ry,rz,pear=0){
  surface(b,c,f,(u,v)=>{
   const t=u*Math.PI,q=v*TAU,st=Math.sin(t),ct=Math.cos(t),s=1-pear*ct;
   const a=[st*Math.cos(q),ct,st*Math.sin(q)];
   const normal=[a[0]/rx,a[1]/ry,a[2]/rz],l=Math.hypot(...normal)||1;
   return [[x+a[0]*rx*s,y+a[1]*ry,z+a[2]*rz*s],normal.map(k=>k/l)];
  });
 }
 // Local origins for limbs; body, eye and horns are one upper-body assembly.
 egg(0,0,1,0,.04,0,.52,.79,.40,.15);
 egg(1,0,.91,0,-.17,0,.15,.29,.17);
 egg(2,0,.91,0,-.17,0,.15,.29,.17);
 egg(3,9,.55,0,0,.07,.20,.13,.23);
 egg(4,9,.55,0,0,.07,.20,.13,.23);
 egg(0,3,0,0,.32,.346,.322,.302,.10);
 egg(5,5,0,0,0,0,.29,.267,.145);
 egg(6,6,0,0,0,0,.197,.194,.068);
 egg(6,7,0,0,0,.056,.132,.135,.035);
 egg(6,5,0,-.05,.062,.085,.035,.033,.012);
 // upper and lower eyelids close by scaling the visible eye and iris.
 egg(0,3,0,0,-.048,.405,.225,.055,.027);
 egg(7,10,0,0,0,0,.18,.063,.034);
 // Smooth tapered curved horns, no fur.
 for(const side of [-1,1])surface(0,2,0,(u,v)=>{
  const q=v*TAU,r=.116*Math.pow(1-u,.8)+.001;
  const x=side*(.35+.16*Math.sin(u*Math.PI*.77)),y=.61+.34*u,z=-.025;
  return [[x+r*Math.cos(q),y,z+r*Math.sin(q)],[Math.cos(q),.17,Math.sin(q)].map(k=>k/Math.sqrt(1.0289))];
 },20,24);
 return {name:"Bubo",bones:8,earBones:[-1,-1,-1,-1],centre:.06,floor:-.85,pos:Int16Array.from(p),nor:Int8Array.from(n),tag:Uint8Array.from(tag),solid:Uint16Array.from(solid),coat:Uint16Array.from(coat),palette:()=>colors.flat(),tips:()=>tips.flat()};
}
function pose(view,state={}){
 const t=view.reduced?0:view.time||0,p=Number(view.preview)||0,m=Number(view.movement)||0;
 const mode=String(state.mode||"").toLowerCase(),mood=String(state.mood||"").toLowerCase();
 const kind=p?["","listening","thinking","speaking","sleepy","happy","excited","surprised","sad","curious","caring","singing"][p]:state.speaking?"speaking":state.listening?"listening":/listen|capture/.test(mode)?"listening":/think|wait/.test(mode)?"thinking":/speak|talk/.test(mode)?"speaking":/sleep/.test(mode)?"sleepy":mood;
 const sin=(f)=>view.reduced?0:Math.sin(t*f), pulse=(f)=>view.reduced?0:(1-Math.cos(t*f))/2;
 let lift=0,stretch=1,tilt=.025*sin(2),lean=0,left=-.18,right=.18,gx=0,gy=0,eye=1,mouth=.35,step=0,armsUp=0;
 if(kind==="listening"){lean=.035;eye=1.06;tilt=.10;}
 if(kind==="thinking"){gx=.045;gy=.035;tilt=-.12;left=-1.9;armsUp=.13;}
 if(kind==="speaking"){mouth=.55+.45*pulse(20);left=-.65-.32*sin(5);right=.6-.28*sin(4);}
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
 if(!view.reduced&&kind!=="sleepy"){const b=Math.abs((t%5.4)-5.15);if(b<.12)eye*=.06+.94*b/.12;}
 return {lift,stretch,tilt,lean,left,right,gx,gy,eye:clamp(eye,.03,1.15),mouth,step,armsUp,kind,breath:1+.012*sin(2.1)};
}
function matrices(m,v){
 const {lift,stretch,tilt,lean,left,right,gx,gy,eye,mouth,step,armsUp,breath}=v;
 const c=Math.cos(tilt),s=Math.sin(tilt);
 function mat(b,x,y,z,a=0,sx=1,sy=1,sz=1,parent=true){
  const q=a+(parent?tilt:0),C=Math.cos(q),S=Math.sin(q);
  const X=parent?x*c-y*s:x,Y=parent?x*s+y*c:y;
  m.set([C*sx,S*sx,0,-S*sy,C*sy,0,0,0,sz,X,Y+lift,z+lean],b*12);
 }
 mat(0,0,0,0,0,breath,stretch,breath);
 mat(1,-.44,.08+armsUp,.025,left);mat(2,.44,.08+armsUp,.025,right);
 mat(3,-.23,-.72+Math.max(0,step),0,-step,1,1,1,false);
 mat(4,.23,-.72+Math.max(0,-step),0,step,1,1,1,false);
 mat(5,0,.32,.402,0,1,eye,1);
 mat(6,gx,.32+gy,.527,0,1,eye,1);
 mat(7,0,-.048,.431,0,1,mouth,1);
}
class BuboFur{
 constructor(canvas=document.createElement("canvas")){this.canvas=canvas;this.renderer=new root.FurRenderer(canvas);this.renderer.zoom=.43;this.model=this.renderer.load(geometry());this.pace=new root.TrumboFur.Pace();this.state={rotation:0,tilt:.07,time:0,dt:.033,puff:0,droop:0,ripple:0,tremble:0,ground:[.82,.77,.80]};this.last=0;this.petted=0;canvas.addEventListener("webglcontextlost",()=>{this.broken=true;});}
 draw(view,now,live={}){
  if(this.broken)throw Error("Bubo GPU context lost");
  this.pace.tick(now);const [detail,pixels]=root.TrumboFur.STEPS[this.pace.step],size=Math.round((view.quality?1080:720)*pixels);
  if(this.canvas.width!==size)this.canvas.width=this.canvas.height=size;
  const s=this.state,v=pose(view,live);matrices(this.model.matrices,v);
  s.dt=this.last?Math.min(.1,(now-this.last)/1000):.033;this.last=now;s.rotation=view.rotation||0;s.time=view.reduced?0:view.time;s.puff=v.kind==="surprised"?.55:0;s.droop=v.kind==="sad"?.55:0;s.ripple=view.reduced?0:Math.max(0,1-(now-this.petted)/800)*.35;
  const base=root.TrumboFur.COATS[view.material]||root.TrumboFur.COATS[1];
  const coat=view.material===1?{...base,length:.19,curl:.34,clump:.55,lean:.72}:base;
  this.renderer.relax(this.model,s.dt,7);this.renderer.draw(this.model,{...coat,layers:view.material===2?0:Math.max(6,Math.round(coat.layers*detail))},s);return this.canvas;
 }
 pick(x,y){return this.renderer.pick(this.model,x,y,this.state);}
 stroke(from,to,now){const d=to.at.map((x,i)=>x-from.at[i]),n=Math.hypot(...d);if(n<.012)return false;this.renderer.stroke(this.model,to.at,d.map(x=>x/n),.24);this.petted=now;return true;}
}
Object.assign(BuboFur,{geometry,pose,matrices});root.BuboFur=BuboFur;
})(globalThis);
