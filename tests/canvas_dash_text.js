/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
 const result={errors:[],cases:[]};
 try{
  for(const [font,text] of [['Test','Aster'],['IconsTTF','\ue001'],['IconsOTF','\ue001']]){
   const sums=[];let width;
   for(const dashed of [false,true]){
    const c=document.createElement('canvas');c.width=256;c.height=64;const g=c.getContext('2d');
    g.font='40px '+font;g.lineWidth=2;g.setLineDash(dashed?[3,2]:[]);
    const measured=g.measureText(text).width;if(width!==undefined&&measured!==width)throw Error('dash changes text metrics');width=measured;
    g.strokeText(text,8,48);const data=g.getImageData(0,0,256,64).data;
    sums.push(data.reduce((sum,v,i)=>sum+(i%4===3?v:0),0));
   }
   if(!(sums[0]>0&&sums[1]>sums[0]*.25&&sums[1]<sums[0]*.95))throw Error('text dash coverage '+font+': '+sums);
   result.cases.push({font,solid:sums[0],dashed:sums[1],width});
  }
 }catch(e){result.errors.push(e.message);}
 console.log('ASTER_CANVAS='+JSON.stringify(result));
})();
