/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
 const result={errors:[],cases:[],conversions:[],observations:[]};let c,g;
 const check=(ok,name)=>{if(!ok)result.errors.push(name);};
 const throws=(name,fn,want)=>{let value='none';try{fn();}catch(e){value=e.name;}check(value===want,name+': '+value);};
 function tile(){const c=document.createElement('canvas');c.width=8;c.height=8;const g=c.getContext('2d');
  for(const [x,y,color] of [[0,0,'red'],[4,0,'lime'],[0,4,'blue'],[4,4,'yellow']]){g.fillStyle=color;g.fillRect(x,y,4,4);}return c;}
 const source=tile(),red=[255,0,0,255],green=[0,255,0,255],blue=[0,0,255,255],empty=[0,0,0,0];
 function pattern(mode='repeat'){return g.createPattern(source,mode);}
 function test(name,draw,samples=[]){try{
  if(c)c.remove();c=document.createElement('canvas');document.body.appendChild(c);c.width=96;c.height=80;g=c.getContext('2d');g.imageSmoothingEnabled=false;draw();
  const pixels=g.getImageData(0,0,96,80).data;
  for(const [x,y,want] of samples){const actual=Array.from(pixels.slice((y*96+x)*4,(y*96+x)*4+4));check(actual.every((v,i)=>Math.abs(v-want[i])<=2),name+' pixel '+x+','+y+': '+actual);}
  result.cases.push({name,rgba:Array.from(pixels,v=>v.toString(16).padStart(2,'0')).join('')});
 }catch(e){result.errors.push(name+': '+e.name+': '+e.message);}}
 for(const mode of ['repeat','repeat-x','repeat-y','no-repeat'])test(mode,()=>{g.fillStyle=pattern(mode);g.fillRect(0,0,96,80);},[[1,1,red],[5,1,green]]);
 test('negative repeat origin',()=>{const p=pattern();p.setTransform({e:3,f:5});g.fillStyle=p;g.fillRect(0,0,96,80);},[[0,0,green],[4,6,red]]);
 test('source Canvas snapshot',()=>{const s=tile(),p=g.createPattern(s,'repeat');s.getContext('2d').clearRect(0,0,8,8);g.fillStyle=p;g.fillRect(0,0,96,80);},[[1,1,red]]);
 test('self source snapshot',()=>{g.fillStyle='red';g.fillRect(0,0,4,80);const p=g.createPattern(c,'repeat');g.clearRect(0,0,96,80);p.setTransform({e:12});g.fillStyle=p;g.fillRect(0,0,96,80);},[[13,40,red],[1,40,empty]]);
 test('transparent nonzero Canvas',()=>{const s=document.createElement('canvas');g.fillStyle=g.createPattern(s,'repeat');s.getContext('2d').fillRect(0,0,8,8);g.fillRect(0,0,96,80);},[[1,1,empty]]);
 test('pattern transform snapshot per draw',()=>{const p=pattern();g.fillStyle=p;g.fillRect(0,0,96,40);p.setTransform({e:4});g.fillRect(0,40,96,40);},[[1,1,red],[1,41,green]]);
 test('current transform after creation',()=>{g.translate(16,8);const p=pattern();g.resetTransform();g.fillStyle=p;g.fillRect(0,0,96,80);},[[1,1,red]]);
 test('pattern and drawing transforms',()=>{const p=pattern();p.setTransform({a:2,d:2,e:4,f:4});g.fillStyle=p;g.translate(8,8);g.scale(2,1);g.fillRect(0,0,40,64);});
 test('nearest affine reflection',()=>{const p=pattern();p.setTransform({a:-2,b:.2,c:.3,d:2,e:40,f:12});g.fillStyle=p;g.fillRect(0,0,96,80);});
 test('bilinear wrap',()=>{const p=pattern();p.setTransform({a:3,d:3,e:.25,f:.5});g.imageSmoothingEnabled=true;g.fillStyle=p;g.fillRect(0,0,96,80);});
 test('no repeat fractional edges',()=>{const p=pattern('no-repeat');p.setTransform({a:3,d:3,e:12.25,f:12.5});g.imageSmoothingEnabled=true;g.fillStyle=p;g.fillRect(0,0,96,80);});
 test('no repeat affine edges',()=>{const p=pattern('no-repeat');p.setTransform({a:3,b:.6,c:-.5,d:3,e:28,f:16});g.fillStyle=p;g.fillRect(0,0,96,80);});
 test('repeat x rotated',()=>{const p=pattern('repeat-x');p.setTransform({a:1.3,b:.4,c:-.4,d:1.3,e:20,f:24});g.fillStyle=p;g.fillRect(0,0,96,80);});
 test('singular pattern transparent',()=>{const p=pattern();p.setTransform({a:0});g.fillStyle=p;g.fillRect(0,0,96,80);},[[1,1,empty]]);
 test('current path matrix independent',()=>{g.rect(4,4,88,72);g.translate(3,5);g.fillStyle=pattern();g.fill();});
 test('curve mask across tiles',()=>{g.beginPath();g.ellipse(48,40,43,35,.2,0,Math.PI*2);g.fillStyle=pattern();g.fill();},[[48,40,red],[1,1,empty]]);
 test('Path2D evenodd across tiles',()=>{const p=new Path2D('M4 4h88v72H4z M32 24h32v32H32z');g.fillStyle=pattern();g.fill(p,'evenodd');},[[48,40,empty]]);
 test('stroke across tiles',()=>{g.moveTo(8,8);g.bezierCurveTo(80,4,16,76,88,72);g.lineWidth=12;g.lineCap='round';g.strokeStyle=pattern();g.stroke();});
 test('transformed stroke',()=>{const p=new Path2D('M4 4L32 28L4 52');g.strokeStyle=pattern();g.lineWidth=4;g.lineJoin='bevel';g.translate(8,8);g.scale(2,1);g.stroke(p);});
 test('curve clip and global alpha',()=>{g.fillStyle='blue';g.fillRect(0,0,96,80);g.beginPath();g.arc(48,40,32,0,2*Math.PI);g.clip();g.globalAlpha=.5;g.fillStyle=pattern();g.fillRect(0,0,96,80);},[[48,40,[128,0,127,255]],[1,1,blue]]);
 test('pattern and solid draw ordering',()=>{g.fillStyle='red';g.fillRect(0,0,96,80);g.fillStyle=pattern();g.fillRect(8,8,80,64);g.fillStyle='blue';g.fillRect(24,24,48,32);},[[1,1,red],[9,9,red],[48,40,blue]]);
 try{
  const p=pattern(),q=g.createLinearGradient(0,0,96,0);q.addColorStop(0,'red');
  g.fillStyle=p;g.strokeStyle=q;g.save();g.fillStyle=q;g.strokeStyle=p;g.restore();check(g.fillStyle===p&&g.strokeStyle===q,'pattern gradient state identity');
  check(p instanceof CanvasPattern&&Object.prototype.toString.call(p)==='[object CanvasPattern]','pattern interface');
  g.fillStyle='bad color';check(g.fillStyle===p,'invalid style preserves pattern');g.save();c.width=c.width;g.restore();check(g.fillStyle==='#000000','resize clears pattern stack');
  g.fillStyle=p;g.save();g.reset();g.restore();check(g.fillStyle==='#000000','reset clears pattern stack');
  throws('illegal constructor',()=>new CanvasPattern(),'TypeError');throws('illegal receiver',()=>CanvasPattern.prototype.setTransform.call({}),'TypeError');
  throws('too few arguments',()=>g.createPattern(source),'TypeError');throws('invalid source',()=>g.createPattern({},'repeat'),'TypeError');throws('bad mode',()=>g.createPattern(source,'Repeat'),'SyntaxError');
  throws('undefined mode',()=>g.createPattern(source,undefined),'SyntaxError');throws('embedded NUL',()=>g.createPattern(source,'repeat\0other'),'SyntaxError');throws('mode Symbol',()=>g.createPattern(source,Symbol()),'TypeError');
  check(g.createPattern(source,null) instanceof CanvasPattern && g.createPattern(source,'') instanceof CanvasPattern,'empty/null mode');
  const blank=document.createElement('canvas');blank.width=0;throws('zero Canvas',()=>g.createPattern(blank,'repeat'),'InvalidStateError');
  const pending=new Image();let unusable='null';try{if(g.createPattern(pending,'bad')!==null)unusable='object';}catch(e){unusable=e.name;}
  result.observations.push({name:'unusable image before repetition validation',value:unusable});
  throws('matrix aliases',()=>p.setTransform({a:2,m11:3}),'TypeError');throws('matrix scalar',()=>p.setTransform(2),'TypeError');p.setTransform();p.setTransform({e:Infinity});
  const log=[];throws('source brand before repetition conversion',()=>g.createPattern({},{toString(){log.push('mode');return 'repeat';}}),'TypeError');check(log.length===0,'invalid source converted repetition');
  throws('conversion before zero check',()=>g.createPattern(blank,{toString(){log.push('mode');return 'bad';}}),'InvalidStateError');check(log.join(',')==='mode','mode conversion ordering');result.conversions.push(log.slice());
  check(g.createPattern.length===2&&p.setTransform.length===0,'method arity');
 }catch(e){result.errors.push('interface: '+e.name+': '+e.message);}
 if(c)c.remove();globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
