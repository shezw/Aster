/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
((query)=>{
    'use strict';
    const rects=new WeakMap(),points=new WeakMap(),matrices=new WeakMap();
    const state=(map,value)=>{const s=map.get(value);if(!s)throw new TypeError('Illegal SVG receiver');return s;};
    const number=(value,float)=>{
        let n=+value;if(float)n=Math.fround(n);
        if(!Number.isFinite(n))throw new TypeError('Finite SVG number required');return n;
    };
    const required=(count,n)=>{if(count<n)throw new TypeError('Missing SVG argument');};
    const make=(ctor,map,values)=>{const object=Object.create(ctor.prototype);map.set(object,values);return object;};
    const rect=values=>make(SVGRect,rects,values.map(Math.fround));
    const point=values=>make(SVGPoint,points,values.map(Math.fround));
    const matrix=values=>make(SVGMatrix,matrices,values);
    const product=(a,b)=>[
        a[0]*b[0]+a[2]*b[1],a[1]*b[0]+a[3]*b[1],
        a[0]*b[2]+a[2]*b[3],a[1]*b[2]+a[3]*b[3],
        a[0]*b[4]+a[2]*b[5]+a[4],a[1]*b[4]+a[3]*b[5]+a[5]
    ];
    class SVGRect {constructor(){throw new TypeError('Illegal constructor');}}
    class SVGPoint {
        constructor(){throw new TypeError('Illegal constructor');}
        matrixTransform(value){
            const p=state(points,this);required(arguments.length,1);const m=state(matrices,value);
            return point([m[0]*p[0]+m[2]*p[1]+m[4],m[1]*p[0]+m[3]*p[1]+m[5]]);
        }
    }
    class SVGMatrix {
        constructor(){throw new TypeError('Illegal constructor');}
        multiply(value){const a=state(matrices,this);required(arguments.length,1);return matrix(product(a,state(matrices,value)));}
        inverse(){
            const a=state(matrices,this),det=a[0]*a[3]-a[1]*a[2];
            if(!det || !Number.isFinite(det))throw new DOMException('Matrix is not invertible','InvalidStateError');
            return matrix([a[3]/det,-a[1]/det,-a[2]/det,a[0]/det,
                (a[2]*a[5]-a[3]*a[4])/det,(a[1]*a[4]-a[0]*a[5])/det]);
        }
        translate(x,y){const a=state(matrices,this);required(arguments.length,2);x=number(x,true);y=number(y,true);return matrix(product(a,[1,0,0,1,x,y]));}
        scale(value){const a=state(matrices,this);required(arguments.length,1);value=number(value,true);return matrix(product(a,[value,0,0,value,0,0]));}
        scaleNonUniform(x,y){const a=state(matrices,this);required(arguments.length,2);x=number(x,true);y=number(y,true);return matrix(product(a,[x,0,0,y,0,0]));}
        rotate(angle){const a=state(matrices,this);required(arguments.length,1);angle=number(angle,true)*Math.PI/180;
            const c=Math.cos(angle),s=Math.sin(angle);return matrix(product(a,[c,s,-s,c,0,0]));}
        rotateFromVector(x,y){
            const a=state(matrices,this);required(arguments.length,2);x=number(x,true);y=number(y,true);
            if(!x || !y)throw new DOMException('Rotation vector component is zero','InvalidAccessError');
            const angle=Math.atan2(y,x),c=Math.cos(angle),s=Math.sin(angle);return matrix(product(a,[c,s,-s,c,0,0]));
        }
        flipX(){return matrix(product(state(matrices,this),[-1,0,0,1,0,0]));}
        flipY(){return matrix(product(state(matrices,this),[1,0,0,-1,0,0]));}
        skewX(angle){const a=state(matrices,this);required(arguments.length,1);angle=number(angle,true);return matrix(product(a,[1,0,Math.tan(angle*Math.PI/180),1,0,0]));}
        skewY(angle){const a=state(matrices,this);required(arguments.length,1);angle=number(angle,true);return matrix(product(a,[1,Math.tan(angle*Math.PI/180),0,1,0,0]));}
    }
    for(const [ctor,map,keys,float] of [[SVGRect,rects,['x','y','width','height'],true],
        [SVGPoint,points,['x','y'],true],[SVGMatrix,matrices,['a','b','c','d','e','f'],false]]){
        for(const [i,key] of keys.entries())Object.defineProperty(ctor.prototype,key,{
            enumerable:true,configurable:true,get(){return state(map,this)[i];},
            set(value){const s=state(map,this);s[i]=number(value,float);}
        });
        for(const key of Object.getOwnPropertyNames(ctor.prototype))if(key!=='constructor')Object.defineProperty(ctor.prototype,key,{enumerable:true});
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
        Object.defineProperty(globalThis,ctor.name,{value:ctor,configurable:true,writable:true});
    }
    for(const ctor of [SVGGraphicsElement,SVGGeometryElement,SVGSVGElement])
        Object.defineProperty(ctor.prototype,Symbol.toStringTag,{value:ctor.name,configurable:true});
    for(const name of ['focus','blur','tabIndex'])
        Object.defineProperty(SVGElement.prototype,name,Object.getOwnPropertyDescriptor(HTMLElement.prototype,name));
    Object.defineProperty(SVGGraphicsElement.prototype,'getBBox',{enumerable:true,configurable:true,writable:true,
        value:function getBBox(){return rect(query(this,0));}
    });
    for(const [name,mode] of [['getCTM',2],['getScreenCTM',3]])
        Object.defineProperty(SVGGraphicsElement.prototype,name,{enumerable:true,configurable:true,writable:true,
            value:{[name](){const values=query(this,mode);return values===null?null:matrix(values);}}[name]
        });
    for(const [name,mode] of [['isPointInFill',4],['isPointInStroke',5]])
        Object.defineProperty(SVGGeometryElement.prototype,name,{enumerable:true,configurable:true,writable:true,
            value:{[name](point={}){return query(this,mode,point);}}[name]
        });
    for(const [name,create] of [['createSVGRect',()=>rect([0,0,0,0])],['createSVGPoint',()=>point([0,0])],['createSVGMatrix',()=>matrix([1,0,0,1,0,0])]])
        Object.defineProperty(SVGSVGElement.prototype,name,{enumerable:true,configurable:true,writable:true,
            value:{[name](){query(this,1);return create();}}[name]
        });
})
