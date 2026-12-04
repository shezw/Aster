/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
 const result={errors:[],cases:[],conversions:[]};let c,g;
 const check=(ok,name)=>{if(!ok)result.errors.push(name);};
 const throws=(name,fn,want)=>{let value='none';try{fn();}catch(e){value=e.name;}check(value===want,name+': '+value);};
 function linear(x0=0,y0=0,x1=64,y1=0){const p=g.createLinearGradient(x0,y0,x1,y1);p.addColorStop(0,'red');p.addColorStop(1,'blue');return p;}
 function radial(...v){const p=g.createRadialGradient(...v);p.addColorStop(0,'red');p.addColorStop(1,'blue');return p;}
 function test(name,draw,samples=[]){try{
  if(c)c.remove();c=document.createElement('canvas');document.body.appendChild(c);c.width=64;c.height=48;g=c.getContext('2d');draw();
  const pixels=g.getImageData(0,0,64,48).data;
  for(const [x,y,want] of samples){const actual=Array.from(pixels.slice((y*64+x)*4,(y*64+x)*4+4));check(actual.every((v,i)=>Math.abs(v-want[i])<=3),name+' pixel '+x+','+y+': '+actual);}
  result.cases.push({name,rgba:Array.from(pixels,v=>v.toString(16).padStart(2,'0')).join('')});
 }catch(e){result.errors.push(name+': '+e.name+': '+e.message);}}
 const empty=[0,0,0,0],red=[255,0,0,255],blue=[0,0,255,255];
 test('linear padding',()=>{g.fillStyle=linear(16,0,48,0);g.fillRect(0,0,64,48);},[[4,4,red],[60,4,blue]]);
 test('no stops',()=>{g.fillStyle=g.createLinearGradient(0,0,64,0);g.fillRect(0,0,64,48);},[[32,24,empty]]);
 test('one stop',()=>{const p=g.createLinearGradient(0,0,64,0);p.addColorStop(.3,'red');g.fillStyle=p;g.fillRect(0,0,64,48);},[[4,4,red],[60,4,red]]);
 test('zero linear geometry',()=>{g.fillStyle=linear(0,0,0,0);g.fillRect(0,0,64,48);},[[32,24,empty]]);
 test('zero radial geometry',()=>{g.fillStyle=radial(16,16,8,16,16,8);g.fillRect(0,0,64,48);},[[32,24,empty]]);
 test('stop order and duplicates',()=>{const p=g.createLinearGradient(0,0,64,0);p.addColorStop(1,'blue');p.addColorStop(.5,'red');p.addColorStop(0,'red');p.addColorStop(.5,'blue');g.fillStyle=p;g.fillRect(0,0,64,48);},[[16,20,red],[48,20,blue]]);
 test('duplicate zero and one',()=>{const p=linear(16,0,48,0);p.addColorStop(0,'lime');p.addColorStop(1,'yellow');g.fillStyle=p;g.fillRect(0,0,64,48);});
 test('unpremultiplied color interpolation',()=>{const p=g.createLinearGradient(0,0,64,0);p.addColorStop(0,'rgba(255,0,0,0)');p.addColorStop(1,'blue');g.fillStyle=p;g.fillRect(0,0,64,48);});
 test('stop snapshot at submission',()=>{const p=linear();g.fillStyle=p;g.fillRect(0,0,64,24);p.addColorStop(.5,'lime');g.fillRect(0,24,64,24);},[[31,8,[129,0,126,255]],[31,32,[4,251,0,255]]]);
 test('gradient uses draw transform',()=>{g.scale(2,2);const p=linear();g.resetTransform();g.fillStyle=p;g.fillRect(0,0,64,48);});
 test('transformed rectangle',()=>{g.fillStyle=linear(0,0,32,0);g.translate(8,8);g.scale(1.5,.5);g.fillRect(0,0,32,64);});
 test('current path draw transform',()=>{g.rect(0,0,64,48);g.fillStyle=linear(0,0,32,0);g.translate(16,0);g.fill();},[[4,20,red],[60,20,blue]]);
 test('current path construction transform',()=>{g.translate(16,8);g.rect(0,0,32,32);g.resetTransform();g.fillStyle=linear();g.fill();});
 test('singular gradient current path',()=>{g.rect(0,0,64,48);g.fillStyle=linear();g.scale(0,1);g.fill();},[[32,24,empty]]);
 test('Path2D gradient fill',()=>{const p=new Path2D('M0 0H32V32H0Z');g.fillStyle=linear(0,0,32,0);g.translate(16,8);g.fill(p);});
 test('current path gradient stroke',()=>{g.moveTo(4,24);g.lineTo(60,24);g.strokeStyle=linear();g.lineWidth=12;g.translate(16,0);g.stroke();});
 test('gradient stroke rectangle',()=>{g.strokeStyle=linear();g.lineWidth=6;g.strokeRect(6,6,52,36);});
 test('radial concentric',()=>{g.fillStyle=radial(32,24,4,32,24,20);g.fillRect(0,0,64,48);});
 test('radial shrinking',()=>{g.fillStyle=radial(32,24,20,32,24,4);g.fillRect(0,0,64,48);});
 test('radial moving circles',()=>{g.fillStyle=radial(12,24,4,42,24,14);g.fillRect(0,0,64,48);});
 test('radial equal radii',()=>{g.fillStyle=radial(12,24,8,42,24,8);g.fillRect(0,0,64,48);});
 test('radial zero end radius',()=>{g.fillStyle=radial(12,24,14,42,24,0);g.fillRect(0,0,64,48);});
 test('radial zero radii',()=>{g.fillStyle=radial(12,24,0,42,24,0);g.fillRect(0,0,64,48);},[[32,8,empty]]);
 test('one stop radial cone',()=>{const p=g.createRadialGradient(12,24,4,42,24,14);p.addColorStop(.5,'red');g.fillStyle=p;g.fillRect(0,0,64,48);});
 test('radial transformed clip alpha',()=>{g.fillStyle='lime';g.fillRect(0,0,64,48);g.beginPath();g.rect(8,8,48,32);g.clip();g.globalAlpha=.5;g.fillStyle=radial(0,0,2,0,0,14);g.translate(32,24);g.transform(1.4,.2,.3,.7,0,0);g.fillRect(-40,-40,80,80);});
 test('shared gradient context',()=>{const other=document.createElement('canvas'),ctx=other.getContext('2d'),p=ctx.createLinearGradient(0,0,64,0);p.addColorStop(0,'red');p.addColorStop(1,'blue');g.fillStyle=p;g.fillRect(0,0,64,48);});
 test('currentColor gradient is canvas neutral',()=>{c.style.color='red';const p=g.createLinearGradient(0,0,64,0);p.addColorStop(0,'currentColor');g.fillStyle=p;g.fillRect(0,0,64,48);},[[32,24,[0,0,0,255]]]);
 try{
  const p=linear(),q=radial(0,0,0,32,24,12);g.fillStyle=p;g.strokeStyle=q;
  check(g.fillStyle===p&&g.strokeStyle===q,'style object identity');check(p instanceof CanvasGradient&&Object.prototype.toString.call(p)==='[object CanvasGradient]','gradient interface');
  g.save();g.fillStyle='yellow';g.strokeStyle=p;g.save();g.fillStyle=q;g.restore();check(g.fillStyle==='#ffff00'&&g.strokeStyle===p,'inner restore');g.restore();check(g.fillStyle===p&&g.strokeStyle===q,'outer restore');
  g.fillStyle='bad color';check(g.fillStyle===p,'invalid style preserves gradient');g.fillStyle=null;check(g.fillStyle===p,'null style preserves gradient');g.fillStyle={toString(){return 'red';}};check(g.fillStyle==='#ff0000','string conversion replaces gradient');
  g.fillStyle=p;g.save();c.width=c.width;check(g.fillStyle==='#000000'&&g.strokeStyle==='#000000','attribute reset');g.restore();check(g.fillStyle==='#000000','attribute reset clears stack');
  g.fillStyle=p;g.save();g.reset();g.restore();check(g.fillStyle==='#000000','reset clears stack');p.addColorStop(.25,'lime');g.fillStyle=p;check(g.fillStyle===p,'gradient survives reset');
  throws('illegal constructor',()=>new CanvasGradient(),'TypeError');throws('illegal receiver',()=>CanvasGradient.prototype.addColorStop.call({},0,'red'),'TypeError');
  throws('missing coordinates',()=>g.createLinearGradient(0,0,1),'TypeError');throws('missing radius',()=>g.createRadialGradient(0,0,0,1,1),'TypeError');throws('negative radius',()=>g.createRadialGradient(0,0,-1,1,1,2),'IndexSizeError');
  for(const value of [NaN,Infinity,-Infinity]){throws('nonfinite coordinate',()=>g.createLinearGradient(value,0,1,1),'TypeError');throws('nonfinite offset',()=>p.addColorStop(value,'red'),'TypeError');}
  throws('out of range',()=>p.addColorStop(2,'red'),'IndexSizeError');throws('invalid stop color',()=>p.addColorStop(0,'nonsense'),'SyntaxError');throws('color Symbol',()=>p.addColorStop(0,Symbol()),'TypeError');throws('coordinate BigInt',()=>g.createLinearGradient(0n,0,1,1),'TypeError');
  const log=[],v=(label,value)=>({valueOf(){log.push(label);return value;}}),color={toString(){log.push('color');return 'red';}};
  throws('conversion before offset check',()=>p.addColorStop(v('offset',2),color),'IndexSizeError');
  check(log.join(',')==='offset,color','stop conversion order');result.conversions.push(log.slice());log.length=0;
  throws('nonfinite conversion stops early',()=>g.createLinearGradient(v('a',Infinity),v('b',0),0,0),'TypeError');check(log.join(',')==='a','restricted double conversion order');result.conversions.push(log.slice());
  check(g.createLinearGradient.length===4&&g.createRadialGradient.length===6&&p.addColorStop.length===2,'method arity');
 }catch(e){result.errors.push('interface: '+e.name+': '+e.message);}
 if(c)c.remove();globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
