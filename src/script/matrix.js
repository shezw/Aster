/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(parseMatrix=>{
  'use strict';
  const states=new WeakMap(),keys=['a','b','c','d','e','f'],aliases=['m11','m12','m21','m22','m41','m42'];
  const identity=()=>[1,0,0,1,0,0];
  const state=o=>{const s=states.get(o);if(!s)throw new TypeError('Illegal DOMMatrix receiver');return s;};
  const unsupported=()=>{throw new DOMException('3D matrices are not implemented','NotSupportedError');};
  function dictionary(v={},validate=true){
    if(v==null)v={};if(typeof v!=='object' && typeof v!=='function')throw new TypeError('Matrix dictionary required');
    const member=k=>{const value=v[k];return value===undefined?undefined:+value;};
    const short=keys.map(member),long=aliases.map(member),out=identity();
    for(let i=0;i<6;i++){
      const a=short[i]===undefined?undefined:+short[i],b=long[i]===undefined?undefined:+long[i];
      if(validate&&a!==undefined&&b!==undefined&&a!==b&&!(Number.isNaN(a)&&Number.isNaN(b)))throw new TypeError('Matrix aliases disagree');
      if(a!==undefined)out[i]=a;else if(b!==undefined)out[i]=b;
    }
    return out;
  }
  function domString(v){
    if(typeof v==='symbol')throw new TypeError('Symbol is not a DOMString');
    return String(v);
  }
  const objectOrFunction=v=>v!==null && (typeof v==='object' || typeof v==='function');
  const apply=Reflect.apply;
  function initial(v){
    if(v===undefined)return identity();
    const method=objectOrFunction(v) ? v[Symbol.iterator] : undefined;
    if(method==null)return parseMatrix(domString(v));
    // Web IDL reads both methods once. Consume and convert the entire input,
    // even after the valid sizes are exceeded, without retaining extras.
    const iterator=apply(method,v,[]);
    if(!objectOrFunction(iterator))throw new TypeError('Iterator required');
    const next=iterator.next, values=[];
    let overlong=false;
    for(;;){
      const step=apply(next,iterator,[]);
      if(!objectOrFunction(step))throw new TypeError('Iterator result required');
      if(step.done)break;
      const value=+step.value;
      if(values.length<16)values[values.length]=value;
      else overlong=true;
    }
    if(overlong || (values.length!==6 && values.length!==16))throw new TypeError('Matrix requires 6 or 16 values');
    if(values.length===16){if(values.some((x,i)=>![0,1,4,5,12,13].includes(i)&&x!==(i===10||i===15?1:0)))unsupported();return [values[0],values[1],values[4],values[5],values[12],values[13]];}
    return values;
  }
  const product=(a,b)=>[a[0]*b[0]+a[2]*b[1],a[1]*b[0]+a[3]*b[1],a[0]*b[2]+a[2]*b[3],a[1]*b[2]+a[3]*b[3],a[0]*b[4]+a[2]*b[5]+a[4],a[1]*b[4]+a[3]*b[5]+a[5]];
  const full=v=>[v[0],v[1],0,0,v[2],v[3],0,0,0,0,1,0,v[4],v[5],0,1];
  class DOMMatrixReadOnly {
    constructor(init){states.set(this,initial(init));}
    static fromMatrix(v){const o=new this();states.set(o,dictionary(v));return o;}
    static fromFloat32Array(v){if(!(v instanceof Float32Array))throw new TypeError('Float32Array required');return new this(v);}
    static fromFloat64Array(v){if(!(v instanceof Float64Array))throw new TypeError('Float64Array required');return new this(v);}
    get is2D(){state(this);return true;}
    get isIdentity(){return state(this).every((v,i)=>v===identity()[i]);}
    multiply(v){return new DOMMatrix(product(state(this),dictionary(v)));}
    inverse(){return new DOMMatrix(state(this)).invertSelf();}
    translate(x=0,y=0,z=0){return new DOMMatrix(state(this)).translateSelf(x,y,z);}
    scale(x=1,y=x,z=1,ox=0,oy=0,oz=0){return new DOMMatrix(state(this)).scaleSelf(x,y,z,ox,oy,oz);}
    rotate(angle=0){return new DOMMatrix(state(this)).rotateSelf(angle);}
    flipX(){return new DOMMatrix(product(state(this),[-1,0,0,1,0,0]));}
    flipY(){return new DOMMatrix(product(state(this),[1,0,0,-1,0,0]));}
    transformPoint(point={}){const p=globalThis.DOMPoint?globalThis.DOMPoint.fromPoint(point):{x:+(point?.x??0),y:+(point?.y??0),z:+(point?.z??0),w:+(point?.w??1)};return p.matrixTransform?p.matrixTransform(this):p;}
    toFloat32Array(){return new Float32Array(full(state(this)));}
    toFloat64Array(){return new Float64Array(full(state(this)));}
    toString(){const v=state(this);if(!v.every(Number.isFinite))throw new DOMException('Nonfinite matrix','InvalidStateError');return 'matrix('+v.join(', ')+')';}
    toJSON(){const v=state(this),o={};keys.forEach((k,i)=>o[k]=v[i]);const f=full(v);for(let c=1;c<=4;c++)for(let r=1;r<=4;r++)o['m'+c+r]=f[(c-1)*4+r-1];o.is2D=true;o.isIdentity=this.isIdentity;return o;}
  }
  class DOMMatrix extends DOMMatrixReadOnly {
    multiplySelf(v){states.set(this,product(state(this),dictionary(v)));return this;}
    preMultiplySelf(v){states.set(this,product(dictionary(v),state(this)));return this;}
    translateSelf(x=0,y=0,z=0){state(this);x=+x;y=+y;if(+z!==0)unsupported();states.set(this,product(state(this),[1,0,0,1,x,y]));return this;}
    scaleSelf(x=1,y=x,z=1,ox=0,oy=0,oz=0){state(this);x=+x;y=+y;ox=+ox;oy=+oy;if(+z!==1||+oz!==0)unsupported();states.set(this,product(state(this),[x,0,0,y,ox*(1-x),oy*(1-y)]));return this;}
    rotateSelf(angle=0){const a=+angle*Math.PI/180,c=Math.cos(a),s=Math.sin(a);states.set(this,product(state(this),[c,s,-s,c,0,0]));return this;}
    invertSelf(){const a=state(this),det=a[0]*a[3]-a[1]*a[2];states.set(this,det?[a[3]/det,-a[1]/det,-a[2]/det,a[0]/det,(a[2]*a[5]-a[3]*a[4])/det,(a[1]*a[4]-a[0]*a[5])/det]:Array(6).fill(NaN));return this;}
    setMatrixValue(value){
      state(this);
      if(!arguments.length)throw new TypeError('Transform string required');
      states.set(this,parseMatrix(domString(value)));return this;
    }
  }
  for(let i=0;i<6;i++)for(const key of [keys[i],aliases[i]]){
    const get=function(){return state(this)[i];};
    Object.defineProperty(DOMMatrixReadOnly.prototype,key,{get,enumerable:true,configurable:true});
    Object.defineProperty(DOMMatrix.prototype,key,{get,set(v){state(this)[i]=+v;},enumerable:true,configurable:true});
  }
  for(let c=1;c<=4;c++)for(let r=1;r<=4;r++){
    const key='m'+c+r;if(aliases.includes(key))continue;
    Object.defineProperty(DOMMatrixReadOnly.prototype,key,{get(){state(this);return c===r?1:0;},enumerable:true,configurable:true});
  }
  for(const ctor of [DOMMatrixReadOnly,DOMMatrix]){
    Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
    Object.defineProperty(globalThis,ctor.name,{value:ctor,writable:true,configurable:true});
  }
  return dictionary;
})
