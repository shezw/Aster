/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(async()=>{
 const result={errors:[],cases:[],observations:[]};let c,g;
 const check=(ok,name)=>{if(!ok)result.errors.push(name);};
 const load=(name,image=new Image(),failure=false)=>new Promise((resolve,reject)=>{
  image.onload=()=>failure?reject(Error('unexpected load '+name)):resolve(image);
  image.onerror=()=>failure?resolve(image):reject(Error('load failed '+name));image.src=name;
 });
 function scene(name,draw){
  if(c)c.remove();c=document.createElement('canvas');c.width=64;c.height=48;document.body.appendChild(c);g=c.getContext('2d');g.imageSmoothingEnabled=false;
  draw();let pixels;
  try{pixels=g.getImageData(0,0,64,48).data;}catch(e){result.cases.push({name,error:e.name});return null;}
  result.cases.push({name,rgba:Array.from(pixels,v=>v.toString(16).padStart(2,'0')).join('')});return pixels;
 }
 function fill(image,mode='repeat'){g.fillStyle=g.createPattern(image,mode);g.fillRect(0,0,64,48);}
 try{
  scene('unloaded source',()=>check(g.createPattern(new Image(),'repeat')===null,'unloaded returns null'));
  const image=await load('quadrants.png');image.width=40;image.height=40;image.style.width='80px';
  const png=scene('PNG natural size repeated',()=>fill(image));
  check(png[0]===255&&png[4*4+1]===255&&png[8*4]===255,'pattern ignores CSS/image width');
  const baseline=await load('baseline.jpg'),progressive=await load('progressive.jpg'),oracle=await load('jpeg-oracle.png');
  const expected=scene('JPEG PNG oracle repeated',()=>fill(oracle));
  for(const [name,jpeg] of [['baseline JPEG repeated',baseline],['progressive JPEG repeated',progressive]]){
   const actual=scene(name,()=>fill(jpeg));check(actual.every((v,i)=>Math.abs(v-expected[i])<=3),name+' decoder tolerance');
  }
  let saved;
  scene('source before replacement',()=>{saved=g.createPattern(image,'repeat');g.fillStyle=saved;g.fillRect(0,0,64,48);});
  await load('blue.png',image);
  scene('pattern retains original PNG',()=>{g.fillStyle=saved;g.fillRect(0,0,64,48);});
  scene('new pattern sees replacement',()=>fill(image));
  for(const name of ['broken.png','missing.png']){
   const broken=await load(name,new Image(),true);
   scene('broken source '+name,()=>{let error='none';try{g.createPattern(broken,'repeat');}catch(e){error=e.name;}check(error==='InvalidStateError',name+' '+error);});
  }
  if(globalThis.__canvasSVG!==false){
   const fixed=await load('fixed.svg'),ratio=await load('ratio.svg'),fractional=await load('fractional.svg');
   scene('SVG intrinsic tile',()=>fill(fixed));
   scene('SVG transformed tile',()=>{const p=g.createPattern(fixed,'repeat');p.setTransform({a:4,d:4});g.fillStyle=p;g.fillRect(0,0,64,48);});
   scene('SVG ratio concrete size',()=>fill(ratio));
   scene('SVG fractional tile',()=>fill(fractional));
   scene('SVG pattern before replacement',()=>{saved=g.createPattern(fixed,'repeat');g.fillStyle=saved;g.fillRect(0,0,64,48);});
   await load('blue.png',fixed);
   scene('pattern retains original SVG',()=>{g.fillStyle=saved;g.fillRect(0,0,64,48);});
  }
 }catch(e){result.errors.push(e.name+': '+e.message);}
 if(c)c.remove();globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
