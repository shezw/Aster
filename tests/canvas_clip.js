/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
  const result={errors:[],cases:[]};let c,g;
  const red=[255,0,0,255],blue=[0,0,255,255],green=[0,128,0,255],empty=[0,0,0,0];
  const check=(ok,name)=>{if(!ok)result.errors.push(name);};
  const rect=(x,y,w,h)=>{g.beginPath();g.rect(x,y,w,h);g.clip();};
  const fill=color=>{g.fillStyle=color;g.fillRect(0,0,64,48);};
  const test=(name,draw,samples=[])=>{
    try{
      if(c)c.remove();c=document.createElement('canvas');document.body.appendChild(c);
      c.width=64;c.height=48;g=c.getContext('2d');g.fillStyle='red';g.strokeStyle='blue';g.lineWidth=2;draw();
      const pixels=g.getImageData(0,0,64,48).data;
      for(const [x,y,want] of samples){const actual=Array.from(pixels.slice((y*64+x)*4,(y*64+x)*4+4));
        check(actual.every((v,i)=>Math.abs(v-want[i])<=1),name+' pixel '+x+','+y+': '+actual);}
      result.cases.push({name,rgba:Array.from(pixels,v=>v.toString(16).padStart(2,'0')).join('')});
    }catch(e){result.errors.push(name+': '+e.name+': '+e.message);}
  };
  test('rectangle',()=>{rect(8,6,32,24);fill('red');},[[10,8,red],[2,2,empty],[42,10,empty]]);
  test('rectangle intersection',()=>{rect(8,6,32,24);rect(20,2,30,18);fill('red');},[[22,8,red],[10,8,empty],[22,22,empty]]);
  test('empty clip retains earlier painting',()=>{fill('red');g.beginPath();g.clip();fill('blue');g.clearRect(0,0,64,48);},[[2,2,red],[40,40,red]]);
  test('disjoint intersection',()=>{rect(2,2,8,8);rect(20,20,8,8);fill('red');},[[4,4,empty],[22,22,empty]]);
  test('construction transform fixed',()=>{g.translate(8,6);g.rect(0,0,24,16);g.clip();g.setTransform(2,0,0,3,0,0);fill('red');},[[10,8,red],[4,8,empty],[34,8,empty]]);
  test('clip ignores alpha and style',()=>{g.globalAlpha=0;g.fillStyle='transparent';rect(8,6,24,16);g.globalAlpha=1;fill('red');},[[10,8,red],[4,8,empty]]);
  test('evenodd hole',()=>{g.rect(2,2,56,40);g.rect(12,10,20,20);g.clip('evenodd');fill('red');},[[4,4,red],[20,20,empty],[50,30,red]]);
  test('nonzero same winding',()=>{g.rect(2,2,56,40);g.rect(12,10,20,20);g.clip();fill('red');},[[4,4,red],[20,20,red]]);
  test('clip closes without changing path',()=>{g.moveTo(4,4);g.lineTo(28,4);g.lineTo(28,28);g.save();g.clip();fill('red');g.restore();g.stroke();},[[15,4,blue],[20,12,red],[10,20,empty],[15,16,empty]]);
  test('path survives clip and beginPath frees clip source',()=>{g.rect(8,6,24,16);g.clip();g.fill();g.beginPath();g.rect(0,0,64,48);g.fillStyle='blue';g.fill();},[[10,8,blue],[4,8,empty]]);
  test('ordered restore between clip runs',()=>{
    rect(2,2,56,40);fill('red');g.save();rect(12,10,20,20);fill('blue');g.restore();
    g.fillStyle='green';g.fillRect(8,8,32,12);g.save();rect(16,6,8,28);fill('blue');g.restore();
    g.fillStyle='red';g.fillRect(20,12,20,12);
  },[[4,4,red],[10,10,green],[18,10,blue],[22,16,red],[14,26,blue],[18,32,blue]]);
  test('curve intersection',()=>{g.arc(24,24,20,0,2*Math.PI);g.clip();g.beginPath();g.arc(40,24,20,0,2*Math.PI);g.clip();fill('red');},[[32,24,red],[12,24,empty],[52,24,empty],[32,2,empty]]);
  test('fractional clipped clear across tiles',()=>{fill('red');rect(6.25,3.5,50,40.25);g.clearRect(0,0,64,48);},[[2,2,red],[8,8,empty],[40,40,empty],[58,40,red]]);
  test('curved clipped clear across tiles',()=>{fill('red');g.arc(32,24,21,0,2*Math.PI);g.clip();g.clearRect(0,0,64,48);},[[32,24,empty],[2,24,red],[62,24,red],[32,2,red]]);
  test('transformed clear ignores paint alpha',()=>{fill('red');rect(8,6,40,32);g.globalAlpha=0;g.translate(32,24);g.rotate(Math.PI/4);g.clearRect(-16,-16,32,32);},[[32,24,empty],[4,24,red],[12,8,red],[52,24,red]]);
  test('single fractional rectangle',()=>{g.rect(8.25,6.5,32.5,24.25);g.clip();fill('red');},[[10,8,red],[4,8,empty]]);
  test('repeated fractional rectangle idempotent',()=>{g.rect(8.25,6.5,32.5,24.25);for(let i=0;i<40;i++)g.clip();fill('red');},[[10,8,red],[4,8,empty]]);
  test('single curve',()=>{g.arc(32,24,20,0,2*Math.PI);g.clip();fill('red');},[[32,24,red],[4,24,empty]]);
  test('repeated curve idempotent',()=>{g.arc(32,24,20,0,2*Math.PI);for(let i=0;i<40;i++)g.clip();fill('red');},[[32,24,red],[4,24,empty]]);
  test('raw pixels ignore empty clip',()=>{g.clip();const data=new ImageData(new Uint8ClampedArray([0,0,255,255]),1,1);g.putImageData(data,2,2);},[[2,2,blue],[3,2,empty]]);
  test('reset drops clip and saved clips',()=>{rect(8,6,24,16);g.save();g.clip();g.reset();g.restore();fill('red');},[[2,2,red],[40,40,red]]);
  test('resize drops clip',()=>{rect(8,6,24,16);g.save();c.width=64;g.restore();fill('red');},[[2,2,red],[40,40,red]]);
  test('subpath union',()=>{g.rect(2,2,8,8);g.rect(40,30,16,12);g.clip();fill('red');},[[4,4,red],[44,34,red],[20,20,empty]]);
  test('trailing move does not enlarge rectangle',()=>{g.rect(8,6,16,12);g.moveTo(60,44);g.clip();fill('red');g.clearRect(10,8,2,2);},[[10,8,empty],[20,12,red],[40,30,empty]]);
  test('stroke obeys clip with changed pen',()=>{rect(8,6,24,16);g.beginPath();g.moveTo(0,12);g.lineTo(64,12);g.scale(2,3);g.stroke();},[[10,12,blue],[4,12,empty],[34,12,empty],[10,16,empty]]);
  test('clipped batches preserve alpha order',()=>{rect(8,6,24,16);g.fillStyle='red';g.globalAlpha=.02;for(let i=0;i<200;i++)g.fillRect(i%64,0,1,48);},[[4,12,empty],[40,12,empty]]);
  for(const value of ['invalid',null,Symbol('rule')]){let name='';try{g.clip(value);}catch(e){name=e.name;}check(name==='TypeError','invalid clip rule '+typeof value);}
  let brand='';try{CanvasRenderingContext2D.prototype.clip.call({});}catch(e){brand=e.name;}check(brand==='TypeError','clip receiver brand');
  c.remove();globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
