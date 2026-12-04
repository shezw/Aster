/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
  const result={errors:[],cases:[],queries:[],conversions:[],observations:[]};let c,g;
  const red=[255,0,0,255],blue=[0,0,255,255],empty=[0,0,0,0];
  const check=(ok,name)=>{if(!ok)result.errors.push(name);};
  const throws=(fn,want)=>{let name='none';try{fn();}catch(e){name=e.name;}check(name===want,String(fn)+' expected '+want+', got '+name);};
  const observe=(name,fn)=>{let value='none';try{fn();}catch(e){value=e.name;}result.observations.push({name,value});check(value==='none',name+': '+value);};
  const path=data=>data===undefined?new Path2D():new Path2D(data);
  const test=(name,draw,samples=[])=>{
    try{
      if(c)c.remove();c=document.createElement('canvas');document.body.appendChild(c);c.width=64;c.height=48;
      g=c.getContext('2d');g.fillStyle='red';g.strokeStyle='blue';g.lineWidth=2;draw();
      const pixels=g.getImageData(0,0,64,48).data;
      for(const [x,y,want] of samples){const actual=Array.from(pixels.slice((y*64+x)*4,(y*64+x)*4+4));
        check(actual.every((v,i)=>Math.abs(v-want[i])<=1),name+' pixel '+x+','+y+': '+actual);}
      result.cases.push({name,rgba:Array.from(pixels,v=>v.toString(16).padStart(2,'0')).join('')});
    }catch(e){result.errors.push(name+': '+e.name+': '+e.message);}
  };
  test('empty object',()=>{const p=path();g.fill(p);g.stroke(p);},[[10,10,empty]]);
  test('path string grammar',()=>{g.fill(path('M4 4h24v20H4z'));},[[8,8,red],[32,8,empty]]);
  test('path string malformed suffix',()=>{g.fill(path('M4 4h24v20H4z L42,'));},[[8,8,red],[32,8,empty]]);
  test('path string arc and smooth curves',()=>{g.fill(path('M4 24 Q4 4 16 4T28 24A12 8 30 0148 30L48 42H4z'));},[[10,30,red],[2,2,empty]]);
  test('clone independence',()=>{const p=path();p.rect(4,4,12,12);const q=path(p);p.rect(28,4,12,12);g.fill(q);},[[8,8,red],[32,8,empty]]);
  test('clone keeps open continuation',()=>{const p=path();p.moveTo(4,4);p.lineTo(16,4);p.lineTo(16,16);const q=path(p);q.lineTo(4,16);g.fill(q);},[[6,14,red]]);
  test('addPath starts fresh continuation',()=>{const p=path();p.moveTo(4,4);p.lineTo(16,4);p.lineTo(16,16);const q=path();q.addPath(p);q.lineTo(4,16);g.fill(q);},[[14,6,red],[6,14,empty]]);
  test('string starts fresh continuation',()=>{const p=path('M4 4L16 4L16 16');p.lineTo(4,16);g.fill(p);},[[14,6,red],[6,14,empty]]);
  test('addPath affine transform and source mutation',()=>{const p=path();p.rect(0,0,8,8);const q=path();q.addPath(p,{a:2,d:1,e:16,f:4});p.rect(40,32,8,8);g.fill(q);},[[20,8,red],[4,4,empty],[44,36,empty]]);
  test('self add with transform',()=>{const p=path();p.rect(4,4,8,8);p.addPath(p,{e:24});g.fill(p);},[[8,8,red],[32,8,red],[20,8,empty]]);
  test('object fill does not change current path',()=>{g.rect(4,4,8,8);const p=path();p.rect(0,0,8,8);g.translate(24,4);g.fill(p);g.resetTransform();g.fillStyle='blue';g.fill();},[[8,8,blue],[28,8,red]]);
  test('object clip captures matrix and geometry',()=>{const p=path();p.rect(0,0,24,16);g.translate(8,6);g.clip(p);p.rect(40,30,16,12);g.resetTransform();g.fillRect(0,0,64,48);},[[10,8,red],[4,8,empty],[44,34,empty]]);
  test('object stroke transforms path and pen',()=>{const p=path();p.moveTo(4,8);p.lineTo(20,8);g.scale(2,3);g.stroke(p);},[[12,24,blue],[42,24,empty],[12,28,empty]]);
  test('object evenodd fill',()=>{const p=path();p.rect(4,4,40,32);p.rect(12,12,16,16);g.fill(p,'evenodd');},[[8,8,red],[20,20,empty]]);
  test('current roundRect',()=>{g.roundRect(4,4,40,32,8);g.fill();},[[4,4,empty],[24,5,red],[24,20,red]]);
  test('object roundRect',()=>{const p=path();p.roundRect(4,4,40,32,8);g.fill(p);},[[4,4,empty],[24,5,red],[24,20,red]]);
  test('four elliptical corner radii',()=>{const p=path();p.roundRect(4,4,48,36,[{x:2,y:12},{x:12,y:2},4,8]);g.fill(p);},[[24,20,red],[2,2,empty]]);
  test('negative dimensions swap physical corners',()=>{g.roundRect(48,40,-40,-32,[2,12,6,0]);g.fill();},[[24,24,red],[50,42,empty]]);
  test('oversize radii scale together',()=>{g.roundRect(4,4,48,32,[60,30]);g.fill();},[[28,20,red],[4,4,empty]]);
  test('roundRect zero radii matches rect',()=>{g.roundRect(4,4,24,16,0);g.fill();},[[4,4,red],[20,12,red]]);
  test('roundRect zero dimensions',()=>{g.roundRect(4,4,0,24,[4,8]);g.fill();},[[4,8,empty],[8,8,empty]]);
  test('roundRect post-close current point',()=>{g.roundRect(4,4,24,24,8);g.lineTo(4,40);g.stroke();},[[4,36,blue],[12,36,empty]]);
  test('roundRect empty radii and errors are atomic',()=>{g.rect(4,4,12,12);throws(()=>g.roundRect(20,4,20,20,[]),'RangeError');throws(()=>g.roundRect(20,4,20,20,-1),'RangeError');g.fill();},[[8,8,red],[24,8,empty]]);
  test('roundRect conversion and nonfinite no-op',()=>{g.rect(4,4,12,12);g.roundRect(20,4,20,20,NaN);observe('nonfinite coordinates before empty radii',()=>g.roundRect(NaN,4,20,20,[]));g.roundRect(20,4,20,20,[Infinity,-1]);g.fill();},[[8,8,red],[24,8,empty]]);
  test('addPath nonfinite transform no-op',()=>{const p=path('M4 4h12v12h-12z');const q=path();q.addPath(p,{a:NaN});q.addPath(p,{e:Infinity});g.fill(q);},[[8,8,empty]]);
  test('path curve methods and reflection',()=>{const p=path();p.moveTo(4,24);p.quadraticCurveTo(4,4,20,4);p.bezierCurveTo(36,4,36,24,20,24);p.arcTo(4,24,4,40,6);p.lineTo(4,40);p.closePath();const q=path();q.addPath(p,{a:-1,d:1,e:60});g.fill(q);},[[58,2,empty]]);
  const query=(name,fn,want)=>{try{const value=fn();result.queries.push({name,value});if(want!==undefined)check(value===want,name+': '+value);}catch(e){result.errors.push(name+': '+e.name);}};
  g.reset();g.rect(4,4,12,12);g.translate(100,100);
  query('current fill ignores later CTM',()=>g.isPointInPath(8,8),true);
  query('current outside',()=>g.isPointInPath(108,108),false);
  g.reset();const p=path('M4 4h12v12h-12z');g.translate(8,6);
  query('object transformed fill',()=>g.isPointInPath(p,14,12),true);
  query('object untransformed point',()=>g.isPointInPath(p,6,6),false);
  query('fill boundary included',()=>g.isPointInPath(p,12,10),true);
  g.clip(path());g.globalAlpha=0;g.fillStyle='transparent';
  query('query ignores clip and paint',()=>g.isPointInPath(p,14,12),true);
  query('nonfinite query',()=>g.isPointInPath(p,Infinity,10),false);
  g.reset();g.moveTo(4,12);g.lineTo(28,12);g.lineWidth=2;g.scale(2,3);
  query('current stroke pen scale inside',()=>g.isPointInStroke(12,14),true);
  query('current stroke pen scale outside',()=>g.isPointInStroke(12,16),false);
  const line=path('M4 12L28 12');
  query('object stroke inside',()=>g.isPointInStroke(line,12,38),true);
  query('object stroke outside',()=>g.isPointInStroke(line,12,40),false);
  g.resetTransform();g.lineWidth=4;g.lineCap='butt';query('butt cap outside',()=>g.isPointInStroke(line,3,12),false);
  g.lineCap='round';query('round cap inside',()=>g.isPointInStroke(line,3,12),true);
  g.lineCap='square';query('square cap corner',()=>g.isPointInStroke(line,3,13),true);
  const ring=path('M4 4h40v32H4z M12 12h16v16H12z');
  query('evenodd hit hole',()=>g.isPointInPath(ring,20,20,'evenodd'),false);
  query('nonzero hit filled',()=>g.isPointInPath(ring,20,20),true);
  const circle=path();circle.arc(24,24,12,0,2*Math.PI);
  query('curve center',()=>g.isPointInPath(circle,24,24),true);
  query('curve outside',()=>g.isPointInPath(circle,37,24),false);
  g.reset();g.lineWidth=4;g.lineCap='round';const zero=path('M10 10L10 10');
  query('zero length stroke cap',()=>g.isPointInStroke(zero,10,10));
  g.beginPath();g.moveTo(4,4);g.lineTo(20,20);query('degenerate fill boundary',()=>g.isPointInPath(12,12));
  try{
    const log=[],matrix={};for(const key of ['a','b','c','d','e','f','m11','m12','m21','m22','m41','m42'])Object.defineProperty(matrix,key,{get(){log.push(key);return {valueOf(){log.push(key+' number');return key==='a'||key==='d'||key==='m11'||key==='m22'?1:0;}};}});
    const dest=path();dest.addPath(p,matrix);result.conversions.push({name:'matrix member conversion order',value:log});
    const emptyPath=path();throws(()=>dest.addPath(p,{a:2,m11:3}),'TypeError');observe('empty source before matrix validation',()=>dest.addPath(emptyPath,{a:2,m11:3}));
    const radiiLog=[],point={};for(const key of ['w','x','y','z'])Object.defineProperty(point,key,{get(){radiiLog.push(key);return key==='w'?1:4;}});
    g.roundRect(0,0,20,20,[point]);result.conversions.push({name:'radius dictionary order',value:radiiLog});
    throws(()=>Path2D(),'TypeError');throws(()=>new Path2D(Symbol()),'TypeError');throws(()=>Path2D.prototype.addPath.call({},p),'TypeError');
    throws(()=>p.addPath({}),'TypeError');throws(()=>g.fill(p,'invalid'),'TypeError');throws(()=>g.stroke(null),'TypeError');
    throws(()=>g.isPointInPath(),'TypeError');
    check(g.isPointInStroke(p,1)===false && g.isPointInPath(p,1)===false,'two argument query uses numeric overload');
    throws(()=>g.isPointInStroke(1,2,3),'TypeError');throws(()=>g.isPointInPath(1,2,3,4),'TypeError');
    throws(()=>g.fill('nonzero','evenodd'),'TypeError');throws(()=>g.clip('nonzero','evenodd'),'TypeError');throws(()=>g.stroke(undefined),'TypeError');
    const arity=[Path2D.length,p.addPath.length,p.roundRect.length,g.isPointInPath.length];result.conversions.push({name:'interface arity',value:arity});
    check(arity.join(',')==='0,1,4,2','interface arity: '+arity);
    check(Object.prototype.toString.call(p)==='[object Path2D]'&&!('beginPath' in p),'Path2D brand and methods');
  }catch(e){result.errors.push('interface/conversion: '+e.name+': '+e.message);}
  c.remove();globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
