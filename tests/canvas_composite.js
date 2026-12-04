/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
 const ops=['source-over','source-in','source-out','source-atop','destination-over','destination-in','destination-out','destination-atop','lighter','copy','xor','multiply','screen'];
 const result={errors:[],cases:[],observations:[]};
 const scene=(name,draw,opaque=false)=>{const c=document.createElement('canvas');c.width=c.height=8;const g=c.getContext('2d',{alpha:!opaque});
  draw(g);result.cases.push({name,width:8,height:8,pixels:Array.from(g.getImageData(0,0,8,8).data)});return g;};
 const check=(v,n)=>{if(!v)result.errors.push(n);};
 const base=g=>{g.fillStyle='rgba(210,80,30,.6)';g.fillRect(0,0,6,6);};
 try{
  for(const opaque of [false,true])for(const op of ops)scene((opaque?'opaque ':'alpha ')+op,g=>{
   base(g);g.globalCompositeOperation=op;check(g.globalCompositeOperation===op,'accept '+op);g.globalAlpha=.7;g.fillStyle='rgba(40,150,220,.5)';g.fillRect(2,2,6,6);
  },opaque);
  for(const op of ['copy','source-in','destination-in','destination-out','multiply'])for(const fractional of [false,true])scene('clip '+op+' '+fractional,g=>{
   g.fillStyle='red';g.fillRect(0,0,8,8);g.beginPath();g.rect(fractional?1.5:1,fractional?1.5:1,5,5);g.clip();
   g.globalCompositeOperation=op;g.fillStyle='rgba(0,0,255,.5)';g.fillRect(3,0,5,8);
  });
  for(const type of ['image','pattern','no-repeat','gradient'])scene(type+' copy',g=>{
   base(g);g.globalCompositeOperation='copy';const c=document.createElement('canvas');c.width=c.height=3;const t=c.getContext('2d');t.fillStyle='rgba(0,0,255,.5)';t.fillRect(0,0,3,3);
   if(type==='image')g.drawImage(c,2,2);
   else if(type==='gradient'){const p=g.createLinearGradient(0,0,8,0);p.addColorStop(0,'rgba(0,0,255,.5)');p.addColorStop(1,'rgba(0,0,255,.5)');g.fillStyle=p;g.fillRect(2,2,6,6);}
   else{g.fillStyle=g.createPattern(c,type==='pattern'?'repeat':'no-repeat');g.fillRect(0,0,8,8);}
  });
  scene('batch ordering',g=>{g.fillStyle='red';g.fillRect(0,0,8,8);g.save();g.globalCompositeOperation='copy';g.fillStyle='blue';g.fillRect(0,0,4,8);g.restore();g.fillStyle='green';g.fillRect(4,0,4,8);});
  scene('self copy',g=>{g.fillStyle='red';g.fillRect(0,0,4,8);g.fillStyle='blue';g.fillRect(4,0,4,8);g.globalCompositeOperation='copy';g.drawImage(g.canvas,2,0);});
  scene('clear ignores mode',g=>{base(g);g.globalCompositeOperation='destination-over';g.clearRect(2,2,2,2);});
  scene('put ignores mode',g=>{base(g);g.globalCompositeOperation='destination-out';const p=new ImageData(new Uint8ClampedArray([20,50,80,255]),1,1);g.putImageData(p,0,0);});
  scene('empty source no context',g=>{base(g);g.globalCompositeOperation='copy';const c=document.createElement('canvas');c.width=c.height=3;g.drawImage(c,0,0);});
  scene('singular pattern then normal',g=>{base(g);const c=document.createElement('canvas');c.width=c.height=2;c.getContext('2d').fillRect(0,0,2,2);const p=g.createPattern(c,'repeat');p.setTransform({a:0,d:0});g.fillStyle=p;g.globalCompositeOperation='copy';g.fillRect(0,0,8,8);g.globalCompositeOperation='source-over';g.fillStyle='red';g.fillRect(6,6,2,2);});
  for(const mask of [false,true])for(const shape of ['triangle','circle','nested'])scene((mask?'mask ':'complex clip ')+shape,g=>{
   if(!mask){g.fillStyle='red';g.fillRect(0,0,8,8);}g.beginPath();
   if(shape==='circle')g.arc(4,4,3,0,2*Math.PI);else{g.moveTo(1,1);g.lineTo(7,1);g.lineTo(1,7);g.closePath();}g.clip();
   if(shape==='nested'){g.beginPath();g.rect(2,2,4,4);g.clip();}
   if(mask){g.fillStyle='white';g.fillRect(0,0,8,8);}else{g.globalCompositeOperation='copy';g.fillStyle='rgba(0,0,255,.5)';g.fillRect(3,0,5,8);}
  });
  const g=document.createElement('canvas').getContext('2d');check(g.globalCompositeOperation==='source-over','default');g.globalCompositeOperation='copy';
  for(const invalid of ['COPY',' copy','unknown',null,undefined,3]){g.globalCompositeOperation=invalid;check(g.globalCompositeOperation==='copy','invalid ignored');}
  g.save();g.globalCompositeOperation='xor';g.restore();check(g.globalCompositeOperation==='copy','restore');g.reset();check(g.globalCompositeOperation==='source-over','reset');
  g.globalCompositeOperation='copy';g.canvas.width=1;check(g.globalCompositeOperation==='source-over','resize');
  let calls=0;g.globalCompositeOperation={toString(){calls++;return 'multiply';}};check(calls===1&&g.globalCompositeOperation==='multiply','conversion once');
  let error;try{g.globalCompositeOperation=Symbol();}catch(e){error=e.name;}check(error==='TypeError','symbol');
  g.globalCompositeOperation='overlay';result.observations.push({name:'optional overlay',actual:g.globalCompositeOperation});
 }catch(e){result.errors.push(e.name+': '+e.message);}
 globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})();
