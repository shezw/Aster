/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
 const result={errors:[],cases:[],observations:[]};
 const check=(ok,name)=>{if(!ok)result.errors.push(name);};
 const canvas=options=>{const c=document.createElement('canvas');c.width=c.height=4;return [c,c.getContext('2d',options)];};
 const record=(name,g,x=0,y=0,w=4,h=4)=>{const pixels=Array.from(g.getImageData(x,y,w,h).data);result.cases.push({name,width:w,height:h,pixels});return pixels;};
 const all=(pixels,color)=>pixels.every((v,i)=>v===color[i%4]);
 const throws=(fn,name)=>{let e='none';try{fn();}catch(x){e=x.name;}check(e==='TypeError',name+': '+e);};
 try{
  let [c,g]=canvas({alpha:false,willReadFrequently:true});
  check(all(record('opaque initial',g),[0,0,0,255]),'opaque initial');
  check(g.getContextAttributes().alpha===false&&g.getContextAttributes().willReadFrequently===true,'attributes');
  let a=g.getContextAttributes();a.alpha=true;a.toneMapping&&(a.toneMapping.mode='extended');check(!g.getContextAttributes().alpha,'attributes copy');
  record('outside opaque',g,-1,-1,6,6);
  g.fillStyle='rgba(255,255,255,0.5)';g.fillRect(0,0,4,4);const grey=record('alpha source-over',g);
  check(grey.every((v,i)=>i%4===3?v===255:Math.abs(v-128)<=1),'source alpha honored');
  const bytes=new Uint8ClampedArray([251,30,91,0,41,209,88,1,7,57,191,127,31,61,91,255]);
  g.putImageData(new ImageData(bytes,4,1),0,0);const put=record('opaque put alpha ignored',g,0,0,4,1);
  check(put.every((v,i)=>v===(i%4===3?255:bytes[i])),'putImageData alpha ignored');
  g.clearRect(1,0,2,4);record('partial clear',g);
  g.save();g.beginPath();g.rect(.5,.5,2,2);g.clip();g.clearRect(0,0,4,4);record('fractional clipped clear',g);g.restore();
  g.reset();check(all(record('opaque reset',g),[0,0,0,255]),'opaque reset');
  check(!g.getContextAttributes().alpha&&g.getContextAttributes().willReadFrequently,'settings survive reset');
  g.fillStyle='red';g.fillRect(0,0,4,4);c.width=4;check(all(record('opaque resize',g),[0,0,0,255]),'opaque resize');
  try{check(c.getContext('2d',{get alpha(){throw Error('read reused option');}})===g,'existing identity');}
  catch(e){result.errors.push('existing identity: '+e.message);}
  const [destination,d]=canvas();d.drawImage(c,0,0);check(all(record('opaque blank image source',d),[0,0,0,255]),'opaque image source');
  const pattern=d.createPattern(c,'repeat');g.fillStyle='red';g.fillRect(0,0,4,4);
  d.clearRect(0,0,4,4);d.fillStyle=pattern;d.fillRect(0,0,4,4);check(all(record('opaque pattern snapshot',d),[0,0,0,255]),'opaque pattern snapshot');
  const [transparent,t]=canvas({alpha:true});check(all(record('transparent initial',t),[0,0,0,0]),'transparent default');
  g.drawImage(transparent,0,0);check(all(record('transparent onto opaque',g),[255,0,0,255]),'transparent source');
  g.globalAlpha=.5;g.drawImage(c,0,0);record('opaque self copy',g);
  for(const value of [true,1,'bad',Symbol(),1n])throws(()=>canvas(value),'dictionary '+typeof value);
  for(const [name,value] of [['colorSpace','bad'],['colorType','bad'],['toneMapping',1],['toneMapping',{mode:'bad'}]])
   throws(()=>canvas({[name]:value}),'invalid '+name);
  const unused=document.createElement('canvas');throws(()=>unused.getContext('2d',{colorSpace:'bad'}),'invalid first');
  check(unused.getContext('2d',{alpha:false}).getContextAttributes().alpha===false,'failed conversion created context');
  try{check(unused.getContext('bad',{get alpha(){throw Error('read unknown options');}})===null,'unknown context');}
  catch(e){result.errors.push('unknown context: '+e.message);}
  const order=[],options=new Proxy({toneMapping:new Proxy({}, {get(o,k){order.push('tone.'+String(k));return undefined;}})},
   {get(o,k){order.push(String(k));return o[k];}});canvas(options);result.observations.push({name:'dictionary order',order});
  for(const options of [undefined,null,{}, {alpha:0},{alpha:'false'}, {desynchronized:true}, {colorSpace:'display-p3'}, {colorType:'float16'}, {toneMapping:{mode:'extended'}}]){
   const [element,ctx]=canvas(options);result.observations.push({name:'settings',requested:options||null,actual:ctx?.getContextAttributes()});
  }
  const re=document.createElement('canvas');let inner;
  const outer=re.getContext('2d',{get alpha(){inner=re.getContext('2d',{alpha:false});return true;}});
  result.observations.push({name:'reentrant',same:inner===outer,current:re.getContext('2d')===outer,alpha:outer.getContextAttributes().alpha});
  throws(()=>g.getContextAttributes.call({}),'attributes brand');check(g.getContextAttributes.length===0,'attributes arity');
 }catch(e){result.errors.push(e.name+': '+e.message);}
 globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})();
