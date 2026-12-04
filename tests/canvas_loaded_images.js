/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(async()=>{
 const result={errors:[],cases:[],observations:[]};let c,g;
 const check=(ok,name)=>{if(!ok)result.errors.push(name);};
 const throws=(name,fn,want)=>{let value='none';try{fn();}catch(e){value=e.name;}check(value===want,name+': '+value);};
 const red=[255,0,0,255],blue=[0,0,255,255],green=[0,255,0,255],empty=[0,0,0,0];
 const load=(name,image=new Image(),failure=false)=>new Promise((resolve,reject)=>{
  image.onload=()=>failure?reject(Error('unexpected load: '+name)):resolve(image);
  image.onerror=()=>failure?resolve(image):reject(Error('unexpected error: '+name));image.src=name;
 });
 function scene(name,draw,samples=[]){
  if(c)c.remove();c=document.createElement('canvas');c.width=64;c.height=48;document.body.appendChild(c);g=c.getContext('2d');g.imageSmoothingEnabled=false;
  draw();const pixels=g.getImageData(0,0,64,48).data;
  for(const [x,y,want] of samples){const v=Array.from(pixels.slice((y*64+x)*4,(y*64+x)*4+4));check(v.every((n,i)=>Math.abs(n-want[i])<=2),name+' pixel '+x+','+y+': '+v);}
  result.cases.push({name,rgba:Array.from(pixels,v=>v.toString(16).padStart(2,'0')).join('')});return pixels;
 }
 try{
  scene('unloaded image',()=>g.drawImage(new Image(),0,0),[[1,1,empty]]);
  const image=await load('quadrants.png');check(image.naturalWidth===8&&image.naturalHeight===8,'PNG dimensions');
  image.width=40;image.height=40;image.style.width='80px';
  scene('loaded PNG natural dimensions',()=>g.drawImage(image,4,4),[[5,5,red],[9,5,green],[13,5,empty]]);
  scene('loaded PNG crop',()=>g.drawImage(image,0,4,4,4,4,4,32,32),[[8,8,blue]]);
  const baseline=await load('baseline.jpg'),progressive=await load('progressive.jpg'),oracle=await load('jpeg-oracle.png');
  const expected=scene('decoded JPEG PNG oracle',()=>g.drawImage(oracle,4,4));
  for(const [name,jpeg] of [['baseline JPEG',baseline],['progressive JPEG',progressive]]){
   check(jpeg.naturalWidth===32&&jpeg.naturalHeight===24,name+' dimensions');
   const actual=scene(name,()=>g.drawImage(jpeg,4,4));check(actual.every((v,i)=>Math.abs(v-expected[i])<=3),name+' decoded color tolerance');
  }
  for(const path of ['broken.png','missing.png']){
   const broken=await load(path,new Image(),true);
   scene('failed image '+path,()=>{throws(path,()=>g.drawImage(broken,0,0),'InvalidStateError');throws('nonfinite '+path,()=>g.drawImage(broken,NaN,0),'none');},[[1,1,empty]]);
  }
  const replacement=load('blue.png',image);
  scene('old image while replacement pending',()=>g.drawImage(image,4,4),[[5,5,red]]);
  await replacement;
  scene('replacement image',()=>g.drawImage(image,4,4),[[5,5,blue]]);
  const restored=await load('quadrants.png',image);
  let next;
  scene('source replacement after submission',()=>{g.drawImage(restored,4,4,32,32);next=load('blue.png',restored);},[[8,8,red]]);await next;
  if(globalThis.__canvasSVG!==false){
   const fixed=await load('fixed.svg'),ratio=await load('ratio.svg'),fractional=await load('fractional.svg');
   scene('SVG scaled vector',()=>g.drawImage(fixed,4,4,48,24),[[10,10,red],[40,10,blue],[55,10,empty]]);
   scene('SVG source crop',()=>g.drawImage(fixed,4,0,4,4,4,4,32,32),[[8,8,blue]]);
   scene('SVG default object size is Canvas',()=>g.drawImage(ratio,0,0),[[8,8,red],[50,8,blue],[8,40,empty]]);
   scene('SVG fractional intrinsic size',()=>g.drawImage(fractional,4,4));
   result.observations.push({name:'SVG natural dimensions',value:[fixed.naturalWidth,fixed.naturalHeight,ratio.naturalWidth,ratio.naturalHeight,fractional.naturalWidth,fractional.naturalHeight]});
  }
 }catch(e){result.errors.push(e.name+': '+e.message);}
 if(c)c.remove();globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
