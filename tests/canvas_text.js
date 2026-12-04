/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
 const result={errors:[],cases:[],metrics:[],fonts:[],observations:[]};let c,g;
 const check=(ok,name)=>{if(!ok)result.errors.push(name);};
 const throws=(name,fn,want='TypeError')=>{let value='none';try{fn();}catch(e){value=e.name;}check(value===want,name+': '+value);};
 const fields=['width','actualBoundingBoxLeft','actualBoundingBoxRight','fontBoundingBoxAscent','fontBoundingBoxDescent','actualBoundingBoxAscent','actualBoundingBoxDescent','emHeightAscent','emHeightDescent','hangingBaseline','alphabeticBaseline','ideographicBaseline'];
 function encode(pixels) {
  const runs=[];
  let color=0, count=0;
  const flush=()=>runs.push(count+':'+color.toString(16).padStart(8,'0'));
  for(let i=0;i<pixels.length;i+=4){
   const next=((pixels[i]<<24)|(pixels[i+1]<<16)|(pixels[i+2]<<8)|pixels[i+3])>>>0;
   if(next===color){count++;continue;}
   if(count)flush();
   color=next;
   count=1;
  }
  if(count)flush();
  return runs.join(';');
 }
 const record=(name,text)=>{const m=g.measureText(text);result.metrics.push({name,text,...Object.fromEntries(fields.map(k=>[k,m[k]]))});return m;};
 function test(name,draw){try{
  if(c)c.remove();c=document.createElement('canvas');document.body.appendChild(c);c.width=192;c.height=96;g=c.getContext('2d');g.font='24px Test';draw();
  result.cases.push({name,width:192,height:96,rgbaRle:encode(g.getImageData(0,0,192,96).data)});
 }catch(e){result.errors.push(name+': '+e.name+': '+e.message);}}
 test('basic',()=>{g.fillText('Aster gy',8,40);record('basic','Aster gy');});
 test('spaces',()=>{g.fillText(' A\tB\nC\rD\f ',0,40);const a=record('spaces',' A\tB\nC\rD\f '),b=g.measureText(' A B C D  ');check(a.width===b.width,'ASCII whitespace normalization');record('empty','');record('only spaces','   ');});
 for(const [name,font,text] of [['combining','Test','A\u0301 e\u0301'],['Arabic','Arabic','العربية'],['Devanagari','Deva','नमस्ते'],['CJK','CJK','中文测试'],['mixed fallback','Test, Arabic, Deva, CJK','中 A العربية']])
  test(name,()=>{g.font='24px '+font;g.direction=name==='Arabic'?'rtl':'ltr';g.textAlign='left';g.fillText(text,8,48);record(name,text);});
 for(const family of ['IconsTTF','IconsOTF']){
  for(const size of [10,40,100])test(family+' '+size,()=>{g.font=size+'px '+family;g.fillText('\ue000',8,80);const m=record(family+' '+size,'\ue000');check(Math.abs(m.width-size)<.001,'icon advance '+family+size);check(Math.abs(m.actualBoundingBoxAscent-size*.75)<.001,'icon ascent '+family+size);});
  test(family+' ligature',()=>{g.font='40px '+family;g.fillText('home',8,60);check(g.measureText('home').width===(globalThis.__asterNominalText?48:g.measureText('\ue000').width),'icon glyph advances '+family);});
 }
 for(const baseline of ['alphabetic','top','middle','bottom','hanging','ideographic'])test('baseline '+baseline,()=>{g.textBaseline=baseline;g.fillText('Hgy',8,48);record('baseline '+baseline,'Hgy');});
 for(const dir of ['ltr','rtl'])for(const align of ['start','end','left','right','center'])test(dir+' '+align,()=>{g.direction=dir;g.textAlign=align;g.fillText('ABC',96,48);record(dir+' '+align,'ABC');});
 test('stroke',()=>{g.lineWidth=1.5;g.strokeStyle='blue';g.strokeText('Aster',8,50);});
 test('maxWidth stroke',()=>{g.lineWidth=2;g.strokeText('Aster',8,50,35);});
 test('maxWidth icon stroke',()=>{
  g.font='40px IconsTTF';g.lineWidth=2;g.strokeText('\ue000',20,60,16);
  const ref=document.createElement('canvas');ref.width=192;ref.height=96;const r=ref.getContext('2d');r.lineWidth=2;
  const polygon=[[100,300],[500,750],[900,300],[800,300],[800,0],[570,0],[570,230],[430,230],[430,0],[200,0],[200,300]];
  polygon.forEach(([x,y],i)=>r[i?'lineTo':'moveTo'](20+x*.016,60-y*.04));r.closePath();r.stroke();
  const actual=g.getImageData(0,0,192,96).data,want=r.getImageData(0,0,192,96).data;
  result.observations.push({name:'stroke after glyph condensation',maxPixelDifference:actual.reduce((maximum,v,i)=>Math.max(maximum,Math.abs(v-want[i])),0)});
 });
 test('maxWidth fill',()=>{g.fillText('Aster',8,50,35);});
 test('affine',()=>{g.transform(1,.15,-.2,1,10,2);g.fillText('Aster',8,45);});
 test('gradient',()=>{const p=g.createLinearGradient(0,0,192,0);p.addColorStop(0,'red');p.addColorStop(1,'blue');g.fillStyle=p;g.fillText('Aster Aster',0,48);});
 test('pattern',()=>{const t=document.createElement('canvas');t.width=t.height=8;const p=t.getContext('2d');p.fillStyle='red';p.fillRect(0,0,4,8);p.fillStyle='blue';p.fillRect(4,0,4,8);g.fillStyle=g.createPattern(t,'repeat');g.fillText('Aster',8,48);});
 test('clip and alpha',()=>{g.rect(10,15,45,30);g.clip();g.globalAlpha=.5;g.fillText('Aster',8,48);});
 test('path preserved',()=>{g.rect(170,8,8,8);g.fillText('text',8,48);g.fillStyle='red';g.fill();check(g.isPointInPath(174,12)&&!g.isPointInPath(20,40),'text changed current path');});
 test('nonfinite no drawing',()=>{for(const values of [[NaN,0],[0,Infinity],[0,0,NaN],[0,0,Infinity],[0,0,0],[0,0,-1]])g.fillText('A',...values);check(g.getImageData(0,0,192,96).data.every(v=>!v),'nonfinite/maxWidth drew');});
 try{
  g.reset();check(g.font==='10px sans-serif'&&g.textAlign==='start'&&g.textBaseline==='alphabetic'&&g.direction==='inherit','text defaults');
  g.font='24px Test';g.direction='rtl';g.textAlign='center';g.textBaseline='middle';g.save();g.font='12px serif';g.direction='ltr';g.textAlign='right';g.textBaseline='top';g.restore();
  check(g.font==='24px Test'&&g.direction==='rtl'&&g.textAlign==='center'&&g.textBaseline==='middle','saved text state');
  for(const invalid of ['garbage','12px','inherit','var(--font)','-2px Test','normal normal normal normal normal 12px Test']){const before=g.font;g.font=invalid;check(g.font===before,'invalid font: '+invalid);}
  for(const valid of ['italic bold 12px Test','oblique 14px "Test", sans-serif','normal 400 16px/2 Test','0px Test','150% Test','2em Test','calc(10px + 2px) Test']){g.font=valid;result.fonts.push({input:valid,output:g.font});}
  c.style.fontSize='20px';g.font='2em Test';check(g.font==='40px Test','relative canvas font: '+g.font);c.style.fontSize='30px';check(g.font==='40px Test','font unexpectedly live');
  c.remove();g.font='2em Test';check(g.font==='20px Test','detached relative font: '+g.font);document.body.appendChild(c);
  g.font='24px Test';g.textAlign='left';g.textBaseline='alphabetic';const m=g.measureText('A');check(m instanceof TextMetrics&&Object.prototype.toString.call(m)==='[object TextMetrics]','TextMetrics brand');
  const width=m.width;try{m.width=123;}catch(_){}check(m.width===width,'TextMetrics mutability');throws('constructor',()=>new TextMetrics());throws('metric receiver',()=>Object.getOwnPropertyDescriptor(TextMetrics.prototype,'width').get.call({}));
  throws('missing text',()=>g.measureText());throws('missing xy',()=>g.fillText('a',0));throws('Symbol text',()=>g.measureText(Symbol()));throws('Symbol font',()=>{g.font=Symbol();});throws('Symbol align',()=>{g.textAlign=Symbol();});
  throws('wrong receiver',()=>g.fillText.call({},'a',0,0));check(g.fillText.length===3&&g.strokeText.length===3&&g.measureText.length===1,'method arity');
  g.scale(2,3);check(g.measureText('A').width===width,'metrics affected by CTM');g.resetTransform();
  c.width=c.width;check(g.font==='10px sans-serif'&&g.textAlign==='start'&&g.textBaseline==='alphabetic'&&g.direction==='inherit','resize text reset');
 }catch(e){result.errors.push('interface: '+e.name+': '+e.message);}
 if(c)c.remove();globalThis.__wptResults=result;globalThis.__wptFinished=true;console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
