/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(function(access,nodeState,matrix2D,pathAccess,gradientAccess,patternAccess,createCtx2D,ctx2DNode,ctx2DSetObjStyle,ctx2DInstallFallbacks){
  'use strict';
  const key=Symbol('canvas context'),creation=Symbol('create context');
  const define=(p,n,v)=>{Object.defineProperty(v,'name',{value:n,configurable:true});Object.defineProperty(p,n,{value:v,writable:true,enumerable:true,configurable:true});};
  const accessor=(p,n,get,set)=>{Object.defineProperty(get,'name',{value:'get '+n,configurable:true});if(set)Object.defineProperty(set,'name',{value:'set '+n,configurable:true});Object.defineProperty(p,n,{get,set,enumerable:true,configurable:true});};
  const need=(count,n)=>{if(count<n)throw new TypeError('Not enough arguments');};
  const domString=value=>{if(typeof value==='symbol')throw new TypeError('Cannot convert Symbol to string');return String(value);};
  const wellFormed=Function.prototype.call.bind(String.prototype.toWellFormed);
  const context=self=>ctx2DNode(self);
  let image,pathHandle,isPath,gradientHandle,isGradient,patternHandle,isPattern;

  class CanvasGradient {
    #handle;
    constructor(...args){if(args[0]!==creation)throw new TypeError('Illegal constructor');this.#handle=args[1];}
    static {
      gradientHandle=self=>self.#handle;
      isGradient=self=>self!==null&&(typeof self==='object'||typeof self==='function')&&#handle in self;
    }
  }
  const finiteNumber=value=>{value=+value;if(!Number.isFinite(value))throw new TypeError('Non-finite gradient value');return value;};
  define(CanvasGradient.prototype,'addColorStop',function addColorStop(offset,color){
    const handle=gradientHandle(this);need(arguments.length,2);offset=finiteNumber(offset);
    if(typeof color==='symbol')throw new TypeError('Cannot convert Symbol to string');color=String(color);
    gradientAccess(2,handle,offset,color);
  });
  Object.defineProperty(CanvasGradient.prototype,Symbol.toStringTag,{value:'CanvasGradient',configurable:true});
  class CanvasPattern {
    #handle;
    constructor(...args){if(args[0]!==creation)throw new TypeError('Illegal constructor');this.#handle=args[1];}
    static {
      patternHandle=self=>self.#handle;
      isPattern=self=>self!==null&&(typeof self==='object'||typeof self==='function')&&#handle in self;
    }
  }
  define(CanvasPattern.prototype,'setTransform',function setTransform(){
    const handle=patternHandle(this),matrix=matrix2D(arguments[0]);if(matrix.every(Number.isFinite))patternAccess(1,handle,...matrix);
  });
  Object.defineProperty(CanvasPattern.prototype,Symbol.toStringTag,{value:'CanvasPattern',configurable:true});
  class Path2D {
    #handle;
    constructor(...args){
      let value=args[0];
      if(isPath(value))value=pathHandle(value);
      else if(value!==undefined){if(typeof value==='symbol')throw new TypeError('Cannot convert Symbol to string');value=String(value);}
      this.#handle=pathAccess(0,value);
    }
    static {
      pathHandle=self=>self.#handle;
      isPath=self=>self!==null&&(typeof self==='object'||typeof self==='function')&&#handle in self;
    }
  }
  const proto=CanvasRenderingContext2D.prototype;
  Object.defineProperty(HTMLCanvasElement.prototype,Symbol.toStringTag,{value:'HTMLCanvasElement',configurable:true});
  const dictionary=value=>{
    if(value===undefined||value===null)return {};
    if(typeof value!=='object'&&typeof value!=='function')throw new TypeError('Expected a settings dictionary');
    return value;
  };
  const enumSetting=(value,values,initial)=>{
    if(value===undefined)return initial;value=domString(value);
    if(!values.includes(value))throw new TypeError('Invalid context setting');return value;
  };
  const contextOptions=value=>{
    const o=dictionary(value);
    const alpha=o.alpha;
    enumSetting(o.colorSpace,['srgb','display-p3'],'srgb');
    enumSetting(o.colorType,['unorm8','float16'],'unorm8');
    const desynchronized=!!o.desynchronized;
    const tone=dictionary(o.toneMapping);enumSetting(tone.mode,['standard','extended'],'standard');
    const read=o.willReadFrequently;
    void desynchronized;return [alpha===undefined?true:!!alpha,!!read];
  };
  define(HTMLCanvasElement.prototype,'getContext',function getContext(id){
    access(this,0);need(arguments.length,1);if(typeof id==='symbol')throw new TypeError('Cannot convert Symbol to string');id=String(id);if(id!=='2d')return null;
    const state=nodeState(this);if(state[key])return state[key];
    const options=contextOptions(arguments[1]);if(state[key])return state[key];
    if(!access(this,1,...options))return null;
    const result=createCtx2D(this);state[key]=result;
    return result;
  });
  define(proto,'setLineDash',function setLineDash(segments){
    const n=context(this);need(arguments.length,1);
    if(segments===null||(typeof segments!=='object'&&typeof segments!=='function'))throw new TypeError('Dash sequence required');
    const values=[];let invalid=false;
    for(const segment of segments){const value=+segment;invalid=invalid||!Number.isFinite(value)||value<0;
      if(values.length===4096)throw new RangeError('Dash list limit');values.push(value);}
    if(!invalid)access(n,27,values);
  });
  define(proto,'getContextAttributes',function getContextAttributes(){
    const options=access(context(this),25);
    return {alpha:!!(options&1),desynchronized:false,colorSpace:'srgb',toneMapping:{mode:'standard'},colorType:'unorm8',willReadFrequently:!!(options&2)};
  });
  define(proto,'createLinearGradient',function createLinearGradient(x0,y0,x1,y1){
    context(this);need(arguments.length,4);
    return new CanvasGradient(creation,gradientAccess(0,finiteNumber(x0),finiteNumber(y0),finiteNumber(x1),finiteNumber(y1)));
  });
  define(proto,'createRadialGradient',function createRadialGradient(x0,y0,r0,x1,y1,r1){
    context(this);need(arguments.length,6);
    return new CanvasGradient(creation,gradientAccess(1,finiteNumber(x0),finiteNumber(y0),finiteNumber(r0),finiteNumber(x1),finiteNumber(y1),finiteNumber(r1)));
  });
  define(proto,'createPattern',function createPattern(image,repetition){
    const n=context(this);need(arguments.length,2);access(n,18,image);
    if(typeof repetition==='symbol')throw new TypeError('Cannot convert Symbol to string');repetition=repetition===null?'':String(repetition);
    const handle=patternAccess(0,n,image,repetition);return handle===null?null:new CanvasPattern(creation,handle);
  });
  for(const [name,op] of [['fillText',23],['strokeText',24]])
    define(proto,name,function(text,x,y){
      const n=context(this);need(arguments.length,3);text=wellFormed(domString(text));x=+x;y=+y;
      if(arguments[3]===undefined)access(n,op,text,x,y);else access(n,op,text,x,y,+arguments[3]);
    });
  let textMetrics;
  class TextMetrics {
    #values;
    constructor(...args){if(args[0]!==creation)throw new TypeError('Illegal constructor');this.#values=args[1];}
    static {textMetrics=self=>self.#values;}
  }
  for(const [index,name] of ['width','actualBoundingBoxLeft','actualBoundingBoxRight','fontBoundingBoxAscent','fontBoundingBoxDescent',
    'actualBoundingBoxAscent','actualBoundingBoxDescent','emHeightAscent','emHeightDescent','hangingBaseline','alphabeticBaseline','ideographicBaseline'].entries())
    accessor(TextMetrics.prototype,name,function(){return textMetrics(this)[index];});
  Object.defineProperty(TextMetrics.prototype,Symbol.toStringTag,{value:'TextMetrics',configurable:true});
  define(proto,'measureText',function measureText(text){const n=context(this);need(arguments.length,1);return new TextMetrics(creation,access(n,22,wellFormed(domString(text))));});

  const pointRadius=value=>{
    if(value==null||typeof value==='object'||typeof value==='function'){
      value=value??{};const member=(k,d)=>{const v=value[k];return v===undefined?d:+v;};
      member('w',1);const x=member('x',0),y=member('y',0);member('z',0);return [x,y];
    }
    const n=+value;return [n,n];
  };
  function radii(value){
    const values=[];let count=0,iterator;
    if(value!==null&&(typeof value==='object'||typeof value==='function'))iterator=value[Symbol.iterator];
    if(iterator!=null){
      if(typeof iterator!=='function')throw new TypeError('Radius iterator is not callable');
      for(const item of {[Symbol.iterator]:()=>iterator.call(value)}){const pair=pointRadius(item);if(count<4)values.push(pair);count++;}
    }else{values.push(pointRadius(value));count=1;}
    return {values,count};
  }
  function makeRoundRect(receiver,build){
    return function roundRect(x,y,w,h){
      const n=receiver(this);need(arguments.length,4);const coords=[+x,+y,+w,+h];
      const {values,count}=radii(arguments[4]===undefined?0:arguments[4]);
      if(!coords.every(Number.isFinite))return;
      if(count<1||count>4)throw new RangeError('One to four radii required');
      for(const pair of values){if(!pair.every(Number.isFinite))return;if(pair.some(v=>v<0))throw new RangeError('Negative radius');}
      const indexes=count===1?[0,0,0,0]:count===2?[0,1,0,1]:count===3?[0,1,2,1]:[0,1,2,3];
      build(n,9,...coords,...indexes.flatMap(i=>values[i]));
    };
  }
  define(proto,'roundRect',makeRoundRect(context,(n,op,...v)=>access(n,13,op,...v)));
  function installPaths(target,receiver,build){
    define(target,'closePath',function closePath(){build(receiver(this),1);});
    for(const [name,op] of [['moveTo',2],['lineTo',3]])
      define(target,name,function(x,y){const n=receiver(this);need(arguments.length,2);build(n,op,+x,+y);});
    define(target,'quadraticCurveTo',function quadraticCurveTo(cx,cy,x,y){const n=receiver(this);need(arguments.length,4);build(n,4,+cx,+cy,+x,+y);});
    define(target,'bezierCurveTo',function bezierCurveTo(ax,ay,bx,by,x,y){const n=receiver(this);need(arguments.length,6);build(n,5,+ax,+ay,+bx,+by,+x,+y);});
    define(target,'rect',function rect(x,y,w,h){const n=receiver(this);need(arguments.length,4);build(n,6,+x,+y,+w,+h);});
    define(target,'ellipse',function ellipse(x,y,rx,ry,rotation,start,end){const n=receiver(this);need(arguments.length,7);build(n,7,+x,+y,+rx,+ry,+rotation,+start,+end,!!arguments[7]);});
    define(target,'arc',function arc(x,y,r,start,end){const n=receiver(this);need(arguments.length,5);x=+x;y=+y;r=+r;start=+start;end=+end;build(n,7,x,y,r,r,0,start,end,!!arguments[5]);});
    define(target,'arcTo',function arcTo(x1,y1,x2,y2,radius){const n=receiver(this);need(arguments.length,5);build(n,8,+x1,+y1,+x2,+y2,+radius);});
    define(target,'roundRect',makeRoundRect(receiver,build));
  }
  installPaths(Path2D.prototype,pathHandle,(n,op,...v)=>pathAccess(1,n,op,...v));
  define(Path2D.prototype,'addPath',function addPath(path){
    const target=pathHandle(this);need(arguments.length,1);const source=pathHandle(path);
    const m=matrix2D(arguments[1],!pathAccess(3,source));if(m.every(Number.isFinite))pathAccess(2,target,source,...m);
  });
  Object.defineProperty(Path2D.prototype,Symbol.toStringTag,{value:'Path2D',configurable:true});
  const fillRule=rule=>{
    if(rule===undefined)rule='nonzero';
    if(typeof rule==='symbol')throw new TypeError('Cannot convert Symbol to string');rule=String(rule);
    if(rule!=='nonzero'&&rule!=='evenodd')throw new TypeError('Invalid fill rule');return rule==='evenodd';
  };
  function styleObjFallback(index,value){
    if(isGradient(value)){ctx2DSetObjStyle(this,index,gradientHandle(value),value);return;}
    if(isPattern(value)){ctx2DSetObjStyle(this,index,patternHandle(value),value);return;}
    const n=context(this);
    if(typeof value==='symbol')throw new TypeError('Cannot convert Symbol to string');
    value=String(value);if(value.trim().toLowerCase()==='currentcolor')value=getComputedStyle(n).color;
    if(access(n,9,index,value)===true)ctx2DSetObjStyle(this,index,null,null);
  }
  function fillFallback(){
    const n=context(this),hasPath=arguments.length>=2||isPath(arguments[0]),path=hasPath?pathHandle(arguments[0]):undefined;
    access(n,14,0,fillRule(arguments[hasPath?1:0]),path);
  }
  function strokeFallback(){
    const n=context(this),path=arguments.length?pathHandle(arguments[0]):undefined;access(n,14,1,0,path);
  }
  function clipFallback(){
    const n=context(this),hasPath=arguments.length>=2||isPath(arguments[0]),path=hasPath?pathHandle(arguments[0]):undefined;
    access(n,15,fillRule(arguments[hasPath?1:0]),path);
  }
  ctx2DInstallFallbacks(proto,styleObjFallback,fillFallback,strokeFallback,clipFallback);

  for(const name of ['isPointInPath','isPointInStroke'])define(proto,name,function(x,y){
    const n=context(this),stroke=name==='isPointInStroke',length=Math.min(arguments.length,stroke?3:4);need(length,2);
    const hasPath=stroke?length===3:length===4||(length===3&&isPath(x)),at=hasPath?1:0,path=hasPath?pathHandle(x):undefined;
    const px=+arguments[at],py=+arguments[at+1];
    return access(n,17,stroke,stroke?0:fillRule(arguments[at+2]),px,py,path);
  });
  define(proto,'getTransform',function getTransform(){return new DOMMatrix(access(context(this),10));});
  define(proto,'setTransform',function setTransform(a,b,c,d,e,f){
    const n=context(this);let values;
    if(arguments.length<=1)values=matrix2D(a);
    else {need(arguments.length,6);values=[+a,+b,+c,+d,+e,+f];}
    access(n,10,...values);
  });
  class ImageData {
    #record;
    static {image=self=>self.#record;}
    constructor(data,width,height){
    need(arguments.length,2);
    let array,w,h;
    if(data instanceof Uint8ClampedArray){
      array=data;w=(+width)>>>0;
      if(!array.length || array.length%4 || !w || array.length%(w*4))throw new DOMException('Invalid pixel dimensions','IndexSizeError');
      h=array.length/(w*4);if(height!==undefined && ((+height)>>>0)!==h)throw new DOMException('Invalid pixel dimensions','IndexSizeError');
    }else{
      w=(+data)>>>0;h=(+width)>>>0;
      if(!w || !h)throw new DOMException('Zero image dimension','IndexSizeError');
      if(w*h>0x1fffffff)throw new RangeError('ImageData exceeds addressable storage');
      array=new Uint8ClampedArray(w*h*4);
    }
    this.#record={width:w,height:h,data:array};
    }
  }
  for(const name of ['width','height','data'])accessor(ImageData.prototype,name,function(){return image(this)[name];});
  Object.defineProperty(ImageData,'length',{value:2,configurable:true});
  accessor(ImageData.prototype,'colorSpace',function(){image(this);return 'srgb';});
  Object.defineProperty(ImageData.prototype,Symbol.toStringTag,{value:'ImageData',configurable:true});
  define(proto,'createImageData',function createImageData(w,h){
    context(this);need(arguments.length,1);
    if(arguments.length===1){const d=image(w);return new ImageData(d.width,d.height);}
    return new ImageData(Math.abs((+w)|0),Math.abs((+h)|0));
  });
  define(proto,'getImageData',function getImageData(x,y,w,h){
    const n=context(this);need(arguments.length,4);x=(+x)|0;y=(+y)|0;w=(+w)|0;h=(+h)|0;
    if(w<0){x+=w;w=-w;}if(h<0){y+=h;h=-h;}
    const result=new ImageData(w,h);access(n,11,x,y,w,h,result.data);return result;
  });
  define(proto,'putImageData',function putImageData(value,x,y){
    const n=context(this);need(arguments.length,3);const d=image(value);x=(+x)|0;y=(+y)|0;
    if(!d.data.byteLength)throw new DOMException('Detached pixel buffer','InvalidStateError');
    let dx=0,dy=0,w=d.width,h=d.height;
    if(arguments.length>3){need(arguments.length,7);dx=(+arguments[3])|0;dy=(+arguments[4])|0;w=(+arguments[5])|0;h=(+arguments[6])|0;}
    if(w<0){dx+=w;w=-w;}if(h<0){dy+=h;h=-h;}
    const right=Math.min(d.width,dx+w),bottom=Math.min(d.height,dy+h);dx=Math.max(0,dx);dy=Math.max(0,dy);
    w=right-dx;h=bottom-dy;if(w<=0||h<=0)return;
    access(n,12,x+dx,y+dy,w,h,d.data.subarray((dy*d.width+dx)*4),d.width);
  });
  let crcTable;
  function crc32(bytes,start,len){
    if(!crcTable){
      crcTable=new Uint32Array(256);
      for(let i=0;i<256;++i){let c=i;for(let k=0;k<8;++k)c=(c&1)?(0xedb88320^(c>>>1)):(c>>>1);crcTable[i]=c>>>0;}
    }
    let c=0xffffffff;
    for(let i=start,end=start+len;i<end;++i)c=crcTable[(c^bytes[i])&255]^(c>>>8);
    return (c^0xffffffff)>>>0;
  }
  function encodePNG(w,h,rgba){
    const rowLen=w*4+1,rawLen=rowLen*h,blocks=Math.max(1,Math.ceil(rawLen/65535));
    const zlibLen=2+rawLen+blocks*5+4;
    const total=8+(12+13)+(12+zlibLen)+12;
    const out=new Uint8Array(total),view=new DataView(out.buffer);
    out.set([137,80,78,71,13,10,26,10],0);
    let pos=8;
    const writeChunk=(type,dataLen,fill)=>{
      view.setUint32(pos,dataLen,false);pos+=4;
      const typeStart=pos;
      for(let i=0;i<4;++i)out[pos++]=type.charCodeAt(i);
      fill(pos);pos+=dataLen;
      view.setUint32(pos,crc32(out,typeStart,4+dataLen),false);pos+=4;
    };
    writeChunk('IHDR',13,p=>{
      view.setUint32(p,w,false);view.setUint32(p+4,h,false);
      out[p+8]=8;out[p+9]=6;out[p+10]=0;out[p+11]=0;out[p+12]=0;
    });
    writeChunk('IDAT',zlibLen,p=>{
      let z=p;out[z++]=0x78;out[z++]=0x01;
      let s1=1,s2=0,row=0,col=0,rem=rawLen;
      const nextByte=()=>{
        let b;
        if(col===0){b=0;}else{b=rgba[row*w*4+(col-1)];}
        if(++col===rowLen){col=0;++row;}
        s1=(s1+b)%65521;s2=(s2+s1)%65521;
        return b;
      };
      while(rem>0){
        const chunk=Math.min(65535,rem);rem-=chunk;
        out[z++]=rem===0?1:0;
        out[z++]=chunk&255;out[z++]=(chunk>>>8)&255;
        const nlen=(~chunk)&0xffff;
        out[z++]=nlen&255;out[z++]=(nlen>>>8)&255;
        for(let i=0;i<chunk;++i)out[z++]=nextByte();
      }
      view.setUint32(z,((s2<<16)|s1)>>>0,false);
    });
    writeChunk('IEND',0,()=>{});
    return out;
  }
  const b64Chars='ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
  function toBase64(bytes){
    let s='';
    for(let i=0;i<bytes.length;i+=3){
      const a=bytes[i],b=i+1<bytes.length?bytes[i+1]:0,c=i+2<bytes.length?bytes[i+2]:0;
      const n=(a<<16)|(b<<8)|c;
      s+=b64Chars[(n>>18)&63]+b64Chars[(n>>12)&63]+(i+1<bytes.length?b64Chars[(n>>6)&63]:'=')+(i+2<bytes.length?b64Chars[n&63]:'=');
    }
    return s;
  }
  function canvasPNG(canvas){
    if(!(canvas instanceof HTMLCanvasElement))throw new TypeError('Illegal invocation');
    const w=canvas.width>>>0,h=canvas.height>>>0;
    if(!w||!h)return null;
    const ctx=canvas.getContext('2d');
    const rgba=ctx?ctx.getImageData(0,0,w,h).data:new Uint8ClampedArray(w*h*4);
    return encodePNG(w,h,rgba);
  }
  define(HTMLCanvasElement.prototype,'toDataURL',function toDataURL(type='image/png'){
    const png=canvasPNG(this);
    if(!png)return 'data:,';
    return 'data:image/png;base64,'+toBase64(png);
  });
  define(HTMLCanvasElement.prototype,'toBlob',function toBlob(callback,type='image/png'){
    if(!(this instanceof HTMLCanvasElement))throw new TypeError('Illegal invocation');
    if(typeof callback!=='function')throw new TypeError('Callback function required');
    const png=canvasPNG(this);
    const blob=png&&typeof Blob==='function'?new Blob([png],{type:'image/png'}):null;
    setTimeout(()=>callback(blob),0);
  });
  Object.defineProperty(globalThis,'ImageData',{value:ImageData,writable:true,configurable:true});
  Object.defineProperty(globalThis,'Path2D',{value:Path2D,writable:true,configurable:true});
  Object.defineProperty(globalThis,'CanvasGradient',{value:CanvasGradient,writable:true,configurable:true});
  Object.defineProperty(globalThis,'CanvasPattern',{value:CanvasPattern,writable:true,configurable:true});
  Object.defineProperty(globalThis,'TextMetrics',{value:TextMetrics,writable:true,configurable:true});
})
