/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(()=>{
  const result={errors:[],dimensions:[],pixels:[],matrix:null},check=(v,name)=>{if(!v)result.errors.push(name);};
  const error=(f,name)=>{try{f();return 'none';}catch(e){check(e.name===name,'error '+name+' got '+e.name);return e.name;}};
  const at=(g,x,y)=>Array.from(g.getImageData(x,y,1,1).data);
  const pixel=(g,x,y,expected,name)=>{const actual=at(g,x,y);check(actual.every((v,i)=>Math.abs(v-expected[i])<=1),name+': '+actual);result.pixels.push(actual);};
  try{
    const c=document.createElement('canvas');document.body.appendChild(c);
    check(c instanceof HTMLCanvasElement,'element interface');check(c.width===300&&c.height===150,'default size');
    for(const value of ['', '-1','+2','2.5','4294967295','2147483647','2147483648','10px','0x10']){
      c.setAttribute('width',value);result.dimensions.push([value,c.width]);
    }
    c.width=32;c.height=24;
    error(()=>c.getContext(),'TypeError');error(()=>c.getContext(Symbol()),'TypeError');
    check(c.getContext('unknown')===null&&c.getContext('2D')===null,'unsupported contexts');
    const g=c.getContext('2d');check(g instanceof CanvasRenderingContext2D&&g.canvas===c,'context interface');
    check(Object.prototype.toString.call(c)==='[object HTMLCanvasElement]'&&g.fillRect.name==='fillRect'&&g.fillRect.length===4&&ImageData.length===2,'interface metadata');
    check(c.getContext('webgl')===null,'bound context excludes other mode');
    check(g===c.getContext('2d'),'stable context identity');
    error(()=>new CanvasRenderingContext2D(),'TypeError');error(()=>g.fillRect.call({},0,0,1,1),'TypeError');
    error(()=>g.fillRect(0,0),'TypeError');
    check(g.fillStyle==='#000000'&&g.lineWidth===1&&g.lineCap==='butt'&&g.lineJoin==='miter'&&g.miterLimit===10,'default paint');
    g.globalAlpha=.1;check(g.globalAlpha===.1,'double alpha');g.globalAlpha=NaN;check(g.globalAlpha===.1,'invalid alpha ignored');
    g.lineWidth=2.25;g.lineWidth=0;check(g.lineWidth===2.25,'invalid width ignored');
    g.fillStyle='red';g.fillStyle='this is not a color';check(g.fillStyle==='#ff0000','color validation');
    g.fillStyle='rgba(255, 0, 0, 0.5)';check(g.fillStyle==='rgba(255, 0, 0, 0.5)','color alpha serialization');
    g.save();g.translate(3,4);g.rotate(Math.PI/2);g.scale(2,3);
    const matrix=g.getTransform();check(matrix instanceof DOMMatrix,'matrix interface');result.matrix=[matrix.a,matrix.b,matrix.c,matrix.d,matrix.e,matrix.f];
    matrix.e=100;check(g.getTransform().e===3,'matrix snapshot');g.restore();check(g.getTransform().isIdentity,'restore transform');
    g.setTransform({a:2,d:3,e:4});check(g.getTransform().a===2&&g.getTransform().f===0,'matrix dictionary');
    error(()=>g.setTransform({a:1,m11:2}),'TypeError');g.resetTransform();
    c.width=c.width;check(g===c.getContext('2d')&&g.fillStyle==='#000000'&&g.lineWidth===1&&g.globalAlpha===1,'same width reset');
    g.restore();check(g.fillStyle==='#000000','reset clears stack');
    g.fillStyle='red';g.fillRect(0,0,16,16);g.save();g.globalAlpha=.5;g.fillStyle='blue';g.fillRect(8,4,16,16);g.restore();
    pixel(g,2,2,[255,0,0,255],'red');pixel(g,10,6,[127,0,128,255],'overlap');pixel(g,20,6,[0,0,255,128],'alpha');
    g.globalAlpha=0;g.translate(2,2);g.clearRect(0,0,2,2);g.resetTransform();pixel(g,2,2,[0,0,0,0],'clear ignores alpha');
    g.globalAlpha=1;g.fillStyle='green';g.fillRect(0,0,32,24);g.translate(16,12);g.rotate(Math.PI/4);g.clearRect(-4,-4,8,8);g.resetTransform();
    pixel(g,16,12,[0,0,0,0],'rotated clear');pixel(g,1,1,[0,128,0,255],'clear preserves outside');
    const data=new ImageData(new Uint8ClampedArray([255,128,64,255,0,255,0,128,0,0,255,255,10,20,30,255]),2);
    check(data.width===2&&data.height===2&&data.data instanceof Uint8ClampedArray&&data.colorSpace==='srgb','ImageData interface');
    g.globalAlpha=0;g.translate(50,50);g.putImageData(data,0,0);g.resetTransform();g.globalAlpha=1;
    pixel(g,0,0,[255,128,64,255],'put ignores drawing state');pixel(g,1,0,[0,255,0,128],'put alpha');
    g.putImageData(data,10,10,1,1,1,1);pixel(g,11,11,[10,20,30,255],'dirty pixel');
    const read=g.getImageData(2,2,-2,-2);check(read.width===2&&read.height===2&&read.data[0]===255,'negative read dimensions');
    error(()=>g.getImageData(0,0,0,1),'IndexSizeError');error(()=>g.putImageData({},0,0),'TypeError');
    check(g.createImageData(data).data.every(v=>v===0),'createImageData transparent');
    const clone=c.cloneNode();check(clone.width===32&&clone.height===24,'clone dimensions');
    pixel(clone.getContext('2d'),0,0,[0,0,0,0],'clone omits pixels');
    c.remove();g.fillStyle='red';g.fillRect(0,0,2,2);pixel(g,0,0,[255,0,0,255],'detached context');
    const inert=document.implementation.createHTMLDocument();inert.body.appendChild(c);check(g.canvas===c&&c.getContext('2d')===g,'adopted identity');
    document.body.appendChild(c);c.setAttribute('height','24');pixel(g,0,0,[0,0,0,0],'attribute reset');
    c.removeAttribute('width');check(c.width===300,'removed width default');
    c.remove();
  }catch(e){result.errors.push(e.name+': '+e.message);}
  globalThis.__wptResults=result;globalThis.__wptFinished=true;
  console.log('ASTER_CANVAS='+JSON.stringify(result));
})()
