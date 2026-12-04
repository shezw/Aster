/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(async()=>{
 const result={errors:[],cases:[]},load=name=>new Promise((resolve,reject)=>{const i=new Image();i.onload=()=>resolve(i);i.onerror=()=>reject(Error(name));i.src=name;});
 const scene=(name,draw)=>{
  const a=document.createElement('canvas'),b=document.createElement('canvas');a.width=b.width=80;a.height=b.height=64;
  const s=a.getContext('2d'),d=b.getContext('2d');s.font=d.font='18px Test';s.globalAlpha=.7;draw(s);
  d.fillStyle='green';d.fillRect(0,0,80,64);d.fillStyle='black';d.globalAlpha=.7;d.globalCompositeOperation='copy';draw(d);
  const expected=s.getImageData(0,0,80,64).data,actual=d.getImageData(0,0,80,64).data;
  let max=0,ink=0;for(let i=0;i<expected.length;i+=4){ink+=expected[i+3]>0;
   for(let k=0;k<4;k++){const x=k===3?expected[i+k]:expected[i+k]*expected[i+3]/255,y=k===3?actual[i+k]:actual[i+k]*actual[i+3]/255;max=Math.max(max,Math.abs(x-y));}}
  if(max>3||!ink)result.errors.push(name+' max='+max+' ink='+ink);result.cases.push({name,max,ink});
 };
 try{
  const png=await load('quadrants.png'),jpg=await load('baseline.jpg');
  scene('PNG crop copy',g=>g.drawImage(png,0,0,4,4,10,8,40,32));
  scene('JPEG copy',g=>g.drawImage(jpg,10,8,40,32));
  scene('filled text copy',g=>g.fillText('Aster',10,28));scene('stroke text copy',g=>g.strokeText('Aster',10,28));
  if(globalThis.__canvasSVG!==false){const svg=await load('fixed.svg');scene('SVG copy',g=>g.drawImage(svg,10,8,40,32));scene('SVG crop copy',g=>g.drawImage(svg,4,0,4,4,10,8,40,32));}
 }catch(e){result.errors.push(e.name+': '+e.message);}
 globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})();
