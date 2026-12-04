/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
 const result={errors:[],cases:[],observations:[]},check=(v,n)=>{if(!v)result.errors.push(n);};
 const scene=(name,draw)=>{
  const c=document.createElement('canvas');c.width=c.height=64;const g=c.getContext('2d');
  g.lineWidth=6;g.strokeStyle='black';draw(g);
  const rgba=g.getImageData(0,0,64,64).data,alpha=[],hits=[];
  for(let y=0;y<64;y++)for(let x=0;x<64;x++)alpha.push(rgba[(y*64+x)*4+3]);
  for(let y=0;y<64;y+=4)for(let x=0;x<64;x+=4)hits.push(g.isPointInStroke(x+.5,y+.5)?1:0);
  const rle=a=>{const b=[];for(let i=0;i<a.length;){let j=i+1;while(j<a.length&&a[j]===a[i])j++;b.push(a[i],j-i);i=j;}return b;};
  result.cases.push({name,width:64,height:64,alpha:rle(alpha),hits:rle(hits)});return g;
 };
 try{
  for(const cap of ['butt','round','square'])for(const offset of [0,3,-3])
   scene('line '+cap+' '+offset,g=>{g.lineCap=cap;g.setLineDash([8,8]);g.lineDashOffset=offset;g.beginPath();g.moveTo(8,32);g.lineTo(56,32);g.stroke();});
  scene('odd',g=>{g.setLineDash([4,3,2]);g.beginPath();g.moveTo(8,32);g.lineTo(56,32);g.stroke();});
  for(const cap of ['butt','round','square'])scene('dots '+cap,g=>{g.lineCap=cap;g.setLineDash([0,8]);g.beginPath();g.moveTo(8,32);g.lineTo(56,32);g.stroke();});
  scene('all zero',g=>{g.setLineDash([0,0]);g.beginPath();g.moveTo(8,32);g.lineTo(56,32);g.stroke();});
  scene('zero gaps',g=>{g.setLineDash([8,0]);g.beginPath();g.moveTo(8,32);g.lineTo(32,32);g.lineTo(32,56);g.stroke();});
  for(const segmented of [false,true])scene('segmented '+segmented,g=>{g.setLineDash([5.5,3.5]);g.beginPath();g.moveTo(8,32);if(segmented)for(let x=10;x<56;x+=2)g.lineTo(x,32);g.lineTo(56,32);g.stroke();});
  for(const dash of [[],[200,10],[31,9],[35,10],[0,8]])scene('closed '+dash.join(','),g=>{g.setLineDash(dash);g.beginPath();g.rect(20,20,32,24);g.stroke();});
  for(const segmented of [false,true])scene('fractional phase '+segmented,g=>{g.setLineDash([6.5,3.5]);g.beginPath();g.moveTo(8,32);if(segmented){g.lineTo(14,32);g.lineTo(17.75,32);g.lineTo(24.25,32);}g.lineTo(56,32);g.stroke();});
  for(const join of ['miter','round','bevel'])scene('corner '+join,g=>{g.lineJoin=join;g.setLineDash([18,7]);g.beginPath();g.moveTo(8,48);g.lineTo(32,16);g.lineTo(56,48);g.stroke();});
  scene('subpaths',g=>{g.setLineDash([8,8]);g.lineDashOffset=-3;g.beginPath();g.moveTo(8,20);g.lineTo(56,20);g.moveTo(8,44);g.lineTo(56,44);g.stroke();});
  for(const cap of ['butt','round','square'])scene('curve '+cap,g=>{g.lineCap=cap;g.setLineDash([9,5]);g.lineDashOffset=2;g.beginPath();g.moveTo(8,52);g.bezierCurveTo(12,-16,52,80,56,12);g.stroke();});
  scene('transformed',g=>{g.scale(1.5,.75);g.setLineDash([8,6]);g.beginPath();g.moveTo(4,40);g.lineTo(40,40);g.stroke();});
  scene('gradient',g=>{const p=g.createLinearGradient(0,0,64,0);p.addColorStop(0,'red');p.addColorStop(1,'blue');g.strokeStyle=p;g.setLineDash([8,8]);g.beginPath();g.moveTo(8,32);g.lineTo(56,32);g.stroke();});
  scene('pattern',g=>{const c=document.createElement('canvas');c.width=c.height=2;const p=c.getContext('2d');p.fillRect(0,0,2,2);g.strokeStyle=g.createPattern(c,'repeat');g.setLineDash([8,8]);g.beginPath();g.moveTo(8,32);g.lineTo(56,32);g.stroke();});
  scene('strokeRect',g=>{g.setLineDash([35,10]);g.strokeRect(20,20,32,24);g.beginPath();g.rect(20,20,32,24);});
  scene('Path2D',g=>{g.setLineDash([35,10]);const p=new Path2D();p.rect(20,20,32,24);g.stroke(p);g.beginPath();g.rect(20,20,32,24);});
  scene('clip and alpha',g=>{g.beginPath();g.rect(12,16,36,32);g.clip();g.globalAlpha=.5;g.setLineDash([8,8]);g.beginPath();g.moveTo(8,32);g.lineTo(56,32);g.stroke();});
  const g=document.createElement('canvas').getContext('2d'),list=[1,2,3];g.setLineDash(list);list[0]=9;
  check(String(g.getLineDash())==='1,2,3,1,2,3','odd copy');const copy=g.getLineDash();copy[0]=11;check(g.getLineDash()[0]===1,'returned copy');
  g.lineDashOffset=-3;g.save();g.setLineDash([6,7]);g.lineDashOffset=2;g.restore();check(String(g.getLineDash())==='1,2,3,1,2,3'&&g.lineDashOffset===-3,'saved state');
  for(const v of [[-1,2],[NaN],[Infinity]]){g.setLineDash(v);check(g.getLineDash()[0]===1,'ignore invalid');}
  g.lineDashOffset=Infinity;check(g.lineDashOffset===-3,'offset finite');
  const order=[];g.setLineDash([{valueOf(){order.push(1);return -1;}},{valueOf(){order.push(2);return 3;}}]);check(String(order)==='1,2','conversion completes before rejection');
  for(const v of [undefined,null,1,'12',{},[Symbol()],[1n]]){let error='none';try{g.setLineDash(v);}catch(e){error=e.name;}check(error==='TypeError','sequence '+typeof v+': '+error);}
  g.setLineDash(new Set([2,3]));check(String(g.getLineDash())==='2,3','iterator');
  g.reset();check(g.getLineDash().length===0&&g.lineDashOffset===0,'reset');g.setLineDash([2,3]);g.canvas.width=7;check(!g.getLineDash().length,'resize');
  result.observations.push({name:'arities',set:g.setLineDash.length,get:g.getLineDash.length});
 }catch(e){result.errors.push(e.name+': '+e.message);}
 globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})();
