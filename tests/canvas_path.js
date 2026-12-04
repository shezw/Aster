/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
  const result={errors:[],cases:[]};let c,g;
  const red=[255,0,0,255],blue=[0,0,255,255],green=[0,128,0,255],empty=[0,0,0,0];
  const check=(ok,name)=>{if(!ok)result.errors.push(name);};
  const throws=(fn,name)=>{let error='none';try{fn();}catch(e){error=e.name;}check(error===name,'expected '+name+', got '+error);};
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
  test('construction transform and fill CTM',()=>{g.translate(8,6);g.rect(0,0,16,12);g.setTransform(2,0,0,3,50,40);g.fill();},[[10,8,red],[2,2,empty],[30,20,empty]]);
  test('singular fill CTM',()=>{g.translate(8,6);g.rect(0,0,16,12);g.setTransform(0,0,0,0,50,40);g.fill();},[[10,8,red],[2,2,empty]]);
  test('resize after singular CTM',()=>{g.setTransform(0,0,0,0,0,0);c.width=c.width;g.fillStyle='red';g.moveTo(2,2);g.lineTo(20,2);g.resetTransform();g.lineTo(20,18);g.closePath();g.fill();},[[18,4,red],[4,16,empty]]);
  test('mixed construction matrices',()=>{g.moveTo(2,2);g.scale(2,2);g.lineTo(10,1);g.resetTransform();g.lineTo(20,18);g.closePath();g.fill();},[[18,4,red],[4,16,empty]]);
  test('beginPath is not restored',()=>{g.rect(2,2,8,8);g.save();g.beginPath();g.rect(20,2,8,8);g.restore();g.fill();},[[4,4,empty],[22,4,red]]);
  test('restore keeps added subpaths',()=>{g.save();g.rect(2,2,8,8);g.restore();g.rect(20,2,8,8);g.fill();},[[4,4,red],[22,4,red]]);
  test('current stroke pen transform',()=>{g.moveTo(4,12);g.lineTo(28,12);g.scale(2,3);g.stroke();},[[12,9,blue],[12,15,empty],[35,12,empty]]);
  test('stroke keeps construction translation',()=>{g.translate(10,0);g.moveTo(0,12);g.lineTo(20,12);g.resetTransform();g.stroke();},[[12,12,blue],[4,12,empty],[32,12,empty]]);
  test('evenodd hole',()=>{g.rect(2,2,30,30);g.rect(10,10,10,10);g.fill('evenodd');},[[4,4,red],[14,14,empty]]);
  test('nonzero same winding',()=>{g.rect(2,2,30,30);g.rect(10,10,10,10);g.fill();},[[4,4,red],[14,14,red]]);
  test('fill closure does not close stroke',()=>{g.moveTo(4,4);g.lineTo(28,4);g.lineTo(28,28);g.fill();g.stroke();},[[9,8,red],[15,4,blue],[4,20,empty]]);
  test('quadratic curve',()=>{g.moveTo(4,28);g.quadraticCurveTo(16,4,28,28);g.lineTo(28,40);g.lineTo(4,40);g.closePath();g.fill();},[[16,20,red],[16,12,empty],[8,36,red]]);
  test('cubic curve',()=>{g.moveTo(4,32);g.bezierCurveTo(4,0,28,0,28,32);g.lineTo(28,40);g.lineTo(4,40);g.closePath();g.fill();},[[16,10,red],[16,4,empty]]);
  test('full arc',()=>{g.arc(20,20,12,0,2*Math.PI);g.fillStyle='green';g.fill();},[[20,20,green],[20,30,green],[20,34,empty]]);
  test('clockwise arc',()=>{g.arc(20,20,12,0,Math.PI);g.fill();},[[20,26,red],[20,14,empty]]);
  test('counterclockwise arc',()=>{g.arc(20,20,12,0,Math.PI,true);g.fill();},[[20,26,empty],[20,14,red]]);
  test('rotated ellipse',()=>{g.ellipse(20,20,12,6,Math.PI/2,0,2*Math.PI);g.fill();},[[20,30,red],[30,20,empty]]);
  test('arcTo tangents',()=>{g.moveTo(4,4);g.arcTo(28,4,28,28,8);g.lineTo(28,40);g.stroke();},[[16,4,blue],[28,18,blue],[28,5,empty],[20,12,empty]]);
  test('arcTo radius zero',()=>{g.moveTo(4,4);g.arcTo(28,4,28,28,0);g.lineTo(28,28);g.stroke();},[[16,4,blue],[28,16,blue]]);
  test('close then continuation',()=>{g.moveTo(4,4);g.lineTo(20,4);g.lineTo(20,20);g.closePath();g.lineTo(4,32);g.stroke();},[[4,28,blue],[16,4,blue],[8,28,empty]]);
  test('line without move',()=>{g.lineTo(4,8);g.lineTo(28,8);g.stroke();},[[16,8,blue],[16,16,empty]]);
  test('quadratic without move',()=>{g.quadraticCurveTo(4,4,28,4);g.lineTo(28,28);g.lineTo(4,28);g.fill();},[[16,16,red],[32,16,empty]]);
  test('negative rectangle',()=>{g.rect(28,28,-20,-20);g.fill();},[[16,16,red],[4,4,empty]]);
  test('invalid coordinates ignored',()=>{g.rect(4,4,12,12);g.moveTo(NaN,30);g.lineTo(Infinity,0);g.arc(20,20,-1,NaN,1);g.fill();},[[8,8,red],[20,20,empty]]);
  test('reset clears path',()=>{g.rect(4,4,12,12);c.width=c.width;g.fill();},[[8,8,empty]]);
  test('wrapped arc angles',()=>{g.arc(20,20,12,5.5,-5.5);g.lineTo(20,20);g.fill();},[[28,20,red],[14,20,empty]]);
  test('path interface failures',()=>{
    throws(()=>g.moveTo(1),'TypeError');throws(()=>g.lineTo(Symbol(),1),'TypeError');throws(()=>g.fill('invalid'),'TypeError');
    throws(()=>g.arc(1,1,-1,0,1),'IndexSizeError');throws(()=>g.ellipse(1,1,1,-1,0,0,1),'IndexSizeError');
    check(g.moveTo.name==='moveTo'&&g.moveTo.length===2&&g.arc.length===5&&g.fill.length===0,'path method metadata');
    g.rect(4,4,8,8);g.fill();
  },[[8,8,red]]);
  test('arcTo negative radius ensures initial point',()=>{throws(()=>g.arcTo(4,4,20,4,-1),'IndexSizeError');g.lineTo(20,4);g.lineTo(20,20);g.lineTo(4,20);g.fill();},[[8,8,red]]);
  c.remove();globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
