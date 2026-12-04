/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
 const result={errors:[],cases:[]},check=(v,n)=>{if(!v)result.errors.push(n);};
 const c=document.createElement('canvas');c.width=264;c.height=73;const g=c.getContext('2d');
 const pixel=(x,y)=>Array.from(g.getImageData(x,y,1,1).data);
 const expect=(x,y,v,n)=>check(pixel(x,y).every((a,i)=>Math.abs(a-v[i])<=1),n+' '+x+','+y);
 const reset=()=>{g.reset();g.fillStyle='red';g.fillRect(0,0,c.width,c.height);};
 try{
  for(const mode of ['copy','source-in','source-out','destination-in','destination-atop']){
   reset();g.globalCompositeOperation=mode;g.fillStyle='blue';g.fillRect(127,31,130,34);
   for(const y of [0,30,31,32,63,64,65,72])for(const x of [0,126,127,128,255,256,257,263]){
    const inside=x>=127&&x<257&&y>=31&&y<65;
    const color=!inside||mode==='source-out'?[0,0,0,0]:mode==='destination-in'||mode==='destination-atop'?[255,0,0,255]:[0,0,255,255];
    expect(x,y,color,mode);
   }
   g.globalCompositeOperation='source-over';g.fillStyle='green';g.fillRect(0,0,1,1);expect(0,0,[0,128,0,255],'origin reset');
   result.cases.push(mode);
  }
  reset();g.save();g.beginPath();g.moveTo(0,0);g.lineTo(264,0);g.lineTo(0,73);g.closePath();g.clip();
  g.globalCompositeOperation='copy';g.fillStyle='blue';g.fillRect(127,31,130,34);g.restore();
  expect(0,0,[0,0,0,0],'mask outside source');expect(128,32,[0,0,255,255],'mask inside');expect(256,64,[255,0,0,255],'mask outside');
  result.cases.push('complex mask across tiles');
  reset();g.globalCompositeOperation='multiply';g.fillStyle='rgba(255,255,255,.5)';g.translate(128,32);g.fillRect(0,0,10,10);g.resetTransform();
  expect(0,0,[255,0,0,255],'bounded mode keeps outside');expect(129,33,[255,0,0,255],'multiply white');result.cases.push('bounded transformed source');
  reset();const source=document.createElement('canvas');source.width=2;source.height=1;const s=source.getContext('2d');s.fillStyle='blue';s.fillRect(0,0,1,1);
  g.globalCompositeOperation='copy';g.fillStyle=g.createPattern(source,'repeat');g.fillRect(0,0,264,73);
  for(const x of [0,127,128,255,256,263])expect(x,64,x%2?[0,0,0,0]:[0,0,255,255],'pattern tile');result.cases.push('pattern phase across tiles');
  reset();g.save();g.beginPath();g.rect(129,33,4,4);g.clip();g.globalCompositeOperation='copy';g.globalAlpha=0;g.fillRect(0,0,1,1);g.restore();
  expect(130,34,[0,0,0,0],'transparent source clears clip');expect(128,32,[255,0,0,255],'transparent source preserves outside');result.cases.push('empty source integer clip');
  reset();g.globalCompositeOperation='copy';g.globalAlpha=0;g.drawImage(source,0,0);expect(260,70,[0,0,0,0],'transparent image clears whole');result.cases.push('transparent image');
  reset();g.globalCompositeOperation='copy';g.fillText('',0,0);expect(260,70,[0,0,0,0],'empty text clears whole');result.cases.push('empty text');
 }catch(e){result.errors.push(e.name+': '+e.message);}
 globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})();
