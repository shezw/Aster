/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
 const result={errors:[],cases:[],conversions:[]};let c,g;
 const check=(ok,name)=>{if(!ok)result.errors.push(name);};
 const throws=(name,fn,want)=>{let value='none';try{fn();}catch(e){value=e.name;}check(value===want,name+': '+value);};
 const source=document.createElement('canvas');source.width=8;source.height=8;const sg=source.getContext('2d');
 for(const [x,y,color] of [[0,0,'red'],[4,0,'lime'],[0,4,'blue'],[4,4,'yellow']]){sg.fillStyle=color;sg.fillRect(x,y,4,4);}
 const red=[255,0,0,255],green=[0,255,0,255],blue=[0,0,255,255],yellow=[255,255,0,255],empty=[0,0,0,0];
 function test(name,draw,samples=[]){try{
  if(c)c.remove();c=document.createElement('canvas');document.body.appendChild(c);c.width=64;c.height=48;g=c.getContext('2d');g.imageSmoothingEnabled=false;draw();
  const pixels=g.getImageData(0,0,64,48).data;
  for(const [x,y,want] of samples){const actual=Array.from(pixels.slice((y*64+x)*4,(y*64+x)*4+4));check(actual.every((v,i)=>Math.abs(v-want[i])<=1),name+' pixel '+x+','+y+': '+actual);}
  result.cases.push({name,rgba:Array.from(pixels,v=>v.toString(16).padStart(2,'0')).join('')});
 }catch(e){result.errors.push(name+': '+e.name+': '+e.message);}}
 test('natural size',()=>g.drawImage(source,4,4),[[5,5,red],[9,5,green],[5,9,blue],[9,9,yellow],[12,5,empty]]);
 test('nearest enlargement',()=>g.drawImage(source,4,4,32,32),[[8,8,red],[24,8,green],[8,24,blue],[24,24,yellow]]);
 test('source crop enlargement',()=>g.drawImage(source,4,0,4,4,8,8,24,24),[[12,12,green],[7,12,empty]]);
 test('crop outside left top',()=>g.drawImage(source,-4,-4,12,12,4,4,36,36),[[8,8,empty],[18,18,red],[34,34,yellow]]);
 test('crop outside right bottom',()=>g.drawImage(source,4,4,8,8,4,4,32,32),[[8,8,yellow],[24,24,empty]]);
 test('fully outside source',()=>g.drawImage(source,20,20,8,8,4,4,32,32),[[8,8,empty]]);
 test('negative source width height',()=>g.drawImage(source,8,8,-8,-8,4,4,32,32),[[8,8,red],[24,24,yellow]]);
 test('negative destination width height',()=>g.drawImage(source,36,36,-32,-32),[[8,8,red],[24,24,yellow]]);
 test('negative source and destination',()=>g.drawImage(source,8,8,-8,-8,36,36,-32,-32),[[8,8,red],[24,24,yellow]]);
 test('current transform reflection',()=>{g.translate(40,4);g.scale(-4,4);g.drawImage(source,0,0);},[[12,8,green],[36,8,red]]);
 test('rotation and clip',()=>{g.beginPath();g.arc(24,24,16,0,2*Math.PI);g.clip();g.translate(24,24);g.rotate(.4);g.drawImage(source,-16,-16,32,32);},[[2,2,empty]]);
 test('clip and global alpha',()=>{g.fillStyle='blue';g.fillRect(0,0,64,48);g.beginPath();g.rect(8,8,12,12);g.clip();g.globalAlpha=.5;g.drawImage(source,0,0,4,4,4,4,32,32);},[[10,10,[128,0,127,255]],[24,10,blue]]);
 test('preserves current path',()=>{g.rect(40,4,12,12);g.drawImage(source,4,4,24,24);g.fillStyle='blue';g.fill();},[[44,8,blue],[8,8,red]]);
 test('source CSS size ignored',()=>{source.style.width='40px';source.style.height='40px';g.drawImage(source,4,4);},[[5,5,red],[16,5,empty]]);
 test('empty source Canvas',()=>{const s=document.createElement('canvas');s.width=s.height=8;g.drawImage(s,4,4);},[[5,5,empty]]);
 test('zero dimension source throws',()=>{const s=document.createElement('canvas');s.width=0;throws('zero source',()=>g.drawImage(s,4,4),'InvalidStateError');},[[5,5,empty]]);
 test('nonfinite before usability',()=>{const s=document.createElement('canvas');s.width=0;throws('nonfinite zero Canvas',()=>g.drawImage(s,NaN,4),'none');g.drawImage(source,4,4,Infinity,4);},[[5,5,empty]]);
 test('zero source or destination rectangle',()=>{g.drawImage(source,0,0,0,8,4,4,32,32);g.drawImage(source,4,4,0,32);},[[5,5,empty]]);
 test('self overlapping copy',()=>{g.drawImage(source,4,4,32,32);g.drawImage(c,4,4,24,32,12,4,24,32);},[[8,8,red],[20,8,red],[32,8,green],[20,28,blue]]);
 test('source reset after submission',()=>{const s=document.createElement('canvas');s.width=s.height=8;const t=s.getContext('2d');t.fillStyle='red';t.fillRect(0,0,8,8);g.drawImage(s,4,4,24,24);s.width=8;},[[8,8,red]]);
 test('source redraw after submission',()=>{const s=document.createElement('canvas');s.width=s.height=8;const t=s.getContext('2d');t.fillStyle='red';t.fillRect(0,0,8,8);g.drawImage(s,4,4,24,24);t.fillStyle='blue';t.fillRect(0,0,8,8);},[[8,8,red]]);
 test('bilinear enlargement',()=>{g.imageSmoothingEnabled=true;g.drawImage(source,4,4,32,32);},[[8,8,red],[30,30,yellow]]);
 test('bilinear crop uses adjacent original pixels',()=>{g.imageSmoothingEnabled=true;g.drawImage(source,3,3,2,2,8,8,24,24);});
 test('fractional source crop',()=>g.drawImage(source,.5,.5,6.5,6.5,4.25,4.5,29.25,29.25));
 test('downsample',()=>{g.imageSmoothingEnabled=true;g.drawImage(source,4,4,3,3);});
 test('sampling captured per call',()=>{g.imageSmoothingEnabled=false;g.drawImage(source,4,4,24,24);g.imageSmoothingEnabled=true;g.drawImage(source,36,4,24,24);});
 try{
  g.reset();check(g.imageSmoothingEnabled===true&&g.imageSmoothingQuality==='low','smoothing defaults');
  g.imageSmoothingEnabled=false;g.imageSmoothingQuality='high';g.save();g.imageSmoothingEnabled=true;g.imageSmoothingQuality='medium';g.restore();
  check(!g.imageSmoothingEnabled&&g.imageSmoothingQuality==='high','smoothing save/restore');
  g.imageSmoothingQuality='bogus';check(g.imageSmoothingQuality==='high','invalid quality ignored');
  throws('quality Symbol',()=>g.imageSmoothingQuality=Symbol(),'TypeError');g.reset();check(g.imageSmoothingEnabled&&g.imageSmoothingQuality==='low','smoothing reset');
  for(const count of [0,1,2,4,6,7,8])throws('drawImage arity '+count,()=>g.drawImage(...[source,0,0,8,8,0,0,8].slice(0,count)),'TypeError');
  const log=[],n=i=>({valueOf(){log.push(i);return i;}});g.drawImage(source,n(0),n(1),n(2),n(3),n(4),n(5),n(6),n(7),Symbol());
  check(log.join(',')==='0,1,2,3,4,5,6,7','numeric conversion order and ignored surplus');result.conversions.push({name:'numeric conversion order',value:log});
  log.length=0;throws('source conversion before coordinates',()=>g.drawImage({},n(1),n(2)),'TypeError');check(log.length===0,'invalid source converted coordinates');
  throws('ImageData is not CanvasImageSource',()=>g.drawImage(new ImageData(1,1),0,0),'TypeError');check(g.drawImage.length===3,'drawImage length');
 }catch(e){result.errors.push('interface: '+e.name+': '+e.message);}
 source.remove();c.remove();globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
