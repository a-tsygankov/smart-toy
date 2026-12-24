/* Browser-only companion art; no changes to toy brain or hardware. */
(function(root){
  const ids=['plush','robot','trumbo','bubo'];
  const key='toy.character.v1';
  function valid(id){return ids.includes(id)?id:'trumbo'}
  function load(storage){try{const saved=storage.getItem(key),id=valid(saved||'trumbo');if(saved&&saved!==id)storage.setItem(key,id);return id}catch{return 'trumbo'}}
  function save(storage,id){id=valid(id);try{storage.setItem(key,id)}catch{}return id}
  function draw(ctx,w,h,id,now,state={},reduced=false){
    const t=reduced?0:now/1000, mode=String(state.mode||'').toLowerCase();
    const listening=!!state.listening||/listen|capture/.test(mode), thinking=/think|wait/.test(mode);
    const speaking=!!state.speaking||/speak|talk/.test(mode);
    const blink=!reduced && t%5.7>5.49;
    const bob=reduced?0:Math.sin(t*2)*2;
    ctx.save();ctx.setTransform(w/240,0,0,h/240,0,0);
    function ellipse(x,y,rx,ry,fill){ctx.beginPath();ctx.ellipse(x,y,rx,ry,0,0,Math.PI*2);ctx.fillStyle=fill;ctx.fill()}
    function path(points,fill){ctx.beginPath();points.forEach(([x,y],i)=>i?ctx.lineTo(x,y):ctx.moveTo(x,y));ctx.closePath();ctx.fillStyle=fill;ctx.fill()}
    function rounded(x,y,w,h,r,fill){ctx.beginPath();ctx.roundRect(x,y,w,h,r);ctx.fillStyle=fill;ctx.fill()}
    const palettes={fox:['#ffe2b3','#e88b42','#fff1d4'],robot:['#dcebf8','#82b6d0','#eaf9ff'],owl:['#e8dfef','#a68ac2','#f6e6cc'],axolotl:['#fce0ed','#ec9bb9','#ffe8ef']};
    const [bg,body,cream]=palettes[id]||palettes.fox;
    ctx.fillStyle=bg;ctx.fillRect(0,0,240,240);
    ctx.translate(0,bob);
    const shade=ctx.createRadialGradient(92,67,6,120,118,115);shade.addColorStop(0,cream);shade.addColorStop(.65,body);shade.addColorStop(1,body);
    if(id==='fox'){
      path([[43,96],[36,27],[98,59]],body);path([[197,96],[204,27],[142,59]],body);
      path([[50,68],[48,44],[78,64]],'#9d554b');path([[190,68],[192,44],[162,64]],'#9d554b');
      ellipse(120,132,88,76,shade);ellipse(84,157,47,35,cream);ellipse(156,157,47,35,cream);
    }else if(id==='robot'){
      rounded(36,61,168,132,33,body);rounded(49,75,142,101,24,'#29445d');
      rounded(24,103,17,44,7,'#668ca5');rounded(199,103,17,44,7,'#668ca5');
      rounded(116,34,8,28,4,'#668ca5');ellipse(120,32,12,12,listening?'#65d99f':'#f4be62');
    }else if(id==='owl'){
      ellipse(120,132,87,90,shade);path([[44,85],[51,30],[95,66]],body);path([[196,85],[189,30],[145,66]],body);
      ellipse(83,120,40,44,cream);ellipse(157,120,40,44,cream);
      ellipse(120,176,52,28,cream);
    }else{
      for(const side of [-1,1])for(let i=0;i<3;i++){
        const x=120+side*(66+i*6),y=89+i*24;
        ctx.save();ctx.translate(x,y);ctx.rotate(side*(.55-i*.36+(reduced?0:Math.sin(t*3+i)*.10)));ellipse(side*21,0,34,12,'#d66b9c');ellipse(side*23,0,24,6,'#f5b5d4');ctx.restore();
      }
      ellipse(120,133,82,74,shade);
    }
    const eyeY=113, gaze=thinking?-7:0, eyeH=blink?2:listening?21:17;
    for(const x of [84,156]){
      ellipse(x,eyeY, id==='robot'?17:20,eyeH,id==='robot'?'#b8f5ed':'#fffdf8');
      if(!blink){ellipse(x+gaze,eyeY,10,Math.min(12,eyeH-2),'#243345');ellipse(x+gaze-3,eyeY-5,3.7,3.7,'white')}
    }
    if(id!=='robot'){ellipse(64,142,12,6,'#e9a0a5');ellipse(176,142,12,6,'#e9a0a5')}
    if(id==='fox')ellipse(120,145,12,7,'#503746');
    if(id==='owl')path([[108,142],[132,142],[120,154]],'#df9b47');
    const mouthY=id==='robot'?151:166;
    if(speaking){ellipse(120,mouthY,12+(reduced?0:Math.sin(t*17)*3),reduced?6:6+Math.abs(Math.sin(t*21))*9,id==='robot'?'#b8f5ed':'#6e3b51')}
    else{ctx.beginPath();ctx.arc(120,mouthY-6,13,.20,Math.PI-.20);ctx.strokeStyle=id==='robot'?'#b8f5ed':'#624456';ctx.lineWidth=3.5;ctx.lineCap='round';ctx.stroke()}
    if(listening||thinking){ellipse(120,217,5,5,listening?'#35866c':'#a87538')}
    ctx.restore();
  }
  const api={ids,valid,load,save,draw};
  root.ToyCharacters=api;
})(globalThis);
