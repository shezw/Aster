/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((parseMatrix,css3dEnabled)=>{
  'use strict';
  const keys=['a','b','c','d','e','f'],aliases=['m11','m12','m21','m22','m41','m42'];
  const identity2D=()=>[1,0,0,1,0,0];
  const sameOrNaN=(a,b)=>a===b||(Number.isNaN(a)&&Number.isNaN(b));
  const objectOrFunction=v=>v!==null&&(typeof v==='object'||typeof v==='function');
  const apply=Reflect.apply;
  function domString(v){
    if(typeof v==='symbol')throw new TypeError('Symbol is not a DOMString');
    return String(v);
  }
  function dictionary2D(v={},validate=true){
    if(v==null)v={};if(!objectOrFunction(v))throw new TypeError('Matrix dictionary required');
    const member=k=>{const value=v[k];return value===undefined?undefined:+value;};
    const short=keys.map(member),long=aliases.map(member),out=identity2D();
    for(let i=0;i<6;i++){
      const a=short[i],b=long[i];
      if(validate&&a!==undefined&&b!==undefined&&!sameOrNaN(a,b))throw new TypeError('Matrix aliases disagree');
      if(a!==undefined)out[i]=a;else if(b!==undefined)out[i]=b;
    }
    return out;
  }
  function readSequence(v){
    const method=objectOrFunction(v)?v[Symbol.iterator]:undefined;
    if(method==null)return null;
    const iterator=apply(method,v,[]);
    if(!objectOrFunction(iterator))throw new TypeError('Iterator required');
    const next=iterator.next,values=[];
    let overlong=false;
    for(;;){
      const step=apply(next,iterator,[]);
      if(!objectOrFunction(step))throw new TypeError('Iterator result required');
      if(step.done)break;
      const value=+step.value;
      if(values.length<16)values[values.length]=value;
      else overlong=true;
    }
    if(overlong||(values.length!==6&&values.length!==16))throw new TypeError('Matrix requires 6 or 16 values');
    return values;
  }

  if(!css3dEnabled){
    const states=new WeakMap();
    const state=o=>{const s=states.get(o);if(!s)throw new TypeError('Illegal DOMMatrix receiver');return s;};
    const unsupported=()=>{throw new DOMException('3D matrices are not implemented','NotSupportedError');};
    const initial=v=>{
      if(v===undefined)return identity2D();
      const seq=readSequence(v);
      if(seq===null)return parseMatrix(domString(v));
      if(seq.length===16){
        if(seq.some((x,i)=>![0,1,4,5,12,13].includes(i)&&x!==(i===10||i===15?1:0)))unsupported();
        return [seq[0],seq[1],seq[4],seq[5],seq[12],seq[13]];
      }
      return seq;
    };
    const product=(a,b)=>[a[0]*b[0]+a[2]*b[1],a[1]*b[0]+a[3]*b[1],a[0]*b[2]+a[2]*b[3],a[1]*b[2]+a[3]*b[3],a[0]*b[4]+a[2]*b[5]+a[4],a[1]*b[4]+a[3]*b[5]+a[5]];
    const full=v=>[v[0],v[1],0,0,v[2],v[3],0,0,0,0,1,0,v[4],v[5],0,1];
    class DOMMatrixReadOnly {
      constructor(init){states.set(this,initial(init));}
      static fromMatrix(v){const o=new this();states.set(o,dictionary2D(v));return o;}
      static fromFloat32Array(v){if(!(v instanceof Float32Array))throw new TypeError('Float32Array required');return new this(v);}
      static fromFloat64Array(v){if(!(v instanceof Float64Array))throw new TypeError('Float64Array required');return new this(v);}
      get is2D(){state(this);return true;}
      get isIdentity(){return state(this).every((v,i)=>v===identity2D()[i]);}
      multiply(v){return new DOMMatrix(product(state(this),dictionary2D(v)));}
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
      multiplySelf(v){states.set(this,product(state(this),dictionary2D(v)));return this;}
      preMultiplySelf(v){states.set(this,product(dictionary2D(v),state(this)));return this;}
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
    return dictionary2D;
  }

  /* Full W3C 4x4 column-major Float64 DOMMatrixReadOnly & DOMMatrix (CSS3D_ENABLE=ON). */
  const states=new WeakMap();
  const state=o=>{const s=states.get(o);if(!s)throw new TypeError('Illegal DOMMatrix receiver');return s;};
  const ID16=[1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1];
  const IDX2D=[0,1,4,5,12,13];
  const idState=()=>({m:new Float64Array(ID16),is2D:true});
  const from6=v=>{const m=new Float64Array(ID16);m[0]=v[0];m[1]=v[1];m[4]=v[2];m[5]=v[3];m[12]=v[4];m[13]=v[5];return {m,is2D:true};};
  const cloneState=s=>({m:new Float64Array(s.m),is2D:s.is2D});
  const isIdentity16=m=>{for(let i=0;i<16;i++)if(m[i]!==ID16[i])return false;return true;};

  function dictionary3D(v={}){
    if(v==null)v={};if(!objectOrFunction(v))throw new TypeError('DOMMatrixInit dictionary required');
    const num=k=>{const x=v[k];return x===undefined?undefined:+x;};
    /* Web IDL lexicographic order: a..f, is2D, m11..m44 */
    const a=num('a'),b=num('b'),c=num('c'),d=num('d'),e=num('e'),f=num('f');
    const rawIs2D=v.is2D,explicitIs2D=rawIs2D===undefined?undefined:Boolean(rawIs2D);
    const m11=num('m11'),m12=num('m12'),m13=num('m13'),m14=num('m14');
    const m21=num('m21'),m22=num('m22'),m23=num('m23'),m24=num('m24');
    const m31=num('m31'),m32=num('m32'),m33=num('m33'),m34=num('m34');
    const m41=num('m41'),m42=num('m42'),m43=num('m43'),m44=num('m44');
    const shorts=[a,b,c,d,e,f],longs=[m11,m12,m21,m22,m41,m42],defs2D=[1,0,0,1,0,0];
    const m=new Float64Array(ID16);
    for(let i=0;i<6;i++){
      const sv=shorts[i],lv=longs[i];
      if(sv!==undefined&&lv!==undefined&&!sameOrNaN(sv,lv))throw new TypeError('Matrix aliases disagree');
      m[IDX2D[i]]=sv!==undefined?sv:(lv!==undefined?lv:defs2D[i]);
    }
    const rest=[[2,m13,0],[3,m14,0],[6,m23,0],[7,m24,0],[8,m31,0],[9,m32,0],[10,m33,1],[11,m34,0],[14,m43,0],[15,m44,1]];
    let has3D=false;
    for(let i=0;i<rest.length;i++){
      const [idx,val,def]=rest[i];
      if(val!==undefined){m[idx]=val;if(val!==def)has3D=true;}
    }
    if(explicitIs2D===true&&has3D)throw new TypeError('DOMMatrixInit with is2D=true has 3D components');
    return {m,is2D:explicitIs2D===undefined?!has3D:explicitIs2D};
  }

  function initial3D(v){
    if(v===undefined)return idState();
    const seq=readSequence(v);
    if(seq!==null)return seq.length===6?from6(seq):{m:new Float64Array(seq),is2D:false};
    const parsed=parseMatrix(domString(v));
    return parsed.length===6?from6(parsed):{m:new Float64Array(parsed),is2D:false};
  }

  function mulState(a,b){
    const am=a.m,bm=b.m;
    if(a.is2D&&b.is2D){
      const out=new Float64Array(ID16);
      out[0]=am[0]*bm[0]+am[4]*bm[1];
      out[1]=am[1]*bm[0]+am[5]*bm[1];
      out[4]=am[0]*bm[4]+am[4]*bm[5];
      out[5]=am[1]*bm[4]+am[5]*bm[5];
      out[12]=am[0]*bm[12]+am[4]*bm[13]+am[12];
      out[13]=am[1]*bm[12]+am[5]*bm[13]+am[13];
      return {m:out,is2D:true};
    }
    const out=new Float64Array(16);
    for(let col=0;col<4;col++){
      const b0=bm[col*4],b1=bm[col*4+1],b2=bm[col*4+2],b3=bm[col*4+3];
      for(let row=0;row<4;row++)
        out[col*4+row]=am[row]*b0+am[4+row]*b1+am[8+row]*b2+am[12+row]*b3;
    }
    return {m:out,is2D:false};
  }

  function rotAxisMatrix(x,y,z,angleDeg){
    const len=Math.hypot(x,y,z);
    if(!Number.isFinite(len)||!Number.isFinite(angleDeg)){
      const bad=new Float64Array(16).fill(NaN);
      return bad;
    }
    if(len===0)return new Float64Array(ID16);
    const nx=x/len,ny=y/len,nz=z/len;
    const half=(angleDeg*Math.PI/180)*0.5,s=Math.sin(half),sc=s*Math.cos(half),sq=s*s;
    const m=new Float64Array(ID16);
    m[0]=1-2*(ny*ny+nz*nz)*sq; m[1]=2*(nx*ny*sq+nz*sc);   m[2]=2*(nx*nz*sq-ny*sc);
    m[4]=2*(nx*ny*sq-nz*sc);   m[5]=1-2*(nx*nx+nz*nz)*sq; m[6]=2*(ny*nz*sq+nx*sc);
    m[8]=2*(nx*nz*sq+ny*sc);   m[9]=2*(ny*nz*sq-nx*sc);   m[10]=1-2*(nx*nx+ny*ny)*sq;
    return m;
  }

  function invertState(s){
    const m=s.m;
    if(s.is2D){
      const det=m[0]*m[5]-m[1]*m[4];
      if(!Number.isFinite(det)||det===0)return {m:new Float64Array(16).fill(NaN),is2D:false};
      const out=new Float64Array(ID16);
      out[0]=m[5]/det; out[1]=-m[1]/det; out[4]=-m[4]/det; out[5]=m[0]/det;
      out[12]=(m[4]*m[13]-m[5]*m[12])/det; out[13]=(m[1]*m[12]-m[0]*m[13])/det;
      return {m:out,is2D:true};
    }
    const s0=m[0]*m[5]-m[4]*m[1],s1=m[0]*m[6]-m[4]*m[2],s2=m[0]*m[7]-m[4]*m[3];
    const s3=m[1]*m[6]-m[5]*m[2],s4=m[1]*m[7]-m[5]*m[3],s5=m[2]*m[7]-m[6]*m[3];
    const c5=m[10]*m[15]-m[14]*m[11],c4=m[9]*m[15]-m[13]*m[11],c3=m[9]*m[14]-m[13]*m[10];
    const c2=m[8]*m[15]-m[12]*m[11],c1=m[8]*m[14]-m[12]*m[10],c0=m[8]*m[13]-m[12]*m[9];
    const det=s0*c5-s1*c4+s2*c3+s3*c2-s4*c1+s5*c0;
    if(!Number.isFinite(det)||det===0)return {m:new Float64Array(16).fill(NaN),is2D:false};
    const inv=1/det,r=new Float64Array(16);
    r[0] =( m[5]*c5-m[6]*c4+m[7]*c3)*inv;
    r[1] =(-m[1]*c5+m[2]*c4-m[3]*c3)*inv;
    r[2] =( m[13]*s5-m[14]*s4+m[15]*s3)*inv;
    r[3] =(-m[9]*s5+m[10]*s4-m[11]*s3)*inv;
    r[4] =(-m[4]*c5+m[6]*c2-m[7]*c1)*inv;
    r[5] =( m[0]*c5-m[2]*c2+m[3]*c1)*inv;
    r[6] =(-m[12]*s5+m[14]*s2-m[15]*s1)*inv;
    r[7] =( m[8]*s5-m[10]*s2+m[11]*s1)*inv;
    r[8] =( m[4]*c4-m[5]*c2+m[7]*c0)*inv;
    r[9] =(-m[0]*c4+m[1]*c2-m[3]*c0)*inv;
    r[10]=( m[12]*s4-m[13]*s2+m[15]*s0)*inv;
    r[11]=(-m[8]*s4+m[9]*s2-m[11]*s0)*inv;
    r[12]=(-m[4]*c3+m[5]*c1-m[6]*c0)*inv;
    r[13]=( m[0]*c3-m[1]*c1+m[2]*c0)*inv;
    r[14]=(-m[12]*s3+m[13]*s1-m[14]*s0)*inv;
    r[15]=( m[8]*s3-m[9]*s1+m[10]*s0)*inv;
    return {m:r,is2D:false};
  }

  function makeMutableClone(self){
    const s=cloneState(state(self));
    const o=new DOMMatrix();
    states.set(o,s);
    return o;
  }

  class DOMMatrixReadOnly {
    constructor(init){states.set(this,initial3D(init));}
    static fromMatrix(other){const o=new this();states.set(o,dictionary3D(other));return o;}
    static fromFloat32Array(v){
      if(!(v instanceof Float32Array)||(v.length!==6&&v.length!==16))throw new TypeError('Float32Array(6 or 16) required');
      return new this(v);
    }
    static fromFloat64Array(v){
      if(!(v instanceof Float64Array)||(v.length!==6&&v.length!==16))throw new TypeError('Float64Array(6 or 16) required');
      return new this(v);
    }
    get is2D(){return state(this).is2D;}
    get isIdentity(){return isIdentity16(state(this).m);}
    translate(tx=0,ty=0,tz=0){return makeMutableClone(this).translateSelf(tx,ty,tz);}
    scale(scaleX=1,scaleY=undefined,scaleZ=1,originX=0,originY=0,originZ=0){
      return makeMutableClone(this).scaleSelf(scaleX,scaleY,scaleZ,originX,originY,originZ);
    }
    scaleNonUniform(scaleX=1,scaleY=1){return makeMutableClone(this).scaleSelf(scaleX,scaleY,1,0,0,0);}
    scale3d(scale=1,originX=0,originY=0,originZ=0){return makeMutableClone(this).scale3dSelf(scale,originX,originY,originZ);}
    rotate(rotX=0,rotY=undefined,rotZ=undefined){return makeMutableClone(this).rotateSelf(rotX,rotY,rotZ);}
    rotateFromVector(x=0,y=0){return makeMutableClone(this).rotateFromVectorSelf(x,y);}
    rotateAxisAngle(x=0,y=0,z=0,angle=0){return makeMutableClone(this).rotateAxisAngleSelf(x,y,z,angle);}
    skewX(sx=0){return makeMutableClone(this).skewXSelf(sx);}
    skewY(sy=0){return makeMutableClone(this).skewYSelf(sy);}
    multiply(other={}){return makeMutableClone(this).multiplySelf(other);}
    flipX(){
      const s=state(this),f=new Float64Array(ID16);f[0]=-1;
      const o=new DOMMatrix();states.set(o,mulState(s,{m:f,is2D:true}));return o;
    }
    flipY(){
      const s=state(this),f=new Float64Array(ID16);f[5]=-1;
      const o=new DOMMatrix();states.set(o,mulState(s,{m:f,is2D:true}));return o;
    }
    inverse(){return makeMutableClone(this).invertSelf();}
    transformPoint(point={}){
      const s=state(this),m=s.m;
      const pt=globalThis.DOMPoint?globalThis.DOMPoint.fromPoint(point):(()=>{
        if(point!=null&&!objectOrFunction(point))throw new TypeError('DOMPointInit dictionary required');
        const o=point??{};
        const w=o.w===undefined?1:+o.w,x=o.x===undefined?0:+o.x,y=o.y===undefined?0:+o.y,z=o.z===undefined?0:+o.z;
        return {x,y,z,w};
      })();
      const x=pt.x,y=pt.y,z=pt.z,w=pt.w;
      let nx,ny,nz,nw;
      if(s.is2D&&z===0&&w===1){
        nx=m[0]*x+m[4]*y+m[12];
        ny=m[1]*x+m[5]*y+m[13];
        nz=0;nw=1;
      }else{
        nx=m[0]*x+m[4]*y+m[8]*z+m[12]*w;
        ny=m[1]*x+m[5]*y+m[9]*z+m[13]*w;
        nz=m[2]*x+m[6]*y+m[10]*z+m[14]*w;
        nw=m[3]*x+m[7]*y+m[11]*z+m[15]*w;
      }
      return globalThis.DOMPoint?new globalThis.DOMPoint(nx,ny,nz,nw):{x:nx,y:ny,z:nz,w:nw};
    }
    toFloat32Array(){return new Float32Array(state(this).m);}
    toFloat64Array(){return new Float64Array(state(this).m);}
    toString(){
      const s=state(this),m=s.m;
      for(let i=0;i<16;i++)if(!Number.isFinite(m[i]))throw new DOMException('Nonfinite matrix','InvalidStateError');
      const norm=n=>n===0?0:n;
      if(s.is2D)return 'matrix('+[m[0],m[1],m[4],m[5],m[12],m[13]].map(norm).join(', ')+')';
      const parts=new Array(16);
      for(let i=0;i<16;i++)parts[i]=norm(m[i]);
      return 'matrix3d('+parts.join(', ')+')';
    }
    toJSON(){
      const s=state(this),m=s.m,o={};
      for(let i=0;i<6;i++)o[keys[i]]=m[IDX2D[i]];
      for(let c=1;c<=4;c++)for(let r=1;r<=4;r++)o['m'+c+r]=m[(c-1)*4+r-1];
      o.is2D=s.is2D;o.isIdentity=isIdentity16(m);
      return o;
    }
  }

  class DOMMatrix extends DOMMatrixReadOnly {
    multiplySelf(other={}){const s=state(this),b=dictionary3D(other);states.set(this,mulState(s,b));return this;}
    preMultiplySelf(other={}){const s=state(this),a=dictionary3D(other);states.set(this,mulState(a,s));return this;}
    translateSelf(tx=0,ty=0,tz=0){
      const s=state(this);tx=+tx;ty=+ty;tz=+tz;
      const t=new Float64Array(ID16);t[12]=tx;t[13]=ty;t[14]=tz;
      const twoD=tz===0;
      states.set(this,mulState(s,{m:t,is2D:twoD}));
      return this;
    }
    scaleSelf(scaleX=1,scaleY=undefined,scaleZ=1,originX=0,originY=0,originZ=0){
      state(this);
      const sx=+scaleX,sy=scaleY===undefined?sx:+scaleY,sz=+scaleZ;
      const ox=+originX,oy=+originY,oz=+originZ;
      if(ox!==0||oy!==0||oz!==0)this.translateSelf(ox,oy,oz);
      const sm=new Float64Array(ID16);sm[0]=sx;sm[5]=sy;sm[10]=sz;
      states.set(this,mulState(state(this),{m:sm,is2D:sz===1}));
      if(ox!==0||oy!==0||oz!==0)this.translateSelf(-ox,-oy,-oz);
      return this;
    }
    scale3dSelf(scale=1,originX=0,originY=0,originZ=0){
      state(this);
      const k=+scale,ox=+originX,oy=+originY,oz=+originZ;
      if(ox!==0||oy!==0||oz!==0)this.translateSelf(ox,oy,oz);
      const sm=new Float64Array(ID16);sm[0]=k;sm[5]=k;sm[10]=k;
      states.set(this,mulState(state(this),{m:sm,is2D:k===1}));
      if(ox!==0||oy!==0||oz!==0)this.translateSelf(-ox,-oy,-oz);
      return this;
    }
    rotateSelf(rotX=0,rotY=undefined,rotZ=undefined){
      const s=state(this);
      let rx=+rotX,ry,rz;
      if(rotY===undefined&&rotZ===undefined){rz=rx;rx=0;ry=0;}
      else{ry=rotY===undefined?0:+rotY;rz=rotZ===undefined?0:+rotZ;}
      let cur=s;
      if(rx!==0||ry!==0)cur={m:cur.m,is2D:false};
      if(rz!==0){
        const a=rz*Math.PI/180,c=Math.cos(a),sn=Math.sin(a),rm=new Float64Array(ID16);
        rm[0]=c;rm[1]=sn;rm[4]=-sn;rm[5]=c;
        cur=mulState(cur,{m:rm,is2D:true});
      }
      if(ry!==0)cur=mulState(cur,{m:rotAxisMatrix(0,1,0,ry),is2D:false});
      if(rx!==0)cur=mulState(cur,{m:rotAxisMatrix(1,0,0,rx),is2D:false});
      states.set(this,cur);
      return this;
    }
    rotateFromVectorSelf(x=0,y=0){
      const s=state(this);x=+x;y=+y;
      const deg=(x===0&&y===0)?0:(Math.atan2(y,x)*180/Math.PI);
      if(deg!==0){
        const a=deg*Math.PI/180,c=Math.cos(a),sn=Math.sin(a),rm=new Float64Array(ID16);
        rm[0]=c;rm[1]=sn;rm[4]=-sn;rm[5]=c;
        states.set(this,mulState(s,{m:rm,is2D:true}));
      }
      return this;
    }
    rotateAxisAngleSelf(x=0,y=0,z=0,angle=0){
      const s=state(this);x=+x;y=+y;z=+z;angle=+angle;
      const twoD=(x===0&&y===0);
      const rm=rotAxisMatrix(x,y,z,angle);
      states.set(this,mulState(s,{m:rm,is2D:twoD}));
      return this;
    }
    skewXSelf(sx=0){
      const s=state(this),t=Math.tan(+sx*Math.PI/180),sm=new Float64Array(ID16);
      sm[4]=t;states.set(this,mulState(s,{m:sm,is2D:true}));return this;
    }
    skewYSelf(sy=0){
      const s=state(this),t=Math.tan(+sy*Math.PI/180),sm=new Float64Array(ID16);
      sm[1]=t;states.set(this,mulState(s,{m:sm,is2D:true}));return this;
    }
    invertSelf(){const s=state(this);states.set(this,invertState(s));return this;}
    setMatrixValue(value){
      state(this);
      if(!arguments.length)throw new TypeError('Transform string required');
      const parsed=parseMatrix(domString(value));
      states.set(this,parsed.length===6?from6(parsed):{m:new Float64Array(parsed),is2D:false});
      return this;
    }
  }

  for(let i=0;i<6;i++){
    const idx=IDX2D[i],k=keys[i];
    const get=function(){return state(this).m[idx];};
    Object.defineProperty(DOMMatrixReadOnly.prototype,k,{get,enumerable:true,configurable:true});
    Object.defineProperty(DOMMatrix.prototype,k,{get,set(v){const s=state(this);s.m[idx]=+v;},enumerable:true,configurable:true});
  }
  for(let c=1;c<=4;c++)for(let r=1;r<=4;r++){
    const idx=(c-1)*4+r-1,key='m'+c+r;
    const is2DSlot=IDX2D.includes(idx),def=c===r?1:0;
    const get=function(){return state(this).m[idx];};
    Object.defineProperty(DOMMatrixReadOnly.prototype,key,{get,enumerable:true,configurable:true});
    Object.defineProperty(DOMMatrix.prototype,key,{
      get,
      set(v){
        const s=state(this),n=+v;
        s.m[idx]=n;
        if(!is2DSlot&&n!==def)s.is2D=false;
      },
      enumerable:true,
      configurable:true
    });
  }
  for(const ctor of [DOMMatrixReadOnly,DOMMatrix]){
    Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
    Object.defineProperty(globalThis,ctor.name,{value:ctor,writable:true,configurable:true});
  }
  Object.defineProperty(globalThis,'WebKitCSSMatrix',{value:DOMMatrix,writable:true,configurable:true});
  return dictionary2D;
})
